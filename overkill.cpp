// Overkill: a standalone VISE plugin for GTA VI 1.0.2.1.
//
// Any ped that loses a large share of its health in a single tick to an explosion
// (tank shells, rockets, grenades...) or a vehicle impact is torn apart through the
// game's own dismemberment manager (head, both arms, both legs).
//
// Detection: every tick, walk the game's ped pool and compare each ped's health
// with the previous tick. A big one-tick drop is classified by checking for an
// explosion near the ped and the game's "damaged by any vehicle" flag.
//
// Game ABI (dismemberment request layout, manager, ped pool, handle conversion)
// comes from the Quicksilver World Controls fork, where it is confirmed working,
// which in turn credits fxceless/bbc-mods (chainsaw dismemberment research).

#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include <tlhelp32.h>

#include "vise.hpp"
#include "vise_natives.hpp"
#include "vise_game.hpp"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {

// ------------------------------------------------------------------ state

vise::Host g_host{nullptr};
vise::game::NativeInvoker g_inv;
vise_handle_t g_tick{};
uintptr_t g_base = 0;
double g_time = 0;
char g_ini[MAX_PATH * 2] = {};

struct Config {
    bool enabled = true;
    bool explosions = true;
    bool vehicles = true;
    bool gunshots = true;        // gunshots and any other cause
    float share = 0.5f;          // fraction of max health lost in one tick
    bool precise_cuts = false;   // cut at hand/forearm/calf/foot (unverified visually)
    float explosion_radius = 8.f;
    bool only_hit_limb = true;    // false: every burst removes head, arms and legs (0.1.0 behaviour)
    float burst_radius = 3.f;     // explosion this close = direct hit, whole body goes
    float torso_burst_share = .9f; // explosion/vehicle torso hit this big = whole body goes
    bool log = false;
} g_cfg;

void logf(vise_log_level_t level, const char* fmt, ...)
{
    if (!g_host.get()) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    const int n = std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) g_host.log(level, std::string_view(buf, std::min<size_t>(n, sizeof buf - 1)));
}

// ------------------------------------------------------------------ memory

bool safe_copy(void* dst, const void* src, size_t n)
{
    __try {
        std::memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool rd(uintptr_t addr, T& out)
{
    return addr > 0x10000 && safe_copy(&out, reinterpret_cast<const void*>(addr), sizeof(T));
}

uintptr_t find_image_base()
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W e{};
    e.dwSize = sizeof e;
    uintptr_t found = 0;
    for (BOOL ok = Module32FirstW(snap, &e); ok; ok = Module32NextW(snap, &e))
        if (wcsstr(e.szModule, L"larp-image")) {
            found = reinterpret_cast<uintptr_t>(e.modBaseAddr);
            break;
        }
    CloseHandle(snap);
    return found;
}

// ------------------------------------------------------------------ game ABI (1.0.2.1)

namespace game {
constexpr uintptr_t manager_rva = 0x0AB56D88;
constexpr uintptr_t pool_rva = 0x0ABB6918;
constexpr uintptr_t ctor_rva = 0x01BFC6F0;
constexpr uintptr_t execute_rva = 0x033A8E00;
constexpr uintptr_t mask_helper_rva = 0x01B77B50;
constexpr uintptr_t entity_to_handle_rva = 0x1FBBAC0; // (entity, NativeHandle* out, int mode)
constexpr uint32_t invalid_ped = 0x1FFFF;
// CDismembermentMgr limb bits (bbc-mods chainsaw research, 1.0.2.1)
enum Limb : int {
    Head = 0,
    LHand = 3, LForearm = 4, LUpperArm = 5,
    RHand = 6, RForearm = 7, RUpperArm = 8,
    LFoot = 9, LCalf = 10, LThigh = 11,
    RFoot = 12, RCalf = 13, RThigh = 14,
    Torso = -1, // no limb: chest, pelvis, root
};
// whole-body burst: head, both upper arms, both thighs
constexpr uint64_t burst_mask = (1ull << Head) | (1ull << LUpperArm) | (1ull << RUpperArm) | (1ull << LThigh) | (1ull << RThigh);

constexpr uint8_t ctor_sig[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xC4, 0xE2, 0x79, 0x18, 0x05};
constexpr uint8_t execute_sig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53};
constexpr uint8_t mask_sig[] = {0xB8, 1, 0, 0, 0, 0xC4, 0xE2, 0xE9, 0xF7, 0xC0, 0xC1, 0xEA, 6, 0x48, 0x09, 0x44, 0xD1, 0x60, 0xC3};
constexpr uint8_t force_sig[] = {0x80, 0x7D, 0x6E, 0};

struct alignas(16) Request {
    uint32_t victim, attacker, other, reserved;
    float impulse[4], spin[4];
    uint8_t private_fields[0x30];
    uint64_t limbs;
    uint32_t effect;
    uint8_t effects, partial, force, padding;
    uint8_t tail[0x10];
};
static_assert(sizeof(Request) == 0x80 && offsetof(Request, limbs) == 0x60 && offsetof(Request, force) == 0x6E);

using Construct = void(__fastcall*)(Request*);
using Execute = uint8_t(__fastcall*)(uintptr_t, Request*);
using EntityToHandle = void(__fastcall*)(void*, vise::NativeHandle*, int);

bool available = false;

template <size_t N>
bool matches(uintptr_t at, const uint8_t (&want)[N])
{
    uint8_t got[N]{};
    return safe_copy(got, reinterpret_cast<const void*>(at), N) && std::memcmp(got, want, N) == 0;
}

bool verify()
{
    available = g_base && matches(g_base + ctor_rva, ctor_sig) && matches(g_base + execute_rva, execute_sig) &&
                matches(g_base + mask_helper_rva, mask_sig) && matches(g_base + 0x033A8EDD, force_sig);
    return available;
}

struct Pool {
    uintptr_t storage = 0, flags = 0;
    uint32_t stride = 0, capacity = 0, live_mask = 0;
};

bool read_pool(Pool& p)
{
    uintptr_t pool = 0;
    if (!rd(g_base + pool_rva, pool) || !rd(pool, p.storage) || !rd(pool + 8, p.stride) || !rd(pool + 12, p.capacity) ||
        !rd(pool + 0x28, p.flags) || !rd(pool + 0x30, p.live_mask))
        return false;
    return p.storage && p.flags && p.stride && p.stride <= 0x10000 && p.capacity && p.capacity <= 0x20000 && p.live_mask;
}

// pool id of a ped (index | generation bits), as the dismemberment manager expects
bool pool_id(const Pool& p, uint32_t index, uint32_t& id)
{
    uint32_t entry = 0;
    if (index >= p.capacity || !rd(p.flags + index * 4ull, entry) || (entry & p.live_mask) != p.live_mask) return false;
    id = index | (entry & 0x07FE0000u);
    return id != invalid_ped;
}

bool to_handle(void* ent, vise::NativeHandle& h)
{
    __try {
        reinterpret_cast<EntityToHandle>(g_base + entity_to_handle_rva)(ent, &h, 2);
        return h.valid();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int submit(uint32_t victim, uint32_t attacker, uint64_t limbs, float up, float spin)
{
    uintptr_t manager = 0;
    if (!available || !rd(g_base + manager_rva, manager) || manager < 0x10000) return -1;
    __try {
        Request r{};
        reinterpret_cast<Construct>(g_base + ctor_rva)(&r);
        r.victim = victim;
        r.attacker = attacker;
        r.other = invalid_ped;
        r.impulse[0] = 0; r.impulse[1] = 0; r.impulse[2] = up; r.impulse[3] = 0;
        r.spin[0] = spin; r.spin[1] = -spin; r.spin[2] = spin * .5f; r.spin[3] = 0;
        r.limbs = limbs;
        r.effects = 1;
        r.partial = 0;
        r.force = 1;
        return reinterpret_cast<Execute>(g_base + execute_rva)(manager, &r) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        available = false;
        return -2;
    }
}
} // namespace game

// ------------------------------------------------------------------ hit limb

using vise::game::joaat32;

struct BonePart { uint32_t bone; int limb; const char* name; };
// Bones the game reports for a hit, by JOAAT name hash, and the limb they belong to.
constexpr BonePart kBones[] = {
    {joaat32("SKEL_Head"), game::Head, "head"},        {joaat32("SKEL_Neck_1"), game::Head, "neck"},
    {joaat32("SKEL_Neck0"), game::Head, "neck"},       {joaat32("SKEL_Neck1"), game::Head, "neck"},
    {joaat32("SKEL_L_Hand"), game::LHand, "left hand"}, {joaat32("SKEL_R_Hand"), game::RHand, "right hand"},
    {joaat32("SKEL_L_Forearm"), game::LForearm, "left forearm"}, {joaat32("SKEL_R_Forearm"), game::RForearm, "right forearm"},
    {joaat32("RB_L_ForeArmRoll"), game::LForearm, "left forearm"}, {joaat32("RB_R_ForeArmRoll"), game::RForearm, "right forearm"},
    {joaat32("SKEL_L_UpperArm"), game::LUpperArm, "left upper arm"}, {joaat32("SKEL_R_UpperArm"), game::RUpperArm, "right upper arm"},
    {joaat32("RB_L_ArmRoll"), game::LUpperArm, "left upper arm"}, {joaat32("RB_R_ArmRoll"), game::RUpperArm, "right upper arm"},
    {joaat32("SKEL_L_Clavicle"), game::LUpperArm, "left shoulder"}, {joaat32("SKEL_R_Clavicle"), game::RUpperArm, "right shoulder"},
    {joaat32("SKEL_L_Foot"), game::LFoot, "left foot"}, {joaat32("SKEL_R_Foot"), game::RFoot, "right foot"},
    {joaat32("SKEL_L_Toe0"), game::LFoot, "left foot"}, {joaat32("SKEL_R_Toe0"), game::RFoot, "right foot"},
    {joaat32("SKEL_L_Calf"), game::LCalf, "left calf"}, {joaat32("SKEL_R_Calf"), game::RCalf, "right calf"},
    {joaat32("SKEL_L_Thigh"), game::LThigh, "left thigh"}, {joaat32("SKEL_R_Thigh"), game::RThigh, "right thigh"},
    {joaat32("RB_L_ThighRoll"), game::LThigh, "left thigh"}, {joaat32("RB_R_ThighRoll"), game::RThigh, "right thigh"},
    {joaat32("SKEL_ROOT"), game::Torso, "root"},       {joaat32("SKEL_Pelvis"), game::Torso, "pelvis"},
    {joaat32("SKEL_Spine_Root"), game::Torso, "torso"}, {joaat32("SKEL_Spine0"), game::Torso, "torso"},
    {joaat32("SKEL_Spine1"), game::Torso, "torso"},    {joaat32("SKEL_Spine2"), game::Torso, "chest"},
    {joaat32("SKEL_Spine3"), game::Torso, "chest"},
};
// Reference bones for hits on bones not listed above (fingers, toes, face...):
// the hit counts as the nearest of these.
constexpr uint32_t kNearest[] = {
    joaat32("SKEL_Head"), joaat32("SKEL_L_Hand"), joaat32("SKEL_R_Hand"), joaat32("SKEL_L_Forearm"),
    joaat32("SKEL_R_Forearm"), joaat32("SKEL_L_UpperArm"), joaat32("SKEL_R_UpperArm"), joaat32("SKEL_L_Foot"),
    joaat32("SKEL_R_Foot"), joaat32("SKEL_L_Calf"), joaat32("SKEL_R_Calf"), joaat32("SKEL_L_Thigh"),
    joaat32("SKEL_R_Thigh"), joaat32("SKEL_Spine2"), joaat32("SKEL_Pelvis"), joaat32("SKEL_Spine0"),
};

// Cuts the game is confirmed to show: head, upper arm (whole arm), thigh (whole leg).
int whole_limb(int limb)
{
    switch (limb) {
    case game::LHand: case game::LForearm: return game::LUpperArm;
    case game::RHand: case game::RForearm: return game::RUpperArm;
    case game::LFoot: case game::LCalf: return game::LThigh;
    case game::RFoot: case game::RCalf: return game::RThigh;
    default: return limb;
    }
}
const char* limb_name(int limb)
{
    switch (limb) {
    case game::Head: return "head";
    case game::LUpperArm: return "left arm"; case game::RUpperArm: return "right arm";
    case game::LThigh: return "left leg"; case game::RThigh: return "right leg";
    default: return "limb";
    }
}

const BonePart* part_of(uint32_t bone)
{
    for (const auto& b : kBones) if (b.bone == bone) return &b;
    return nullptr;
}

bool bone_position(const vise::NativeHandle& ped, uint32_t bone, vise::Vec3& at)
{
    const auto index = g_inv.try_call<int32_t>(vise::natives::ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME, ped, bone);
    if (!index || *index < 0) return false;
    at = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE, ped, *index);
    return std::isfinite(at.x) && std::isfinite(at.y) && std::isfinite(at.z) && (at.x || at.y || at.z);
}

// Which part of the body took the last hit. nullptr if the game recorded none.
const BonePart* hit_part(const vise::NativeHandle& ped, uint32_t& raw)
{
    alignas(16) uint32_t bone = 0;
    raw = 0;
    // GTA VI 1.0.2.1 GET_PED_LAST_DAMAGE_BONE: handle (2 cells), u32* out; returns bool.
    // The out value is the JOAAT hash of the bone name; SKEL_ROOT when none is recorded.
    const auto ok = g_inv.try_call<bool>(vise::natives::PED::GET_PED_LAST_DAMAGE_BONE, ped, &bone);
    if (!ok || !*ok) return nullptr;
    raw = bone;
    if (const BonePart* p = part_of(bone)) return p;
    vise::Vec3 hit{};
    if (!bone_position(ped, bone, hit)) return nullptr;
    const BonePart* best = nullptr;
    float best_d = 1e9f;
    for (uint32_t ref : kNearest) {
        vise::Vec3 at{};
        if (!bone_position(ped, ref, at)) continue;
        const float dx = at.x - hit.x, dy = at.y - hit.y, dz = at.z - hit.z, d = dx * dx + dy * dy + dz * dz;
        if (d < best_d) { best_d = d; best = part_of(ref); }
    }
    return best;
}

// ------------------------------------------------------------------ detection

struct Tracked {
    uint32_t id = 0;        // pool id incl. generation; 0 = slot unused
    int32_t health = 0;
    int32_t max_health = 0;
    bool skip = false;      // player or non-human
    bool done = false;      // already burst
};
std::vector<Tracked> g_peds;
int g_bursts = 0;
uint32_t g_player_id = game::invalid_ped; // attacker credited for bursts

const char* cause_name(int c) { return c == 1 ? "explosion" : c == 2 ? "vehicle" : c == 3 ? "gunshot/hit" : "none"; }

void scan()
{
    game::Pool pool{};
    if (!game::read_pool(pool)) return;
    if (g_peds.size() < pool.capacity) g_peds.resize(pool.capacity);

    const auto player = vise::game::Player::local(g_inv).ped_handle();

    for (uint32_t i = 0; i < pool.capacity; ++i) {
        uint32_t id = 0;
        Tracked& t = g_peds[i];
        if (!game::pool_id(pool, i, id)) { t.id = 0; continue; }
        void* ent = reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride));
        vise::NativeHandle h{};
        if (t.id != id) { // new ped in this slot
            t = Tracked{};
            t.id = id;
            if (!game::to_handle(ent, h)) { t.skip = true; continue; }
            const bool is_player = player.valid() && h.lo == player.lo && h.hi == player.hi;
            if (is_player) g_player_id = id;
            t.skip = is_player || !g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, h);
            t.max_health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, h);
            t.health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
            continue;
        }
        if (t.skip || t.done) continue;
        if (!game::to_handle(ent, h)) continue;
        if (player.valid() && h.lo == player.lo && h.hi == player.hi) { g_player_id = id; t.skip = true; continue; }

        const int32_t now = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
        const int32_t drop = t.health - now;
        t.health = now;
        if (t.max_health <= 0) t.max_health = std::max(now, 1);
        if (drop <= 0 || drop < g_cfg.share * t.max_health) continue;

        // big one-tick drop: find out what did it
        int cause = 0;
        const auto at = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, h, true);
        if (g_cfg.explosions && vise::game::Fire(g_inv).is_explosion_in_sphere(
                vise::game::ExplosionTag::DontCare, at, g_cfg.explosion_radius))
            cause = 1;
        else if (g_cfg.vehicles && g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE, h))
            cause = 2;
        else if (g_cfg.gunshots)
            cause = 3;
        g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);

        if (!cause) {
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: big hit ignored (lost %d of %d, no explosion or vehicle)", drop, t.max_health);
            continue;
        }

        // What comes off:
        //  - an explosion right on top of the body: everything
        //  - a hit on a limb or the head: only that part
        //  - an explosion or vehicle hit to the torso that took (nearly) all health: everything
        //  - anything else: nothing
        uint32_t raw_bone = 0;
        const BonePart* part = hit_part(h, raw_bone);
        uint64_t limbs = 0;
        const char* what = "nothing";
        const bool direct_blast = cause == 1 &&
            vise::game::Fire(g_inv).is_explosion_in_sphere(vise::game::ExplosionTag::DontCare, at, g_cfg.burst_radius);
        const bool crushing = cause != 3 && drop >= g_cfg.torso_burst_share * t.max_health;
        if (!g_cfg.only_hit_limb || direct_blast) {
            limbs = game::burst_mask;
            what = direct_blast && g_cfg.only_hit_limb ? "whole body (direct blast)" : "whole body";
        } else if (part && part->limb >= 0) {
            const int limb = g_cfg.precise_cuts ? part->limb : whole_limb(part->limb);
            limbs = 1ull << limb;
            what = g_cfg.precise_cuts ? part->name : limb_name(limb);
        } else if (crushing) {
            limbs = game::burst_mask;
            what = "whole body (torso)";
        }
        if (!limbs) {
            if (g_cfg.log)
                logf(VISE_LOG_INFO, "overkill: %s took %d of %d health on the %s (bone 0x%08X) -> left intact",
                     cause_name(cause), drop, t.max_health, part ? part->name : "unknown part", raw_bone);
            continue;
        }

        // let the parts fly: explosions throw harder than cars and bullets
        const float up = cause == 1 ? 9.f : cause == 2 ? 6.f : 3.f, spin = cause == 1 ? 3.f : 2.f;
        const int result = game::submit(id, g_player_id, limbs, up, spin);
        t.done = result == 1;
        if (t.done) ++g_bursts;
        if (g_cfg.log)
            logf(result >= 0 ? VISE_LOG_INFO : VISE_LOG_WARN, "overkill: %s took %d of %d health (bone 0x%08X) -> %s: %s",
                 cause_name(cause), drop, t.max_health, raw_bone, what,
                 result == 1 ? "accepted" : result == 0 ? "rejected" : result == -1 ? "unavailable" : "faulted (disabled)");
    }
}

// ------------------------------------------------------------------ config

bool read_bool(const char* key, bool def)
{
    char v[16];
    GetPrivateProfileStringA("overkill", key, def ? "true" : "false", v, sizeof v, g_ini);
    return _stricmp(v, "true") == 0 || std::strcmp(v, "1") == 0 || _stricmp(v, "on") == 0;
}
float read_float(const char* key, float def, float lo, float hi)
{
    char v[32], d[32];
    std::snprintf(d, sizeof d, "%g", def);
    GetPrivateProfileStringA("overkill", key, d, v, sizeof v, g_ini);
    const float f = static_cast<float>(std::atof(v));
    return std::isfinite(f) ? std::clamp(f, lo, hi) : def;
}
void read_config()
{
    g_cfg.enabled = read_bool("Enabled", true);
    g_cfg.explosions = read_bool("Explosions", true);
    g_cfg.vehicles = read_bool("Vehicles", true);
    g_cfg.gunshots = read_bool("Gunshots", true);
    g_cfg.share = read_float("HealthShare", .5f, .05f, 1.f);
    g_cfg.precise_cuts = read_bool("PreciseCuts", false);
    g_cfg.explosion_radius = read_float("ExplosionRadius", 8.f, 1.f, 50.f);
    g_cfg.only_hit_limb = read_bool("OnlyHitLimb", true);
    g_cfg.burst_radius = read_float("DirectBlastRadius", 3.f, 0.f, 50.f);
    g_cfg.torso_burst_share = read_float("TorsoBurstShare", .9f, .05f, 1.01f);
    g_cfg.log = read_bool("Logging", false);
}
void save_config()
{
    auto w = [](const char* k, const char* v) { WritePrivateProfileStringA("overkill", k, v, g_ini); };
    auto f = [&](const char* k, float v) { char b[32]; std::snprintf(b, sizeof b, "%.2f", v); w(k, b); };
    w("Enabled", g_cfg.enabled ? "true" : "false");
    w("Explosions", g_cfg.explosions ? "true" : "false");
    w("Vehicles", g_cfg.vehicles ? "true" : "false");
    w("Gunshots", g_cfg.gunshots ? "true" : "false");
    f("HealthShare", g_cfg.share);
    w("PreciseCuts", g_cfg.precise_cuts ? "true" : "false");
    f("ExplosionRadius", g_cfg.explosion_radius);
    w("OnlyHitLimb", g_cfg.only_hit_limb ? "true" : "false");
    f("DirectBlastRadius", g_cfg.burst_radius);
    f("TorsoBurstShare", g_cfg.torso_burst_share);
    w("Logging", g_cfg.log ? "true" : "false");
}

// ------------------------------------------------------------------ vise-menu page

struct MenuApi { // vise-menu public extension ABI v1
    uint32_t size; uint16_t major, minor;
    vise_status_t(VISE_CALL* submenu)(const char*, const char*, const char*, uint64_t*);
    vise_status_t(VISE_CALL* remove_submenu)(uint64_t);
    vise_status_t(VISE_CALL* action)(const char*, const char*, const char*, void(VISE_CALL*)(void*), void*, uint64_t*);
    vise_status_t(VISE_CALL* toggle)(const char*, const char*, const char*, int32_t, void(VISE_CALL*)(void*, int32_t), void*, uint64_t*);
    vise_status_t(VISE_CALL* remove_item)(uint64_t);
    vise_status_t(VISE_CALL* set_toggle)(uint64_t, int32_t);
    int32_t(VISE_CALL* is_open)();
};

namespace menu {
enum Row { Enabled, OnlyLimb, Explosions, Vehicles, AnyHit, Share, Logging, Count };
constexpr const char* page_id = "overkill_settings";
const MenuApi* api = nullptr;
uint64_t page = 0;
std::array<uint64_t, Count> items{};
std::string shown;
double retry = 0;
std::mutex mutex;
std::vector<std::pair<int, int>> pending;

const MenuApi* resolve()
{
    HMODULE m = GetModuleHandleW(L"vise-menu.asi");
    if (!m) return nullptr;
    auto get = reinterpret_cast<const MenuApi*(VISE_CALL*)()>(GetProcAddress(m, "vise_menu_get_ext_v1"));
    const MenuApi* a = get ? get() : nullptr;
    return a && a->major == 1 && a->submenu && a->toggle && a->action && a->remove_item && a->set_toggle ? a : nullptr;
}
bool* flag(int row)
{
    switch (row) {
    case Enabled: return &g_cfg.enabled;
    case OnlyLimb: return &g_cfg.only_hit_limb;
    case Explosions: return &g_cfg.explosions;
    case Vehicles: return &g_cfg.vehicles;
    case AnyHit: return &g_cfg.gunshots;
    case Logging: return &g_cfg.log;
    default: return nullptr;
    }
}
void VISE_CALL on_toggle(void* user, int32_t on)
{
    std::lock_guard l(mutex);
    pending.push_back({int(reinterpret_cast<intptr_t>(user)) - 1, on});
}
void VISE_CALL on_action(void* user) { on_toggle(user, -1); }

std::array<std::string, Count> labels()
{
    char share[64];
    std::snprintf(share, sizeof share, "Damage needed: %.0f%% of health in one hit (cycle)", g_cfg.share * 100);
    return {"Overkill dismemberment", "Only the hit limb comes off", "Explosions tear bodies apart", "Hard vehicle hits tear bodies apart",
            "Gunshots and other big hits count", share, "Log each burst to vise.log"};
}
const char* describe(int row)
{
    switch (row) {
    case Enabled: return "Peds hit hard enough lose body parts through the game's own dismemberment system.";
    case OnlyLimb: return "On: only the part that was hit comes off (a headshot takes the head). Direct explosions and crushing torso hits still tear the whole body apart. Off: every burst removes head, arms and legs.";
    case Explosions: return "Tank shells, rockets, grenades and other explosions that deal enough damage in one hit.";
    case Vehicles: return "Being run over or rammed hard enough by any vehicle.";
    case AnyHit: return "Gunshots, melee and any other cause, when one hit removes enough health. Only the part that was hit comes off.";
    case Share: return "How much of a ped's max health one hit must remove before anything comes off. Lower means more cuts.";
    default: return "Writes one line per burst (and per ignored big hit) to vise.log for tuning.";
    }
}
void build()
{
    auto l = labels();
    std::string snap;
    for (auto& s : l) snap += s + '\n';
    if (snap == shown) {
        for (int r = 0; r < Count; ++r)
            if (bool* f = flag(r); f && items[r]) api->set_toggle(items[r], *f);
        return;
    }
    for (auto& it : items) if (it) api->remove_item(it);
    items.fill(0);
    for (int r = 0; r < Count; ++r) {
        void* user = reinterpret_cast<void*>(intptr_t(r + 1));
        if (bool* f = flag(r)) api->toggle(page_id, l[r].c_str(), describe(r), *f, on_toggle, user, &items[r]);
        else api->action(page_id, l[r].c_str(), describe(r), on_action, user, &items[r]);
    }
    shown = snap;
}
void tick()
{
    const MenuApi* now = resolve();
    if (now != api) { api = nullptr; page = 0; items.fill(0); shown.clear(); }
    if (!api && now && g_time >= retry) {
        if (now->submenu(page_id, "Overkill", "Heavy hits tear off the limb they land on; direct explosions tear peds apart.", &page) == VISE_OK) api = now;
        else retry = g_time + 2;
    }
    std::vector<std::pair<int, int>> todo;
    { std::lock_guard l(mutex); todo.swap(pending); }
    for (auto [row, value] : todo) {
        if (bool* f = flag(row)) *f = value != 0;
        else if (row == Share) {
            constexpr float steps[] = {.25f, .35f, .5f, .65f, .8f, .95f};
            float next = steps[0];
            for (float s : steps) if (s > g_cfg.share + .001f) { next = s; break; }
            g_cfg.share = next;
        }
        save_config();
    }
    if (api) build();
}
} // namespace menu

// ------------------------------------------------------------------ plugin

void VISE_CALL on_tick(void*, double dt)
{
    g_time += dt;
    menu::tick();
    if (!g_cfg.enabled || !game::available) return;
    scan();
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto s = api.check(); s != VISE_OK) return s;
    if (!api.has_capability("script_tick")) return VISE_ERR_NOT_SUPPORTED;
    if (const auto s = vise::fill_info(info, "Overkill", "0.2.1", "local"); s != VISE_OK) return s;
    g_host = api;
    g_inv.bind(api);

    // plugins\overkill.ini beside the .asi
    wchar_t wpath[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), wpath, MAX_PATH * 2);
    std::wstring p(wpath, n);
    p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"overkill.ini";
    WideCharToMultiByte(CP_ACP, 0, p.c_str(), -1, g_ini, sizeof g_ini, nullptr, nullptr);
    read_config();
    if (GetFileAttributesA(g_ini) == INVALID_FILE_ATTRIBUTES) save_config();

    g_base = find_image_base();
    if (!g_base) {
        logf(VISE_LOG_ERROR, "overkill: game image not found; disabled");
        return VISE_ERR_NOT_SUPPORTED;
    }
    if (!game::verify()) {
        logf(VISE_LOG_ERROR, "overkill: game code differs from 1.0.2.1 (dismemberment signatures); disabled");
        return VISE_ERR_NOT_SUPPORTED;
    }
    if (const auto r = api.register_tick(&on_tick, nullptr, &g_tick); r != VISE_OK) return r;
    logf(VISE_LOG_INFO, "overkill 0.2.1: dismemberment signatures verified; explosions=%d vehicles=%d gunshots=%d share=%.2f only_hit_limb=%d",
         g_cfg.explosions, g_cfg.vehicles, g_cfg.gunshots, g_cfg.share, g_cfg.only_hit_limb);
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    if (menu::api) {
        for (auto it : menu::items) if (it) menu::api->remove_item(it);
        if (menu::page && menu::api->remove_submenu) menu::api->remove_submenu(menu::page);
    }
    menu::api = nullptr;
    if (g_host.get() && g_tick.id) g_host.unregister_tick(g_tick);
    g_tick = {};
}
