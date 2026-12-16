// Overkill core: shared by the standalone overkill.asi and by plugins that bundle it
// (Quicksilver World Controls). GTA VI 1.0.2.1, VISE.
//
// Any ped that loses a large share of its health in one hit has the part that was hit
// cut off through the game's own dismemberment manager: a headshot takes the head, a
// hit on an arm or leg takes that limb. Direct explosions and crushing explosion or
// vehicle hits to the torso tear the whole body apart.
//
// Detection: every tick, walk the game's ped pool and compare each ped's health with
// the previous tick. A big one-tick drop is classified (explosion nearby, vehicle
// damage flag, anything else) and the hit bone is read with GET_PED_LAST_DAMAGE_BONE.
//
// Game ABI (dismemberment request layout, manager, ped pool, handle conversion) comes
// from fxceless/bbc-mods' chainsaw research, as verified in Quicksilver World Controls.
//
// Use:  overkill::start(host, image_base, ini_path, bundled)   once, at plugin init
//       overkill::tick(dt)                                     every VISE script tick
//       overkill::stop()                                       at plugin shutdown
// A bundled copy stands down while the standalone overkill.asi is loaded.
#pragma once

#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include <tlhelp32.h>

#include "vise.hpp"
#include "vise_natives.hpp"
#include "vise_game.hpp"

namespace overkill {

inline constexpr const char* kVersion = "1.0.1";

namespace {

// ------------------------------------------------------------------ state

vise::Host g_host{nullptr};
vise::game::NativeInvoker g_inv;
uintptr_t g_base = 0;
double g_time = 0;
char g_ini[MAX_PATH * 2] = {};
const char* g_section = "overkill"; // ini section read and written: the live settings, or a preset

// kill cam kinds, in Config::cam_on / cam_chance order (ini keys KillCam<Kind> and KillCam<Kind>Chance)
enum KillKind { KillDriving, KillHeadshot, KillGunshot, KillExplosion, KillBleedOut };
constexpr const char* kKillKinds[5] = {"Driving", "Headshot", "Gunshot", "Explosion", "BleedOut"};
// How the advanced kill cam gets from your view to the victim. Kills past kAlwaysZoomFrom always zoom.
enum Approach { ApproachAuto, ApproachFly, ApproachZoom, ApproachCut };
constexpr const char* kApproachKeys[4] = {"Auto", "Fly", "Zoom", "Cut"};
constexpr float kAlwaysZoomFrom = 200.f;
constexpr const char* kKillNames[5] = {"driving", "headshot", "gunshot", "explosion", "bleed-out"};

struct Config {
    bool enabled = true;
    bool explosions = true;
    bool vehicles = true;
    bool gunshots = true;        // gunshots and any other cause
    float share = 0.5f;          // fraction of max health lost in one tick
    float explosion_radius = 8.f;
    float burst_radius = 3.f;     // explosion this close = direct hit, whole body goes
    bool fatal_cuts = true;     // head or burst: instant death; leg: drop and bleed out
    float bleed_seconds = 15.f; // how long someone who lost a leg takes to bleed out
    bool blood_pools = true;    // pool blood on the floor where bodies land
    int blood_amount = 6;       // pools per whole-body burst (limb cuts get fewer)
    bool dying = true;          // maimed or badly hurt peds go down into the game's dying state (crawl, bleed out)
    bool spare_companions = true; // your partner (Lucia or Jason) and peds in your group are left alone
    bool spare_story = true;      // story characters (the game's persistent characters, and anyone it won't let die)
    int dying_level = 5;        // injury level held while dying (0..6)
    float slowmo_speed = .15f;
    float slowmo_seconds = .65f;
    float slowmo_recover = .25f;
    float slowmo_cooldown = 2.f;
    float killcam_range = 60.f;  // metres; kills further away do not count (gunshot kills: no limit)
    bool kill_cam = true;        // kill cam: your kills slow the game and a camera watches the victim die
    float killcam_seconds = 1.5f; // how long the kill cam holds (slow motion lasts at least this long)
    // which kills set it off, and how likely (percent): driving, headshot, other gunshot, explosion, bleed-out
    bool cam_on[5] = {true, true, true, true, false};
    float cam_chance[5] = {85.f, 100.f, 60.f, 85.f, 50.f};
    float cam_seconds[5] = {1.5f, 1.5f, 1.5f, 1.5f, 1.5f}; // how long it lingers, per kind
    // advanced kill cam: time freezes at the kill, the camera flies to the victim, then it plays in slow motion
    bool cam_adv[5] = {false, true, false, false, false};
    float adv_long_from = 100.f; // m; past this (0 = never) time stays frozen while the view zooms to them and their area loads
    int cam_approach[5] = {ApproachAuto, ApproachAuto, ApproachAuto, ApproachAuto, ApproachAuto}; // per kind
    float adv_long_hold = .45f;  // seconds that zoom-and-load hold lasts at adv_long_from (longer shots: up to twice)
    float adv_freeze = .8f;      // seconds frozen on the close-up after a long shot, before the slow motion
    float adv_fly_speed = 1.f;   // how fast the camera flies in (1 = normal)
    bool full_limbs = true;     // gunshots remove the piece they hit (game's own path, mask unlocked)
    bool post_mortem = true;    // allow cuts long after death
    float bullet_chance = 75.f; // gunshot dismemberment chance, %; 0 = the game's own roll
    // Per body part: the share of max health one hit must remove to take that piece off. While on, the game's
    // own bullet gore roll is held at (almost) never, so bullets also cut only when the part's threshold is met.
    bool part_thresholds = true;
    float part_share[7] = {.50f, .10f, .20f, .35f, .10f, .20f, .35f}; // PartKind order
    bool log = false;
    int ini_changes = 0;        // when overkill.ini is edited by hand while the game runs: IniChanges order
} g_cfg;
enum IniChanges { IniAsk, IniAlways, IniOff };
constexpr const char* kIniChangesKeys[3] = {"Ask", "Always", "Off"};

enum PartKind { PartHead, PartHand, PartForearm, PartUpperArm, PartFoot, PartCalf, PartThigh };
constexpr const char* kPartKeys[7] = {"Head", "Hand", "Forearm", "UpperArm", "Foot", "Calf", "Thigh"};
// Which threshold a limb uses, or -1 (torso, unknown): those use HealthShare.
inline int part_kind(int limb)
{
    switch (limb) {
    case 0: return PartHead;
    case 3: case 6: return PartHand;
    case 4: case 7: return PartForearm;
    case 5: case 8: return PartUpperArm;
    case 9: case 12: return PartFoot;
    case 10: case 13: return PartCalf;
    case 11: case 14: return PartThigh;
    default: return -1;
    }
}
// The game's bullet gore roll Overkill asks for: the GunshotChance, or (nearly) never while per-part thresholds
// decide (0 would mean "leave the game's own roll", so a tiny chance stands for never).
inline float bullet_roll() { return g_cfg.part_thresholds ? .0001f : g_cfg.bullet_chance; }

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

// ------------------------------------------------------------------ native gore switches (1.0.2.1)
// Three switches in the game's own dismemberment code, the ones GoreVI by Ridz showed can be turned on
// (found by Ridz; written anew here against the game's code, nothing of GoreVI's is used):
//  - bullet chance: the call that rolls a gunshot's dismemberment probability returns a fixed chance instead;
//  - full limbs: the gunshot path stops masking the limbs it may remove (and rdx,[rcx+60h] -> mov rdx,[rcx+60h]),
//    so the piece the bullet hit (hand, forearm, foot, calf...) comes off;
//  - post-mortem: the "more than 10 s after death" refusal is skipped.
// Each is written only where the game's bytes are exactly the original ones, with one aligned 8-byte store, and
// put back on stop. If another mod (GoreVI) already changed them, they are left alone.
namespace native_gore {
constexpr uintptr_t chance_site = 0x026D8970; // ... c5 f8 28 d6 | e8 <rel32 -> 0x1ACEE60> | 48 8b
constexpr uint8_t chance_orig[8] = {0xD6, 0xE8, 0xEA, 0x64, 0x3F, 0xFF, 0x48, 0x8B};
constexpr uintptr_t limbs_site = 0x026D8BD8;  // 00 | 48 23 51 60 | e8 6e 5f
constexpr uint8_t limbs_orig[8] = {0x00, 0x48, 0x23, 0x51, 0x60, 0xE8, 0x6E, 0x5F};
constexpr uintptr_t death_site = 0x033AB0F8;  // 27 00 00 | 7f c7 (jg) | 48 89 f1
constexpr uint8_t death_orig[8] = {0x27, 0x00, 0x00, 0x7F, 0xC7, 0x48, 0x89, 0xF1};

struct Site { uintptr_t at = 0; uint64_t orig = 0; bool on = false; };
Site g_chance, g_limbs, g_death;
uint8_t* g_stub = nullptr; // movss xmm0,[rip+1]; ret; <float chance>

void* alloc_near(uintptr_t site, size_t size)
{
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    for (uintptr_t delta = gran; delta < 0x70000000ull; delta += gran * 16)
        for (int sign = 1; sign >= -1; sign -= 2) {
            uintptr_t hint = ((sign > 0) ? site + delta : site - delta) & ~(gran - 1);
            if (hint < 0x10000) continue;
            void* mem = VirtualAlloc(reinterpret_cast<void*>(hint), size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (!mem) continue;
            const auto d = reinterpret_cast<intptr_t>(mem) - static_cast<intptr_t>(site);
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) return mem;
            VirtualFree(mem, 0, MEM_RELEASE);
        }
    return nullptr;
}

bool store8(uintptr_t at, uint64_t value)
{
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(at), 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(at), static_cast<LONG64>(value));
    VirtualProtect(reinterpret_cast<void*>(at), 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), 8);
    return true;
}

// Writes `value` over the 8 bytes at base+rva if they are exactly `orig`.
const char* apply(Site& s, uintptr_t rva, const uint8_t (&orig)[8], uint64_t value)
{
    if (s.on) return "on";
    uint64_t now = 0, want = 0;
    std::memcpy(&want, orig, 8);
    if (!rd(g_base + rva, now)) return "unreadable";
    if (now != want) return "already changed (GoreVI installed?)";
    if (!store8(g_base + rva, value)) return "write failed";
    s = {g_base + rva, want, true};
    return "on";
}
void undo(Site& s)
{
    if (s.on) store8(s.at, s.orig);
    s.on = false;
}

void set_chance(float chance)
{
    if (g_stub) std::memcpy(g_stub + 9, &chance, 4);
}

void enable(bool full_limbs, bool post_mortem, float bullet_chance)
{
    if (full_limbs) {
        uint64_t v; std::memcpy(&v, limbs_orig, 8);
        reinterpret_cast<uint8_t*>(&v)[2] = 0x8B; // and -> mov
        logf(VISE_LOG_INFO, "overkill: full limbs from gunshots: %s", apply(g_limbs, limbs_site, limbs_orig, v));
    }
    if (post_mortem) {
        uint64_t v; std::memcpy(&v, death_orig, 8);
        reinterpret_cast<uint8_t*>(&v)[3] = 0x90; reinterpret_cast<uint8_t*>(&v)[4] = 0x90;
        logf(VISE_LOG_INFO, "overkill: cuts long after death: %s", apply(g_death, death_site, death_orig, v));
    }
    if (bullet_chance > 0.f) {
        const uintptr_t call_at = g_base + chance_site + 1;
        if (!g_stub) {
            g_stub = static_cast<uint8_t*>(alloc_near(call_at, 64));
            if (g_stub) {
                const uint8_t code[] = {0xF3, 0x0F, 0x10, 0x05, 0x01, 0x00, 0x00, 0x00, 0xC3, 0, 0, 0, 0};
                std::memcpy(g_stub, code, sizeof code);
            }
        }
        if (!g_stub) {
            logf(VISE_LOG_WARN, "overkill: gunshot chance: no memory near the game");
        } else {
            set_chance(bullet_chance / 100.f);
            uint64_t v; std::memcpy(&v, chance_orig, 8);
            const int32_t rel = static_cast<int32_t>(reinterpret_cast<intptr_t>(g_stub) - static_cast<intptr_t>(call_at + 5));
            std::memcpy(reinterpret_cast<uint8_t*>(&v) + 2, &rel, 4);
            logf(VISE_LOG_INFO, "overkill: gunshot dismemberment chance %.0f%%: %s", bullet_chance,
                 apply(g_chance, chance_site, chance_orig, v));
        }
    }
}

void disable()
{
    undo(g_chance);
    undo(g_limbs);
    undo(g_death);
}
} // namespace native_gore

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

// ------------------------------------------------------------------ rng (blood spread)

struct Rng {
    uint32_t s;
    float next() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFF) / 65535.f; } // 0..1
};


// ------------------------------------------------------------------ kill slow motion
//
// A nearby kill slows the game briefly, then eases back to normal speed. Only when the game is running at
// normal speed (a time-control mod's slow world, time stop or anything else changing game speed wins), and it stops
// at once, without touching the speed, if someone else changes it meanwhile.
// While the game is slowed it never takes a step shorter than 1/30 s: it saves up slowed time and moves the
// world in 1/30 s jumps, a few times a second, so slow motion is choppy and a near-freeze barely freezes.
// The two loads of that minimum in the engine timer are pointed at our own value, made tiny during the kill
// cam (as Quicksilver does for its slow world). Standalone only: bundled, the host plugin owns these sites
// and asks kill_cam_running() instead.
namespace fine_time {
constexpr uintptr_t kMinRva = 0x06847660;                  // the engine's minimum slowed step (1/30 s)
constexpr uintptr_t kSites[2] = {0x0222607D, 0x0222609C};  // vmovss xmm1|xmm3, [rip -> kMinRva]
constexpr uint8_t kRegs[2] = {0x0D, 0x1D};
float* value = nullptr;
float original = 1.f / 30.f;
uint8_t saved[2][8]{};
bool ready = false, fine = false;
bool write(uintptr_t at, const uint8_t* bytes)
{
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(at), 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(reinterpret_cast<void*>(at), bytes, 8);
    VirtualProtect(reinterpret_cast<void*>(at), 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), 8);
    return true;
}
void* alloc_near(uintptr_t site)
{
    for (uintptr_t delta = 0x10000; delta < 0x70000000ull; delta += 0x100000)
        for (int sign = 1; sign >= -1; sign -= 2) {
            const uintptr_t hint = ((sign > 0) ? site + delta : site - delta) & ~uintptr_t(0xFFFF);
            void* mem = VirtualAlloc(reinterpret_cast<void*>(hint), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!mem) continue;
            const auto d = reinterpret_cast<intptr_t>(mem) - static_cast<intptr_t>(site);
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) return mem;
            VirtualFree(mem, 0, MEM_RELEASE);
        }
    return nullptr;
}
void install()
{
    if (ready || !g_base) return;
    float v = 0;
    if (!rd(g_base + kMinRva, v) || !std::isfinite(v) || v <= 0 || v > .1f) return;
    original = v;
    uint8_t expect[2][8];
    for (int i = 0; i < 2; ++i) {
        const uintptr_t site = g_base + kSites[i];
        const int32_t disp = int32_t(intptr_t(g_base + kMinRva) - intptr_t(site + 8));
        const uint8_t e[8] = {0xC5, 0xFA, 0x10, kRegs[i], 0, 0, 0, 0};
        std::memcpy(expect[i], e, 8);
        std::memcpy(expect[i] + 4, &disp, 4);
        if (std::memcmp(reinterpret_cast<const void*>(site), expect[i], 8) != 0) {
            logf(VISE_LOG_WARN, "overkill: timer step site differs (another mod owns it?); kill cam slow motion stays choppy");
            return;
        }
    }
    value = static_cast<float*>(alloc_near(g_base + kSites[0]));
    if (!value) return;
    *value = original;
    for (int i = 0; i < 2; ++i) {
        const uintptr_t site = g_base + kSites[i];
        std::memcpy(saved[i], expect[i], 8);
        uint8_t code[8];
        std::memcpy(code, expect[i], 8);
        const int32_t disp = int32_t(intptr_t(value) - intptr_t(site + 8));
        std::memcpy(code + 4, &disp, 4);
        if (!write(site, code)) {
            if (i == 1) write(g_base + kSites[0], saved[0]);
            return;
        }
    }
    ready = true;
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: smooth slow motion ready (game minimum step %.4f s)", original);
}
void set(bool on)
{
    if (!ready || on == fine) return;
    fine = on;
    *value = on ? 1e-9f : original;
}
void remove()
{
    if (!ready) return;
    *value = original;
    for (int i = 0; i < 2; ++i) write(g_base + kSites[i], saved[i]);
    ready = fine = false; // the value page is kept: a game thread may still be reading it
}
} // namespace fine_time

namespace slowmo {
constexpr uintptr_t scale_rva = 0x06DF5B80;      // the game's current time scale (float)
constexpr uintptr_t scale_lock_rva = 0x098F8278; // SET_TIME_SCALE's lock byte (as Quicksilver clears it)
bool active = false;
double started = 0, next_allowed = 0, last_shot = -100, cam_last = 0;
float last_set = 1.f, hold = 0;
uint32_t rng = 0x5EED1234u;

// kill cam
constexpr uint64_t POINT_CAM_AT_ENTITY = 0xF8B2C59E03D79819ull; // (cam, entity, Vec3 offset, bool), 1.0.2.1 handler
constexpr uint64_t SET_CAM_ACTIVE_WITH_INTERP = 0x783E537074EA51D6ull; // (to, from, ms, ease pos, ease rot)
constexpr uint64_t SET_HD_AREA = 0x05CA34B247746FA5ull;   // (Vec3 pos, float radius), 1.0.2.1 handler
constexpr uint64_t CLEAR_HD_AREA = 0xB1AD8D7227C4DDBCull;
constexpr uint64_t IS_CAM_INTERPOLATING = 0x55E842D4A87070E3ull; // (cam) -> bool
constexpr uint64_t HAS_DAMAGED_BY_ENTITY = 0xEEBC537984918413ull; // (entity, entity, bool, bool) -> bool
int32_t cam = 0, cam_mid = 0, cam_end = 0, cam_zoom = 0;
bool focused = false; // a high-detail area set round a far victim
bool cam_checked = false;
// advanced kill cam: frozen while the camera flies from your view to the victim, then slow motion
constexpr float kFreezeScale = .01f; // as near a stop as the game takes through SET_TIME_SCALE
bool adv = false;
double frozen_for = 0, fly_for = 0;
vise::NativeHandle adv_victim{};
vise::Vec3 fly_from{}, fly_to{}, adv_head{};
float fov_from = 50.f, adv_side = 1.f, adv_angle = 0.f, adv_lift = .6f;

bool read_scale(float& out)
{
    return rd(g_base + scale_rva, out) && std::isfinite(out);
}
void set_scale(float v)
{
    uint8_t* lock = reinterpret_cast<uint8_t*>(g_base + scale_lock_rva);
    DWORD old = 0;
    if (VirtualProtect(lock, 1, PAGE_READWRITE, &old)) { *lock = 0; VirtualProtect(lock, 1, old, &old); }
    g_inv.invoke_void(vise::natives::MISC::SET_TIME_SCALE, v);
    last_set = v;
}

void release_cam()
{
    adv = false;
    if (focused) {
        g_inv.invoke_void(CLEAR_HD_AREA); // drop the extra high-detail area round the victim
        focused = false;
    }
    vise::game::Camera c(g_inv);
    if (cam || cam_zoom || cam_mid || cam_end) c.render_script_cams(false, true, 300, true, false, 0);
    for (int32_t* k : {&cam, &cam_zoom, &cam_mid, &cam_end}) {
        if (!*k) continue;
        c.set_active(*k, false);
        c.destroy_cam(*k, false);
        *k = 0;
    }
}
// Two cameras around the victim, both looking at them; the game blends from the first to the second every
// frame (smooth, unlike moving one camera from a script tick): a slow arc round them and a gentle push in.
void start_cam(const vise::NativeHandle& victim, const vise::Vec3& at, const vise::Vec3& from, float seconds)
{
    float dx = from.x - at.x, dy = from.y - at.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < .1f) { dx = 1; dy = 0; } else { dx /= len; dy /= len; }
    rng = rng * 1664525u + 1013904223u;
    const float side = (rng >> 31) ? 1.f : -1.f;
    // start between you and them, off to one side; end further round and a little closer
    const float a0 = std::atan2(dy, dx) + side * .7f, a1 = a0 - side * .75f;
    const float r0 = 3.0f, r1 = 2.3f;
    const vise::Vec3 p0{at.x + std::cos(a0) * r0, at.y + std::sin(a0) * r0, at.z + .6f};
    const vise::Vec3 p1{at.x + std::cos(a1) * r1, at.y + std::sin(a1) * r1, at.z + .35f};
    vise::game::Camera c(g_inv);
    const uint32_t kind = vise::game::joaat32("DEFAULT_SCRIPTED_CAMERA");
    cam = c.create_camera_with_params(kind, p0, vise::Vec3{0, 0, 0}, 42.f, true, 2);
    cam_end = c.create_camera_with_params(kind, p1, vise::Vec3{0, 0, 0}, 34.f, false, 2);
    if (!cam || !cam_end) {
        if (g_cfg.log) logf(VISE_LOG_WARN, "overkill: kill cam could not be created");
        release_cam();
        return;
    }
    const vise::Vec3 aim{0, 0, .15f};
    g_inv.invoke_void(POINT_CAM_AT_ENTITY, cam, victim, aim, true);
    g_inv.invoke_void(POINT_CAM_AT_ENTITY, cam_end, victim, aim, true);
    c.render_script_cams(true, false, 0, true, false, 0);
    g_inv.invoke_void(SET_CAM_ACTIVE_WITH_INTERP, cam_end, cam, int32_t(seconds * 1000.f), int32_t(1), int32_t(1));
    cam_checked = false;
}
inline float smooth(float k) { k = k < 0 ? 0 : k > 1 ? 1 : k; return k * k * (3.f - 2.f * k); }
// Advanced: three cameras, and the game's own camera blends between them every rendered frame. (Moving a
// camera from the script tick looked choppy: while the game is slowed, script ticks come only about four
// times a second.) Your view -> close-up of the head (while frozen) -> a slow drift back round them.
bool adv_drift = false, adv_flying = false, adv_cut = false;
double adv_logged = 0, load_for = 0;
// Long shots: the game has to load the victim's area in full detail before the camera gets there, or it
// hitches and video memory jumps. The approach (per kind of kill) picks how the camera gets there:
//   Auto: fly; past the long-shot distance, first zoom down the line of fire while their area loads, then fly.
//   Fly: fly from your view.  Zoom: zoom while their area loads, then cut.  Cut: straight to the close-up.
// Past kAlwaysZoomFrom it always zooms and cuts, so only the one place has to load.
bool start_adv(const vise::NativeHandle& victim, const vise::Vec3& at, int kill)
{
    vise::game::Camera c(g_inv);
    // start exactly where the screen is looking from, at its zoom (through a scope: the scope's zoom)
    fly_from = g_inv.call<vise::Vec3>(vise::natives::CAMERA::GET_FINAL_RENDERED_CAM_COORD);
    fov_from = g_inv.call<float>(vise::natives::CAMERA::GET_FINAL_RENDERED_CAM_FOV);
    if (!(fov_from > .5f && fov_from < 130.f)) { fly_from = c.coords(); fov_from = c.fov(); }
    if (!(fov_from > .5f && fov_from < 130.f)) fov_from = 50.f;
    if (!bone_position(victim, joaat32("SKEL_Head"), adv_head)) adv_head = vise::Vec3{at.x, at.y, at.z + .6f};
    {
        // Aiming down a scope the view sits inside the rifle: a camera there shows the inside of the scope
        // (black, then a ring). Start a little way out in front of it, along the line to them, instead.
        const bool scoped = g_inv.call<bool>(vise::natives::CAMERA::IS_FIRST_PERSON_AIM_CAM_ACTIVE) || fov_from < 25.f;
        const float ex = adv_head.x - fly_from.x, ey = adv_head.y - fly_from.y, ez = adv_head.z - fly_from.z;
        const float d = std::sqrt(ex * ex + ey * ey + ez * ez);
        if (scoped && d > 3.f) {
            const float k = 1.2f / d;
            fly_from = vise::Vec3{fly_from.x + ex * k, fly_from.y + ey * k, fly_from.z + ez * k};
        }
    }
    adv_lift = adv_head.z - at.z;
    float dx = fly_from.x - adv_head.x, dy = fly_from.y - adv_head.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < .1f) { dx = 1; dy = 0; } else { dx /= len; dy /= len; }
    rng = rng * 1664525u + 1013904223u;
    adv_side = (rng >> 31) ? 1.f : -1.f;
    adv_angle = std::atan2(dy, dx) + adv_side * .45f; // from your side, a little off the line of fire
    fly_to = vise::Vec3{adv_head.x + std::cos(adv_angle) * 1.6f, adv_head.y + std::sin(adv_angle) * 1.6f, adv_head.z + .12f};
    // where the drift ends: further round, a little back and above, looking down at where they fall
    const float a2 = adv_angle - adv_side * .6f;
    const vise::Vec3 drift_to{at.x + std::cos(a2) * 2.3f, at.y + std::sin(a2) * 2.3f, at.z + 1.1f};
    // longer flights for longer shots: .7 s up close, up to 1.6 s from far off
    fly_for = (std::min)(1.6, .7 + double(len) / 250.0) / g_cfg.adv_fly_speed;
    const bool long_shot = (g_cfg.adv_long_from > 0 && len > g_cfg.adv_long_from) || len > kAlwaysZoomFrom;
    const int approach = len > kAlwaysZoomFrom ? ApproachZoom : g_cfg.cam_approach[kill];
    const bool zoom = approach == ApproachZoom || (approach == ApproachAuto && long_shot);
    adv_cut = approach == ApproachZoom || approach == ApproachCut;
    load_for = 0;
    if (long_shot) {
        // an extra high-detail area round them; loading stays centred on you, so your surroundings keep their
        // detail (moving the loading focus there made everything round you go rough for a moment)
        g_inv.invoke_void(SET_HD_AREA, adv_head, 60.f);
        focused = true;
    }
    if (zoom) {
        // time stays stopped while it loads, zoomed in on them (below): .45 s (by default), up to twice that
        // for the longest shots. Short, and the zoom starts at once, so it reads as part of the shot.
        const double base = g_cfg.adv_long_hold;
        const double past = g_cfg.adv_long_from > 0 && len > g_cfg.adv_long_from ? double(len - g_cfg.adv_long_from) : 0.0;
        load_for = (std::min)(2.0 * base, base + past / 450.0);
    }
    // then a beat on the close-up before it moves again; longer after a long shot, so the last of their
    // area finishes loading while everything is still stopped
    frozen_for = load_for + (adv_cut ? 0.0 : fly_for) + (long_shot ? double(g_cfg.adv_freeze) : .3);
    if (g_cfg.log)
        logf(VISE_LOG_INFO, "overkill: advanced kill cam %.0f m: %s%s", len, zoom ? "zoom, then " : "", adv_cut ? "cut" : "fly");
    const uint32_t kind = vise::game::joaat32("DEFAULT_SCRIPTED_CAMERA");
    cam = c.create_camera_with_params(kind, fly_from, vise::Vec3{0, 0, 0}, fov_from, true, 2);
    cam_mid = c.create_camera_with_params(kind, fly_to, vise::Vec3{0, 0, 0}, 38.f, false, 2);
    cam_end = c.create_camera_with_params(kind, drift_to, vise::Vec3{0, 0, 0}, 42.f, false, 2);
    if (!cam || !cam_mid || !cam_end) {
        if (g_cfg.log) logf(VISE_LOG_WARN, "overkill: advanced kill cam could not be created");
        release_cam();
        return false;
    }
    adv_victim = victim;
    g_inv.invoke_void(POINT_CAM_AT_ENTITY, cam, victim, vise::Vec3{0, 0, adv_lift}, true);
    g_inv.invoke_void(POINT_CAM_AT_ENTITY, cam_mid, victim, vise::Vec3{0, 0, adv_lift}, true);
    g_inv.invoke_void(POINT_CAM_AT_ENTITY, cam_end, victim, vise::Vec3{0, 0, .3f}, true);
    c.render_script_cams(true, false, 0, true, false, 0);
    if (load_for > 0) {
        // While their area loads, zoom down the line of fire to them like a scope. The game picks a ped's
        // high-detail model by distance from the camera scaled by its zoom, so this close framing makes it start
        // loading theirs now, not only once the camera reaches them (it used to arrive a second too early and
        // show the rough model through the whole close-up).
        const float zoom = (std::clamp)(2.f * std::atan(2.5f / len) * 57.2958f, 1.5f, 12.f);
        cam_zoom = c.create_camera_with_params(kind, fly_from, vise::Vec3{0, 0, 0}, zoom, false, 2);
        if (cam_zoom) {
            g_inv.invoke_void(POINT_CAM_AT_ENTITY, cam_zoom, victim, vise::Vec3{0, 0, adv_lift}, true);
            g_inv.invoke_void(SET_CAM_ACTIVE_WITH_INTERP, cam_zoom, cam, int32_t(load_for * .6 * 1000.0),
                              int32_t(1), int32_t(1));
        }
    }
    adv = true;
    adv_flying = false;
    adv_drift = false;
    adv_logged = 0;
    return true;
}
void move_adv()
{
    if (!adv || !cam_end) return;
    const double t = g_time - started;
    if (g_cfg.log && t >= adv_logged) {
        // how far the blend has got (the game runs it; this shows whether it keeps going while frozen)
        adv_logged = t + .25;
        const auto at = g_inv.call<vise::Vec3>(vise::natives::CAMERA::GET_FINAL_RENDERED_CAM_COORD);
        const float tx = fly_to.x - fly_from.x, ty = fly_to.y - fly_from.y, tz = fly_to.z - fly_from.z;
        const float d2 = tx * tx + ty * ty + tz * tz;
        const float k = d2 > 1e-4f ? ((at.x - fly_from.x) * tx + (at.y - fly_from.y) * ty + (at.z - fly_from.z) * tz) / d2 : 1.f;
        logf(VISE_LOG_INFO, "overkill: advanced kill cam t=%.2fs fly %.0f%% (%s)", t, k * 100.f, adv_drift ? "drift" : "frozen");
    }
    if (!adv_flying && t >= load_for) {
        // loaded (or close): fly in, or cut straight there for very long shots
        adv_flying = true;
        g_inv.invoke_void(SET_CAM_ACTIVE_WITH_INTERP, cam_mid, cam_zoom ? cam_zoom : cam, int32_t(adv_cut ? 0 : fly_for * 1000.0),
                          int32_t(1), int32_t(1));
        if (g_cfg.log && load_for > 0)
            logf(VISE_LOG_INFO, "overkill: zoomed while their area loaded for %.2fs, then %s", load_for, adv_cut ? "cut" : "fly");
    }
    if (!adv_drift && t >= frozen_for) {
        adv_drift = true;
        g_inv.invoke_void(SET_CAM_ACTIVE_WITH_INTERP, cam_end, cam_mid, int32_t((std::max)(.5f, hold) * 1000.f), int32_t(1), int32_t(1));
    }
}
void move_cam()
{
    if (adv) { move_adv(); return; }
    // The game moves the camera. Once, halfway through, log whether its blend is still running, to learn
    // whether the blend runs in real time or slowed game time.
    if (cam_end && !cam_checked && g_cfg.log && g_time - started >= hold * .5f) {
        cam_checked = true;
        logf(VISE_LOG_INFO, "overkill: kill cam halfway: blend running=%d",
             g_inv.call<bool>(IS_CAM_INTERPOLATING, cam_end) ? 1 : 0);
    }
}

// What kind of kill it was, or -1 when it does not count (someone else's kill, a fall...).
int kill_kind(const vise::NativeHandle& victim, const vise::NativeHandle& player, const vise::Vec3& at, const vise::Vec3& you,
              bool bleeding, bool head)
{
    const bool by_you = g_inv.call<bool>(HAS_DAMAGED_BY_ENTITY, victim, player, true, true);
    const bool shot = by_you && g_time - last_shot < 1.0;
    if (bleeding && !shot) return KillBleedOut; // bled out (a finishing shot counts as a shot)
    const float dx = at.x - you.x, dy = at.y - you.y;
    if (g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE, victim) &&
        g_inv.call<bool>(vise::natives::PED::IS_PED_IN_ANY_VEHICLE, player, false) && dx * dx + dy * dy < 20.f * 20.f)
        return KillDriving;
    if (!by_you) return -1;
    if (vise::game::Fire(g_inv).is_explosion_in_sphere(vise::game::ExplosionTag::DontCare, at, g_cfg.explosion_radius))
        return KillExplosion;
    if (shot) return head ? KillHeadshot : KillGunshot;
    return -1;
}
void on_kill(const vise::NativeHandle& victim, const vise::NativeHandle& player, bool bleeding, bool head)
{
    if (!g_cfg.kill_cam || active || g_time < next_allowed || !player.valid()) return;
    float now = 0;
    if (!read_scale(now) || now < .99f || now > 1.01f) return; // someone else has the game's speed
    const auto a = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, victim, true);
    const auto b = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, player, true);
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    const int kind = kill_kind(victim, player, a, b, bleeding, head);
    if (kind < 0 || !g_cfg.cam_on[kind]) return;
    // your shots count at any distance (sniper kills); other kills only within the range
    const bool shot = kind == KillHeadshot || kind == KillGunshot;
    if (!shot && dx * dx + dy * dy + dz * dz > g_cfg.killcam_range * g_cfg.killcam_range) return;
    rng = rng * 1664525u + 1013904223u;
    if (float((rng >> 8) & 0xFFFF) / 655.35f >= g_cfg.cam_chance[kind]) {
        if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %s kill, kill cam not rolled (%.0f%%)", kKillNames[kind], g_cfg.cam_chance[kind]);
        return;
    }
    active = true;
    started = g_time;
    hold = (std::max)(g_cfg.slowmo_seconds, g_cfg.cam_seconds[kind]);
    frozen_for = 0;
    if (g_cfg.cam_adv[kind] && start_adv(victim, a, kind)) {
        set_scale(kFreezeScale);
    } else {
        set_scale(g_cfg.slowmo_speed);
        start_cam(victim, a, b, hold);
    }
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %s kill, %s kill cam (%.2fx)%s", kKillNames[kind], adv ? "advanced" : "basic",
                        g_cfg.slowmo_speed, cam ? "" : " without camera");
}
void end()
{
    release_cam();
    active = false;
    next_allowed = g_time + g_cfg.slowmo_cooldown;
}
void tick()
{
    fine_time::set(active);
    const auto player = vise::game::Player::local(g_inv).ped_handle();
    if (player.valid() && g_inv.call<bool>(vise::natives::PED::IS_PED_SHOOTING, player)) last_shot = g_time;
    if (!active) return;
    float now = 0;
    if (!read_scale(now) || std::fabs(now - last_set) > .02f) { end(); return; } // someone else changed the speed: theirs now
    move_cam();
    const double t = g_time - started - frozen_for;
    if (t < 0) {
        set_scale(kFreezeScale); // advanced: frozen while the camera flies in
    } else if (t < hold) {
        set_scale(g_cfg.slowmo_speed);
    } else if (t < hold + g_cfg.slowmo_recover) {
        release_cam(); // ease back to your view while the speed comes back
        const float k = float((t - hold) / g_cfg.slowmo_recover);
        set_scale(g_cfg.slowmo_speed + (1.f - g_cfg.slowmo_speed) * k * k * (3.f - 2.f * k));
    } else {
        set_scale(1.f);
        end();
    }
}
void stop()
{
    release_cam();
    if (active) set_scale(1.f);
    active = false;
    fine_time::set(false);
}
} // namespace slowmo

// ------------------------------------------------------------------ aftermath: blood
//
// After a cut, follow the body until it lands, then pool blood on the floor around it.

struct Fall {
    vise::NativeHandle ped{};
    double cut_at = 0;
    bool whole = false;     // whole-body burst
    int parts = 0;          // pieces cut off
    bool airborne = false;
    bool kill = false;      // fatal cut still to be applied
};
std::vector<Fall> g_falls;
Rng g_rng{0xC0FFEEu};

void spill(const vise::NativeHandle& ped, const vise::Vec3& at, bool whole, int parts)
{
    if (!g_cfg.blood_pools) return;
    g_inv.invoke_void(vise::natives::GRAPHICS::_ADD_BLOOD_POOLS_FOR_PED, ped);
    // more pools, spread wider, for bigger messes
    const int pools = whole ? g_cfg.blood_amount : (std::max)(1, g_cfg.blood_amount * (1 + parts) / 4);
    const float spread = whole ? 1.4f : .8f;
    for (int i = 0; i < pools; ++i) {
        const float a = g_rng.next() * 6.2831853f, r = spread * std::sqrt(g_rng.next());
        const vise::Vec3 p{at.x + std::cos(a) * r, at.y + std::sin(a) * r, at.z};
        g_inv.invoke_void(vise::natives::GRAPHICS::_ADD_BLOOD_POOL_AT_COORDS, p);
    }
}

constexpr uint64_t kHeadMask = 1ull;            // head: instant death
constexpr uint64_t kLegMask = 0x3Full << 9;      // feet, calves, thighs (bits 9..14): bleed out

void kill_now(const vise::NativeHandle& ped)
{
    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_HEALTH, ped, int32_t(0), vise::NativeHandle{}, false, false);
}

// Limp ragdoll ("relax"), the same request Quicksilver's touch-ragdoll uses.
bool drop_limp(const vise::NativeHandle& ped, int32_t ms)
{
    alignas(16) static int32_t req[64]{};
    std::memset(req, 0, sizeof req);
    req[0] = static_cast<int32_t>(0x4349E22Bu); // joaat("relax")
    req[1] = ms;
    req[2] = ms + 1000;
    g_inv.invoke_void(vise::natives::PED::SET_PED_CAN_RAGDOLL, ped, true);
    g_inv.invoke_void(vise::natives::PED::CLEAR_RAGDOLL_BLOCKING_FLAGS, ped, static_cast<int>(0x3FFFFu & ~0x1000u));
    return g_inv.call<bool>(vise::natives::PED::_REQUEST_RAGDOLL_FOR_PED, ped, static_cast<void*>(req));
}

// The game's own dying state. Argument shapes read from the 1.0.2.1 native handlers.
// The ped does not die when injured, is held at an injury level, gets the game's bleed-out time and its
// injured locomotion. What the game then reports (dying, writhing) is logged.
constexpr uint64_t SET_PED_DIES_WHEN_INJURED = 0x3AF3ADE13DC2D490ull;   // (ped, bool)
constexpr uint64_t SET_PED_MIN_INJURY_LEVEL = 0xD4284D0DB6C62766ull;    // (ped, int 0..6)
constexpr uint64_t SET_PED_BLEEDOUT_TIME = 0xF7BC525D02CEA2CFull;       // (ped, float)
constexpr uint64_t FAKE_SET_PED_LOCO_INJURED = 0xA7167B7E74C34F7Eull;   // (ped, bool, float)
constexpr uint64_t IS_PED_DYING = 0x8056C6514B649B62ull;                // (ped) -> bool

// Maimed or badly hurt: down in the dying state, health drained to zero, blood keeps pooling under them.
struct Bleeder {
    vise::NativeHandle ped{};
    double start = 0, next_pool = 0, next_drop = 0, next_report = 0;
    int32_t from = 0;
    int reports = 0;
};
std::vector<Bleeder> g_bleeders;

struct BledOut { vise::NativeHandle ped{}; double until = 0; };
BledOut g_bled[16]{};
int g_bled_next = 0;
bool is_bleeding(const vise::NativeHandle& ped)
{
    for (auto& b : g_bleeders) if (b.ped.lo == ped.lo && b.ped.hi == ped.hi) return true;
    for (auto& b : g_bled) if (b.until > g_time && b.ped.lo == ped.lo && b.ped.hi == ped.hi) return true;
    return false;
}

void enter_dying(const vise::NativeHandle& ped)
{
    g_inv.invoke_void(SET_PED_DIES_WHEN_INJURED, ped, false);
    g_inv.invoke_void(SET_PED_MIN_INJURY_LEVEL, ped, int32_t(g_cfg.dying_level));
    g_inv.invoke_void(SET_PED_BLEEDOUT_TIME, ped, g_cfg.bleed_seconds);
    g_inv.invoke_void(FAKE_SET_PED_LOCO_INJURED, ped, true, 1.0f);
}

void start_bleeding(const vise::NativeHandle& ped, const char* why)
{
    for (auto& b : g_bleeders) if (b.ped.lo == ped.lo && b.ped.hi == ped.hi) return;
    if (g_bleeders.size() >= 32) { kill_now(ped); return; }
    const int32_t hp = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, ped);
    if (g_cfg.dying) enter_dying(ped);
    else drop_limp(ped, 8000);
    g_bleeders.push_back({ped, g_time, g_time + 1.5, g_time + 1.0, g_time + 1.0, (std::max)(hp, int32_t(2)), 0});
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %s, %s over %.0fs", why,
                        g_cfg.dying ? "dying state (crawl and bleed out)" : "down and bleeding out", g_cfg.bleed_seconds);
}

void bleed_tick()
{
    for (size_t i = 0; i < g_bleeders.size();) {
        Bleeder& b = g_bleeders[i];
        bool done = !g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, b.ped) ||
                    g_inv.call<bool>(vise::natives::PED::IS_PED_DEAD_OR_DYING, b.ped, true);
        if (!done) {
            const double t = (g_time - b.start) / g_cfg.bleed_seconds;
            if (t >= 1.0) {
                kill_now(b.ped);
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: bled out");
                done = true;
            } else {
                if (g_cfg.dying) {
                    // keep the game's dying state asked for; report what the game makes of it
                    if (g_time >= b.next_drop) { enter_dying(b.ped); b.next_drop = g_time + 1.0; }
                    if (g_cfg.log && b.reports < 4 && g_time >= b.next_report) {
                        ++b.reports;
                        b.next_report = g_time + 2.0;
                        // (not IS_PED_IN_WRITHE: in 1.0.2.1 it faults inside the game's native lock and hangs the game)
                        logf(VISE_LOG_INFO, "overkill: dying ped after %.1fs: dying=%d ragdoll=%d health=%d",
                             g_time - b.start, g_inv.call<bool>(IS_PED_DYING, b.ped) ? 1 : 0,
                             g_inv.call<bool>(vise::natives::PED::IS_PED_RAGDOLL, b.ped) ? 1 : 0,
                             g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, b.ped));
                    }
                } else if (g_time >= b.next_drop && !g_inv.call<bool>(vise::natives::PED::IS_PED_RAGDOLL, b.ped)) {
                    // stay down: ask again whenever they are not ragdolled (trying to get up)
                    drop_limp(b.ped, 8000);
                    b.next_drop = g_time + .5;
                }
                const int32_t hp = (std::max)(int32_t(1), int32_t(b.from * (1.0 - t)));
                if (hp < g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, b.ped))
                    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_HEALTH, b.ped, hp, vise::NativeHandle{}, false, false);
                if (g_cfg.blood_pools && g_time >= b.next_pool) {
                    b.next_pool = g_time + 2.0;
                    const auto at = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, b.ped, true);
                    const float h = g_inv.call<float>(vise::natives::ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND, b.ped);
                    const float a = g_rng.next() * 6.2831853f, r = .5f * g_rng.next();
                    const vise::Vec3 p{at.x + std::cos(a) * r, at.y + std::sin(a) * r, at.z - (std::isfinite(h) ? h : 0.f)};
                    g_inv.invoke_void(vise::natives::GRAPHICS::_ADD_BLOOD_POOL_AT_COORDS, p);
                }
            }
        }
        if (done) {
            g_bled[g_bled_next++ % 16] = {b.ped, g_time + 5.0};
            g_bleeders[i] = g_bleeders.back();
            g_bleeders.pop_back();
        }
        else ++i;
    }
}

void queue_aftermath(const vise::NativeHandle& ped, uint64_t limbs, bool whole, bool alive)
{
    int parts = 0;
    for (uint64_t m = limbs; m; m &= m - 1) ++parts;
    const bool kill = alive && g_cfg.fatal_cuts && (whole || (limbs & kHeadMask));
    if (alive && g_cfg.fatal_cuts && !kill && limbs)
        start_bleeding(ped, (limbs & kLegMask) ? "lost a leg" : "lost an arm");
    if (g_falls.size() < 64) g_falls.push_back({ped, g_time, whole, parts, false, kill});
    else if (kill) kill_now(ped);
}

void aftermath_tick()
{
    for (size_t i = 0; i < g_falls.size();) {
        Fall& f = g_falls[i];
        const double age = g_time - f.cut_at;
        bool done = age > 4.0 || !g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, f.ped);
        if (!done && f.kill && age > .05) {
            // a tick after the cut, so the dismemberment request is already processed
            f.kill = false;
            if (!g_inv.call<bool>(vise::natives::PED::IS_PED_DEAD_OR_DYING, f.ped, true)) {
                kill_now(f.ped);
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: fatal cut (%s), ped killed", f.whole ? "whole body" : "head");
            }
        }
        if (!done) {
            const float height = g_inv.call<float>(vise::natives::ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND, f.ped);
            const auto vel = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_VELOCITY, f.ped);
            if (height > .9f || vel.z < -2.f) f.airborne = true;
            // on the floor: low and no longer dropping (thrown bodies must have left the ground first)
            const bool down = std::isfinite(height) && height < .6f && vel.z > -1.2f && (f.airborne || age > .35);
            if (down || age > 3.0) {
                const auto at = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, f.ped, true);
                const vise::Vec3 floor{at.x, at.y, at.z - (std::isfinite(height) ? height : 0.f)};
                spill(f.ped, floor, f.whole, f.parts);
                if (g_cfg.log)
                    logf(VISE_LOG_INFO, "overkill: body landed %.2fs after the cut (%s, %d part(s), height %.2f) -> blood=%d",
                         age, f.whole ? "whole body" : "limb", f.parts, height, g_cfg.blood_pools);
                done = true;
            }
        }
        if (done) { g_falls[i] = g_falls.back(); g_falls.pop_back(); }
        else ++i;
    }
}

// ------------------------------------------------------------------ detection

struct Tracked {
    uint32_t id = 0;        // pool id incl. generation; 0 = slot unused
    int32_t health = 0;
    int32_t max_health = 0;
    bool skip = false;      // player or non-human
    uint64_t cut = 0;       // limbs already taken off
    double seen_at = 0;     // when the scan first saw it (just spawned: health still being set up)
};
std::vector<Tracked> g_peds;
int g_bursts = 0;
uint32_t g_player_id = game::invalid_ped; // attacker credited for bursts
double g_settle_until = 0;                // health changes are not damage until then (loading, reload after death)

const char* cause_name(int c) { return c == 1 ? "explosion" : c == 2 ? "vehicle" : c == 3 ? "gunshot/hit" : "none"; }

void scan()
{
    game::Pool pool{};
    if (!game::read_pool(pool)) return;
    if (g_peds.size() < pool.capacity) g_peds.resize(pool.capacity);

    const auto player = vise::game::Player::local(g_inv).ped_handle();
    // Spawning, loading and reloading after a death set peds' health directly (150 down to 100, all at once):
    // health drops then are not damage. Hold off until a few seconds after the screen is back and you are alive.
    if (g_inv.call<bool>(vise::natives::DLC::GET_IS_LOADING_SCREEN_ACTIVE) ||
        g_inv.call<bool>(vise::natives::CAMERA::IS_SCREEN_FADED_OUT) ||
        (player.valid() && g_inv.call<bool>(vise::natives::PED::IS_PED_DEAD_OR_DYING, player, true)))
        g_settle_until = g_time + 3.0;
    const bool settling = g_time < g_settle_until;
    // your partner (the protagonist you are not playing), spared with the rest of your group
    vise::NativeHandle partner{};
    vise::NativeHandle your_group{};
    if (g_cfg.spare_companions) {
        partner = vise::game::Protagonist(g_inv).get_partner_ped();
        if (player.valid()) your_group = vise::game::Ped(g_inv, player).get_ped_group_index();
    }
    // story characters: the game's persistent characters (its named cast), and anyone it has made undamageable
    auto story = [&](const vise::NativeHandle& h) {
        if (!g_cfg.spare_story) return false;
        if (!g_inv.call<bool>(vise::natives::ENTITY::GET_ENTITY_CAN_BE_DAMAGED, h)) return true;
        return g_inv.call<vise::NativeHandle>(vise::natives::PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX, h).valid();
    };
    auto companion = [&](const vise::NativeHandle& h) {
        if (!g_cfg.spare_companions) return false;
        if (partner.valid() && h.lo == partner.lo && h.hi == partner.hi) return true;
        if (!your_group.valid()) return false;
        const vise::NativeHandle g = vise::game::Ped(g_inv, h).get_ped_group_index();
        return g.valid() && g.lo == your_group.lo && g.hi == your_group.hi;
    };

    for (uint32_t i = 0; i < pool.capacity; ++i) {
        uint32_t id = 0;
        Tracked& t = g_peds[i];
        if (!game::pool_id(pool, i, id)) { t.id = 0; continue; }
        void* ent = reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride));
        vise::NativeHandle h{};
        if (t.id != id) { // new ped in this slot
            t = Tracked{};
            t.id = id;
            t.seen_at = g_time;
            if (!game::to_handle(ent, h)) { t.skip = true; continue; }
            const bool is_player = player.valid() && h.lo == player.lo && h.hi == player.hi;
            if (is_player) g_player_id = id;
            t.skip = is_player || !g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, h);
            t.max_health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, h);
            t.health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
            continue;
        }
        if (t.skip || (t.cut & game::burst_mask) == game::burst_mask) continue;
        if (!game::to_handle(ent, h)) continue;
        if (player.valid() && h.lo == player.lo && h.hi == player.hi) { g_player_id = id; t.skip = true; continue; }

        const int32_t now = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
        const int32_t drop = t.health - now;
        if (t.health > 0 && now <= 0) {
            uint32_t kb = 0;
            const BonePart* kp = hit_part(h, kb);
            slowmo::on_kill(h, player, is_bleeding(h), (t.cut & 1) || (kp && kp->limb == 0));
        }
        t.health = now;
        if (t.max_health <= 0) t.max_health = (std::max)(now, 1);

        // the lowest threshold anything could use; the hit part's own threshold is checked once it is known
        float lowest = g_cfg.share;
        if (g_cfg.part_thresholds) for (float v : g_cfg.part_share) lowest = (std::min)(lowest, v);
        if (drop <= 0) continue;
        if (drop < lowest * t.max_health) {
            // too small to matter: forget who did it, so an old hit can't vouch for a later health change
            g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
            continue;
        }
        if (settling || g_time - t.seen_at < 3.0) continue; // just spawned or reloaded: health being set, not damage
        if (companion(h) || story(h)) {
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %d of %d health off your partner, a companion or a story character -> spared", drop, t.max_health);
            g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
            continue;
        }

        // find out what did it
        int cause = 0;
        const auto at = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, h, true);
        const bool blast = vise::game::Fire(g_inv).is_explosion_in_sphere(vise::game::ExplosionTag::DontCare, at, g_cfg.explosion_radius);
        const bool by_vehicle = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE, h);
        const bool by_ped = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED, h);
        const bool by_object = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_OBJECT, h);
        g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
        if (!blast && !by_vehicle && !by_ped && !by_object) {
            // health set by a script, or a short fall: nothing hit them
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %d of %d health gone with nothing hitting them -> ignored", drop, t.max_health);
            continue;
        }
        if (g_cfg.explosions && blast)
            cause = 1;
        else if (g_cfg.vehicles && by_vehicle)
            cause = 2;
        else
            cause = 3; // gunshots and the rest: cut only if Gunshots is on (the game's own bullet gore handles them)


        // What comes off:
        //  - an explosion right on top of the body: everything
        //  - a hit on a limb or the head: only that part
        //  - an explosion or vehicle hit to the torso that took (nearly) all health: everything
        //  - anything else: nothing
        uint32_t raw_bone = 0;
        const BonePart* part = hit_part(h, raw_bone);
        // per-part threshold (hands come off easier than whole arms); torso and unknown parts use HealthShare
        const int pk = part ? part_kind(part->limb) : -1;
        const float need = (g_cfg.part_thresholds && pk >= 0) ? g_cfg.part_share[pk] : g_cfg.share;
        if (drop < need * t.max_health) {
            if (g_cfg.log)
                logf(VISE_LOG_INFO, "overkill: %s took %d of %d health on the %s -> below its %.0f%% threshold",
                     cause_name(cause), drop, t.max_health, part ? part->name : "unknown part", need * 100.f);
            continue;
        }
        uint64_t limbs = 0;
        const char* what = "nothing";
        const bool direct_blast = cause == 1 &&
            vise::game::Fire(g_inv).is_explosion_in_sphere(vise::game::ExplosionTag::DontCare, at, g_cfg.burst_radius);
        // Always the piece that was hit (hand, forearm, foot, calf...), like the game's own bullet gore;
        // only an explosion right on the body takes it all.
        const bool may_cut = cause != 3 || g_cfg.gunshots;
        if (may_cut && direct_blast) {
            limbs = game::burst_mask;
            what = "whole body (direct blast)";
        } else if (may_cut && part && part->limb >= 0) {
            limbs = 1ull << part->limb;
            what = part->name;
        }
        const bool whole = limbs == game::burst_mask;
        limbs &= ~t.cut; // what is already gone cannot come off again
        if (!limbs) {
            if (g_cfg.log)
                logf(VISE_LOG_INFO, "overkill: %s took %d of %d health on the %s (bone 0x%08X) -> %s",
                     cause_name(cause), drop, t.max_health,
                     part ? part->name : "unknown part", raw_bone, what[0] == 'n' ? "left intact" : "already gone");
            // badly hurt but nothing (more) to cut: down into the dying state
            if (now > 0 && g_cfg.fatal_cuts && g_cfg.dying) start_bleeding(h, "badly hurt");
            continue;
        }

        // let the parts fly: explosions throw harder than cars and bullets
        const float up = cause == 1 ? 9.f : cause == 2 ? 6.f : 3.f, spin = cause == 1 ? 3.f : 2.f;
        const int result = game::submit(id, g_player_id, limbs, up, spin);
        if (result == 1) {
            t.cut |= limbs;
            ++g_bursts;
            queue_aftermath(h, limbs, whole, now > 0);
        }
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
    GetPrivateProfileStringA(g_section, key, def ? "true" : "false", v, sizeof v, g_ini);
    return _stricmp(v, "true") == 0 || std::strcmp(v, "1") == 0 || _stricmp(v, "on") == 0;
}
float read_float(const char* key, float def, float lo, float hi)
{
    char v[32], d[32];
    std::snprintf(d, sizeof d, "%g", def);
    GetPrivateProfileStringA(g_section, key, d, v, sizeof v, g_ini);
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
    g_cfg.explosion_radius = read_float("ExplosionRadius", 8.f, 1.f, 50.f);
    g_cfg.burst_radius = read_float("DirectBlastRadius", 3.f, 0.f, 50.f);
    g_cfg.fatal_cuts = read_bool("FatalCuts", true);
    g_cfg.bleed_seconds = read_float("BleedOutSeconds", 15.f, 2.f, 120.f);
    g_cfg.blood_pools = read_bool("BloodPools", true);
    g_cfg.blood_amount = int(read_float("BloodAmount", 6.f, 1.f, 20.f));
    g_cfg.dying = read_bool("DyingState", true);
    g_cfg.spare_companions = read_bool("SpareCompanions", true);
    g_cfg.spare_story = read_bool("SpareStoryCharacters", true);
    g_cfg.dying_level = int(read_float("DyingInjuryLevel", 5.f, 0.f, 6.f));
    g_cfg.slowmo_speed = read_float("KillSlowMoSpeed", .15f, .05f, .9f);
    g_cfg.slowmo_seconds = read_float("KillSlowMoSeconds", .65f, .1f, 3.f);
    g_cfg.slowmo_recover = read_float("KillSlowMoRecover", .25f, .05f, 2.f);
    g_cfg.slowmo_cooldown = read_float("KillSlowMoCooldown", 2.f, 0.f, 30.f);
    g_cfg.kill_cam = read_bool("KillCam", true);
    g_cfg.killcam_range = read_float("KillCamRange", 60.f, 10.f, 2000.f);
    g_cfg.killcam_seconds = read_float("KillCamSeconds", 1.5f, .3f, 6.f);
    g_cfg.adv_long_from = read_float("KillCamLongShotDistance", 100.f, 0.f, 2000.f);
    g_cfg.adv_long_hold = read_float("KillCamLongShotHold", .45f, .1f, 2.f);
    g_cfg.adv_freeze = read_float("KillCamCloseUpFreeze", .8f, .1f, 3.f);
    g_cfg.adv_fly_speed = read_float("KillCamFlySpeed", 1.f, .25f, 4.f);
    {
        const Config d{};
        for (int k = 0; k < 5; ++k) {
            char key[48];
            std::snprintf(key, sizeof key, "KillCam%s", kKillKinds[k]);
            g_cfg.cam_on[k] = read_bool(key, d.cam_on[k]);
            std::snprintf(key, sizeof key, "KillCam%sChance", kKillKinds[k]);
            g_cfg.cam_chance[k] = read_float(key, d.cam_chance[k], 0.f, 100.f);
            std::snprintf(key, sizeof key, "KillCam%sSeconds", kKillKinds[k]);
            g_cfg.cam_seconds[k] = read_float(key, g_cfg.killcam_seconds, .3f, 6.f);
            std::snprintf(key, sizeof key, "KillCam%sAdvanced", kKillKinds[k]);
            g_cfg.cam_adv[k] = read_bool(key, d.cam_adv[k]);
            std::snprintf(key, sizeof key, "KillCam%sApproach", kKillKinds[k]);
            char v[16];
            GetPrivateProfileStringA(g_section, key, kApproachKeys[d.cam_approach[k]], v, sizeof v, g_ini);
            g_cfg.cam_approach[k] = d.cam_approach[k];
            for (int a = 0; a < 4; ++a) if (_stricmp(v, kApproachKeys[a]) == 0) g_cfg.cam_approach[k] = a;
        }
    }
    g_cfg.full_limbs = read_bool("FullLimbs", true);
    g_cfg.post_mortem = read_bool("PostMortem", true);
    g_cfg.bullet_chance = read_float("GunshotChance", 75.f, 0.f, 100.f);
    g_cfg.part_thresholds = read_bool("PartThresholds", true);
    {
        const Config d{};
        for (int k = 0; k < 7; ++k) {
            char key[32];
            std::snprintf(key, sizeof key, "Cut%s", kPartKeys[k]);
            g_cfg.part_share[k] = read_float(key, d.part_share[k], .01f, 1.f);
        }
    }
    g_cfg.log = read_bool("Logging", false);
    {
        char v[16];
        GetPrivateProfileStringA(g_section, "IniChanges", kIniChangesKeys[IniAsk], v, sizeof v, g_ini);
        g_cfg.ini_changes = IniAsk;
        for (int a = 0; a < 3; ++a) if (_stricmp(v, kIniChangesKeys[a]) == 0) g_cfg.ini_changes = a;
    }
}
// overkill.ini's last write time, to tell hand edits from Overkill's own saves
uint64_t ini_stamp()
{
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExA(g_ini, GetFileExInfoStandard, &a)) return 0;
    return (uint64_t(a.ftLastWriteTime.dwHighDateTime) << 32) | a.ftLastWriteTime.dwLowDateTime;
}
uint64_t g_ini_seen = 0;   // the stamp after Overkill last read or wrote it
bool g_ini_pending = false; // edited by hand, not applied yet (IniChanges=Ask)
// Every setting as ini key and text, through w(key, value).
template <class W> void emit_config(W&& w)
{
    auto f = [&](const char* k, float v) { char b[32]; std::snprintf(b, sizeof b, "%.2f", v); w(k, b); };
    w("Enabled", g_cfg.enabled ? "true" : "false");
    w("Explosions", g_cfg.explosions ? "true" : "false");
    w("Vehicles", g_cfg.vehicles ? "true" : "false");
    w("Gunshots", g_cfg.gunshots ? "true" : "false");
    f("HealthShare", g_cfg.share);
    f("ExplosionRadius", g_cfg.explosion_radius);
    f("DirectBlastRadius", g_cfg.burst_radius);
    w("FatalCuts", g_cfg.fatal_cuts ? "true" : "false");
    f("BleedOutSeconds", g_cfg.bleed_seconds);
    w("BloodPools", g_cfg.blood_pools ? "true" : "false");
    { char b[16]; std::snprintf(b, sizeof b, "%d", g_cfg.blood_amount); w("BloodAmount", b); }
    w("DyingState", g_cfg.dying ? "true" : "false");
    w("SpareCompanions", g_cfg.spare_companions ? "true" : "false");
    w("SpareStoryCharacters", g_cfg.spare_story ? "true" : "false");
    { char b[16]; std::snprintf(b, sizeof b, "%d", g_cfg.dying_level); w("DyingInjuryLevel", b); }
    f("KillSlowMoSpeed", g_cfg.slowmo_speed);
    f("KillSlowMoSeconds", g_cfg.slowmo_seconds);
    f("KillSlowMoRecover", g_cfg.slowmo_recover);
    f("KillSlowMoCooldown", g_cfg.slowmo_cooldown);
    w("KillCam", g_cfg.kill_cam ? "true" : "false");
    f("KillCamRange", g_cfg.killcam_range);
    f("KillCamSeconds", g_cfg.killcam_seconds);
    f("KillCamLongShotDistance", g_cfg.adv_long_from);
    f("KillCamLongShotHold", g_cfg.adv_long_hold);
    f("KillCamCloseUpFreeze", g_cfg.adv_freeze);
    f("KillCamFlySpeed", g_cfg.adv_fly_speed);
    for (int k = 0; k < 5; ++k) {
        char key[48];
        std::snprintf(key, sizeof key, "KillCam%s", kKillKinds[k]);
        w(key, g_cfg.cam_on[k] ? "true" : "false");
        std::snprintf(key, sizeof key, "KillCam%sChance", kKillKinds[k]);
        f(key, g_cfg.cam_chance[k]);
        std::snprintf(key, sizeof key, "KillCam%sSeconds", kKillKinds[k]);
        f(key, g_cfg.cam_seconds[k]);
        std::snprintf(key, sizeof key, "KillCam%sAdvanced", kKillKinds[k]);
        w(key, g_cfg.cam_adv[k] ? "true" : "false");
        std::snprintf(key, sizeof key, "KillCam%sApproach", kKillKinds[k]);
        w(key, kApproachKeys[g_cfg.cam_approach[k]]);
    }
    w("FullLimbs", g_cfg.full_limbs ? "true" : "false");
    w("PostMortem", g_cfg.post_mortem ? "true" : "false");
    f("GunshotChance", g_cfg.bullet_chance);
    w("PartThresholds", g_cfg.part_thresholds ? "true" : "false");
    for (int k = 0; k < 7; ++k) {
        char key[32];
        std::snprintf(key, sizeof key, "Cut%s", kPartKeys[k]);
        f(key, g_cfg.part_share[k]);
    }
    w("Logging", g_cfg.log ? "true" : "false");
    w("IniChanges", kIniChangesKeys[g_cfg.ini_changes]);
}
void save_config()
{
    emit_config([](const char* k, const char* v) { WritePrivateProfileStringA(g_section, k, v, g_ini); });
    if (std::strcmp(g_section, "overkill") == 0) g_ini_seen = ini_stamp();
}
using ConfigText = std::vector<std::pair<std::string, std::string>>;
ConfigText config_text()
{
    ConfigText out;
    emit_config([&](const char* k, const char* v) { out.emplace_back(k, v); });
    return out;
}
// Write only the settings that differ from before: a menu change then never overwrites hand edits to other
// keys that are waiting to be applied.
void save_changed(const ConfigText& before)
{
    const ConfigText now = config_text();
    bool wrote = false;
    for (size_t i = 0; i < now.size() && i < before.size(); ++i)
        if (now[i].second != before[i].second) {
            WritePrivateProfileStringA("overkill", now[i].first.c_str(), now[i].second.c_str(), g_ini);
            wrote = true;
        }
    if (wrote && !g_ini_pending) g_ini_seen = ini_stamp(); // while edits wait, keep noticing them
}
// Re-read overkill.ini after a hand edit: everything applies at once, as a script reload would.
void apply_ini_edit()
{
    read_config();
    g_ini_seen = ini_stamp();
    g_ini_pending = false;
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: applied the edits to overkill.ini");
}

// Presets: numbered slots in overkill.ini ([preset1] ...), each a full copy of the settings. Logging stays as it is.
constexpr int kPresets = 3;
int g_preset_known[kPresets] = {-1, -1, -1}; // cached: -1 not checked yet, 0 empty, 1 saved
bool preset_saved(int slot)
{
    if (g_preset_known[slot] < 0) {
        char sec[16], v[8];
        std::snprintf(sec, sizeof sec, "preset%d", slot + 1);
        GetPrivateProfileStringA(sec, "Saved", "", v, sizeof v, g_ini);
        g_preset_known[slot] = v[0] != 0;
    }
    return g_preset_known[slot] == 1;
}
void save_preset(int slot)
{
    char sec[16];
    std::snprintf(sec, sizeof sec, "preset%d", slot + 1);
    g_section = sec;
    save_config();
    WritePrivateProfileStringA(sec, "Saved", "true", g_ini);
    g_section = "overkill";
    g_preset_known[slot] = 1;
    g_ini_seen = ini_stamp();
}
bool load_preset(int slot)
{
    if (!preset_saved(slot)) return false;
    char sec[16];
    std::snprintf(sec, sizeof sec, "preset%d", slot + 1);
    const bool log = g_cfg.log;
    g_section = sec;
    read_config();
    g_section = "overkill";
    g_cfg.log = log;
    save_config(); // the loaded preset becomes the live settings
    g_ini_pending = false;
    return true;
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
enum Row { IniApply, IniAlwaysApply, IniStopAsking, Enabled, Explosions, Vehicles, AnyHit, Share, Fatal, Dying, Spare, SpareStory, KillCam, CamRange, SlowSpeed, Cooldown,
           AdvLongFrom, AdvHold, AdvFreeze, AdvFly, CamFirst, CamLast = CamFirst + 5 * 5 - 1, Blood, Logging, IniMode, PartsOn, PartFirst,
           PartLast = PartFirst + 6, PresetFirst, PresetLast = PresetFirst + 2 * kPresets - 1, Count };
// kill cam rows come in fives (on, advanced, approach, chance, length), in KillKind order
inline int cam_kind(int row) { return row >= CamFirst && row <= CamLast ? (row - CamFirst) / 5 : -1; }
inline bool cam_adv_row(int row) { return cam_kind(row) >= 0 && (row - CamFirst) % 5 == 1; }
inline bool cam_approach_row(int row) { return cam_kind(row) >= 0 && (row - CamFirst) % 5 == 2; }
inline bool cam_chance_row(int row) { return cam_kind(row) >= 0 && (row - CamFirst) % 5 == 3; }
inline bool cam_length_row(int row) { return cam_kind(row) >= 0 && (row - CamFirst) % 5 == 4; }
// preset rows come in pairs (save, load)
inline int preset_slot(int row) { return row >= PresetFirst && row <= PresetLast ? (row - PresetFirst) / 2 : -1; }
constexpr const char* page_id = "overkill_settings";
constexpr const char* cam_page_id = "overkill_killcam"; // the kill cam rows, on their own page
const MenuApi* api = nullptr;
constexpr const char* parts_page_id = "overkill_parts"; // damage needed per body part
constexpr const char* presets_page_id = "overkill_presets"; // save and load whole sets of settings
uint64_t page = 0, cam_page = 0, parts_page = 0, presets_page = 0;
inline const char* page_of(int row)
{
    return row >= KillCam && row <= CamLast ? cam_page_id : row >= PartsOn && row <= PartLast ? parts_page_id
         : row >= PresetFirst && row <= PresetLast ? presets_page_id : page_id;
}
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
    if (const int k = cam_kind(row); k >= 0) return (cam_chance_row(row) || cam_length_row(row) || cam_approach_row(row)) ? nullptr : cam_adv_row(row) ? &g_cfg.cam_adv[k] : &g_cfg.cam_on[k];
    if (preset_slot(row) >= 0) return nullptr;
    switch (row) {
    case Enabled: return &g_cfg.enabled;
    case Explosions: return &g_cfg.explosions;
    case Vehicles: return &g_cfg.vehicles;
    case AnyHit: return &g_cfg.gunshots;
    case Fatal: return &g_cfg.fatal_cuts;
    case Dying: return &g_cfg.dying;
    case KillCam: return &g_cfg.kill_cam;
    case Blood: return &g_cfg.blood_pools;
    case Spare: return &g_cfg.spare_companions;
    case SpareStory: return &g_cfg.spare_story;
    case PartsOn: return &g_cfg.part_thresholds;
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
    std::array<std::string, Count> l;
    char b[96];
    std::snprintf(b, sizeof b, "Damage needed: %.0f%% of health in one hit (cycle)", g_cfg.share * 100);
    l[Enabled] = "Overkill dismemberment";
    l[Explosions] = "Explosions tear bodies apart";
    l[Vehicles] = "Hard vehicle hits take off what they hit";
    l[AnyHit] = "Gunshots and other big hits count";
    l[Share] = b;
    l[Fatal] = "Lost heads kill, lost limbs bleed out";
    l[Dying] = "Maimed peds crawl and die slowly";
    l[KillCam] = "Kill cam (slow motion and camera) on";
    std::snprintf(b, sizeof b, "   Kill cam range: %.0f m, gunshots any distance (press to change)", g_cfg.killcam_range);
    l[CamRange] = b;
    std::snprintf(b, sizeof b, "   Slow motion speed: %.0f%% (press to change)", g_cfg.slowmo_speed * 100);
    l[SlowSpeed] = b;
    std::snprintf(b, sizeof b, "   Time between kill cams: %.2g seconds (press to change)", g_cfg.slowmo_cooldown);
    l[Cooldown] = b;
    if (g_cfg.adv_long_from > 0) std::snprintf(b, sizeof b, "   Advanced, long shots: from %.0f m (press to change)", g_cfg.adv_long_from);
    else std::snprintf(b, sizeof b, "   Advanced, long shots: off (press to change)");
    l[AdvLongFrom] = b;
    std::snprintf(b, sizeof b, "   Advanced, long shots: zoom hold %.2g seconds (press to change)", g_cfg.adv_long_hold);
    l[AdvHold] = b;
    std::snprintf(b, sizeof b, "   Advanced, long shots: frozen close-up %.2g seconds (press to change)", g_cfg.adv_freeze);
    l[AdvFreeze] = b;
    std::snprintf(b, sizeof b, "   Advanced: fly-in speed x%.2g (press to change)", g_cfg.adv_fly_speed);
    l[AdvFly] = b;
    static const char* what[5] = {"Driving kills", "Headshots", "Other gunshot kills", "Explosion kills", "Bleed-outs"};
    for (int k = 0; k < 5; ++k) {
        static const char* approach[4] = {"by distance", "fly", "zoom, then cut", "cut"};
        l[CamFirst + 5 * k] = std::string("   Kill cam on ") + what[k];
        l[CamFirst + 5 * k + 1] = std::string("   ") + what[k] + ": advanced kill cam (off: basic)";
        std::snprintf(b, sizeof b, "   %s, advanced: %s (press to change)", what[k], approach[g_cfg.cam_approach[k]]);
        l[CamFirst + 5 * k + 2] = b;
        std::snprintf(b, sizeof b, "   %s chance: %.0f%% (press to change)", what[k], g_cfg.cam_chance[k]);
        l[CamFirst + 5 * k + 3] = b;
        std::snprintf(b, sizeof b, "   %s length: %.2g seconds (press to change)", what[k], g_cfg.cam_seconds[k]);
        l[CamFirst + 5 * k + 4] = b;
    }
    l[Blood] = "Blood pools where they land";
    l[Spare] = "Spare your partner and companions";
    l[SpareStory] = "Spare story characters";
    if (g_ini_pending) {
        l[IniApply] = "overkill.ini was edited: apply the changes now";
        l[IniAlwaysApply] = "   Apply now, and always apply edits from now on";
        l[IniStopAsking] = "   Don't apply, and stop asking (reload scripts yourself)";
    }
    static const char* ini_mode[3] = {"ask first", "apply them straight away", "ignore them (reload scripts yourself)"};
    l[IniMode] = std::string("When overkill.ini is edited: ") + ini_mode[g_cfg.ini_changes] + " (press to change)";
    l[Logging] = "Log each burst to vise.log";
    l[PartsOn] = "Damage needed per body part";
    static const char* part_names[7] = {"Head", "Hand", "Forearm", "Upper arm (whole arm)", "Foot", "Calf", "Thigh (whole leg)"};
    for (int k = 0; k < 7; ++k) {
        std::snprintf(b, sizeof b, "   %s: %.0f%% of health in one hit (press to change)", part_names[k], g_cfg.part_share[k] * 100);
        l[PartFirst + k] = b;
    }
    for (int k = 0; k < kPresets; ++k) {
        std::snprintf(b, sizeof b, "Save current settings to preset %d%s", k + 1, preset_saved(k) ? " (replaces it)" : "");
        l[PresetFirst + 2 * k] = b;
        std::snprintf(b, sizeof b, "Load preset %d%s", k + 1, preset_saved(k) ? "" : " (empty)");
        l[PresetFirst + 2 * k + 1] = b;
    }
    return l;
}
const char* describe(int row)
{
    if (row >= PartFirst && row <= PartLast)
        return "How much of a ped's max health one hit on this part must remove to take it off. Lower comes off easier. Each press steps through 5, 10, 15, 20, 25, 30, 35, 40, 50, 65, 80 and 100%.";
    if (const int k = cam_kind(row); k >= 0) {
        static const char* on[5] = {
            "Kill cam for people you kill with a vehicle you are driving.",
            "Kill cam for your headshot kills.",
            "Kill cam for your other gunshot kills (not the head).",
            "Kill cam for people your explosions kill.",
            "Kill cam when a maimed ped finally bleeds out near you."};
        if (cam_approach_row(row))
            return "How the advanced kill cam gets from your view to the victim. By distance: it flies, and past the long-shot distance it first zooms down the line of fire while their area loads. Fly: it always flies from your view. Zoom, then cut: it zooms down the line of fire, then cuts to them. Cut: straight to the close-up. Kills past 200 m always zoom, then cut, whatever is chosen here.";
        if (cam_adv_row(row))
            return "Advanced kill cam: time freezes the moment they die, you included, the camera flies to them, then their death plays in slow motion before it speeds up and returns to you. Off: the basic one, a quicker slow-motion sweep round them.";
        if (cam_length_row(row))
            return "How long the kill cam stays on the victim for this kind of kill, before easing back to your view. Each press steps through 0.75, 1, 1.5, 2, 3, 4 and 5 seconds.";
        return cam_chance_row(row) ? "How likely the kill cam is for this kind of kill. Each press steps through 0, 10, 25, 50, 75, 90 and 100%." : on[k];
    }
    switch (row) {
    case IniApply: return "You edited overkill.ini while the game was running. Apply those changes now, as a script reload would. You'll be asked again next time.";
    case IniAlwaysApply: return "Apply the changes now, and from now on apply edits to overkill.ini as soon as they're saved, without asking. Change this later with 'When overkill.ini is edited' on this page.";
    case IniStopAsking: return "Leave the changes unapplied and stop asking. Edits to overkill.ini then wait until you reload scripts yourself. Change this later with 'When overkill.ini is edited' on this page.";
    case IniMode: return "What happens when overkill.ini is edited by hand while the game is running. Ask first: these rows appear at the top of this page. Apply them straight away: no asking. Ignore them: nothing happens until you reload scripts yourself. Settings changed in this menu always apply at once.";
    default: break;
    }
    if (const int k = preset_slot(row); k >= 0)
        return (row - PresetFirst) % 2 == 0
            ? "Saves every Overkill setting as it is now (all pages) to this preset slot in overkill.ini, replacing what was there."
            : "Loads every Overkill setting from this preset slot, replacing the current ones (logging stays as it is).";
    switch (row) {
    case Enabled: return "Peds hit hard enough lose body parts through the game's own dismemberment system.";
    case Explosions: return "Tank shells, rockets, grenades and other explosions that deal enough damage in one hit.";
    case Vehicles: return "Being run over or rammed hard enough by any vehicle takes off the piece that was hit: hand, forearm, foot, leg or head.";
    case AnyHit: return "Gunshots, melee and any other cause, when one hit removes enough health. Only the part that was hit comes off.";
    case Share: return "How much of a ped's max health one hit must remove before anything comes off. With damage per body part on, this is only for torso hits (which put them in the dying state). Lower means more cuts.";
    case PartsOn: return "On: each body part has its own damage needed below, so a hand comes off far easier than a whole arm, and bullets follow these too (the game's own bullet gore roll is held off). Off: every part uses Damage needed on the main page, and bullets also get the game's roll (GunshotChance).";
    case Fatal: return "On: losing the head or bursting kills at once. Losing an arm or a leg puts the ped down to bleed out (BleedOutSeconds in overkill.ini).";
    case Dying: return "On: maimed and badly hurt peds go into the game's own injured state (crawling, writhing) while they bleed out. Off: they lie limp.";
    case SlowSpeed: return "Game speed while the kill cam plays, as a share of normal speed. Each press steps through 5, 10, 15, 20, 25, 35 and 50%.";
    case Cooldown: return "How long after one kill cam ends before the next one can start. Each press steps through 0, 1, 2, 3, 5 and 10 seconds.";
    case AdvLongFrom: return "Advanced kill cam on kills at least this far away: their area loads in full detail, the close-up stays frozen longer, and with the by-distance approach the view first zooms down the line of fire to them, so their detailed model loads before the camera gets there. Each press steps through 50, 75, 100, 150 and 200 m, then off. Kills past 200 m always count as long shots.";
    case AdvHold: return "How long the zoom toward the victim holds before the camera flies or cuts to them. Farther shots hold longer, up to twice this. Shorter gets there sooner but gives their area less time to load. Each press steps through 0.2, 0.3, 0.45, 0.6, 0.8 and 1 second.";
    case AdvFreeze: return "After a long shot, how long time stays frozen on the close-up of the victim before their death plays in slow motion. Each press steps through 0.3, 0.5, 0.8, 1.2, 1.6 and 2 seconds.";
    case AdvFly: return "How fast the advanced kill cam flies from your view to the victim. Each press steps through x0.5, x0.75, x1, x1.5 and x2.";
    case CamRange: return "How far away a driving, explosion or bleed-out kill can be and still get the kill cam. Your gunshot kills (sniper kills too) count at any distance. Each press steps through 30, 60, 100, 200 and 500 m.";
    case KillCam: return "Your kills slow the game and cut to a camera on the victim as they die, then back to your view. Off: no slowdown and no camera. Choose below which kills set it off, basic or advanced, how often and for how long. Only while nothing else changes game speed.";
    case Spare: return "On: your partner (Lucia or Jason, whoever you are not playing) and anyone in your group are left alone, like you: no cuts, no dying state, no bleeding out. They still take the game's own damage.";
    case SpareStory: return "On: the game's story characters (its persistent, named cast) and anyone the game won't let be hurt are left alone: no cuts, no dying state, no bleeding out. Off: only the game's own rules protect them.";
    case Blood: return "Bodies that burst or lose a limb leave pools of blood on the floor where they land. Whole-body bursts leave the most (BloodAmount in overkill.ini).";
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
        if (l[r].empty()) continue; // hidden (the edit prompt when there is nothing to apply)
        void* user = reinterpret_cast<void*>(intptr_t(r + 1));
        if (bool* f = flag(r)) api->toggle(page_of(r), l[r].c_str(), describe(r), *f, on_toggle, user, &items[r]);
        else api->action(page_of(r), l[r].c_str(), describe(r), on_action, user, &items[r]);
    }
    shown = snap;
}
void tick()
{
    const MenuApi* now = resolve();
    if (now != api) { api = nullptr; page = 0; cam_page = 0; parts_page = 0; presets_page = 0; items.fill(0); shown.clear(); }
    if (!api && now && g_time >= retry) {
        if (now->submenu(page_id, "Overkill", "Heavy hits tear off the limb they land on; direct explosions tear peds apart.", &page) == VISE_OK &&
            now->submenu(cam_page_id, "Overkill: Kill cam", "Slow motion and a camera on your kills: which kills, basic or advanced, how often and how long.", &cam_page) == VISE_OK &&
            now->submenu(parts_page_id, "Overkill: Body parts", "How much damage each body part needs before it comes off.", &parts_page) == VISE_OK &&
            now->submenu(presets_page_id, "Overkill: Presets", "Save all your Overkill settings to a preset slot, and load them back.", &presets_page) == VISE_OK)
            api = now;
        else {
            if (page && now->remove_submenu) now->remove_submenu(page);
            if (cam_page && now->remove_submenu) now->remove_submenu(cam_page);
            if (parts_page && now->remove_submenu) now->remove_submenu(parts_page);
            if (presets_page && now->remove_submenu) now->remove_submenu(presets_page);
            page = cam_page = parts_page = presets_page = 0;
            retry = g_time + 2;
        }
    }
    // hand edits to overkill.ini, checked once a second
    static double next_check = 0;
    if (g_time >= next_check) {
        next_check = g_time + 1;
        const uint64_t st = ini_stamp();
        if (st && st != g_ini_seen) {
            g_ini_seen = st;
            if (g_cfg.ini_changes == IniAlways) apply_ini_edit();
            else if (g_cfg.ini_changes == IniAsk && !g_ini_pending) {
                g_ini_pending = true;
                logf(VISE_LOG_INFO, "overkill: overkill.ini was edited; apply it from the Overkill menu page");
            }
        }
    }
    std::vector<std::pair<int, int>> todo;
    { std::lock_guard l(mutex); todo.swap(pending); }
    for (auto [row, value] : todo) {
        const ConfigText before = config_text();
        if (bool* f = flag(row)) *f = value != 0;
        else if (cam_chance_row(row)) {
            constexpr float steps[] = {0.f, 10.f, 25.f, 50.f, 75.f, 90.f, 100.f};
            float& c = g_cfg.cam_chance[cam_kind(row)];
            float next = steps[0];
            for (float st : steps) if (st > c + .01f) { next = st; break; }
            c = next;
        }
        else if (row == CamRange) {
            constexpr float steps[] = {30.f, 60.f, 100.f, 200.f, 500.f};
            float next = steps[0];
            for (float st : steps) if (st > g_cfg.killcam_range + .5f) { next = st; break; }
            g_cfg.killcam_range = next;
        }
        else if (row >= SlowSpeed && row <= AdvFly) {
            // press: the next step up, wrapping round to the first
            auto cycle = [](float& v, std::initializer_list<float> steps) {
                float next = *steps.begin();
                for (float st : steps) if (st > v + .001f) { next = st; break; }
                v = next;
            };
            switch (row) {
            case SlowSpeed: cycle(g_cfg.slowmo_speed, {.05f, .1f, .15f, .2f, .25f, .35f, .5f}); break;
            case Cooldown: cycle(g_cfg.slowmo_cooldown, {0.f, 1.f, 2.f, 3.f, 5.f, 10.f}); break;
            case AdvLongFrom: // 50 .. 200, then off (0), then back to 50
                if (g_cfg.adv_long_from >= 199.f) g_cfg.adv_long_from = 0.f;
                else cycle(g_cfg.adv_long_from, {50.f, 75.f, 100.f, 150.f, 200.f});
                break;
            case AdvHold: cycle(g_cfg.adv_long_hold, {.2f, .3f, .45f, .6f, .8f, 1.f}); break;
            case AdvFreeze: cycle(g_cfg.adv_freeze, {.3f, .5f, .8f, 1.2f, 1.6f, 2.f}); break;
            case AdvFly: cycle(g_cfg.adv_fly_speed, {.5f, .75f, 1.f, 1.5f, 2.f}); break;
            }
        }
        else if (row == IniApply || row == IniAlwaysApply || row == IniStopAsking) {
            if (!g_ini_pending) continue; // already handled (a stale press)
            if (row == IniStopAsking) { g_cfg.ini_changes = IniOff; g_ini_pending = false; }
            else {
                apply_ini_edit();
                if (row == IniAlwaysApply) g_cfg.ini_changes = IniAlways;
            }
            WritePrivateProfileStringA("overkill", "IniChanges", kIniChangesKeys[g_cfg.ini_changes], g_ini);
            g_ini_seen = ini_stamp();
            continue; // only the choice is saved: the rest stays as edited
        }
        else if (row == IniMode) {
            g_cfg.ini_changes = (g_cfg.ini_changes + 1) % 3;
            if (g_cfg.ini_changes != IniAsk) g_ini_pending = false;
        }
        else if (cam_approach_row(row)) {
            int& a = g_cfg.cam_approach[cam_kind(row)];
            a = (a + 1) % 4;
        }
        else if (const int k = preset_slot(row); k >= 0) {
            if ((row - PresetFirst) % 2 == 0) save_preset(k);
            else if (load_preset(k)) { if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: loaded preset %d", k + 1); }
            shown.clear(); // labels and toggles change
            continue;      // already saved (or nothing to load)
        }
        else if (cam_length_row(row)) {
            constexpr float steps[] = {.75f, 1.f, 1.5f, 2.f, 3.f, 4.f, 5.f};
            float& len = g_cfg.cam_seconds[cam_kind(row)];
            float next = steps[0];
            for (float st : steps) if (st > len + .01f) { next = st; break; }
            len = next;
        }
        else if (row >= PartFirst && row <= PartLast) {
            constexpr float steps[] = {.05f, .10f, .15f, .20f, .25f, .30f, .35f, .40f, .50f, .65f, .80f, 1.f};
            float& v = g_cfg.part_share[row - PartFirst];
            float next = steps[0];
            for (float st : steps) if (st > v + .001f) { next = st; break; }
            v = next;
        }
        else if (row == Share) {
            constexpr float steps[] = {.25f, .35f, .5f, .65f, .8f, .95f};
            float next = steps[0];
            for (float s : steps) if (s > g_cfg.share + .001f) { next = s; break; }
            g_cfg.share = next;
        }
        save_changed(before);
    }
    if (api) build();
}
} // namespace menu

// ------------------------------------------------------------------ lifecycle

bool g_started = false;
bool g_bundled = false;
bool g_deferring = false;   // bundled copy standing down for the standalone plugin
double g_defer_check = -1;
constexpr wchar_t kStandaloneMarker[] = L"OVERKILL_STANDALONE_ACTIVE";

void drop_menu()
{
    if (menu::api) {
        for (auto it : menu::items) if (it) menu::api->remove_item(it);
        if (menu::page && menu::api->remove_submenu) menu::api->remove_submenu(menu::page);
        if (menu::cam_page && menu::api->remove_submenu) menu::api->remove_submenu(menu::cam_page);
        if (menu::parts_page && menu::api->remove_submenu) menu::api->remove_submenu(menu::parts_page);
        if (menu::presets_page && menu::api->remove_submenu) menu::api->remove_submenu(menu::presets_page);
    }
    menu::api = nullptr;
    menu::page = 0;
    menu::cam_page = 0;
    menu::parts_page = 0;
    menu::presets_page = 0;
    menu::items.fill(0);
    menu::shown.clear();
}

bool standalone_active()
{
    wchar_t v[4];
    return GetEnvironmentVariableW(kStandaloneMarker, v, 4) > 0;
}

} // namespace

// plugins\overkill.ini beside the given module (the .asi that hosts Overkill)
inline void ini_beside(HMODULE module, char* out, size_t size)
{
    wchar_t wpath[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(module, wpath, MAX_PATH * 2);
    std::wstring p(wpath, n);
    p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"overkill.ini";
    WideCharToMultiByte(CP_ACP, 0, p.c_str(), -1, out, static_cast<int>(size), nullptr, nullptr);
}

// image_base 0: find larp-image-*.dll. Returns false (and logs why) if Overkill cannot run.
inline bool start(const vise_host_api_v1* host, uintptr_t image_base, const char* ini_path, bool bundled)
{
    g_host = vise::Host(host);
    g_inv.bind(host);
    g_bundled = bundled;
    std::snprintf(g_ini, sizeof g_ini, "%s", ini_path);
    read_config();
    if (GetFileAttributesA(g_ini) == INVALID_FILE_ATTRIBUTES) save_config();
    g_ini_seen = ini_stamp();
    const char* who = bundled ? "overkill (bundled)" : "overkill";
    g_base = image_base ? image_base : find_image_base();
    if (!g_base) {
        logf(VISE_LOG_ERROR, "%s: game image not found; disabled", who);
        return false;
    }
    if (!game::verify()) {
        logf(VISE_LOG_ERROR, "%s: game code differs from 1.0.2.1 (dismemberment signatures); disabled", who);
        return false;
    }
    if (!bundled) SetEnvironmentVariableW(kStandaloneMarker, L"1");
    if (!bundled) fine_time::install();
    g_started = true;
    logf(VISE_LOG_INFO, "%s %s: dismemberment signatures verified; explosions=%d vehicles=%d gunshots=%d share=%.2f kill_cam=%d dying=%d",
         who, kVersion, g_cfg.explosions, g_cfg.vehicles, g_cfg.gunshots, g_cfg.share, g_cfg.kill_cam, g_cfg.dying);
    return true;
}

inline void tick(double dt)
{
    if (!g_started) return;
    g_time += dt;
    if (g_bundled && g_time >= g_defer_check) {
        g_defer_check = g_time + 1;
        const bool defer = standalone_active();
        if (defer != g_deferring) {
            g_deferring = defer;
            if (defer) drop_menu();
            logf(VISE_LOG_INFO, defer ? "overkill (bundled): standalone overkill.asi is loaded; the bundled copy stands down"
                                      : "overkill (bundled): standalone overkill.asi is gone; the bundled copy takes over");
        }
    }
    {
        // The game's own gore switches follow Enabled (and stand down with the bundled copy).
        static bool on = false;
        static float chance = -1.f;
        const bool want = !g_deferring && g_cfg.enabled && game::available;
        if (want && (!on || chance != bullet_roll())) {
            if (on) native_gore::disable();
            native_gore::enable(g_cfg.full_limbs, g_cfg.post_mortem, bullet_roll());
            chance = bullet_roll();
            on = true;
        } else if (!want && on) {
            native_gore::disable();
            on = false;
            chance = -1.f;
        }
    }
    if (g_deferring) return;
    menu::tick();
    if (!g_cfg.enabled || !game::available) { slowmo::stop(); return; }
    slowmo::tick();
    aftermath_tick();
    bleed_tick();
    scan();
}

// For a host that bundles Overkill and owns the engine's minimum slowed step: true while the kill cam runs,
// when that minimum should be made tiny so the slowed world moves every frame.
inline bool kill_cam_running() { return g_started && !g_deferring && slowmo::active; }

inline void stop()
{
    native_gore::disable();
    slowmo::stop();
    fine_time::remove();
    drop_menu();
    g_falls.clear();
    g_bleeders.clear();
    if (g_started && !g_bundled) SetEnvironmentVariableW(kStandaloneMarker, nullptr);
    g_started = false;
}

} // namespace overkill
