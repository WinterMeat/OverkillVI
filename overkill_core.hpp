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
#include <iterator>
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
#include <unordered_map>
#include <utility>
#include <vector>
#include <tlhelp32.h>
#include <type_traits>

#include "vise.hpp"
#include "vise_natives.hpp"
#include "kerosene_abi.h"
#pragma comment(lib, "user32.lib") // the setup guide reads the keyboard
#include "vise_game.hpp"
#include "impact_rules.hpp"
#include "cut_push.hpp"
#include "gore_life.hpp"
#include "mortal_hits.hpp"
#include "places.hpp"
#include "black_window.hpp"

// ------------------------------------------------------------------ gore API (C ABI)
// Other plugins hand a ped to Overkill's gore through overkill_gore_get_v1(), exported by every module that
// builds Overkill (OVERKILL_EXPORT_GORE_API below). Only the copy that is running answers; the others return
// NULL. Find it with GetProcAddress on each loaded module and use the first non-NULL table, or, in a plugin that
// bundles this file, just call overkill::bite(), which finds the running copy itself.
#include "overkill_gore_api.h"

namespace overkill {

inline constexpr const char* kVersion = "2.0.0";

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
    bool enabled = true;         // dismemberment, and only that: everything else has its own switch
    bool world_impact_damage = true; // supplement hard landings/world collisions when native damage is too small
    bool exit_momentum = true;       // inherit the car's velocity once on exit, before contact
    float impact_min_speed = 8.f;    // minimum velocity change (m/s) at contact
    float occupant_impact_strength = .35f;
    float world_impact_strength = 1.f;
    bool explosions = true;
    bool vehicles = true;
    bool animals = true;         // animal attacks take limbs
    bool wounds = false;         // the game's wounds for every kind of hit, cuts or no cuts
    bool your_tuning = false;    // you and your companion go by g_yours
    int player_gore = 0;         // you and your companion: 0 = never, 1 = the killing blow, 2 = tuned like everyone else
    bool gunshots = true;        // gunshots and any other cause
    float share = 0.5f;          // fraction of max health lost in one tick
    float explosion_radius = 8.f;
    float burst_radius = 3.f;     // explosion this close = direct hit, whole body goes
    bool fatal_cuts = true;     // head or burst: instant death; leg: drop and bleed out
    float your_bleed = 0.f;      // the same for you and your companion; 0: as everyone
    float bleed_seconds = 15.f; // how long someone who lost a leg takes to bleed out
    bool blood_pools = true;    // pool blood on the floor where bodies land
    int blood_amount = 6;       // pools per whole-body burst (limb cuts get fewer)
    bool dying = true;          // maimed or badly hurt peds go down into the game's dying state (crawl, bleed out)
    float survive_small = 100.f; // % chance someone who loses a hand or a foot lives on, down and writhing
    float survive_large = 0.f;   // % chance someone who loses a forearm, calf or whole arm lives on
    int body_seconds = 0;         // how long bodies stay: 0 = the game decides, -1 = until the body limit, else seconds
    int gore_seconds = 0;         // how long loose fingers, eyes, brain and bones stay: 0 = the game decides, else seconds
    int max_bodies = 0;           // most bodies at once: 0 = the game decides (Overkill's own bodies still stop at kBodySafety)
    int dying_level = 5;        // injury level held while dying (0..6)
    float slowmo_speed = .15f;
    float slowmo_seconds = .65f;
    float slowmo_recover = .25f;
    float slowmo_cooldown = 2.f;
    bool cam_under_other = true;  // kill cams also while another mod has slowed the game (camera only, their speed)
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
bool g_setup_done = false; // the setup guide was finished or closed once (SetupDone=2; kept out of presets)
enum IniChanges { IniAsk, IniAlways, IniOff };
constexpr const char* kPlayerGoreKeys[3] = {"Off", "OnDeath", "LikeNPCs"};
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
// Overkill's weapon tuning decides every cut, so the game's own roll is always held at (almost) never.
inline float bullet_roll() { return .0001f; }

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

// ------------------------------------------------------------------ ViceHook
// ViceHook's exports, looked up at run time: the real ViceHook under Kerosene, or VISE's own ViceHook bridge
// (VISE loads it beside vise_core.dll). The setup guide draws with them; a ViceHook-only install also runs
// Overkill through them (overkill.cpp).
namespace vh {
struct Api {
    HMODULE mod = nullptr;
    void (*drawRect)(float, float, float, float, uint32_t) = nullptr;
    void (*drawText)(const char*, float, float, float, uint32_t, int) = nullptr;
    float (*getTextWidth)(const char*, float) = nullptr;
    void (*blockGameInput)(uint32_t) = nullptr;
    void (*blockGameKey)(int) = nullptr; // VISE 0.7.0's ViceHook bridge: holds one key back from the game until the next tick
    BOOL (*getPadState)(VhPad*) = nullptr;
    void (*showNotification)(const char*) = nullptr;
    void (*logLine)(const char*) = nullptr;
    void* (*getGameBase)() = nullptr;
    void (*scriptRegister)(HMODULE, void (*)()) = nullptr;
    void (*scriptWait)(DWORD) = nullptr;
    void (*unloadHandlerRegister)(HMODULE, void (*)()) = nullptr;
    void (*nativeInit)(uint64_t) = nullptr;
    void (*nativePush64)(uint64_t) = nullptr;
    uint64_t* (*nativeCall)() = nullptr;
    BOOL (*nativeExists)(uint64_t) = nullptr;
    using KeyFn = void (*)(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL);
    void (*keyboardHandlerRegister)(KeyFn) = nullptr;
    void (*keyboardHandlerUnregister)(KeyFn) = nullptr;
    bool load()
    {
        if (mod) return true;
        HMODULE m = GetModuleHandleW(L"ViceHook.dll");
        if (!m) return false;
        auto get = [m](auto& f, const char* name) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(GetProcAddress(m, name)); };
        get(drawRect, "drawRect"); get(drawText, "drawText"); get(getTextWidth, "getTextWidth");
        get(blockGameInput, "blockGameInput"); get(blockGameKey, "blockGameKey"); get(getPadState, "getPadState"); get(showNotification, "showNotification");
        get(logLine, "logLine"); get(getGameBase, "getGameBase"); get(scriptRegister, "scriptRegister");
        get(scriptWait, "scriptWait"); get(unloadHandlerRegister, "unloadHandlerRegister");
        get(nativeInit, "nativeInit"); get(nativePush64, "nativePush64"); get(nativeCall, "nativeCall");
        get(nativeExists, "nativeExists");
        get(keyboardHandlerRegister, "keyboardHandlerRegister"); get(keyboardHandlerUnregister, "keyboardHandlerUnregister");
        mod = m;
        return true;
    }
    bool can_draw() { return load() && drawRect && drawText; }
};
inline Api api;
} // namespace vh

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

int submit(uint32_t victim, uint32_t attacker, uint64_t limbs, const cut_push::Push& push, bool sever = false)
{
    uintptr_t manager = 0;
    if (!available || !rd(g_base + manager_rva, manager) || manager < 0x10000) return -1;
    __try {
        Request r{};
        reinterpret_cast<Construct>(g_base + ctor_rva)(&r);
        r.victim = victim;
        r.attacker = attacker;
        r.other = invalid_ped;
        r.impulse[0] = push.v.x; r.impulse[1] = push.v.y; r.impulse[2] = push.v.z; r.impulse[3] = 0;
        r.spin[0] = push.spin.x; r.spin[1] = push.spin.y; r.spin[2] = push.spin.z; r.spin[3] = 0;
        r.limbs = limbs;
        r.effects = 1;
        r.partial = sever ? 1 : 0; // the game's other cut path (+0x6D): checks clothing first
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

// With dismemberment off, the game cuts nothing with bullets either. It adds up the damage to each part and past a limit
// skips the roll: the jump to that roll is made to be taken always, and the call that makes the roll becomes a jump to
// where a failed roll goes.
constexpr uintptr_t forced_site = 0x026D8950;  // 4f 0c | f6 c1 01 | 74 0a (je) | c5
constexpr uint8_t forced_orig[8] = {0x4F, 0x0C, 0xF6, 0xC1, 0x01, 0x74, 0x0A, 0xC5};
constexpr uintptr_t no_cut_rva = 0x026D8B89;

struct Site { uintptr_t at = 0; uint64_t orig = 0; bool on = false; };
Site g_chance, g_limbs, g_death, g_forced;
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

void block()
{
    uint64_t v; std::memcpy(&v, chance_orig, 8);
    const int32_t rel = static_cast<int32_t>(no_cut_rva - (chance_site + 6));
    reinterpret_cast<uint8_t*>(&v)[1] = 0xE9; // call -> jmp
    std::memcpy(reinterpret_cast<uint8_t*>(&v) + 2, &rel, 4);
    const char* roll = apply(g_chance, chance_site, chance_orig, v);
    std::memcpy(&v, forced_orig, 8);
    reinterpret_cast<uint8_t*>(&v)[5] = 0xEB; // je -> jmp
    logf(VISE_LOG_INFO, "overkill: dismemberment off, the game's own bullet cuts blocked: %s, %s", roll, apply(g_forced, forced_site, forced_orig, v));
}

void disable()
{
    undo(g_forced);
    undo(g_chance);
    undo(g_limbs);
    undo(g_death);
}
} // namespace native_gore

// The worst screams the game has for Jason and Lucia are the ones for being on fire. It gives them to whoever you play only
// below about 45% health, and cuts them off as soon as it sees no flames. Both checks are skipped while you bleed out.
namespace fire_voice {
constexpr uintptr_t health_site = 0x02AA99DC; // 0f 86 ce 03 00 00 (jbe) | c7 07
constexpr uint8_t health_orig[8] = {0x0F, 0x86, 0xCE, 0x03, 0x00, 0x00, 0xC7, 0x07};
constexpr uintptr_t flames_site = 0x003D98F7; // 00 00 21 c1 e0 c6 | 74 39 (je)
constexpr uint8_t flames_orig[8] = {0x00, 0x00, 0x21, 0xC1, 0xE0, 0xC6, 0x74, 0x39};
native_gore::Site g_health, g_flames;
// True if the fire screams can be used now.
bool allow(bool on)
{
    if (!on) { native_gore::undo(g_health); native_gore::undo(g_flames); return false; }
    if (g_health.on && g_flames.on) return true;
    const uint8_t no_limit[8] = {0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00, 0xC7, 0x07}, no_flames[8] = {0x00, 0x00, 0x21, 0xC1, 0xE0, 0xC6, 0x90, 0x90};
    uint64_t v;
    std::memcpy(&v, no_limit, 8);
    const char* health = native_gore::apply(g_health, health_site, health_orig, v);
    std::memcpy(&v, no_flames, 8);
    const char* flames = native_gore::apply(g_flames, flames_site, flames_orig, v);
    static bool told = false;
    if (!told) { told = true; logf(VISE_LOG_INFO, "overkill: fire screams: %s, %s", health, flames); }
    if (g_health.on && g_flames.on) return true;
    return allow(false);
}
} // namespace fire_voice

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
uint8_t patched_code[2][8]{};
bool patched = false;
// Checks the two sites and makes our value; the code is changed only while the kill cam runs (set).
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
    if (!value) value = static_cast<float*>(alloc_near(g_base + kSites[0]));
    if (!value) return;
    *value = 1e-9f;
    for (int i = 0; i < 2; ++i) {
        const uintptr_t site = g_base + kSites[i];
        std::memcpy(saved[i], expect[i], 8);
        std::memcpy(patched_code[i], expect[i], 8);
        const int32_t disp = int32_t(intptr_t(value) - intptr_t(site + 8));
        std::memcpy(patched_code[i] + 4, &disp, 4);
    }
    ready = true;
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: smooth slow motion ready (game minimum step %.4f s)", original);
}
// Only during the kill cam do the two sites read our tiny step; the rest of the time the game's own code runs
// untouched, so its own slow motion (Focus and the like, which change that step themselves) works as without
// Overkill. Called from the script tick, on the game thread, so the timer is not running meanwhile.
void set(bool on)
{
    if (!ready || on == patched) return;
    for (int i = 0; i < 2; ++i) {
        // only where the site still holds what we expect: another mod may have taken it since
        const uint8_t* want = on ? saved[i] : patched_code[i];
        if (std::memcmp(reinterpret_cast<const void*>(g_base + kSites[i]), want, 8) != 0) {
            if (on) { if (i == 1) write(g_base + kSites[0], saved[0]); return; }
            continue;
        }
        write(g_base + kSites[i], on ? patched_code[i] : saved[i]);
    }
    patched = fine = on;
}
void remove()
{
    if (!ready) return;
    set(false);
    ready = fine = false; // the value page is kept: a game thread may still be reading it
}
} // namespace fine_time

namespace slowmo {
// The game keeps a time scale per system (scripts, Focus and other slowdowns of its own) and runs at the slowest
// of them, written to its current time scale. SET_TIME_SCALE sets only the scripts' one, so the kill cam stacks
// with Focus (the slower wins) and the checks below read that one: Focus is not someone else taking the speed.
constexpr uintptr_t scale_rva = 0x06DD88F4;      // the scripts' time scale (float), set by SET_TIME_SCALE
constexpr uintptr_t scale_lock_rva = 0x098F8278; // SET_TIME_SCALE's lock byte (as Quicksilver clears it)
bool active = false;
// Riding along: another mod had the game's speed when the kill came. The camera plays as usual, but Overkill
// leaves the speed to that mod (it keeps setting its own, so changing it would only fight it).
bool riding = false;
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
              bool bleeding, bool head, bool yours)
{
    const bool by_you = yours || g_inv.call<bool>(HAS_DAMAGED_BY_ENTITY, victim, player, true, true);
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
void on_kill(const vise::NativeHandle& victim, const vise::NativeHandle& player, bool bleeding, bool head, bool yours)
{
    if (!g_cfg.kill_cam || active || g_time < next_allowed || !player.valid()) return;
    float now = 0;
    if (!read_scale(now)) return;
    const bool other = now < .99f || now > 1.01f; // another script or mod has the game's speed
    if (other && !g_cfg.cam_under_other) return;
    const auto a = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, victim, true);
    const auto b = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, player, true);
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    const int kind = kill_kind(victim, player, a, b, bleeding, head, yours);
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
    riding = other;
    started = g_time;
    hold = (std::max)(g_cfg.slowmo_seconds, g_cfg.cam_seconds[kind]);
    frozen_for = 0;
    if (g_cfg.cam_adv[kind] && start_adv(victim, a, kind)) {
        if (!riding) set_scale(kFreezeScale);
    } else {
        frozen_for = 0; // the advanced one may have set it before it failed
        if (!riding) set_scale(g_cfg.slowmo_speed);
        start_cam(victim, a, b, hold);
    }
    if (riding && !cam) { active = riding = false; return; } // nothing to show: the speed was never ours
    if (g_cfg.log) {
        if (riding) logf(VISE_LOG_INFO, "overkill: %s kill, %s kill cam at another mod's speed (%.2fx)", kKillNames[kind],
                         adv ? "advanced" : "basic", now);
        else logf(VISE_LOG_INFO, "overkill: %s kill, %s kill cam (%.2fx)%s", kKillNames[kind], adv ? "advanced" : "basic",
                  g_cfg.slowmo_speed, cam ? "" : " without camera");
    }
}
void end()
{
    release_cam();
    active = false;
    riding = false;
    next_allowed = g_time + g_cfg.slowmo_cooldown;
}
void tick()
{
    fine_time::set(active);
    const auto player = vise::game::Player::local(g_inv).ped_handle();
    if (player.valid() && g_inv.call<bool>(vise::natives::PED::IS_PED_SHOOTING, player)) last_shot = g_time;
    if (!active) return;
    if (riding) {
        // the other mod keeps the speed: the camera plays its course (frozen part, then the hold) and lets go
        move_cam();
        if (g_time - started - frozen_for >= hold) end();
        return;
    }
    float now = 0;
    if (!read_scale(now) || std::fabs(now - last_set) > .02f) { end(); return; } // another script or mod changed the speed: theirs now
    move_cam();
    const double t = g_time - started - frozen_for;
    const float speed = g_cfg.slowmo_speed;
    if (t < 0) {
        set_scale(kFreezeScale); // advanced: frozen while the camera flies in
    } else if (t < hold) {
        set_scale(speed);
    } else if (t < hold + g_cfg.slowmo_recover) {
        release_cam(); // ease back to your view while the speed comes back
        const float k = float((t - hold) / g_cfg.slowmo_recover);
        set_scale(speed + (1.f - speed) * k * k * (3.f - 2.f * k));
    } else {
        set_scale(1.f);
        end();
    }
}
void stop()
{
    release_cam();
    float now = 0;
    if (active && !riding && read_scale(now) && std::fabs(now-last_set) <= .02f) set_scale(1.f);
    active = riding = false;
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
    bool sure = false;      // asked for again until it has worked
    bool told = false;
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
constexpr uint64_t kWholeLegMask = (1ull << 11) | (1ull << 14); // cut at the thigh, through the main artery: nobody lives on
constexpr uint64_t kSmallMask = (1ull << 3) | (1ull << 6) | (1ull << 9) | (1ull << 12); // hands and feet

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
    double next_up = 0;   // when to look again whether they got up
    int ups = 0;          // how often they did
    bool survive = false; // lives on: down and writhing, never bled out
    bool hurt = false;    // a survivor hit again since: held at what that hit left them, no longer topped up
    // you:
    double next_fall = 0;    // when the fall is asked for again
    double next_scream = 0;
    int severity = 3;        // 1: a hand or foot, 2: up to the elbow or knee, 3: a whole arm or leg, 4: more than that
    int cries = 0;
};
// The game keeps its crawling state from whoever is played (it refuses to let them be incapacitated), so you would get up
// and run on. You lie limp and scream for as long as you bleed. (The game's writhing, played on you, lay the wrong way round;
// turning you to match sent you spinning.)
constexpr int32_t kScream = 7;                // the game's own scream, as opposed to a grunt for a hit
// The pain value picks the sound only and hurts nobody. The game knows two levels: 0 is a yelp, anything above the full scream.
// Measured, the longest of each: yelps Jason 0.83 s, Lucia 0.44; screams Jason 3.86 s, Lucia 2.77.
struct Cry { int32_t kind; float pain; double length, lucia; const char* name; };
constexpr double kSurvivorCries = 20; // someone who lives on goes quiet after this
constexpr Cry kYelp{kScream, 0.f, .83, .45, "yelp"}, kFullScream{kScream, 10.f, 3.87, 2.78, "scream"};
constexpr Cry kFireScream{1, 10.f, 10.12, 4.27, "scream as if on fire"}; // five each: Jason 6.4 to 10.1 s, Lucia 2.7 to 4.3
// Always a full scream first. The worse the loss, the fewer yelps in between: one in three, one in four, none.
const Cry& cry_for(int severity, int nth) { return severity >= 3 || nth % (severity + 2) != severity + 1 ? kFullScream : kYelp; }
// You: the first is always the worst one. Then, in turn: a hand or foot: scream, yelp; a forearm or calf: scream; a whole arm
// or leg: the worst again, scream; more than that: nothing but the worst.
const Cry& your_cry(int severity, int nth)
{
    if (severity >= 4) return kFireScream;
    const int turn = nth % (severity == 2 ? 2 : 3);
    if (turn == 0 || (severity == 3 && turn == 1)) return kFireScream;
    return severity == 1 && turn == 2 ? kYelp : kFullScream;
}
int severity_of(uint64_t limbs)
{
    int sum = 0;
    for (int hand_or_foot : {3, 6, 9, 12}) { // then forearm or calf, then upper arm or thigh
        const uint64_t m = limbs >> hand_or_foot & 7;
        sum += m & 4 ? 3 : m & 2 ? 2 : m & 1 ? 1 : 0;
    }
    return (std::min)(sum, 4);
}
// In their own voice, you in your character's: the call takes no voice, only who is in pain.
void scream(Bleeder& b, bool you)
{
    if (g_time < b.next_scream) return;
    const Cry& cry = you && fire_voice::allow(true) ? your_cry(b.severity, b.cries++) : cry_for(b.severity, b.cries++);
    if (g_cfg.log && b.cries <= (you ? 8 : 1)) logf(VISE_LOG_INFO, "overkill: %s %s (severity %d)", you ? "you" : "they", cry.name, b.severity);
    // never over the one before (someone else's clips are not measured: the longest known length)
    const bool lucia = you && g_inv.call<uint32_t>(vise::natives::PLAYER::_GET_PLAYER_CHARACTER_HASH, uint32_t(0)) == vise::game::Protagonist::kPersCharLucia;
    b.next_scream = g_time + (lucia ? cry.lucia : cry.length) + .25 + .75 * g_rng.next();
    g_inv.invoke_void(vise::natives::AUDIO::PLAY_PAIN, b.ped, cry.kind, cry.pain, false);
}
constexpr double kFallAgain = 3;
void keep_you_down(Bleeder& b)
{
    using namespace vise::natives;
    const double since = g_time - (b.next_fall - kFallAgain);
    if (since < .5 || (since < kFallAgain && g_inv.call<bool>(PED::IS_PED_RAGDOLL, b.ped))) return;
    b.next_fall = g_time + kFallAgain;
    if (g_inv.call<bool>(PED::IS_PED_IN_ANY_VEHICLE, b.ped, false)) return;
    const bool fell = drop_limp(b.ped, 8000);
    if (g_cfg.log && b.reports < 4) logf(VISE_LOG_INFO, "overkill: you are kept down: %s", fell ? "fell" : "the game refused the fall");
}
// How far the hips are off the ground, in metres; -1 when it cannot be told or they are limp, in a car, in water or in the air.
float hips_up(const vise::NativeHandle& ped)
{
    using namespace vise::natives;
    if (g_inv.call<bool>(PED::IS_PED_RAGDOLL, ped) || g_inv.call<bool>(PED::IS_PED_IN_ANY_VEHICLE, ped, false) ||
        g_inv.call<bool>(ENTITY::IS_ENTITY_IN_WATER, ped)) return -1;
    vise::Vec3 hips{};
    const float height = g_inv.call<float>(ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND, ped);
    if (!(height < 1.6f) || !bone_position(ped, joaat32("SKEL_Pelvis"), hips)) return -1;
    return hips.z - (g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, ped, true).z - height);
}
std::vector<Bleeder> g_bleeders;

// The game's dying state lets people get to their feet, on one leg if need be. They go limp again as soon as the hips are off
// the ground; crawling and writhing are left alone.
constexpr float kHipsUp = .55f; // metres: standing is about .9
void keep_them_down(Bleeder& b)
{
    using namespace vise::natives;
    if (g_time < b.next_up) return;
    b.next_up = g_time + .15;
    const float up = hips_up(b.ped);
    if (!(up > kHipsUp)) return;
    const bool fell = drop_limp(b.ped, 6000);
    b.next_up = g_time + .5;
    if (g_cfg.log && b.ups++ < 3) logf(VISE_LOG_INFO, "overkill: they were getting up after %.1fs (hips at %.2f m): %s", g_time - b.start, up, fell ? "down again" : "the game refused the fall");
}

// A real hit on a survivor counts: from now on they are held at the health it left them, so more hits can kill them.
void wounded(const vise::NativeHandle& ped, int32_t health)
{
    for (auto& b : g_bleeders)
        if (b.survive && b.ped.lo == ped.lo && b.ped.hi == ped.hi) { b.from = (std::max)(health, int32_t(1)); b.hurt = true; }
}

struct BledOut { vise::NativeHandle ped{}; double until = 0; };
BledOut g_bled[16]{};
int g_bled_next = 0;
bool is_bleeding(const vise::NativeHandle& ped)
{
    for (auto& b : g_bleeders) if (b.ped.lo == ped.lo && b.ped.hi == ped.hi) return true;
    for (auto& b : g_bled) if (b.until > g_time && b.ped.lo == ped.lo && b.ped.hi == ped.hi) return true;
    return false;
}

bool protagonist(const vise::NativeHandle& h); // you or your companion, with player gore on
float bleed_time(const vise::NativeHandle& ped) { return g_cfg.your_bleed > 0 && protagonist(ped) ? g_cfg.your_bleed : g_cfg.bleed_seconds; }
void enter_dying(const vise::NativeHandle& ped, bool survive = false)
{
    g_inv.invoke_void(SET_PED_DIES_WHEN_INJURED, ped, false);
    g_inv.invoke_void(SET_PED_MIN_INJURY_LEVEL, ped, int32_t(g_cfg.dying_level));
    g_inv.invoke_void(SET_PED_BLEEDOUT_TIME, ped, survive ? 3600.f : bleed_time(ped)); // survivors: the game never bleeds them out
    g_inv.invoke_void(FAKE_SET_PED_LOCO_INJURED, ped, true, 1.0f);
}

void start_bleeding(const vise::NativeHandle& ped, const char* why, bool survive = false, int severity = 3)
{
    for (auto& b : g_bleeders)
        if (b.ped.lo == ped.lo && b.ped.hi == ped.hi) {
            if (b.severity < 4) b.cries = 0; // worse than before: heard at the next cry
            b.severity = (std::min)(b.severity + severity, 4);
            // already down: a fatal loss on top of a survivable one ends the survival
            if (b.survive && !survive) {
                b.survive = false;
                b.start = g_time;
                b.from = (std::max)(g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, ped), int32_t(2));
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %s on top, now bleeding out over %.0fs", why, bleed_time(ped));
            }
            if (g_cfg.dying) enter_dying(ped, b.survive);
            else drop_limp(ped, 8000);
            b.next_drop = g_time + .05;
            return;
        }
    const int32_t hp = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, ped);
    // Always apply the initial state, even if this ped cannot fit in the bounded maintenance list.
    if (g_cfg.dying) enter_dying(ped, survive);
    else drop_limp(ped, 8000);
    if (g_bleeders.size() >= 32) {
        // full: let the longest survivor go (it stays as it is), or kill a new fatal one at once
        size_t oldest = g_bleeders.size();
        for (size_t i = 0; i < g_bleeders.size(); ++i)
            if (g_bleeders[i].survive && (oldest == g_bleeders.size() || g_bleeders[i].start < g_bleeders[oldest].start)) oldest = i;
        if (oldest == g_bleeders.size()) { if (!survive) kill_now(ped); return; }
        g_bleeders[oldest] = g_bleeders.back();
        g_bleeders.pop_back();
    }
    // The cut is queued in the engine. Reassert on a subsequent tick after it has processed,
    // before returning to the normal one-second maintenance interval.
    Bleeder b{ped, g_time, g_time + 1.5, g_time + .05, g_time + 1.0, (std::max)(hp, int32_t(2)), 0};
    b.survive = survive;
    b.severity = severity;
    g_bleeders.push_back(b);
    if (g_cfg.log) {
        if (survive) logf(VISE_LOG_INFO, "overkill: %s, %s and lives on", why, g_cfg.dying ? "down writhing" : "down");
        else logf(VISE_LOG_INFO, "overkill: %s, %s over %.0fs", why,
                  g_cfg.dying ? "dying state (crawl and bleed out)" : "down and bleeding out", bleed_time(ped));
    }
}


void bleed_tick()
{
    const auto player = vise::game::Player::local(g_inv).ped_handle();
    bool yours = false;
    for (size_t i = 0; i < g_bleeders.size();) {
        Bleeder& b = g_bleeders[i];
        const bool exists = g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, b.ped);
        // Dying is the living injured state we deliberately requested, not a completed death.
        // Stop on removal or zero health; never revive a genuinely dead survivor.
        bool done = !exists || g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, b.ped) <= 0;
        if (done && exists && b.survive && g_cfg.log)
            logf(VISE_LOG_INFO, "overkill: a survivor died anyway after %.1fs (health %d)", g_time - b.start,
                 g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, b.ped));
        if (!done && b.survive) {
            // lives on: held well clear of death, whatever the game's injured state does to their health
            const int32_t keep = b.hurt ? b.from : (std::max)(b.from, int32_t(60));
            if (g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, b.ped) < keep)
                g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_HEALTH, b.ped, keep, vise::NativeHandle{}, false, false);
        }
        const bool you = player.valid() && b.ped.lo == player.lo && b.ped.hi == player.hi;
        if (!done && (you || !b.survive || g_time - b.start < kSurvivorCries)) scream(b, you);
        if (!done) {
            const double t = b.survive ? 0.0 : (g_time - b.start) / bleed_time(b.ped);
            if (t >= 1.0) {
                if (you) g_inv.invoke_void(vise::natives::AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH, b.ped, int32_t(0)); // no screaming on
                kill_now(b.ped);
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: bled out");
                done = true;
            } else {
                if (g_cfg.dying) {
                    // keep the game's dying state asked for; report what the game makes of it
                    if (you) keep_you_down(b);
                    else {
                        if (g_time >= b.next_drop) { enter_dying(b.ped, b.survive); b.next_drop = g_time + 1.0; }
                        keep_them_down(b);
                    }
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
                if (g_cfg.blood_pools && g_time >= b.next_pool && g_time - b.start < bleed_time(b.ped)) {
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
        else { yours |= you; ++i; }
    }
    if (!yours) fire_voice::allow(false);
}

// protagonist: you or your companion, who always bleed out from a lost limb
void queue_aftermath(const vise::NativeHandle& ped, uint64_t limbs, bool whole, bool alive, bool protagonist = false)
{
    int parts = 0;
    for (uint64_t m = limbs; m; m &= m - 1) ++parts;
    // Without a head you always die, whatever FatalCuts says and however little health was left to read.
    const bool kill = (whole || (limbs & kHeadMask)) && (protagonist || (alive && g_cfg.fatal_cuts));
    if (kill) {
        for (auto& b : g_bleeders) if (b.ped.lo == ped.lo && b.ped.hi == ped.hi) b.next_scream = 1e18;
        g_inv.invoke_void(vise::natives::AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH, ped, int32_t(0)); // nor do you scream on
    }
    if (alive && g_cfg.fatal_cuts && !kill && limbs) {
        // a hand or a foot, or a larger piece: each with its own chance to live on (a whole leg: none)
        const bool hand_foot = (limbs & ~kSmallMask) == 0;
        const bool lives = !protagonist && !(limbs & kWholeLegMask) && g_rng.next() * 100.f < (hand_foot ? g_cfg.survive_small : g_cfg.survive_large);
        const char* why = hand_foot ? ((limbs & kLegMask) ? "lost a foot" : "lost a hand") : ((limbs & kLegMask) ? "lost a leg" : "lost an arm");
        start_bleeding(ped, why, lives, severity_of(limbs));
    }
    if (g_falls.size() < 64) g_falls.push_back({ped, g_time, whole, parts, false, kill, kill && protagonist});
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
            f.kill = f.sure; // you: until it has worked
            // (health, not IS_PED_DEAD_OR_DYING: that is also true for someone already down in the dying state)
            if (g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, f.ped) > 0) {
                kill_now(f.ped);
                if (g_cfg.log && !f.told) logf(VISE_LOG_INFO, "overkill: fatal cut (%s), ped killed", f.whole ? "whole body" : "head");
                f.told = true;
            } else f.kill = false;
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

// ------------------------------------------------------------------ weapon tuning
// What it takes to cut, in three layers: Simple (one set for everything), per weapon type, per weapon. A type or
// weapon without its own settings uses the layer above; the tuning mode says how deep to look.
enum TuneMode { ModeSimple, ModeType, ModeWeapon };
constexpr const char* kModeKeys[3] = {"Simple", "ByType", "ByWeapon"};
enum TunePart { TpHead, TpHand, TpForearm, TpUpperArm, TpFoot, TpCalf, TpThigh, TpTorso, kTuneParts };
constexpr const char* kTunePartKeys[kTuneParts] = {"head", "hand", "forearm", "upperarm", "foot", "calf", "thigh", "torso"};
constexpr float kNever = 2.f; // above any hit: this part never comes off

struct Tune {
    bool own = false; // types and weapons: off = use the layer above
    bool cut = true;  // can dismember at all (the torso's dying state still applies)
    // share of max health one hit must remove; the torso's puts them in the dying state
    float need[kTuneParts] = {.5f, .1f, .2f, .35f, .1f, .2f, .35f, .5f};
    float fall_from = 0, fall_to = 0, fall_min = 1; // range falloff: full to fall_from, fall_min left past fall_to (0: none)
    float chance = 1.f;                             // chance that a hit heavy enough takes the part off
    // how much of the hit counts at this range
    float strength(float dist) const
    {
        if (fall_to <= 0 || dist <= fall_from) return 1.f;
        if (dist >= fall_to) return fall_min;
        return 1.f - (1.f - fall_min) * (dist - fall_from) / (std::max)(fall_to - fall_from, .1f);
    }
};

// Weapon types: the game's own weapon groups, SMGs split by whether the game calls them one-handed.
enum WType { TPistol, TRevolver, TCompactSmg, TSmg, TShotgun, TRifle, TRepeater, TSniper, TMg, TLauncher, TThrown,
             TBlade, TBlunt, TExplosion, TVehicle, TAnimal, TCrash, TWorld, TOther, kTypes };
constexpr const char* kTypeKeys[kTypes] = {"Pistols", "Revolvers", "CompactSMGs", "SMGs", "Shotguns", "Rifles",
                                           "Repeaters", "SniperRifles", "MachineGuns", "Launchers", "Thrown",
                                           "Blades", "Blunt", "Explosions", "Vehicles", "Animals", "OccupantCrashes", "WorldImpacts", "Other"};
constexpr const char* kTypeNames[kTypes] = {"Pistols", "Revolvers", "Compact SMGs", "SMGs", "Shotguns", "Rifles",
                                            "Repeaters", "Sniper rifles", "Machine guns", "Launchers", "Thrown",
                                            "Blades", "Blunt weapons", "Explosions (any source)", "Vehicle strikes (outside)",
                                            "Animals", "Vehicle occupants (crashes)", "World impacts (outside)", "Fists and other"};
// The game's weapon group hashes (GET_WEAPONTYPE_GROUP).
constexpr uint32_t kGroupMg = 0x451B04BC, kGroupPistol = 0x18D5FA97, kGroupRepeater = 0xDC8FB3E9,
                   kGroupRevolver = 0xBE5B8969, kGroupRifle = 0x39D5C192, kGroupShotgun = 0x33431399,
                   kGroupSmg = 0xC6E9A5C5, kGroupSniper = 0xB7BBD827, kGroupMelee = 0xD49321D4,
                   kGroupThrown = 0x5C4C5883, kGroupHeavy = 0xA27A4F9F, kGroupLauncher = 0x992827F7;

// How hard a weapon hits, in real-world terms; each class has its own values in every built-in tuning.
enum PClass { PcNone, PcSmall, PcPistol, PcMagnum, PcIntermediate, PcFull, PcFifty, PcBuck, PcSawn, PcLongBuck,
              PcExplosive, PcHeavyBlade, PcKnife, PcHeavyBlunt, PcVehicle, PcAnimal, PcCrash, PcWorld };

struct WeaponDef { uint32_t hash; const char* name; WType type; PClass cls; };
// GTA VI 1.0.2.1 weapons (hashes as the game gives them) and the closest real-world equivalent's power.
// `type` is the expected type: the game's own group decides at runtime.
constexpr WeaponDef kWeapons[] = {
    {0x63701876u, "Duke 1922", TPistol, PcPistol},            {0x29EB8AE0u, "Fairview Kalinga .50", TPistol, PcMagnum},
    {0xB46F4EFEu, "Girardi ES18", TPistol, PcPistol},         {0x362C337Eu, "Girardi ES9", TPistol, PcPistol},
    {0x5875B5DCu, "Klose K17", TPistol, PcPistol},            {0x58A6DAA2u, "Klose K17 MCD", TPistol, PcPistol},
    {0x9FCAD864u, "Schlamm DRX", TPistol, PcPistol},          {0xA0F6D6A7u, "Scorpio Nipper .38", TPistol, PcSmall},
    {0x63900E61u, "Duke Mustang .357", TRevolver, PcMagnum},  {0xB0942FB7u, "Hawk & Little .38", TRevolver, PcSmall},
    {0x796A1F2Au, "Hawk & Little Morgan", TRevolver, PcMagnum}, {0xA96D4140u, "Scorpio Akulus", TRevolver, PcMagnum},
    {0x40C2BFB8u, "Wortham WCR1", TRevolver, PcMagnum},
    {0x78F78BADu, "AdB PD-90", TSmg, PcPistol},               {0x5EA6E528u, "BZI Vatra", TCompactSmg, PcSmall},
    {0x3B209582u, "Deever Tech DSG", TCompactSmg, PcPistol},  {0x42A2194Au, "Schlamm DW-9", TCompactSmg, PcPistol},
    {0x9B877501u, "Vom Feuer VF5", TSmg, PcPistol},           {0xEDDA1BF8u, "Vom Feuer VF5C", TCompactSmg, PcPistol},
    {0x241C85A2u, "Wortham W-10", TCompactSmg, PcPistol},     {0x817F229Bu, "Zhang Wu Type 9", TSmg, PcPistol},
    {0x73C0E6BDu, "Fortune & Son Gorse 425", TShotgun, PcBuck}, {0xF238661Cu, "Fortune & Son Moreland 850", TShotgun, PcBuck},
    {0x2E40179Cu, "Girardi AZ1200", TShotgun, PcBuck},        {0xA4C51AAEu, "Girardi Super400", TShotgun, PcBuck},
    {0x218CBD7Du, "Girardi Verro", TShotgun, PcBuck},         {0x8A47693Cu, "Goodwin Comshot 12", TShotgun, PcBuck},
    {0x62315124u, "Kozlov KVGA-12", TShotgun, PcBuck},        {0x6EE185ACu, "Mason & Keen Longshot", TShotgun, PcLongBuck},
    {0xDD26FA33u, "Mason & Keen Shortstraw", TShotgun, PcSawn}, {0x3A7F4DE1u, "Shrewsbury Drifter", TShotgun, PcBuck},
    {0xF6A49C8Cu, "Shrewsbury Hobo", TShotgun, PcSawn},
    {0xD20C3144u, "AdB FRA", TRifle, PcFull},                 {0x298D4E30u, "Duke 556", TRifle, PcIntermediate},
    {0x1CDD313Eu, "Hillinger Heathen", TRifle, PcIntermediate}, {0x01B42DD9u, "Kozlov Hind", TRifle, PcIntermediate},
    {0x5DD5E66Du, "Kozlov KZ-59", TRifle, PcIntermediate},    {0xB371B958u, "Vom Feuer VF-G1", TRifle, PcFull},
    {0xE685E32Fu, "Hawk & Little Mediator", TRifle, PcIntermediate}, {0xACBF3E81u, "Hillinger M306", TRifle, PcIntermediate},
    {0xCF339C0Du, "Hillinger M306 TMR", TRifle, PcFull},      {0x77080F3Eu, "Wortham W-14", TRifle, PcFull},
    {0x5694B416u, "Wortham W-22", TRifle, PcSmall},
    {0xF6F083A9u, "Fairview FF-50", TSniper, PcFifty},        {0x2F824957u, "Fairview FF-SR", TSniper, PcFull},
    {0x13A8DC79u, "Fortune & Son Laird 350", TSniper, PcFull}, {0x3DB03763u, "Shrewsbury SM-69", TSniper, PcFull},
    {0xC4E9D4EDu, "Shrewsbury SMS-01", TSniper, PcFull},
    {0xD1882243u, "AdB M350 Combat MG", TMg, PcFull},         {0xF2FB85F4u, "Goodwin LMG 6", TMg, PcIntermediate},
    {0x9C7767FEu, "Arras Bullhead", TLauncher, PcExplosive},  {0x7115D13Au, "Deever Tech GLR40", TLauncher, PcExplosive},
    {0x1FEF3CBDu, "Hauners H-AT RPG", TLauncher, PcExplosive}, {0x9A605B86u, "Hillinger Boomer", TLauncher, PcExplosive},
    {0xCECD88ABu, "Arras Flasher", TLauncher, PcNone},        {0xF591E1D5u, "Coil Shocker", TOther, PcNone},
    {0x82ACE2D4u, "Flash Grenade", TThrown, PcNone},          {0xC24E18BFu, "Frag Grenade", TThrown, PcExplosive},
    {0x517AB3F0u, "Molotov", TThrown, PcNone},                {0x25EAE03Cu, "Sticky Bomb", TThrown, PcExplosive},
    {0xA856495Au, "Aluminum Bat", TBlunt, PcNone},            {0x29E48687u, "Baseball Bat", TBlunt, PcNone},
    {0x304358EDu, "Baton", TBlunt, PcNone},                   {0xE9578D10u, "Brass Knuckles", TBlunt, PcNone},
    {0x8D6185FCu, "Bushcraft Knife", TBlade, PcKnife},        {0x98E79C22u, "Chef's Knife", TBlade, PcKnife},
    {0xF59F9D17u, "Claw Hammer", TBlunt, PcNone},             {0xD5B28DE0u, "Cleaver", TBlade, PcHeavyBlade},
    {0x92B24A47u, "Club Hammer", TBlunt, PcNone},             {0x4969611Cu, "Combat Knife", TBlade, PcKnife},
    {0xD39BACD9u, "Crowbar", TBlunt, PcNone},                 {0xEC26DA4Au, "Diving Knife", TBlade, PcKnife},
    {0xBB98E9A9u, "EDC Knife", TBlade, PcKnife},              {0x1F1A340Cu, "Fillet Knife", TBlade, PcKnife},
    {0x6B992EEEu, "Hunting Knife", TBlade, PcKnife},          {0xED6E6008u, "Machete", TBlade, PcHeavyBlade},
    {0x72E7B75Cu, "Mallet", TBlunt, PcNone},                  {0x2EDAFB4Bu, "Pipe", TBlunt, PcNone},
    {0xDC972F17u, "Pipe Wrench", TBlunt, PcNone},             {0x25DCBACCu, "Pool Cue", TBlunt, PcNone},
    {0xFB1F3128u, "Shovel", TBlunt, PcNone},                  {0x027DF103u, "Sledgehammer", TBlunt, PcHeavyBlunt},
    {0x44B3E022u, "Spade", TBlunt, PcNone},                   {0xA17B7528u, "Survival Knife", TBlade, PcKnife},
    {0x3DEF9F33u, "Switchblade", TBlade, PcKnife},            {0xC64CC482u, "Torque Wrench", TBlunt, PcNone},
    {0x8A545EC9u, "Vegetable Knife", TBlade, PcKnife},        {0x6531E559u, "Wrench", TBlunt, PcNone},
};
constexpr int kWeaponCount = int(sizeof kWeapons / sizeof kWeapons[0]);
// the class a type's own settings come from
// Each weapon's damage per hit as the game sets it (its weapon data, 1.0.2.1: packs.rpf), and shotgun pellets per
// shot. The Rockstar and Overkill tunings lean on these, and a hit on a corpse counts as this share of a person's 150 health.
struct GameDamage { uint32_t hash; float damage; int pellets; };
constexpr GameDamage kGameDamage[] = {
    {0x63701876u, 40.f, 1}, {0x29EB8AE0u, 60.f, 1}, {0xB46F4EFEu, 23.f, 1}, {0x362C337Eu, 23.f, 1},
    {0x5875B5DCu, 25.f, 1}, {0x58A6DAA2u, 25.f, 1}, {0x9FCAD864u, 30.f, 1}, {0xA0F6D6A7u, 20.f, 1},
    {0x63900E61u, 45.f, 1}, {0xB0942FB7u, 35.f, 1}, {0x796A1F2Au, 50.f, 1}, {0xA96D4140u, 55.f, 1},
    {0x40C2BFB8u, 25.f, 1}, {0x78F78BADu, 26.f, 1}, {0x5EA6E528u, 18.f, 1}, {0x3B209582u, 16.f, 1},
    {0x42A2194Au, 22.f, 1}, {0x9B877501u, 22.f, 1}, {0xEDDA1BF8u, 22.f, 1}, {0x241C85A2u, 16.f, 1},
    {0x817F229Bu, 18.f, 1}, {0x73C0E6BDu, 18.f, 8}, {0xF238661Cu, 18.f, 8}, {0x2E40179Cu, 21.f, 8},
    {0xA4C51AAEu, 21.f, 8}, {0x218CBD7Du, 21.f, 8}, {0x8A47693Cu, 27.f, 8}, {0x62315124u, 21.f, 8},
    {0x6EE185ACu, 30.f, 8}, {0xDD26FA33u, 30.f, 8}, {0x3A7F4DE1u, 30.f, 8}, {0xF6A49C8Cu, 30.f, 8},
    {0xD20C3144u, 26.f, 1}, {0x298D4E30u, 22.f, 1}, {0x1CDD313Eu, 30.f, 1}, {0x01B42DD9u, 20.f, 1},
    {0x5DD5E66Du, 20.f, 1}, {0xB371B958u, 22.f, 1}, {0xE685E32Fu, 27.f, 1}, {0xACBF3E81u, 35.f, 1},
    {0xCF339C0Du, 35.f, 1}, {0x77080F3Eu, 30.f, 1}, {0x5694B416u, 14.f, 1}, {0xF6F083A9u, 120.f, 1},
    {0x2F824957u, 120.f, 1}, {0x13A8DC79u, 70.f, 1}, {0x3DB03763u, 70.f, 1}, {0xC4E9D4EDu, 70.f, 1},
    {0xD1882243u, 55.f, 1}, {0xF2FB85F4u, 65.f, 1}, {0x9C7767FEu, 50.f, 1}, {0x7115D13Au, 50.f, 1},
    {0x1FEF3CBDu, 90.f, 1}, {0x9A605B86u, 50.f, 1}, {0xCECD88ABu, 1.f, 1}, {0xF591E1D5u, 1.f, 1},
    {0x82ACE2D4u, 3.5f, 1}, {0xC24E18BFu, 3.5f, 1}, {0x517AB3F0u, 3.5f, 1}, {0x25EAE03Cu, 3.5f, 1},
    {0xA856495Au, 70.f, 1}, {0x29E48687u, 70.f, 1}, {0x304358EDu, 70.f, 1}, {0xE9578D10u, 15.f, 1},
    {0x8D6185FCu, 150.f, 1}, {0x98E79C22u, 150.f, 1}, {0xF59F9D17u, 70.f, 1}, {0xD5B28DE0u, 150.f, 1},
    {0x92B24A47u, 70.f, 1}, {0x4969611Cu, 150.f, 1}, {0xD39BACD9u, 70.f, 1}, {0xEC26DA4Au, 150.f, 1},
    {0xBB98E9A9u, 121.f, 1}, {0x1F1A340Cu, 150.f, 1}, {0x6B992EEEu, 150.f, 1}, {0xED6E6008u, 150.f, 1},
    {0x72E7B75Cu, 70.f, 1}, {0x2EDAFB4Bu, 70.f, 1}, {0xDC972F17u, 70.f, 1}, {0x25DCBACCu, 70.f, 1},
    {0xFB1F3128u, 90.f, 1}, {0x027DF103u, 90.f, 1}, {0x44B3E022u, 70.f, 1}, {0xA17B7528u, 150.f, 1},
    {0x3DEF9F33u, 121.f, 1}, {0xC64CC482u, 70.f, 1}, {0x8A545EC9u, 150.f, 1}, {0x6531E559u, 70.f, 1}};
float game_hit(uint32_t hash)
{
    for (const auto& g : kGameDamage) if (g.hash == hash) return (std::min)(1.f, g.damage * float(g.pellets) / 150.f);
    return -1.f;
}

constexpr PClass kTypeClass[kTypes] = {PcPistol, PcMagnum, PcPistol, PcPistol, PcBuck, PcIntermediate, PcFull,
                                       PcFull, PcFull, PcExplosive, PcExplosive, PcKnife, PcNone, PcExplosive,
                                       PcVehicle, PcAnimal, PcCrash, PcWorld, PcNone};

// The three built-in tunings, for guns, blasts, blades, cars and falls. A good hit from a strong gun counts as two thirds of
// someone's health or more wherever it lands, so what a hit must take tells the kinds apart and the chance sets how gory it gets.
// Realistic: what the closest real weapon could plausibly do, and seldom. Rockstar: now and then, from what hits hard. Overkill: the
// most, from nearly anything, but not from every hit.
enum Style { Realistic, Rockstar, Overkill, kStyles };
constexpr const char* kStyleNames[kStyles] = {"Realistic", "Rockstar", "Overkill"};
struct Level { float need[kTuneParts]; float chance; }; // head, hand, forearm, upper arm, foot, calf, thigh, torso
Level style_level(PClass c, Style s)
{
    constexpr float N = kNever;
    constexpr Level none{{N, N, N, N, N, N, N, .5f}, 1.f};
    // Overkill: every gun has the same low bar; what the game makes its hit do, and the chance, rank them
    auto gun = [](float chance) { return Level{{.45f, .12f, .2f, .35f, .12f, .2f, .35f, .4f}, chance}; };
    auto pick = [&](const Level& realistic, const Level& rockstar, const Level& overkill) { return s == Realistic ? realistic : s == Rockstar ? rockstar : overkill; };
    switch (c) {
    case PcSmall: return pick(none, {{N, .35f, N, N, .35f, N, N, .5f}, .15f}, gun(.5f));
    case PcPistol: return pick(none, {{N, .3f, .55f, N, .3f, .6f, N, .5f}, .2f}, gun(.6f));
    case PcMagnum: return pick({{N, .6f, N, N, N, N, N, .5f}, .1f}, {{.9f, .25f, .4f, .65f, .25f, .45f, .65f, .45f}, .35f}, gun(.8f));
    case PcIntermediate: // (most of these fire fast: many rolls)
        return pick({{N, .5f, N, N, .6f, N, N, .45f}, .1f}, {{.9f, .2f, .35f, .65f, .2f, .4f, .65f, .4f}, .25f}, gun(.6f));
    case PcFull: return pick({{.9f, .4f, .7f, N, .4f, .8f, N, .4f}, .25f}, {{.7f, .2f, .3f, .55f, .2f, .35f, .6f, .4f}, .4f}, gun(.8f));
    case PcFifty: return pick({{.4f, .15f, .25f, .4f, .15f, .25f, .45f, .35f}, .7f}, {{.4f, .15f, .2f, .35f, .15f, .2f, .4f, .35f}, .85f}, {{.15f, .1f, .1f, .2f, .1f, .1f, .2f, .3f}, .95f});
    case PcBuck: case PcLongBuck: return pick({{.7f, .3f, .5f, N, .3f, .6f, N, .4f}, .35f}, {{.65f, .25f, .35f, .6f, .25f, .4f, .65f, .4f}, .6f}, gun(.85f));
    case PcSawn: return pick({{.7f, .3f, .5f, N, .3f, .6f, N, .4f}, .4f}, {{.65f, .25f, .35f, .6f, .25f, .4f, .65f, .4f}, .7f}, gun(.9f));
    case PcExplosive: // one roll for all that a blast takes
        return pick({{.5f, .25f, .3f, .5f, .25f, .3f, .5f, .35f}, .8f}, {{.3f, .15f, .2f, .4f, .15f, .2f, .4f, .3f}, .9f}, {{.1f, .1f, .1f, .1f, .1f, .1f, .1f, .25f}, 1.f});
    case PcHeavyBlade: return pick({{N, .4f, .6f, N, N, N, N, .5f}, .3f}, {{.9f, .3f, .5f, .85f, .4f, .65f, N, .5f}, .5f}, {{.8f, .2f, .35f, .7f, .3f, .5f, N, .5f}, .9f});
    case PcKnife: return pick(none, none, {{N, .5f, N, N, N, N, N, .5f}, .5f});
    case PcHeavyBlunt: return pick(none, {{.9f, N, N, N, N, N, N, .5f}, .3f}, {{.7f, N, N, N, N, N, N, .5f}, .7f});
    case PcVehicle: return pick({{.95f, .7f, .7f, .85f, .7f, .7f, .85f, .6f}, .3f}, {{.9f, .5f, .55f, .7f, .5f, .55f, .7f, .5f}, .5f}, {{.5f, .35f, .35f, .45f, .35f, .35f, .45f, .4f}, .8f});
    case PcWorld: // landing or hitting the world outside a vehicle; separate from being run over
        return pick({{N, .85f, .9f, N, .85f, .9f, N, .6f}, .2f}, {{.95f, .65f, .75f, .95f, .65f, .75f, .95f, .5f}, .4f}, {{.8f, .5f, .6f, .8f, .5f, .6f, .8f, .5f}, .8f});
    case PcAnimal: // a single bite (what a finished grab takes: grab_takes); the same in every tuning
        return {{.6f, .25f, .25f, .45f, .25f, .25f, .45f, .35f}, 1.f};
    default: return none; // PcNone, and PcCrash: the cabin absorbs the impact, so injury and bleed-out only
    }
}
Tune class_tune(PClass c, Style s)
{
    const Level l = style_level(c, s);
    Tune t;
    t.own = true;
    t.chance = l.chance;
    t.cut = false;
    for (int i = 0; i < kTuneParts; ++i) { t.need[i] = l.need[i]; t.cut |= i != TpTorso && l.need[i] < kNever; }
    auto fall = [&](float a, float b, float m) { t.fall_from = a; t.fall_to = b; t.fall_min = m; };
    const bool real = s == Realistic;
    switch (c) { // range
    case PcSmall: case PcPistol: real ? fall(15, 60, .5f) : fall(20, 80, .7f); break;
    case PcMagnum: real ? fall(20, 75, .55f) : fall(25, 100, .75f); break;
    case PcIntermediate: real ? fall(50, 300, .7f) : fall(75, 400, .85f); break;
    case PcFull: real ? fall(75, 400, .75f) : fall(100, 500, .85f); break;
    case PcFifty: if (real) fall(200, 1000, .9f); break;
    case PcBuck: real ? fall(3, 12, 0) : fall(5, 15, 0); break; // pellets spread
    case PcSawn: real ? fall(2, 8, 0) : fall(3, 10, 0); break;
    case PcLongBuck: real ? fall(5, 18, 0) : fall(7, 20, 0); break;
    default: break;
    }
    return t;
}

struct Tuning {
    int mode = ModeWeapon;
    Tune simple{};
    Tune types[kTypes]{};
    Tune weapons[kWeaponCount]{};
} g_tune, g_yours;           // everyone's; Jason's and Lucia's own, used with YourTuning on
bool g_yours_made = false;   // yours has been set up: until then it is a copy of everyone's
Tuning* g_set = &g_tune;     // the one the functions below work on
struct OnSet { // for as long as it lives
    Tuning* was = g_set;
    explicit OnSet(Tuning* t) { g_set = t; }
    ~OnSet() { g_set = was; }
    OnSet(const OnSet&) = delete;
};

// Fill types and weapons with a built-in tuning; Simple is left as it is. A weapon gets its own settings only
// where it differs from its type, so tuning a type carries every ordinary weapon of it along.
void apply_style(Style style)
{
    for (int t = 0; t < kTypes; ++t) g_set->types[t] = class_tune(kTypeClass[t], style);
    for (int w = 0; w < kWeaponCount; ++w) {
        g_set->weapons[w] = class_tune(kWeapons[w].cls, style);
        g_set->weapons[w].own = kWeapons[w].cls != kTypeClass[kWeapons[w].type];
    }
    g_set->mode = ModeWeapon;
}

// The weapon's type as the game groups it (cached per hash); TOther for anything it does not group.
std::unordered_map<uint32_t, int> g_type_of;
int weapon_type(uint32_t hash)
{
    if (!hash) return TOther;
    if (auto it = g_type_of.find(hash); it != g_type_of.end()) return it->second;
    // listed weapons by their list: the game files the machete and cleaver under blunt melee (not knives)
    for (const auto& w : kWeapons) if (w.hash == hash) return g_type_of[hash] = w.type;
    int t = TOther;
    if (!g_inv.call<bool>(vise::natives::WEAPON::IS_WEAPON_VALID, hash)) return t; // not remembered: it may be loaded later
    {
        const uint32_t g = static_cast<uint32_t>(g_inv.call<int32_t>(vise::natives::WEAPON::GET_WEAPONTYPE_GROUP, hash));
        switch (g) {
        case kGroupPistol: t = TPistol; break;
        case kGroupRevolver: t = TRevolver; break;
        case kGroupSmg: t = g_inv.call<bool>(vise::natives::WEAPON::_IS_WEAPON_ONE_HANDED, hash) ? TCompactSmg : TSmg; break;
        case kGroupShotgun: t = TShotgun; break;
        case kGroupRifle: t = TRifle; break;
        case kGroupRepeater: t = TRepeater; break;
        case kGroupSniper: t = TSniper; break;
        case kGroupMg: t = TMg; break;
        case kGroupHeavy: case kGroupLauncher: t = TLauncher; break;
        case kGroupThrown: t = TThrown; break;
        case kGroupMelee: t = g_inv.call<bool>(vise::natives::WEAPON::_IS_WEAPON_KNIFE, hash) ? TBlade : TBlunt; break;
        default: break;
        }
    }
    g_type_of[hash] = t;
    return t;
}
int weapon_index(uint32_t hash)
{
    for (int i = 0; i < kWeaponCount; ++i) if (kWeapons[i].hash == hash) return i;
    return -1;
}
// A listed weapon's type: the game's grouping once it can be asked, the expected one before.
int listed_type(int w) { return g_type_of.count(kWeapons[w].hash) ? g_type_of[kWeapons[w].hash] : kWeapons[w].type; }

// Vehicle strikes, crashes and world impacts are tuned on their own page: they never share the guns' settings,
// whatever the tuning mode.
inline bool impact_type(int t) { return t == TVehicle || t == TCrash || t == TWorld; }
// An impact type without settings of its own uses its built-in default.
const Tune& impact_default(int t)
{
    static const Tune d[3] = {class_tune(PcVehicle, Rockstar), class_tune(PcCrash, Rockstar), class_tune(PcWorld, Rockstar)};
    return d[t == TVehicle ? 0 : t == TCrash ? 1 : 2];
}

// Animals are not tuned: what a bite must do is fixed, and one switch turns their dismemberment on or off.
const Tune& animal_tune()
{
    static Tune t = class_tune(PcAnimal, Rockstar);
    t.cut = g_cfg.animals && g_cfg.enabled;
    return t;
}

// The settings that apply to a type or weapon (w < 0: the type itself) under the current mode.
const Tune& effective(int type, int w)
{
    if (type == TAnimal) return animal_tune();
    if (type >= 0 && type < kTypes && impact_type(type)) return g_set->types[type].own ? g_set->types[type] : impact_default(type);
    if (g_set->mode == ModeSimple) return g_set->simple;
    if (g_set->mode == ModeWeapon && w >= 0 && g_set->weapons[w].own) return g_set->weapons[w];
    if (type >= 0 && type < kTypes && g_set->types[type].own) return g_set->types[type];
    return g_set->simple;
}
// What a type or weapon falls back on when it has no settings of its own.
const Tune& inherited(int type, int w)
{
    if (w >= 0 && type >= 0 && g_set->types[type].own) return g_set->types[type];
    return g_set->simple;
}

// What a hit on them goes by: you and your companion can have a tuning of your own.
const Tune& effective_on(bool lead, int type, int w)
{
    const OnSet on(lead && g_cfg.your_tuning ? &g_yours : &g_tune);
    return effective(type, w);
}
// Yours is always by weapon, every type with values of its own.
void settle_yours()
{
    for (int t = 0; t < kTypes; ++t) {
        if (t == TAnimal || g_yours.types[t].own) continue;
        g_yours.types[t] = impact_type(t) ? impact_default(t) : g_yours.simple;
        g_yours.types[t].own = true;
    }
    g_yours.mode = ModeWeapon;
}
void copy_to_yours()
{
    g_yours = g_tune;
    if (g_tune.mode == ModeSimple) for (int t = 0; t < kTypes; ++t) if (!impact_type(t)) g_yours.types[t].own = false;
    if (g_tune.mode != ModeWeapon) for (Tune& w : g_yours.weapons) w.own = false;
    settle_yours();
}

// Whether a cut limb falls or flies is up to what cut it, not a setting: a blade's always falls, a club's always flies,
// a blast nearly always throws it, a pistol's falls half the time.
// How hard a kind of attack throws a cut limb at full force (cut_push), and how much of that goes upwards.
// Blades cut: it falls where it was. Cars and falls go by their speed instead (push_for).
struct Throw { float speed, lift; };
Throw cause_throw(int type, int weapon)
{
    switch (weapon >= 0 ? kWeapons[weapon].cls : kTypeClass[type]) {
    case PcSmall: return {1.2f, .15f};
    case PcPistol: return {1.8f, .15f};
    case PcMagnum: return {2.8f, .15f};
    case PcIntermediate: return {2.6f, .15f};
    case PcFull: return {3.4f, .15f};
    case PcFifty: return {5.f, .2f};
    case PcBuck: case PcSawn: case PcLongBuck: return {4.f, .2f};
    case PcExplosive: return {9.f, .4f};
    case PcHeavyBlade: return {.6f, 0};
    case PcKnife: return {.3f, 0};
    case PcHeavyBlunt: return {3.f, .2f};
    case PcVehicle: return {6.f, .35f};
    case PcAnimal: return {1.f, .1f};
    default: return {.8f, .1f};
    }
}

// ini text of a tune: "inherit", or "cut head=0.30 ... torso=0.50 falloff=15-60:0.50 chance=1.00"
std::string tune_text(const Tune& t, bool layered)
{
    if (layered && !t.own) return "inherit";
    std::string s = t.cut ? "cut" : "nocut";
    char b[48];
    for (int p = 0; p < kTuneParts; ++p) {
        if (t.need[p] >= kNever) std::snprintf(b, sizeof b, " %s=never", kTunePartKeys[p]);
        else std::snprintf(b, sizeof b, " %s=%.2f", kTunePartKeys[p], t.need[p]);
        s += b;
    }
    if (t.fall_to > 0) std::snprintf(b, sizeof b, " falloff=%g-%g:%.2f", t.fall_from, t.fall_to, t.fall_min);
    else std::snprintf(b, sizeof b, " falloff=off");
    s += b;
    std::snprintf(b, sizeof b, " chance=%.2f", t.chance);
    return s + b;
}
// Reads what tune_text wrote; anything missing keeps `t`'s value. False for an empty text.
bool parse_tune(const char* text, Tune& t)
{
    std::string s = text;
    if (s.empty()) return false;
    if (_stricmp(s.c_str(), "inherit") == 0) { t.own = false; return true; }
    t.own = true;
    t.chance = 1; // settings and presets from before it existed: always
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == ',' || s[i] == '\t')) ++i;
        size_t j = i;
        while (j < s.size() && s[j] != ' ' && s[j] != ',' && s[j] != '\t') ++j;
        std::string tok = s.substr(i, j - i);
        i = j;
        if (tok.empty()) continue;
        if (_stricmp(tok.c_str(), "cut") == 0) { t.cut = true; continue; }
        if (_stricmp(tok.c_str(), "nocut") == 0) { t.cut = false; continue; }
        const size_t eq = tok.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = tok.substr(0, eq), v = tok.substr(eq + 1);
        auto num = [&](const std::string& x, float lo, float hi, float def) {
            const float f = float(std::atof(x.c_str()));
            return std::isfinite(f) ? std::clamp(f, lo, hi) : def;
        };
        bool done = false;
        for (int p = 0; p < kTuneParts && !done; ++p)
            if (_stricmp(k.c_str(), kTunePartKeys[p]) == 0) {
                t.need[p] = _stricmp(v.c_str(), "never") == 0 ? kNever : num(v, .01f, 1.f, t.need[p]);
                done = true;
            }
        if (done) continue;
        if (_stricmp(k.c_str(), "chance") == 0) t.chance = num(v, 0.f, 1.f, t.chance);
        else if (_stricmp(k.c_str(), "falloff") == 0) {
            if (_stricmp(v.c_str(), "off") == 0) { t.fall_to = 0; continue; }
            float a = 0, b = 0, m = 1;
            if (std::sscanf(v.c_str(), "%f-%f:%f", &a, &b, &m) >= 2 && b > a && a >= 0) {
                t.fall_from = a; t.fall_to = (std::min)(b, 5000.f); t.fall_min = std::clamp(m, 0.f, 1.f);
            }
        }
    }
    return true;
}
std::string type_key(int t) { return std::string("Type.") + kTypeKeys[t]; }
std::string weapon_key(int w) { return std::string("Weapon.") + kWeapons[w].name; }

// ------------------------------------------------------------------ detection

// How one part of someone moves against an animal's jaws.
void mark_cut(uint32_t id, uint64_t limbs); // the scan's record of what is gone
#include "body_double.hpp"
#include "look.hpp"
#include "player_gore.hpp"

struct Hold { float last = -1, slip = 0, dist = 0; vise::Vec3 off{}; int n = 0; };
constexpr int kHolds = 16;

// An animal and someone it has bitten. What a bite takes comes off when the animal lets go, not when it bites: the game
// plays its grab with the limb still in the jaws, and reports no damage while the animal shakes or rolls them.
struct Grip {
    vise::NativeHandle by{};      // the last animal that bit them
    double until = 0;             // forget it then
    const struct BonePart* part = nullptr; // what is in its jaws (nullptr: nothing seen yet)
    const struct BonePart* shaken = nullptr; // the part it shook
    vise::Vec3 jaws{}, way{};     // the jaws at the last sample, and the way they were swinging
    vise::Vec3 at{};              // the part at the last sample
    bool slipped = false;         // the first part got out of the jaws: still waiting to see whether it has really let go
    double sampled = 0, since = 0, moved = 0; // last sample; when it took hold; when the jaws last moved with the part
    double loose = 0;             // since when the part is out of the jaws (0: it is in them)
    float dist = 0;               // jaws to part when it took hold
    int swings = 0;               // times the jaws changed direction with the part following
    bool shook = false;           // enough of those in a row: a shake or a roll
    double pulled = 0;            // how long in all the jaws dragged the part along
    double part_pulled = 0;       // and this part, since they took hold of it
    double phase_at = 0, phase_pulled = 0; // when the jaws went to this kind of limb (head, arms, legs), and `pulled` then
    bool acting = false;          // the animal is in the middle of an attack move
    int traced = 0, trace = -1;   // log lines written about this animal, and what the last one said
    Hold holds[kHolds]{};         // during a grapple: the parts by kNearest
    double grabbed = 0, seen = 0; // the game itself says they are being grappled: since when, and when last
    const struct BonePart* bitten = nullptr; // the limb the game says its first bite of this grab hit
    double bitten_at = 0;
    const struct BonePart* owed = nullptr; // what the bite takes once the animal lets go
    double owed_at = 0;
    bool owed_guess = false;      // the bite was to the body: that limb was only the nearest one
    bool owed_hurt = false;       // the bite was a heavy one to the body: they bleed out as well
};
struct Tracked {
    uint32_t id = 0;        // pool id incl. generation; 0 = slot unused
    vise::NativeHandle self{};
    int32_t health = 0;
    int32_t max_health = 0;
    bool skip = false;      // player or non-human
    uint64_t cut = 0;       // limbs already taken off
    double hold_until = 0;  // cut through the gore API (a bite): the scan leaves it alone until then
    double seen_at = 0;     // when the scan first saw it (just spawned: health still being set up)
    double dead_at = 0;     // when it died (0: alive)
    float maul_share = 0;   // the most health an animal's bite took off it alive: its bites on the corpse count as much
    Grip grip;
    bool animal = false;       // not a person: only looked at for whom it goes after
    double bitten = -100;      // when an animal last bit them
    double called_off = -100;  // an animal: when it was last made to drop an attack
    bool left_alone = false;   // logged already: an animal was called off them
    double next_maul = 0;   // an animal's body bite takes no other limb before this
    double next_strike = 0; // a car strike on the body takes no other limb before this
    double next_blast = 0;  // one explosion can hurt several times: it takes limbs once
    double by_player = -100;   // when you last hurt them
    double next_may = 0;       // when the scan next works out whether they may bleed out instead of dying at once
    double watched = -100;     // you: when the scan last looked at your health
    bool kept_records = false; // a mission's ped: its damage records were left in place (see drop_kept_records)
    double owned_wait = 0;     // a mission's body, left alone: its records stay, so it is looked at again only then
    bool corpse_ready = false; // damage from before the death has been cleared: later hits are hits on the corpse
};
std::vector<Tracked> g_peds;
int g_bursts = 0;
uint32_t g_player_id = game::invalid_ped; // attacker credited for bursts
double g_load_until = 0;                  // the same, but not for your own death: the hit that killed you counts
double g_settle_until = 0;                // health changes are not damage until then (loading, reload after death)
void mark_cut(uint32_t id, uint64_t limbs)
{
    for (Tracked& t : g_peds) if (t.id == id) { t.cut |= limbs; ++g_bursts; return; }
}
vise::NativeHandle g_you{}, g_ally_ped{}; // you and your companion, as the scan last saw them
bool protagonist(const vise::NativeHandle& h)
{
    return player_gore::mode() != player_gore::Off &&
           ((g_you.valid() && h.lo == g_you.lo && h.hi == g_you.hi) || (g_ally_ped.valid() && h.lo == g_ally_ped.lo && h.hi == g_ally_ped.hi));
}
// an animal's hold on you or your companion counts too, when you are tuned like everyone else
bool held_like_npcs(const Tracked& t) { return player_gore::mode() == player_gore::LikeNpcs && !player_gore::working() && protagonist(t.self); }


// Identify story characters by persistent identity, never by damageability or group membership. Ordinary
// dead peds may be undamageable, and random peds may share a group without being the player's companion.
bool is_persistent(const vise::NativeHandle& h)
{
    return g_inv.call<vise::NativeHandle>(vise::natives::PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX, h).valid();
}
// The other protagonist is always protected, not random group members.
// Shared by gore and body cleanup. Pass the known partner, or an invalid handle to look it up here.
bool is_spared_companion(const vise::NativeHandle& h, vise::NativeHandle partner = {})
{
    if (!partner.valid()) partner = vise::game::Protagonist(g_inv).get_partner_ped();
    return partner.valid() && h.lo == partner.lo && h.hi == partner.hi;
}
// Mission characters: people a running game script (a mission, a Strangers and Freaks job) owns and needs. Kyle in
// "Buddy?" is one: the job's own ped (not a persistent character, and damageable), who has to live through the police
// shooting at him while you hide. A police head shot that came off as a lost head failed the job every time.
// They are left alone only from damage someone else does, and only while they have never been against you:
// - owner: the script thread that owns the ped (GET_ENTITY_SCRIPT, 0: none), the way scripts test it themselves.
//   Ownership is broad (238 scripts claim peds, ambient events and compounds among them), hence the rest.
// - self: the thread Overkill's natives run on (VISE runs plugins inside one game script). What it owns was made or
//   taken over by mods, like bodies kept from the game's clean-up or peds other mods spawn: not a mission's.
// - against you: they hated you either way round (relationship 5) or fought you while alive. That is the relationship
//   and combat half of the threat test in the game's gamemodes script (which also counts law factions; this does not).
//   Looked at while they live and kept until the ped is gone: an enemy who dies, or goes down writhing, stays eligible.
// - by you: the most recent damage was yours or your vehicle's (_GET_ENTITY_MOST_RECENT_DAMAGER). Your own hits count
//   as anywhere else: a target you take out, a guard you shoot, a body you shoot again.
constexpr int32_t kRelHate = 5;
constexpr double kOwnedLook = .25; // seconds between looks at a ped's owner and how it stands with you
inline bool hostile_to_you(int32_t they_to_you, int32_t you_to_them, bool fighting_you)
{
    return they_to_you == kRelHate || you_to_them == kRelHate || fighting_you;
}
inline bool mission_owned(int32_t owner, int32_t self) { return owner != 0 && owner != self; }
inline bool mission_spared(int32_t owner, int32_t self, bool against_you, bool by_you)
{
    return mission_owned(owner, self) && !against_you && !by_you;
}
struct Owned {
    int32_t owner = 0;                        // the script thread that owns them (0: none)
    int32_t they_to_you = 0, you_to_them = 0; // relationships when last looked at
    bool fighting_you = false;
    bool against_you = false;                 // has been against you while alive: kept while the ped is around
    bool by_you = false;                      // the last damage judged was yours (for the log)
    double next = 0, seen = 0;
    int8_t said[2] = {-1, -1};                // the verdict last logged where it is only logged when it changes
                                              // ([0]: asked about a hit, [1]: asked ahead of any hit)
};
// One look at a living script's ped: once against you, always.
inline void note_against(Owned& o, bool alive, int32_t they_to_you, int32_t you_to_them, bool fighting_you)
{
    o.they_to_you = they_to_you;
    o.you_to_them = you_to_them;
    o.fighting_you = fighting_you;
    if (alive && hostile_to_you(they_to_you, you_to_them, fighting_you)) o.against_you = true;
}
// Health went up (a script raised it, as "Buddy?" does to Kyle after he appears, or healing): the max health may have
// changed with it, and hits are measured against it.
template <class ReadMax> int32_t follow_max_health(int32_t max_health, int32_t before, int32_t now, ReadMax read)
{
    if (now > before) return (std::max)((std::max)(int32_t(read()), now), int32_t(1));
    return max_health > 0 ? max_health : (std::max)(now, int32_t(1));
}
struct HandleHash {
    size_t operator()(const vise::NativeHandle& h) const noexcept { return size_t(h.lo ^ (h.hi * 0x9E3779B97F4A7C15ull)); }
};
struct HandleSame {
    bool operator()(const vise::NativeHandle& a, const vise::NativeHandle& b) const noexcept { return a.lo == b.lo && a.hi == b.hi; }
};
std::unordered_map<vise::NativeHandle, Owned, HandleHash, HandleSame> g_owned;
int32_t g_self_thread = -1; // the thread Overkill runs on, read once per scan (-1: not yet)
double g_owned_pruned = 0;
int32_t self_thread()
{
    if (g_self_thread < 0) g_self_thread = g_inv.call<int32_t>(vise::natives::SCRIPT::GET_ID_OF_THIS_THREAD);
    return g_self_thread;
}
// Each scan: the thread is read again, and peds not seen for a while are forgotten.
void owned_tick()
{
    g_self_thread = -1;
    if (g_time < g_owned_pruned) return;
    g_owned_pruned = g_time + 5;
    for (auto it = g_owned.begin(); it != g_owned.end();) it = g_time - it->second.seen > 5 ? g_owned.erase(it) : std::next(it);
}
// A slot holds another ped now: what was known about the one before goes.
void owned_forget(const vise::NativeHandle& h)
{
    if (h.valid()) g_owned.erase(h);
}
// Who owns a ped and whether it has turned against you, looked at every kOwnedLook seconds.
Owned& owned_watch(const vise::NativeHandle& h, const vise::NativeHandle& player)
{
    Owned& o = g_owned[h];
    o.seen = g_time;
    if (g_time < o.next) return o;
    o.next = g_time + kOwnedLook;
    o.owner = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_SCRIPT, h);
    if (!mission_owned(o.owner, self_thread()) || !player.valid()) return o;
    if (g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h) <= 0) return o; // the dead keep what they were
    note_against(o, true, g_inv.call<int32_t>(vise::natives::PED::GET_RELATIONSHIP_BETWEEN_PEDS, h, player),
                 g_inv.call<int32_t>(vise::natives::PED::GET_RELATIONSHIP_BETWEEN_PEDS, player, h),
                 g_inv.call<bool>(vise::natives::PED::IS_PED_IN_COMBAT, h, player));
    return o;
}
// The most recent damage was yours, or your vehicle's.
bool hurt_by_you(const vise::NativeHandle& h, const vise::NativeHandle& player)
{
    const auto who = g_inv.call<vise::NativeHandle>(vise::natives::ENTITY::_GET_ENTITY_MOST_RECENT_DAMAGER, h);
    if (!who.valid() || !player.valid()) return false;
    if (who.lo == player.lo && who.hi == player.hi) return true;
    if (!g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_A_VEHICLE, who)) return false;
    const auto car = g_inv.call<vise::NativeHandle>(vise::natives::PED::GET_VEHICLE_PED_IS_USING, player, false);
    return car.valid() && car.lo == who.lo && car.hi == who.hi;
}
// A mission's ped whose damage records Overkill left in place while it was spared (kept). Once it is not spared and the
// damage is not yours (the mission let them go, owner 0), those records are old: they are cleared and the pass skips it,
// so an old hit can't cut it now.
inline bool stale_records(bool kept, bool by_you) { return kept && !by_you; }
bool drop_kept_records(bool& kept, const vise::NativeHandle& h, const vise::NativeHandle& player)
{
    if (!kept) return false;
    kept = false;
    if (!stale_records(true, hurt_by_you(h, player))) return false;
    g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: records kept while a mission had this ped cleared (no longer spared, not your damage)");
    return true;
}
// A mission's ped left alone from this damage. judge_damager false: decided ahead of any hit, from whatever comes.
// With no player to compare with (loading), an owned ped that has not been against you is left alone.
bool is_mission_character(const vise::NativeHandle& h, const vise::NativeHandle& player, bool judge_damager = true)
{
    Owned& o = owned_watch(h, player);
    o.by_you = false;
    if (!mission_owned(o.owner, self_thread()) || o.against_you) return false;
    if (judge_damager) o.by_you = hurt_by_you(h, player);
    return mission_spared(o.owner, self_thread(), o.against_you, o.by_you);
}
// One log line about a script's ped (nothing for peds no script owns): where it was asked, what was known, the verdict.
void log_owned(const char* where, const vise::NativeHandle& h, bool spared_now, int32_t drop = -1, int32_t max_health = -1)
{
    if (!g_cfg.log) return;
    const auto it = g_owned.find(h);
    if (it == g_owned.end() || it->second.owner == 0) return;
    const Owned& o = it->second;
    char health[48] = "";
    if (drop >= 0) std::snprintf(health, sizeof health, "%d of %d health off ", drop, max_health);
    // the owning program's hash ("Buddy?" is 0xE37E6C8F): GET_NAME_OF_SCRIPT_WITH_THIS_ID, a u32 (handler 0x445E410)
    const uint32_t script = g_inv.call<uint32_t>(vise::natives::SCRIPT::GET_NAME_OF_SCRIPT_WITH_THIS_ID, o.owner);
    logf(VISE_LOG_INFO, "overkill: %s: %sa script's ped (script thread %d = 0x%08X, ours %d, relationship %d/%d, fighting you %d, "
         "against you %d, last damage yours %d) -> %s", where, health, o.owner, script, self_thread(), o.they_to_you, o.you_to_them,
         o.fighting_you ? 1 : 0, o.against_you ? 1 : 0, o.by_you ? 1 : 0, spared_now ? "spared" : "eligible");
}
bool g_spared_by_mission = false; // the last ped spared() let off was let off as a mission character
// Only the player, the companion, actual story characters and mission characters are protected from Overkill's gore.
// judge_damager false: asked ahead of any hit (who bleeds out, crash injuries). where: logged as that for script peds;
// a "wound" (5% of max health or more) every time, anything else only when the answer changes.
bool spared(const vise::NativeHandle& h, vise::NativeHandle partner = {}, vise::NativeHandle player = {}, bool judge_damager = true,
            const char* where = nullptr)
{
    g_spared_by_mission = false;
    if (!player.valid()) player = vise::game::Player::local(g_inv).ped_handle();
    if (player.valid() && h.lo == player.lo && h.hi == player.hi) return true;
    if (is_persistent(h) || is_spared_companion(h, partner)) return true;
    g_spared_by_mission = is_mission_character(h, player, judge_damager);
    if (where && g_cfg.log) {
        Owned& o = g_owned[h];
        const int8_t verdict = g_spared_by_mission ? 1 : 0;
        int8_t& said = o.said[judge_damager ? 0 : 1];
        if (std::strcmp(where, "wound") == 0 || said != verdict) log_owned(where, h, g_spared_by_mission);
        said = verdict;
    }
    return g_spared_by_mission;
}

// What hurt a ped: the weapon's type and listed weapon (or vehicle, explosion), and how far away it was.
struct Source { int type = TOther; int weapon = -1; uint32_t hash = 0; float dist = 0; vise::NativeHandle by{}; };
// How much of a person's health one hit takes, per weapon: learnt from hits on the living, used for hits on corpses
// (a corpse has no health left to lose). Until a weapon has hit someone alive, its type's usual share.
std::unordered_map<uint32_t, float> g_share;
constexpr float kTypeShare[kTypes] = {.35f, .65f, .3f, .35f, 1.f, .5f, .6f, 1.f, .5f, 1.f, 1.f, .5f, .4f, 1.f, .6f, .3f, .5f, .5f, .2f};
float corpse_share(const Source& s)
{
    if (s.hash) if (auto it = g_share.find(s.hash); it != g_share.end()) return it->second;
    if (s.type != TLauncher && s.type != TThrown && s.hash) if (const float g = game_hit(s.hash); g > 0) return g;
    return kTypeShare[s.type];
}
constexpr float kSmallestHit = .05f; // below this share of health a hit is never looked at
constexpr float kSmallestLead = .01f; // on you or your companion, shot by someone: the game weakens those a lot
// What one bullet of this gun takes from anyone else (0: not a gun, or a shotgun, where it depends on the pellets).
float bullet_share(const Source& s)
{
    if (s.type > TMg || !s.hash || s.type == TShotgun) return 0;
    return (std::max)(0.f, game_hit(s.hash));
}
Source hit_source(const vise::NativeHandle& ped, const vise::Vec3& at, bool blast, bool by_vehicle, bool dead, bool occupant)
{
    Source s;
    const auto who = g_inv.call<vise::NativeHandle>(vise::natives::ENTITY::_GET_ENTITY_MOST_RECENT_DAMAGER, ped);
    bool who_ped = false, who_vehicle = false, who_animal = false;
    if (who.valid() && g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, who)) {
        s.by = who;
        who_ped = g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_A_PED, who);
        who_vehicle = g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_A_VEHICLE, who);
        who_animal = who_ped && !g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, who); // a dog, a gator, a cougar...
        const auto from = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, who, true);
        const float dx = from.x - at.x, dy = from.y - at.y, dz = from.z - at.z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (std::isfinite(d)) s.dist = d;
    }
    // what killed them, if this was the kill; else what the one who hurt them holds
    if (dead) s.hash = g_inv.call<uint32_t>(vise::natives::PED::GET_PED_CAUSE_OF_DEATH, ped);
    if ((!s.hash || weapon_type(s.hash) == TOther) && who_ped)
        if (auto w = vise::game::Weapon(g_inv).current_weapon(who)) s.hash = *w;
    s.type = weapon_type(s.hash);
    s.weapon = weapon_index(s.hash);
    if ((who_vehicle || by_vehicle) && s.type == TOther && !blast) {
        s.type = impact_rules::contact(occupant, true) == impact_rules::Contact::Occupant ? TCrash : TVehicle;
        s.weapon = -1;
    }
    // The game credits some car hits to whoever is at the wheel, bare hands and all.
    else if (who_ped && !who_animal && !blast && s.type == TOther && g_inv.call<bool>(vise::natives::PED::IS_PED_IN_ANY_VEHICLE, who, false)) {
        s.type = occupant ? TCrash : TVehicle;
        s.weapon = -1; s.hash = 0;
    }
    else if (who_animal && !blast) { s.type = TAnimal; s.weapon = -1; s.hash = 0; }
    else if (blast && s.type != TLauncher && s.type != TThrown) { s.type = TExplosion; s.weapon = -1; }
    return s;
}

// Whether a limb is gone, on its own or with the part above it.
int limb_group(int limb) { return limb == game::Head ? 0 : limb <= game::RUpperArm ? 1 : 2; } // head, arms, legs
bool limb_gone(uint64_t cut, int limb)
{
    auto has = [&](int l) { return (cut >> l & 1) != 0; };
    switch (limb) {
    case game::LHand: return has(game::LHand) || has(game::LForearm) || has(game::LUpperArm);
    case game::RHand: return has(game::RHand) || has(game::RForearm) || has(game::RUpperArm);
    case game::LForearm: return has(game::LForearm) || has(game::LUpperArm);
    case game::RForearm: return has(game::RForearm) || has(game::RUpperArm);
    case game::LFoot: return has(game::LFoot) || has(game::LCalf) || has(game::LThigh);
    case game::RFoot: return has(game::RFoot) || has(game::RCalf) || has(game::RThigh);
    case game::LCalf: return has(game::LCalf) || has(game::LThigh);
    case game::RCalf: return has(game::RCalf) || has(game::RThigh);
    default: return has(limb);
    }
}
constexpr double kMaulGap = .5; // seconds between limbs taken this way: a long mauling doesn't strip a body at once
// The game reports a big animal's bite (a death roll) on the torso, and later bites on a limb that is already gone.
// The limb such a bite takes: the nearest to the animal's jaws that is still there and whose threshold it clears.
// Never the head: no animal takes that.
const BonePart* nearest_limb(const vise::NativeHandle& ped, const vise::Vec3& jaws, uint64_t cut, float hit, const Tune& tune)
{
    const BonePart* best = nullptr;
    float best_d = 1e9f;
    for (uint32_t ref : kNearest) {
        const BonePart* p = part_of(ref);
        if (!p || p->limb < 0 || p->limb == game::Head || limb_gone(cut, p->limb) || hit < tune.need[part_kind(p->limb)]) continue;
        vise::Vec3 at{};
        if (!bone_position(ped, ref, at)) continue;
        const float dx = at.x - jaws.x, dy = at.y - jaws.y, dz = at.z - jaws.z, d = dx * dx + dy * dy + dz * dz;
        if (d < best_d) { best_d = d; best = p; }
    }
    return best;
}
const BonePart* mauled_part(const vise::NativeHandle& ped, const vise::NativeHandle& animal, uint64_t cut, float hit, const Tune& tune)
{
    if (!animal.valid()) return nullptr;
    vise::Vec3 jaws{};
    if (!bone_position(animal, joaat32("SKEL_Head"), jaws))
        jaws = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, animal, true);
    return nearest_limb(ped, jaws, cut, hit, tune);
}
// The game reports nearly every car strike on the pelvis. A hard one takes the limb nearest to the bumper, on the side the car
// came from. `by`: the car, or whoever drives it.
constexpr double kStrikeGap = 1; // one strike hurts several times: it takes one limb
const BonePart* struck_part(const vise::NativeHandle& ped, const vise::Vec3& body, const vise::NativeHandle& by, uint64_t cut, float hit, const Tune& tune)
{
    using namespace vise::natives;
    if (!by.valid() || !g_inv.call<bool>(ENTITY::DOES_ENTITY_EXIST, by)) return nullptr;
    const auto v = g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_VELOCITY, by, int32_t(0));
    cut_push::Vec to{-v.x, -v.y, 0};
    if (!(cut_push::length(to) > 1)) { // stopped by it
        const auto c = g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, by, true);
        to = {c.x - body.x, c.y - body.y, 0};
    }
    to = cut_push::unit(to);
    return nearest_limb(ped, {body.x + to.x, body.y + to.y, body.z - .4f}, cut, hit, tune);
}

constexpr double kGrabGap = 1.5;      // a body bite this soon after a grapple is still part of it: one part per grab
constexpr float kGripReach = 1.6f;    // the skull bone to the part in the jaws (an alligator's snout is long)
constexpr float kGripSlack = .3f;     // how far that may change while the hold lasts
constexpr float kSwingSpeed = 1.f;    // m/s the jaws move at in a shake or roll; slower is just looking about
constexpr int kSwings = 3;            // changes of direction that make a shake
constexpr double kLetGo = .3;         // the part out of the jaws (or the game's grapple over) for this long: it let go
constexpr double kStill = .5;         // no grapple, and jaws on the part but not moving it for this long: it is done with it
constexpr double kHeldLong = 1.2;     // no grapple: jaws on one part this long, having dragged it for kPulled, are a grab
constexpr double kPulled = .4;
constexpr double kActing = 4.0;       // an attack move keeps a still hold going no longer than this
constexpr double kPlainHold = 2;       // in a grapple: jaws on one kind of limb this long had it, dragged or not
constexpr double kShortGrab = .8;     // a grapple shorter than this takes nothing by itself
constexpr float kDragSpeed = .5f;     // m/s the part itself moves at when the jaws move it, not just pass it
constexpr float kBigAnimal = .75f;    // m from skull to middle: from a cougar up, not a dog
constexpr double kLongestGrab = 20;   // whatever it looks like, a hold is over by then

// What is in an animal's jaws: the part nearest its skull. The head counts as nearest when it is about as near as the
// neck and shoulders around it.
const BonePart* gripped_part(const vise::NativeHandle& ped, const vise::Vec3& jaws, uint64_t cut, float& dist)
{
    const BonePart* best = nullptr;
    float best_d = kGripReach, best_real = 0;
    for (uint32_t ref : kNearest) {
        const BonePart* p = part_of(ref);
        vise::Vec3 at{};
        if (!p || (p->limb >= 0 && limb_gone(cut, p->limb)) || !bone_position(ped, ref, at)) continue;
        const float dx = at.x - jaws.x, dy = at.y - jaws.y, dz = at.z - jaws.z;
        const float real = std::sqrt(dx * dx + dy * dy + dz * dz), d = real - (p->limb == game::Head ? .2f : 0.f);
        if (real <= kGripReach && d < best_d) { best_d = d; best_real = real; best = p; }
    }
    dist = best_real;
    return best;
}

void note_animal(Tracked& t, const vise::NativeHandle& ped, const vise::NativeHandle& animal)
{
    if (t.grip.by.lo != animal.lo || t.grip.by.hi != animal.hi) {
        if (t.grip.owed) return; // another one has them in its jaws: that comes first
        t.grip = Grip{};
    }
    t.self = ped;
    t.bitten = g_time;
    t.grip.by = animal;
    t.grip.until = g_time + 20.0;
}

// The part of a limb, by its number (hands, forearms, upper arms, then feet, calves, thighs; left before right).
const BonePart* part_of_limb(int limb)
{
    for (uint32_t ref : kNearest) if (const BonePart* p = part_of(ref); p && p->limb == limb) return p;
    return nullptr;
}

// While the game's grapple lasts: how steadily each part keeps its distance to the moving jaws. What is in them stays put;
// a free leg swings about. (The bone the game reports for the bite is no help: it named the left calf with the right in the jaws.)
void watch_holds(Grip& g, const vise::NativeHandle& ped, const vise::Vec3& jaws, uint64_t cut, bool moving, double dt)
{
    int i = 0;
    for (uint32_t ref : kNearest) {
        if (i >= kHolds) break;
        Hold& h = g.holds[i++];
        const BonePart* p = part_of(ref);
        vise::Vec3 at{};
        if (!p || p->limb < 0 || limb_gone(cut, p->limb) || !bone_position(ped, ref, at)) { h.last = -1; continue; }
        const float dx = at.x - jaws.x, dy = at.y - jaws.y, dz = at.z - jaws.z, d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (moving && h.last >= 0) {
            // how much the distance changes (a roll leaves it alone), and how much it fails to move along (a swing sideways)
            const float ox = dx - h.off.x, oy = dy - h.off.y, oz = dz - h.off.z;
            h.slip += (std::fabs(d - h.last) + .5f * std::sqrt(ox * ox + oy * oy + oz * oz)) / float(dt);
            h.dist += d;
            ++h.n;
        }
        h.last = d;
        h.off = {dx, dy, dz};
    }
}
// The part the jaws held through a grapple; nullptr if they hardly moved. Upper arms and thighs are left out: they stay
// near the body, whichever side is held.
const BonePart* held_part(const Grip& g, float& score, float& next)
{
    const BonePart* best = nullptr;
    score = next = 1e9f;
    int i = 0;
    for (uint32_t ref : kNearest) {
        if (i >= kHolds) break;
        const Hold& h = g.holds[i++];
        const BonePart* p = part_of(ref);
        if (!p || p->limb < 0 || h.n < 6 || (p->limb != game::Head && (p->limb - game::LHand) % 3 == 2)) continue;
        const float each = (h.slip + .5f * h.dist) / float(h.n); // m/s it slides at, plus half of how far off it is in m
        if (h.dist / float(h.n) > kGripReach + .4f) continue;
        const bool same = best && best->limb != game::Head && p->limb != game::Head && (best->limb - game::LHand) / 3 == (p->limb - game::LHand) / 3;
        if (each < score) { if (!same) next = score; score = each; best = p; }
        else if (!same && each < next) next = each;
    }
    return best;
}

// What a finished grab takes off: what the jaws had. The bite the game reports only says how high up (a calf or the whole
// leg), never which side. A big animal, or one that has bitten them badly, never takes just a hand or foot, and takes a limb
// with a hold on the body. A small one takes no more than a hand, forearm, foot or calf.
const BonePart* grab_takes(const Tracked& t, const vise::NativeHandle& animal, const vise::Vec3& skull, const BonePart* had, const BonePart* bitten, const Tune& tune)
{
    const auto middle = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, animal, true);
    const float dx = skull.x - middle.x, dy = skull.y - middle.y, dz = skull.z - middle.z;
    const bool strong = std::sqrt(dx * dx + dy * dy + dz * dz) >= kBigAnimal || t.maul_share >= tune.need[TpThigh];
    if (!had || (had->limb < 0 && bitten && bitten->limb >= 0)) had = bitten;
    if (!had) return nullptr;
    if (had->limb < 0) return strong ? mauled_part(t.self, animal, t.cut, 1.f, tune) : nullptr;
    if (had->limb == game::Head) return nullptr; // animals leave the head on: the game does its own damage to the face
    const int group = (had->limb - game::LHand) / 3; // left arm, right arm, left leg, right leg
    int level = (had->limb - game::LHand) % 3;       // hand or foot, forearm or calf, all of it
    if (bitten && bitten->limb >= game::LHand && (bitten->limb - game::LHand) / 6 == group / 2) level = (std::max)(level, (bitten->limb - game::LHand) % 3);
    if (strong) level = (std::max)(level, 1);
    else level = (std::min)(level, 1);
    for (; level >= 0; --level)
        if (const int limb = game::LHand + group * 3 + level; !limb_gone(t.cut, limb)) return part_of_limb(limb);
    return nullptr;
}

// What an animal pulls off goes with its jaws: the way they were swinging it, else towards the animal.
cut_push::Push bite_push(const vise::NativeHandle& ped, const Grip& was, uint32_t bone)
{
    const Throw kind = cause_throw(TAnimal, -1);
    vise::Vec3 at{};
    cut_push::Vec way{};
    if (was.shook) way = {was.way.x, was.way.y, was.way.z};
    else if (was.by.valid() && bone_position(ped, bone, at) && g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, was.by)) {
        const auto from = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, was.by, true);
        way = {from.x - at.x, from.y - at.y, from.z - at.z};
    }
    return cut_push::make(way, was.shook ? kind.speed * 2 : kind.speed * .6f, kind.lift);
}
// When the animal lets go, one part comes off: what its bite was heavy enough for, else what a finished shake, roll or
// grapple takes (grab_takes). An animal killed or gone before that takes nothing.
void grip_tick()
{
    for (Tracked& t : g_peds) {
        Grip& g = t.grip;
        const bool lead = held_like_npcs(t);
        if (!t.id || (t.skip && !lead) || !g.by.valid() || g_time - g.sampled < .05) continue;
        const double dt = g_time - g.sampled;
        const bool first = g.sampled <= 0 || dt > .25;
        g.sampled = g_time;
        if (!g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, t.self)) { g = Grip{}; continue; }
        const bool busy = g.owed || g.grabbed > 0 || g.shook;
        if (g_time > g.until && !busy) { g = Grip{}; continue; }
        if (!g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, g.by) ||
            g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, g.by) <= 0) {
            const bool hurt = g.owed_hurt;
            if (g.owed && g_cfg.log) logf(VISE_LOG_INFO, "overkill: the animal is dead or gone before it let go -> %s stays on", g.owed->name);
            g = Grip{};
            if (hurt && !lead && g_cfg.fatal_cuts && g_cfg.dying && g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, t.self) > 0)
                start_bleeding(t.self, "badly hurt");
            continue;
        }
        // the game's own word for it, where the animal's grab is a grapple (safe on anyone who exists)
        // (someone already down may count only on the animal's side)
        const bool victim = g_inv.call<bool>(vise::natives::PED::GET_PED_IS_BEING_GRAPPLED, t.self);
        bool holder = false;
        if (!victim && g_inv.call<bool>(vise::natives::PED::GET_PED_IS_GRAPPLING, g.by)) {
            const auto who = g_inv.call<vise::NativeHandle>(vise::natives::PED::_GET_PED_GRAPPLER, g.by); // the other one of the two
            holder = who.lo == t.self.lo && who.hi == t.self.hi;
        }
        g.acting = g_inv.call<bool>(vise::natives::PED::IS_PED_PERFORMING_MELEE_ACTION, g.by, int32_t(-1), int32_t(0));
        if (g_cfg.log && g.traced < 40) {
            const int say = (victim ? 1 : 0) | (holder ? 2 : 0) | (g.acting ? 4 : 0) | (g.part ? (g.part->limb + 2) << 3 : 0);
            if (say != g.trace) {
                g.trace = say;
                ++g.traced;
                logf(VISE_LOG_INFO, "overkill: animal watch %.1f, person %u: grappled %d, grappling %d, attack move %d, at the %s", g_time, t.id & 0x1FFFF, victim, holder, g.acting, g.part ? g.part->name : "-");
            }
        }
        if (victim || holder) {
            if (g.grabbed <= 0) g.grabbed = g_time;
            g.seen = g_time;
        }
        // what the jaws do
        vise::Vec3 jaws{};
        const bool head = bone_position(g.by, joaat32("SKEL_Head"), jaws);
        if (head) {
            const vise::Vec3 v{float((jaws.x - g.jaws.x) / dt), float((jaws.y - g.jaws.y) / dt), float((jaws.z - g.jaws.z) / dt)};
            g.jaws = jaws;
            if (first) { g.swings = 0; g.way = {}; g.moved = g_time; } // not watched for a moment: judge from here
            bool held = false;
            float dragged = 0; // how fast the part moves
            if (g.part) {
                vise::Vec3 at{};
                if (bone_position(t.self, g.part->bone, at)) {
                    const float dx = at.x - jaws.x, dy = at.y - jaws.y, dz = at.z - jaws.z;
                    held = std::fabs(std::sqrt(dx * dx + dy * dy + dz * dz) - g.dist) <= kGripSlack;
                    const float mx = at.x - g.at.x, my = at.y - g.at.y, mz = at.z - g.at.z;
                    if (!first) dragged = std::sqrt(mx * mx + my * my + mz * mz) / float(dt);
                    g.at = at;
                }
            }
            if (g.grabbed > 0 ? g.seen == g_time : held) // only while the hold lasts, not as it moves off
                watch_holds(g, t.self, jaws, t.cut, !first && std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z) >= kSwingSpeed, dt);
            if (held) {
                g.loose = 0;
                const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
                if (!first && speed >= kSwingSpeed && dragged >= kDragSpeed) {
                    g.moved = g_time;
                    g.pulled += dt;
                    g.part_pulled += dt;
                    g.until = (std::max)(g.until, g_time + 10.0);
                    const float w = std::sqrt(g.way.x * g.way.x + g.way.y * g.way.y + g.way.z * g.way.z);
                    if (w <= 0) g.way = v;
                    else if ((v.x * g.way.x + v.y * g.way.y + v.z * g.way.z) < -.3f * speed * w) {
                        g.way = v; // swung back the other way (a shake), or half way round (a roll)
                        if (++g.swings >= kSwings && !g.shook) { g.shook = true; g.shaken = g.part; }
                    }
                }
            } else {
                g.swings = 0; // swings only count in a row, with the part following
                g.way = {};
                if (g.part && g.loose <= 0) g.loose = g_time;
            }
        } else if (!g.owed && g.grabbed <= 0) {
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: animal has no head bone to follow, its hold is not watched");
            g = Grip{};
            continue;
        }
        // has it let go?
        const double hold = g.grabbed > 0 ? g.grabbed : g.owed ? g.owed_at : g.since; // when this hold began
        bool over = false;
        const char* how = "let go";
        if (g.grabbed > 0) over = g_time - g.seen >= kLetGo;
        else if (g.part) {
            over = g.loose > 0 && g_time - g.loose >= kLetGo;
            if (over && !g.slipped && head && (g.owed || g.shook || g.pulled >= kPulled)) {
                // a limb flails about in the jaws, or they shift their hold: over only if nothing else is in them, or
                // what is does not move with them for a moment either
                float dist = 0;
                if (const BonePart* now = gripped_part(t.self, jaws, t.cut, dist)) {
                    g.part = now;
                    g.dist = dist;
                    g.since = g.moved = g_time;
                    g.part_pulled = 0;
                    g.loose = 0;
                    g.slipped = true;
                    bone_position(t.self, now->bone, g.at);
                    over = false;
                }
            } else if (g.slipped && g.moved > g.since) g.slipped = false; // it moves with them: still at it
            if (!over && g.loose <= 0 && g_time - (std::max)(g.moved, (std::max)(g.since, g.owed_at)) >= (g.acting && g_time - hold < kActing ? kActing : kStill)) { over = true; how = "went still"; }
        } else over = g.owed && g_time - g.owed_at >= kLetGo; // a snap: never held on
        // one long grab that goes from the leg to the head: the leg is paid for when the jaws really have something else
        const bool moved_on = !over && g.owed && !g.owed_guess && g.grabbed > 0 && g.part && g.part->limb >= 0 && limb_group(g.part->limb) != limb_group(g.owed->limb) &&
                              g.part_pulled >= kPulled;
        if (moved_on) { over = true; how = "moved on"; }
        if (!over && (g.part || g.owed || g.grabbed > 0) && g_time - hold >= kLongestGrab) { over = true; how = "held on too long"; }
        if (!over) {
            // take hold of what is in the jaws; during a grapple they can move on to another part
            if (head && (!g.part || (g.grabbed > 0 && g.loose > 0 && g_time - g.loose >= kLetGo))) {
                float dist = 0;
                if (const BonePart* now = gripped_part(t.self, jaws, t.cut, dist)) {
                    if (!g.part || g.part->limb < 0 || now->limb < 0 || limb_group(g.part->limb) != limb_group(now->limb)) {
                        // the grapple goes on to another part: the limb it really had until now is owed, whatever its bite did
                        const double from = (std::max)(g.phase_at, g.grabbed);
                        const double had_for = (g.loose > 0 ? g.loose : g_time) - from, dragged_for = g.pulled - g.phase_pulled;
                        if (g.part && g.part->limb >= 0 && g.grabbed > 0 && (!g.owed || g.owed_guess) &&
                            ((had_for >= kShortGrab && dragged_for >= kPulled) || had_for >= kPlainHold)) {
                            float score = 0, next = 0;
                            const BonePart* had = held_part(g, score, next);
                            if (!had || next < score * 1.15f || limb_group(had->limb) != limb_group(g.part->limb)) had = g.part;
                            if (const BonePart* takes = grab_takes(t, g.by, jaws, had, g.bitten, effective(TAnimal, -1))) {
                                g.owed = takes;
                                g.owed_at = g_time;
                                g.owed_guess = false;
                                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: jaws went from the %s to the %s after %.1fs (dragged %.1fs) -> %s, once they have it", g.part->name, now->name, had_for, dragged_for, takes->name);
                            }
                        }
                        g.phase_at = g_time;
                        g.phase_pulled = g.pulled;
                        for (Hold& h : g.holds) h = Hold{}; // what is held from here on is measured by itself
                    }
                    g.part = now;
                    g.dist = dist;
                    g.since = g.moved = g_time;
                    g.part_pulled = 0;
                    g.loose = 0;
                    bone_position(t.self, now->bone, g.at);
                }
            }
            continue;
        }
        const Grip was = g;
        g = Grip{}; // the next grab starts afresh
        g.by = was.by;
        g.sampled = was.sampled;
        g.jaws = was.jaws;
        g.until = (std::max)(was.until, g_time + 10.0);
        g.traced = was.traced;
        g.trace = was.trace;
        const bool dragged_off = was.grabbed <= 0 && g_time - hold >= kHeldLong && was.pulled >= kPulled;
        const bool grapple = was.grabbed > 0 && was.seen - was.grabbed >= kShortGrab;
        if (!was.owed && !was.shook && !grapple && !dragged_off) { // it only stood near them, or its grab is yet to start
            g.until = was.until;
            if (g_time - was.bitten_at < 2.0) { g.bitten = was.bitten; g.bitten_at = was.bitten_at; }
            continue;
        }
        const Tune& tune = effective(TAnimal, -1);
        // what the jaws had through a grapple or a shake; else what the bite was heavy enough for
        const BonePart* off = nullptr;
        const BonePart* had = nullptr;
        float score = 0, next = 0;
        if (grapple || was.shook || dragged_off) had = held_part(was, score, next);
        const bool measured = had != nullptr;
        if (had && next < score * 1.15f && was.part && was.part->limb >= 0) had = was.part; // too close to call: what is nearest the jaws
        if (!had) had = was.shaken ? was.shaken : was.part;
        if (was.shook || grapple || dragged_off) off = grab_takes(t, was.by, jaws, had, was.bitten, tune);
        if (moved_on && off && limb_group(off->limb) != limb_group(was.owed->limb)) off = nullptr; // that one is still held
        // (held by the head, which stays on: no other limb goes in its place, only one that was really bitten or held)
        const bool by_head = (was.shook || grapple || dragged_off) && had && had->limb == game::Head;
        if (!off && was.owed && !(by_head && was.owed_guess) && !limb_gone(t.cut, was.owed->limb)) off = was.owed;
        // the bite had earned another limb than the one held in the end: both go
        const BonePart* also = off && was.owed && !was.owed_guess && limb_group(off->limb) != limb_group(was.owed->limb) && !limb_gone(t.cut, was.owed->limb) ? was.owed : nullptr;
        const bool alive = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, t.self) > 0;
        int result = 0;
        if (off && tune.cut && g_time >= t.hold_until && g_time >= (lead ? g_load_until : g_settle_until) && (lead || !spared(t.self)) &&
            (was.owed || g_time >= t.next_maul)) {
            const uint64_t limbs = (1ull << off->limb) | (also ? 1ull << also->limb : 0);
            const cut_push::Push push = bite_push(t.self, was, off->bone);
            if (lead) result = player_gore::submit(t.self, t.id == g_player_id, t.id, g_player_id, limbs, push, false);
            else result = game::submit(t.id, g_player_id, limbs, push);
            if (lead) t.next_maul = g_time + (grapple ? kGrabGap : kMaulGap);
            else if (result == 1) {
                t.cut |= limbs;
                t.next_maul = g_time + (grapple ? kGrabGap : kMaulGap);
                ++g_bursts;
                queue_aftermath(t.self, limbs, false, alive);
            }
        }
        // a heavy bite to the body is as bad as it was, whatever came off
        if (was.owed_hurt && alive && !lead && g_cfg.fatal_cuts && g_cfg.dying && !spared(t.self)) start_bleeding(t.self, "badly hurt");
        if (g_cfg.log)
            logf(VISE_LOG_INFO, "overkill: animal %s after %.1fs (%s%s, had the %s, bit the %s) -> %s%s", how,
                 g_time - (was.grabbed > 0 ? was.grabbed : was.owed ? was.owed_at : was.since),
                 was.grabbed > 0 ? "the game's grapple" : "by its jaws", was.shook ? ", shook them" : "", had ? had->name : "bite only", was.bitten ? was.bitten->name : "body",
                 off ? off->name : "nothing", !off ? "" : result == 1 ? also ? " comes off, and what the bite had earned" : " comes off" : result == 2 ? " comes off in a moment" : " stays on");
        if (g_cfg.log && measured) logf(VISE_LOG_INFO, "overkill: hold measured: %s %.2f, next limb %.2f (lower is steadier)", had->name, score, next < 1e8f ? next : -1.f);
    }
}

// Animals leave someone alone who is down and alive after losing a limb. A grab in progress is finished first.
constexpr float kLeaveRange = 40.f;
double g_leave_next = 0;
void leave_downed_tick()
{
    if (g_time < g_leave_next && g_leave_next - g_time < 1) return;
    g_leave_next = g_time + .25;
    const auto player = vise::game::Player::local(g_inv).ped_handle();
    for (Tracked& d : g_peds) {
        if (!d.id || d.animal || !d.cut || !is_bleeding(d.self)) continue;
        if (!g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, d.self) ||
            g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, d.self) <= 0 ||
            g_inv.call<bool>(vise::natives::PED::GET_PED_IS_BEING_GRAPPLED, d.self)) continue;
        const auto at = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, d.self, true);
        for (Tracked& a : g_peds) {
            if (!a.id || !a.animal || (a.self.lo == player.lo && a.self.hi == player.hi)) continue;
            if (!g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, a.self)) continue;
            const auto p = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, a.self, true);
            const float x = p.x - at.x, y = p.y - at.y, z = p.z - at.z;
            if (x * x + y * y + z * z > kLeaveRange * kLeaveRange) continue;
            const bool biter = d.grip.by.lo == a.self.lo && d.grip.by.hi == a.self.hi;
            if (biter && (d.grip.owed || d.grip.grabbed > 0 || d.grip.shook)) continue; // still has hold of them
            g_inv.invoke_void(vise::natives::PED::_REMOVE_TARGET, a.self, d.self);
            const bool fighting = g_inv.call<bool>(vise::natives::PED::IS_PED_IN_COMBAT, a.self, d.self);
            if (!(fighting || (biter && g_time - d.bitten < 1.0)) || g_time - a.called_off < 1.0) continue;
            a.called_off = g_time;
            g_inv.invoke_void(vise::natives::TASK::CLEAR_PED_TASKS, a.self, false, false);
            if (g_cfg.log && !d.left_alone) logf(VISE_LOG_INFO, "overkill: an animal leaves someone who lost a limb alone (in combat %d)", fighting ? 1 : 0);
            d.left_alone = true;
        }
    }
}

#include "vehicle_impacts.hpp"

// Where the game weighs a hit against someone's health (see mortal_hits.hpp).
namespace mortal_hook {
using namespace mortal;
constexpr uintptr_t site = 0x026D3470; // vmovss xmm9,[rsp+4Ch] | the first two bytes of the next one
constexpr uint8_t orig[8] = {0xC5, 0x7A, 0x10, 0x4C, 0x24, 0x4C, 0xC4, 0x41};
constexpr uintptr_t bone_name_rva = 0x00302820; // (u32* out, bone) -> the hash GET_PED_LAST_DAMAGE_BONE reports
native_gore::Site g_site;
uint8_t* g_stub = nullptr;
std::atomic<uintptr_t> g_storage{0};
std::atomic<uint32_t> g_stride{0};
std::atomic<int> g_inside{0};

// Kills at once: the head, the upper chest with the heart (a blast is always reported there, wherever it was: not that one),
// and anything without a body part, such as a fall or a fire.
bool vital(uint32_t bone, uint32_t weapon)
{
    if (!bone) return true;
    if (const BonePart* p = part_of(bone); p && p->limb == game::Head) return true;
    if (bone != joaat32("SKEL_Spine3")) return false;
    const int type = weapon ? weapon_type(weapon) : int(TOther);
    return type != TLauncher && type != TThrown && type != TExplosion;
}
float on_hit(uintptr_t ped, uintptr_t result, float health, float damage, uintptr_t hit)
{
    if (!kills(health, damage)) return damage;
    float counts = damage;
    ++g_inside;
    __try {
        const uintptr_t storage = g_storage;
        const uint32_t stride = g_stride;
        const uint64_t slot = storage && stride && ped >= storage ? (ped - storage) / stride : kSlots;
        if (slot < kSlots && slots[slot].may) {
            uint32_t bone = 0;
            const uint64_t handle = *reinterpret_cast<const uint64_t*>(result + 0x48);
            const uint32_t weapon = *reinterpret_cast<const uint32_t*>(hit + 0x7C);
            reinterpret_cast<void (*)(uint32_t*, uint64_t)>(g_base + bone_name_rva)(&bone, handle);
            counts = weigh(slots[slot], GetTickCount(), vital(bone, weapon), health, damage, bone, weapon);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        counts = damage;
    }
    --g_inside;
    return counts;
}
void enable()
{
    game::Pool pool{};
    if (!game::read_pool(pool)) return;
    g_stride = pool.stride;
    g_storage = pool.storage;
    static bool tried = false;
    if (g_site.on || tried) return;
    const uintptr_t at = g_base + site;
    if (!g_stub) g_stub = static_cast<uint8_t*>(native_gore::alloc_near(at, 128));
    if (!g_stub) { tried = true; logf(VISE_LOG_WARN, "overkill: bleeding out from killing hits: no memory near the game"); return; }
    uint8_t code[kStubSize];
    build(code, reinterpret_cast<uint64_t>(&on_hit), at + 6);
    std::memcpy(g_stub, code, sizeof code);
    FlushInstructionCache(GetCurrentProcess(), g_stub, sizeof code);
    uint64_t v; std::memcpy(&v, orig, 8);
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<intptr_t>(g_stub) - static_cast<intptr_t>(at + 5));
    reinterpret_cast<uint8_t*>(&v)[0] = 0xE9;
    std::memcpy(reinterpret_cast<uint8_t*>(&v) + 1, &rel, 4);
    reinterpret_cast<uint8_t*>(&v)[5] = 0x90;
    logf(VISE_LOG_INFO, "overkill: bleeding out from killing hits: %s", native_gore::apply(g_site, site, orig, v));
    tried = !g_site.on;
}
void disable()
{
    if (!g_site.on) return;
    for (Slot& s : slots) s.may = 0;
    native_gore::undo(g_site);
    Sleep(1); // whoever was on the way in
    for (int i = 0; i < 100 && g_inside; ++i) Sleep(1);
}
} // namespace mortal_hook
#include "wounds.hpp"

// Whether a damager is you, or the vehicle you are in.
bool players(const vise::NativeHandle& by, const vise::NativeHandle& player)
{
    if (!by.valid() || !player.valid()) return false;
    if (by.lo == player.lo && by.hi == player.hi) return true;
    if (!g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_A_VEHICLE, by)) return false;
    const auto car = g_inv.call<vise::NativeHandle>(vise::natives::PED::GET_VEHICLE_PED_IS_USING, player, false);
    return car.lo == by.lo && car.hi == by.hi;
}

cut_push::Vec flat3(const vise::Vec3& v) { return {v.x, v.y, v.z}; }
// The way an attack was going and its force, as a push on the limb it took. `slot`: the victim's, for its own motion.
// Where the explosion near this point went off.
bool find_blast(const cut_push::Vec& at, cut_push::Vec& centre)
{
    const float reach = g_cfg.explosion_radius + 2.f;
    auto inside = [&](cut_push::Vec p, float r) {
        return vise::game::Fire(g_inv).is_explosion_in_sphere(vise::game::ExplosionTag::DontCare, vise::Vec3{p.x, p.y, p.z}, r);
    };
    auto gap_to = [&](cut_push::Vec p) {
        float in = 0, out = reach;
        if (!inside(p, out)) return -1.f;
        for (int n = 0; n < 9; ++n) { const float mid = (in + out) * .5f; (inside(p, mid) ? out : in) = mid; }
        return (in + out) * .5f;
    };
    return cut_push::blast_centre(at, gap_to, centre);
}
cut_push::Push push_for(const vise::NativeHandle& ped, const Source& src, const vise::Vec3& body, const BonePart* part, uint32_t slot,
                        bool blast, bool whole, float force)
{
    vise::Vec3 bone = body;
    if (part && !whole) bone_position(ped, part->bone, bone);
    const cut_push::Vec at = flat3(bone);
    const cut_push::Vec outward = cut_push::minus(at, flat3(body)); // when the way it came is not known: away from the body
    const Throw kind = cause_throw(src.type, src.weapon);
    const bool there = src.by.valid() && g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, src.by);
    cut_push::Vec way = outward;
    float speed = cut_push::speed(kind.speed, force);
    if (blast) {
        // away from where it went off
        cut_push::Vec centre{};
        if (find_blast(at, centre)) way = cut_push::minus(at, centre);
        if (whole) way.z = (std::max)(way.z, cut_push::length(way)); // right on top of it: up as well
    } else if (src.type == TVehicle || src.type == TCrash || src.type == TWorld) {
        // along with the car that hit them, or on the way they were going themselves
        cut_push::Vec moving = flat3(vehicle_impacts::motion_before(slot));
        if (src.type == TVehicle && there) moving = flat3(g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_VELOCITY, src.by, int32_t(0)));
        if (cut_push::length(moving) > 1.f) { way = moving; speed = cut_push::from_motion(cut_push::length(moving)); }
        else speed = (std::min)(speed, cut_push::speed(kind.speed, 0));
    } else if (there) {
        // the shot's or the blow's line: from whoever did it to the part it hit
        way = cut_push::minus(at, flat3(g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, src.by, true)));
    }
    return cut_push::make(way, speed * (.9f + .2f * g_rng.next()), kind.lift);
}

// The game reports every blast on the chest, wherever it went off. What one takes: the arms and legs nearest to it, up to three,
// more of them and more of each the heavier it hit. The head goes only with the whole body.
constexpr float kBurstHit = .75f; // share of health: from here a direct hit takes everything
struct Blown { uint64_t limbs = 0; int count = 0; const BonePart* first = nullptr; };
Blown blown_off(const vise::NativeHandle& ped, const vise::Vec3& body, uint64_t cut, float hit, const Tune& tune)
{
    cut_push::Vec centre{};
    const bool found = find_blast(flat3(body), centre);
    struct Limb { int hand_or_foot; float gap; } order[4];
    for (int i = 0; i < 4; ++i) {
        order[i] = {game::LHand + i * 3, g_rng.next()}; // not known where: any of them
        const BonePart* middle = part_of_limb(order[i].hand_or_foot + 1);
        vise::Vec3 at{};
        if (found && middle && bone_position(ped, middle->bone, at)) order[i].gap = cut_push::length(cut_push::minus(flat3(at), centre));
    }
    std::sort(order, order + 4, [](const Limb& a, const Limb& b) { return a.gap < b.gap; });
    Blown b;
    const int most = hit < .35f ? 1 : hit < .6f ? 2 : 3;
    for (const Limb& l : order) {
        if (b.count >= most) break;
        const float force = hit * (1.f - .25f * float(b.count)) * (.8f + .4f * g_rng.next());
        int limb = -1;
        for (int level = force >= .6f ? 2 : force >= .3f ? 1 : 0; level >= 0 && limb < 0; --level)
            if (const int n = l.hand_or_foot + level; !limb_gone(cut, n) && hit >= tune.need[part_kind(n)]) limb = n;
        if (limb < 0) continue;
        b.limbs |= 1ull << limb;
        if (!b.count++) b.first = part_of_limb(limb);
    }
    return b;
}

void scan()
{
    game::Pool pool{};
    if (!game::read_pool(pool)) return;
    if (g_peds.size() < pool.capacity) g_peds.resize(pool.capacity);
    owned_tick();

    const auto player = vise::game::Player::local(g_inv).ped_handle();
    // Spawning, loading and reloading after a death set peds' health directly (150 down to 100, all at once):
    // health drops then are not damage. Hold off until a few seconds after the screen is back and you are alive.
    if (g_inv.call<bool>(vise::natives::DLC::GET_IS_LOADING_SCREEN_ACTIVE) ||
        g_inv.call<bool>(vise::natives::CAMERA::IS_SCREEN_FADED_OUT) || player_gore::working())
        g_load_until = g_settle_until = g_time + 3.0;
    // (bleeding out from a lost limb is not dead yet: the fight goes on around you)
    else if (player.valid() && (player_gore::mode() && is_bleeding(player)
                 ? g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, player) <= 0
                 : g_inv.call<bool>(vise::natives::PED::IS_PED_DEAD_OR_DYING, player, true)))
        g_settle_until = g_time + 3.0;
    const bool settling = g_time < g_settle_until, loading = g_time < g_load_until;
    // Your companion is the protagonist you are not playing; group membership is not a protection test.
    vise::NativeHandle partner{};
    partner = vise::game::Protagonist(g_inv).get_partner_ped();
    g_you = player;
    g_ally_ped = partner;
    for (uint32_t i = 0; i < pool.capacity; ++i) {
        uint32_t id = 0;
        Tracked& t = g_peds[i];
        if (!game::pool_id(pool, i, id)) { t.id = 0; mortal::forbid(i); continue; }
        void* ent = reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride));
        vise::NativeHandle h{};
        if (t.id != id) { // new ped in this slot
            mortal::forget(i);
            owned_forget(t.self);
            t = Tracked{};
            t.id = id;
            t.seen_at = g_time;
            if (!game::to_handle(ent, h)) { t.skip = true; continue; }
            const bool is_player = player.valid() && h.lo == player.lo && h.hi == player.hi;
            if (is_player) g_player_id = id;
            t.animal = !is_player && !g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, h);
            t.skip = is_player || t.animal;
            t.max_health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, h);
            t.health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
            t.self = h;
            if (t.health <= 0) t.dead_at = g_time;
            continue;
        }
        if (t.skip && (t.animal || !player_gore::mode())) { mortal::forbid(i); continue; }
        if (!game::to_handle(ent, h)) continue;
        const bool you = player.valid() && h.lo == player.lo && h.hi == player.hi;
        if (you) { g_player_id = id; t.skip = true; }
        if (!you && player_gore::spare(h)) { mortal::forbid(i); continue; } // your hidden copy
        const bool lead = protagonist(h); // you or your companion, with player gore on
        if (t.skip && !lead) { mortal::forbid(i); continue; }

        int32_t now = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
        // who owns them and whether they turned against you (every .25 s), the dead too: what was seen stays with the body
        if (!lead) owned_watch(h, player);
        if (g_time >= t.next_may) { // who bleeds out instead of dying on the spot (not in a car, where nobody can go down)
            t.next_may = g_time + .25;
            const bool may = g_cfg.fatal_cuts && now > 0 && !loading && !vehicle_impacts::seated(h) &&
                             (lead ? player_gore::mode() == player_gore::LikeNpcs : !spared(h, partner, player, false, "bleed-out decision"));
            mortal::allow(i, may, is_bleeding(h), GetTickCount());
        }
        const bool mortal_blow = mortal::take(i) && now > 0; // would have killed them, and will
        if (mortal_blow) {
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: a killing hit outside head and heart (bone 0x%08X, weapon 0x%08X, %d health before)",
                                i < mortal::kSlots ? mortal::slots[i].bone.load() : 0, i < mortal::kSlots ? mortal::slots[i].weapon.load() : 0, t.health);
            start_bleeding(h, "mortally hit");
        }
        if (lead) {
            if (now == 1 && !is_bleeding(h)) now = 0; // the game holds a beaten protagonist at 1
            const bool gap = g_time - t.watched > .5;
            t.watched = g_time;
            t.self = h;
            if (gap || player_gore::working()) { t.health = now; continue; } // not looked at for a while: judge from here
        }
        const bool killing = now <= 0 || mortal_blow;
        int32_t drop = mortal_blow ? (std::max)(t.health, 1) : t.health - now; // all they had left, as any other killing hit
        if (t.health > 0 && now <= 0) {
            uint32_t kb = 0;
            const BonePart* kp = hit_part(h, kb);
            if (!lead) slowmo::on_kill(h, player, is_bleeding(h), (t.cut & 1) || (kp && kp->limb == 0),
                                       g_time - t.by_player < 1.0); // a fatal cut kills a tick after the hit, whose record is cleared by then
            if (i < mortal::kSlots && mortal::slots[i].judged.exchange(0) && g_cfg.log)
                logf(VISE_LOG_INFO, "overkill: killed outright (bone 0x%08X, weapon 0x%08X)", mortal::slots[i].bone.load(), mortal::slots[i].weapon.load());
            t.dead_at = g_time;
            t.corpse_ready = false;
        }
        if (now > 0) t.dead_at = 0;
        t.max_health = follow_max_health(t.max_health, t.health, now,
                                         [&] { return g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, h); });
        t.health = now;
        if ((t.cut & game::burst_mask) == game::burst_mask) continue; // nothing left to take
        const bool last_blow = lead && player_gore::mode() == player_gore::OnDeath; // only the hit that kills counts, and in full
        // a copy only once it is getting serious: a tap or a scratch is none (a cut asks for one by itself)
        if (you && now > 0 && drop > 0 && t.max_health > 0 && (now * 2 <= t.max_health || drop * 4 >= t.max_health)) player_gore::hurt(h);
        if (last_blow && now > 0) continue;

        // A corpse loses no health, so a hit on it shows only as damage from a ped or a vehicle: it is cut by the same
        // tuning, counting the share of health that weapon takes off the living.
        bool corpse = false;
        if (drop <= 0) {
            if (now > 0 || t.dead_at <= 0 || g_time - t.dead_at < .5) continue;
            if (!t.corpse_ready) { // forget what killed them: only later hits count (a mission's own records stay)
                if (!lead && is_mission_character(h, player)) t.kept_records = true;
                else g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
                t.corpse_ready = true;
                continue;
            }
            if (g_time < t.owned_wait) continue;
            if (!g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED, h) &&
                !g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE, h))
                continue;
            corpse = true;
        }
        // (a killing hit is never too small: it could only take the health that was left)
        auto shot_lead = [&] {
            if (!lead || drop < kSmallestLead * t.max_health || !g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED, h)) return false;
            const auto by = g_inv.call<vise::NativeHandle>(vise::natives::ENTITY::_GET_ENTITY_MOST_RECENT_DAMAGER, h);
            return by.valid() && g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, by) &&
                   g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_A_PED, by) && g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, by);
        };
        if (!corpse && drop < kSmallestHit * t.max_health && !shot_lead() &&
            !(killing && g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED, h))) {
            // (a nip still means an animal has hold of them)
            const auto who = g_inv.call<vise::NativeHandle>(vise::natives::ENTITY::_GET_ENTITY_MOST_RECENT_DAMAGER, h);
            if (who.valid() && g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, who) &&
                g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_A_PED, who) && !g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, who))
                note_animal(t, h, who);
            if (who.valid() && now > 0) wounded(h, now);
            // too small to matter: forget who did it, so an old hit can't vouch for a later health change (but a
            // mission's ped keeps its records: its script may read them)
            if (!lead && is_mission_character(h, player)) t.kept_records = true;
            else g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
            continue;
        }
        if (g_time < t.hold_until) continue; // a bite cut it just now: not cut twice
        if ((lead ? loading : settling) || g_time - t.seen_at < 3.0) continue; // just spawned or reloaded: health being set, not damage
        if (!lead && spared(h, partner, player)) {
            if (g_spared_by_mission) { // its records stay: the mission's script may read them
                t.kept_records = true;
                if (corpse) t.owned_wait = g_time + .25; // still damaged by someone: looked at again in a moment, quietly
                else log_owned("hit", h, true, drop, t.max_health);
                continue;
            }
            if (g_cfg.log && !corpse) logf(VISE_LOG_INFO, "overkill: %d of %d health off your partner, a companion or a story character -> spared", drop, t.max_health);
            g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
            continue;
        }
        if (!lead && drop_kept_records(t.kept_records, h, player)) continue; // old records from while a mission had them
        if (!lead) log_owned(corpse ? "hit on a body" : "hit", h, false, drop, t.max_health); // a script's ped, not spared

        // find out what did it, and with what
        const auto at = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, h, true);
        const bool blast = vise::game::Fire(g_inv).is_explosion_in_sphere(vise::game::ExplosionTag::DontCare, at, g_cfg.explosion_radius);
        const bool by_vehicle = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE, h);
        const bool by_ped = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED, h);
        const bool by_object = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_OBJECT, h);
        const bool occupant = vehicle_impacts::seated(h);
        Source src = hit_source(h, at, blast, by_vehicle, killing && !corpse, occupant);
        if (src.type == TAnimal) note_animal(t, h, src.by);
        const auto contact = vehicle_impacts::event_for(i);
        const bool physical_contact = contact != vehicle_impacts::Event::None && !blast &&
                                      (src.type == TOther || src.type == TVehicle || src.type == TCrash);
        if (physical_contact) {
            src.type = contact == vehicle_impacts::Event::Occupant ? TCrash :
                       contact == vehicle_impacts::Event::VehicleStrike || by_vehicle || src.type == TVehicle ? TVehicle : TWorld;
            src.weapon = -1; src.hash = 0; src.dist = 0;
            vehicle_impacts::consume(i);
        } else if (src.type == TOther && by_object && !blast) { src.type = occupant ? TCrash : TWorld; src.weapon = -1; }
        g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
        if (corpse) {
            const float share = src.type == TAnimal ? (std::max)(corpse_share(src), t.maul_share) : corpse_share(src);
            drop = int32_t(share * float(t.max_health) + .5f);
        } else if (src.type == TAnimal) t.maul_share = (std::max)(t.maul_share, float(drop) / float(t.max_health));
        else if (!lead && src.hash && (by_ped || by_vehicle)) { // (hits on you are weakened: nothing to learn from)
            // a killing hit takes only the health that was left: it never lowers what the weapon is known to do
            const float took = float(drop) / float(t.max_health);
            g_share[src.hash] = !killing ? took : (std::max)(took, corpse_share(src));
        }
        if (!blast && !by_vehicle && !by_ped && !by_object && contact == vehicle_impacts::Event::None) {
            // health set by a script, or a short fall: nothing hit them
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %d of %d health gone with nothing hitting them -> ignored", drop, t.max_health);
            continue;
        }
        if (!corpse && now > 0) wounded(h, now);
        if (!corpse && players(src.by, player)) t.by_player = g_time;
        // the kill cam goes with the shot, not with the end of the bleeding
        if (mortal_blow && !lead && t.by_player == g_time) slowmo::on_kill(h, player, false, false, true);

        // What comes off, by the tuning of the weapon (or its type) that did it:
        //  - an explosion right on top of the body, heavy enough for the torso: everything
        //  - a hit on a limb or the head that clears that part's threshold: only that part
        //  - a car strike on the body that clears a limb's threshold: the limb nearest to the bumper
        //  - a torso hit that clears the torso's threshold: nothing comes off, they go down to bleed out
        // Range falloff scales how much of the hit counts first.
        uint32_t raw_bone = 0;
        // A supplemental world/cabin impact has no verified limb hit: do not reuse an old bullet's bone.
        const BonePart* part = physical_contact && !vehicle_impacts::vehicle_bone(i) ? nullptr : hit_part(h, raw_bone);
        if (src.type == TAnimal && !t.grip.bitten && part && part->limb >= 0) { t.grip.bitten = part; t.grip.bitten_at = g_time; }
        // (the face and such have bones of their own, known as the head only here)
        if (mortal_blow && part && part->limb == game::Head) kill_now(h);
        const int tp = part && part->limb >= 0 ? part_kind(part->limb) : TpTorso;
        const Tune& tune = effective_on(lead, src.type, src.weapon);
        const bool can_cut = g_cfg.enabled && tune.cut;
        const float strength = tune.strength(src.dist);
        const bool explosive = src.type == TExplosion || src.type == TLauncher || src.type == TThrown;
        float counted = float(drop) / float(t.max_health);
        // a weapon's killing hit counts at least as much as the same hit on a corpse, however little health was left
        if (killing && !corpse && by_ped && src.hash && src.type != TOther && !explosive && !physical_contact)
            counted = (std::max)(counted, corpse_share(src));
        // You take less from the same bullet than anyone else: it counts as it would on them. The bullet that kills you takes
        // what it hit, as a guard's or a gangster's heavy hit would (the game never gives you those).
        const bool bullet = lead && !corpse && by_ped && !blast && !physical_contact && src.type <= TMg;
        if (bullet) counted = (std::max)(counted, bullet_share(src));
        const float hit = (last_blow && !corpse) || (bullet && killing) ? 1.f : counted * strength; // share of max health that counts
        const bool direct_blast = blast && explosive &&
            vise::game::Fire(g_inv).is_explosion_in_sphere(vise::game::ExplosionTag::DontCare, at, g_cfg.burst_radius);
        uint64_t limbs = 0;
        const char* what = "nothing";
        Blown blown;
        char blown_name[48];
        if (can_cut && direct_blast && hit >= (std::max)(tune.need[TpTorso], kBurstHit)) {
            limbs = game::burst_mask;
            what = "whole body (direct blast)";
        } else if (blast && explosive) {
            if (can_cut && g_time >= t.next_blast) blown = blown_off(h, at, t.cut, hit, tune);
            if (blown.count) {
                t.next_blast = g_time + 1;
                limbs = blown.limbs;
                std::snprintf(blown_name, sizeof blown_name, blown.count > 1 ? "%s and %d more" : "%s", blown.first ? blown.first->name : "limb", blown.count - 1);
                what = blown_name;
            }
        } else if (can_cut && part && part->limb >= 0 && hit >= tune.need[tp] && !(src.type == TAnimal && part->limb == game::Head)) {
            limbs = 1ull << part->limb;
            what = part->name;
        }
        const bool torso_hurt = tp == TpTorso && hit >= tune.need[TpTorso];
        bool mauled = false;
        const BonePart* maul = nullptr;
        if (src.type == TAnimal && can_cut && g_time >= t.next_maul &&
            (torso_hurt || (part && part->limb >= 0 && limb_gone(t.cut, part->limb)))) {
            if (const BonePart* m = mauled_part(h, src.by, t.cut, hit, tune)) {
                limbs = 1ull << m->limb;
                what = m->name;
                mauled = true;
                maul = m;
            }
        }
        const BonePart* struck = nullptr;
        if (src.type == TVehicle && can_cut && !limbs && tp == TpTorso && g_time >= t.next_strike)
            if ((struck = struck_part(h, at, src.by, t.cut, hit, tune)) != nullptr) {
                limbs = 1ull << struck->limb;
                what = struck->name;
                t.next_strike = g_time + kStrikeGap;
            }
        const bool whole = limbs == game::burst_mask;
        const uint64_t wanted = limbs;
        limbs &= ~t.cut; // what is already gone cannot come off again
        const bool kept = limbs && tune.chance < 1.f && g_rng.next() >= tune.chance; // heavy enough, but not this time
        if (kept) limbs = 0;
        char by[96];
        if (src.weapon >= 0) std::snprintf(by, sizeof by, "%s (%s, %.0f m%s)", kWeapons[src.weapon].name, kTypeNames[src.type], src.dist, corpse ? ", corpse" : "");
        else std::snprintf(by, sizeof by, "%s (%.0f m%s)", kTypeNames[src.type], src.dist, corpse ? ", corpse" : "");
        if (!limbs) {
            const bool hurt = torso_hurt;
            if (g_cfg.log) {
                const float need = tune.need[tp];
                char needs[24];
                if (need >= kNever || (!can_cut && tp != TpTorso)) std::snprintf(needs, sizeof needs, "never");
                else std::snprintf(needs, sizeof needs, "%.0f%%", need * 100.f);
                logf(VISE_LOG_INFO, "overkill: %s took %d of %d health on the %s (%.0f%% counted at %.0f%% strength, needs %s) -> %s",
                     by, drop, t.max_health, part ? part->name : "unknown part", hit * 100.f, strength * 100.f, needs,
                     kept ? "stays on this time (sever chance)" : wanted ? "already gone" : hurt ? "badly hurt" : "left intact");
            }
            // badly hurt in the body: down into the dying state
            if (hurt && now > 0 && !lead && g_cfg.fatal_cuts && g_cfg.dying) start_bleeding(h, "badly hurt");
            continue;
        }

        // an animal still has it in its jaws: it comes off when it lets go (grip_tick)
        if (src.type == TAnimal && src.by.valid() && !last_blow) {
            const BonePart* taken = mauled ? maul : part;
            if (!t.grip.owed) {
                t.grip.owed = taken;
                t.grip.owed_at = g_time;
                t.grip.owed_guess = mauled;
                t.grip.owed_hurt = mauled && torso_hurt;
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %s took %d of %d health (%.0f%% counted, bone 0x%08X) -> %s, once it lets go",
                                    by, drop, t.max_health, hit * 100.f, raw_bone, what);
            }
            continue;
        }

        // which way it goes and how hard: by what did it, the way that came, and its force
        const cut_push::Push push = push_for(h, src, at, blown.first ? blown.first : struck ? struck : part, i, blast && explosive, whole, last_blow ? 1.f : counted * strength);
        const int result = lead ? player_gore::submit(h, you, id, g_player_id, limbs, push, whole) : game::submit(id, g_player_id, limbs, push);
        if (result == 1 && !lead) {
            t.cut |= limbs;
            ++g_bursts;
            queue_aftermath(h, limbs, whole, now > 0);
            if ((blown.count || struck) && torso_hurt && now > 0 && g_cfg.fatal_cuts && g_cfg.dying) start_bleeding(h, "badly hurt"); // the body took it as well
        }
        if (g_cfg.log)
            logf(result >= 0 ? VISE_LOG_INFO : VISE_LOG_WARN, "overkill: %s took %d of %d health (%.0f%% counted, bone 0x%08X) -> %s %s (push %.1f %.1f %.1f): %s",
                 by, drop, t.max_health, hit * 100.f, raw_bone, what, whole ? "burst" : cut_push::drops(push) ? "drops" : "thrown", push.v.x, push.v.y, push.v.z,
                 result == 1 ? "accepted" : result == 2 ? "once the copy is made" : result == 0 ? "rejected" : result == -1 ? "unavailable" : result == -3 ? "left whole: no spare body" : "faulted (disabled)");
    }
}

// ------------------------------------------------------------------ bodies

// How long bodies stay and how many lie around at once. With a time set, Overkill takes each new body over (as a
// mission entity) so the game no longer clears it, and clears it itself: when its time is up, or the oldest first
// once there are too many. Bodies a mission or story script owns, and spared people, are left to the game.
namespace bodies {
constexpr int kBodySafety = 40;     // with a time set and no limit, Overkill still keeps no more than this
constexpr double kFade = 1.5;       // seconds a body takes to fade out in view
constexpr double kInterval = .5;    // how often bodies are checked
constexpr int kLow = 60;            // places left (places.hpp) below which the oldest bodies make room and no more are kept
constexpr int kVeryLow = 20;        // ... at once, without fading
struct Body {
    uint32_t id = 0;        // pool id incl. generation; 0 = no body here
    double died_at = 0;
    double fade_at = 0;     // 0: not going
    bool owned = false;     // taken over from the game: Overkill clears it
    bool ignored = false;   // a script's or a spared person's: the game's
};
std::vector<Body> g_bodies;
double g_next = 0;
bool g_low = false;

// A script reload starts a new copy of Overkill, to which the bodies this one took over look like a mission's. They are
// handed on as text: "id:seconds dead:owned:fading" each. The id holds the slot and its generation, so a body that went
// meanwhile is not mistaken for another.
std::string hand_over()
{
    std::string out;
    char one[64];
    for (const Body& b : g_bodies) {
        if (!b.id || b.ignored || (!b.owned && b.fade_at <= 0)) continue;
        std::snprintf(one, sizeof one, "%u:%.1f:%d:%d ", b.id, g_time - b.died_at, b.owned ? 1 : 0, b.fade_at > 0 ? 1 : 0);
        out += one;
    }
    return out;
}
void take_over(const char* text)
{
    unsigned id = 0;
    double dead = 0;
    int owned = 0, fading = 0, used = 0;
    while (std::sscanf(text, "%u:%lf:%d:%d %n", &id, &dead, &owned, &fading, &used) == 4) {
        text += used;
        const uint32_t slot = id & 0x1FFFF;
        if (!id || !std::isfinite(dead)) continue;
        if (g_bodies.size() <= slot) g_bodies.resize(slot + 1);
        g_bodies[slot] = {id, g_time - dead, fading ? (std::max)(g_time, .001) : 0.0, owned != 0, false};
    }
}
void remove(const vise::NativeHandle& h, Body& b, const char* why)
{
    vise::NativeHandle gone = h;
    vise::game::Ped(g_inv, h).delete_ped(gone, !b.owned);
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: body cleared (%s, %.0f s after death)", why, g_time - b.died_at);
    b = Body{};
}

// You are up again after dying: a clean slate, whatever the settings above say. Every body goes, and everyone left bleeding
// or writhing, with the blood and loose pieces around them and where you died. A mission's and spared people stay.
constexpr float kCleanRange = 200;  // metres around where you died
constexpr float kCleanBody = 15;    // around a body further off than that
bool g_you_died = false;
vise::Vec3 g_died_where{};
void clean_up(const vise::NativeHandle& player)
{
    using namespace vise::natives;
    auto clean = [](const vise::Vec3& at, float range) {
        g_inv.invoke_void(GRAPHICS::REMOVE_PARTICLE_FX_IN_RANGE, at, range);
        g_inv.invoke_void(GRAPHICS::REMOVE_DECALS_IN_RANGE, at, range);
    };
    int gone = 0;
    game::Pool pool{};
    if (game::read_pool(pool)) for (uint32_t i = 0; i < pool.capacity; ++i) {
        uint32_t id = 0;
        vise::NativeHandle h{};
        if (!game::pool_id(pool, i, id) || !game::to_handle(reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride)), h)) continue;
        if (h.lo == player.lo && h.hi == player.hi) continue;
        if (g_inv.call<int32_t>(ENTITY::GET_ENTITY_HEALTH, h) > 0 && !is_bleeding(h)) continue;
        Body b = i < g_bodies.size() && g_bodies[i].id == id ? g_bodies[i] : Body{};
        if (!b.owned && g_inv.call<bool>(ENTITY::IS_ENTITY_A_MISSION_ENTITY, h)) continue;
        if (is_persistent(h) || is_spared_companion(h)) continue;
        const auto at = g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, h, true);
        const float x = at.x - g_died_where.x, y = at.y - g_died_where.y, z = at.z - g_died_where.z;
        vise::NativeHandle it = h;
        vise::game::Ped(g_inv, h).delete_ped(it, !b.owned);
        if (i < g_bodies.size()) g_bodies[i] = Body{};
        if (x * x + y * y + z * z > kCleanRange * kCleanRange) clean(at, kCleanBody);
        ++gone;
    }
    clean(g_died_where, kCleanRange);
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: you are up again: %d bodies and the gore cleared", gone);
}
void respawn_tick()
{
    const auto player = vise::game::Player::local(g_inv).ped_handle();
    if (!player.valid()) return;
    if (g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, player) <= 1) {
        g_you_died = true;
        g_died_where = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, player, true);
    } else if (g_you_died) {
        g_you_died = false;
        clean_up(player);
    }
}

// on = false (game not recognised): as with both settings at the game's own, bodies taken over are still cleared.
void tick(bool on = true)
{
    if (on && !g_inv.call<bool>(vise::natives::DLC::GET_IS_LOADING_SCREEN_ACTIVE)) respawn_tick();
    const int seconds = on ? g_cfg.body_seconds : 0, most = on ? g_cfg.max_bodies : 0;
    const bool active = seconds != 0 || most > 0;
    if (!active) {
        // switched back to the game's own handling: bodies taken over earlier still need clearing
        bool any = false;
        for (const Body& b : g_bodies) if (b.owned || b.fade_at > 0) { any = true; break; }
        if (!any) { g_bodies.clear(); return; }
    }
    bool full_pass = true; // false: only fades in progress move (every frame)
    if (g_time < g_next) {
        full_pass = false;
        bool fading = false;
        for (const Body& b : g_bodies) if (b.fade_at > 0) { fading = true; break; }
        if (!fading) return;
    } else g_next = g_time + kInterval;
    if (g_time < g_settle_until) return; // loading: the pool is being refilled

    game::Pool pool{};
    if (!game::read_pool(pool)) return;
    if (g_bodies.size() < pool.capacity) g_bodies.resize(pool.capacity);
    const auto player = vise::game::Player::local(g_inv).ped_handle();

    // The game shuts down when it runs out of places for things scripts keep, and every body kept here takes one.
    int room = full_pass ? places::left(g_base) : -1, leaving = 0;
    const bool very_low = room >= 0 && room < kVeryLow;

    struct Live { uint32_t slot; double died_at; };
    std::vector<Live> live;
    for (uint32_t i = 0; i < pool.capacity; ++i) {
        Body& b = g_bodies[i];
        uint32_t id = 0;
        if (!game::pool_id(pool, i, id)) { b = Body{}; continue; }
        if (b.id && b.id != id) b = Body{}; // a new ped in this slot: the old body went
        if (!b.id && !full_pass) continue;
        void* ent = reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride));
        vise::NativeHandle h{};
        if (!game::to_handle(ent, h)) continue;

        if (b.fade_at > 0) { // going: fade, then clear
            if (g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h) > 0) { // revived meanwhile
                vise::game::Entity(g_inv, h).set_alpha(255, false);
                b = Body{};
                continue;
            }
            const double t = very_low && b.owned ? 1.0 : (g_time - b.fade_at) / kFade;
            leaving += b.owned;
            if (t >= 1.0) { remove(h, b, "faded"); continue; }
            vise::game::Entity(g_inv, h).set_alpha(int32_t(255.0 * (1.0 - t)), false);
            continue;
        }
        if (!full_pass) continue;
        if (!b.id) {
            if (!active) continue;
            if (player.valid() && h.lo == player.lo && h.hi == player.hi) continue;
            if (g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h) > 0) continue;
            if (!g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, h)) continue; // people only, not animals
            b.id = id;
            b.died_at = g_time;
            b.ignored = g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_A_MISSION_ENTITY, h) ||
                        is_persistent(h) || is_spared_companion(h);
            if (!b.ignored && seconds != 0 && (room < 0 || room > kLow)) {
                if (room > 0) --room;
                g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_AS_MISSION_ENTITY, h, true, true);
                b.owned = true;
            }
            if (g_cfg.log && !b.ignored) logf(VISE_LOG_INFO, "overkill: body noted%s", b.owned ? ", kept from the game's clean-up" : "");
        }
        if (b.ignored) continue;
        if (g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h) > 0) { b = Body{}; continue; } // revived
        live.push_back({i, b.died_at});
    }
    if (!full_pass) return;

    auto go = [&](uint32_t slot, const char* why) {
        Body& b = g_bodies[slot];
        void* ent = reinterpret_cast<void*>(pool.storage + slot * uintptr_t(pool.stride));
        vise::NativeHandle h{};
        if (!game::to_handle(ent, h)) return;
        // out of sight: gone at once; in view: fade out first
        if (very_low || !g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_ON_SCREEN, h)) { remove(h, b, why); return; }
        b.fade_at = g_time;
        if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: body fading (%s)", why);
    };
    // time up (or the game's handling back on: Overkill's bodies go once out of sight)
    std::vector<Live> keep;
    for (const Live& l : live) {
        Body& b = g_bodies[l.slot];
        if (seconds > 0 && g_time - b.died_at >= seconds) go(l.slot, "time up");
        else if (seconds == 0 && b.owned) {
            void* ent = reinterpret_cast<void*>(pool.storage + l.slot * uintptr_t(pool.stride));
            vise::NativeHandle h{};
            if (game::to_handle(ent, h) && !g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_ON_SCREEN, h)) remove(h, b, "handed back");
            else keep.push_back(l);
        }
        else keep.push_back(l);
    }
    // too many: the oldest go first
    const int cap = most > 0 ? most : seconds != 0 ? kBodySafety : 0;
    if (cap > 0 && int(keep.size()) > cap) {
        std::sort(keep.begin(), keep.end(), [](const Live& a, const Live& b) { return a.died_at < b.died_at; });
        for (size_t k = 0; k + cap < keep.size(); ++k) { leaving += g_bodies[keep[k].slot].owned; go(keep[k].slot, "too many bodies"); }
        keep.erase(keep.begin(), keep.end() - cap);
    }
    // room running out: the oldest of those kept here go, as many as it takes
    const bool low = room >= 0 && room < kLow;
    if (low && !g_low) logf(VISE_LOG_WARN, "overkill: only %d places left for script-made things: the oldest bodies make room", room);
    g_low = low;
    if (low) {
        std::sort(keep.begin(), keep.end(), [](const Live& a, const Live& b) { return a.died_at < b.died_at; });
        int need = kLow - room - leaving;
        for (const Live& l : keep) if (need > 0 && g_bodies[l.slot].owned) { go(l.slot, "making room"); --need; }
    }
}
} // namespace bodies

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
// The tuning: Tuning, Simple, Type.<type>, Weapon.<weapon>. Missing keys get the Rockstar tuning; a missing Simple is
// made from 1.0's per-part keys (Cut<Part>, PartThresholds, HealthShare).
void read_tuning()
{
    char v[512];
    apply_style(Rockstar);
    GetPrivateProfileStringA(g_section, "Tuning", kModeKeys[ModeWeapon], v, sizeof v, g_ini);
    for (int m = 0; m < 3; ++m) if (_stricmp(v, kModeKeys[m]) == 0) g_tune.mode = m;
    Tune simple{};
    GetPrivateProfileStringA(g_section, "Simple", "", v, sizeof v, g_ini);
    if (!parse_tune(v, simple)) {
        for (int k = 0; k < 7; ++k) simple.need[k] = g_cfg.part_thresholds ? g_cfg.part_share[k] : g_cfg.share;
        simple.need[TpTorso] = g_cfg.share;
    }
    simple.own = true;
    g_tune.simple = simple;
    auto read_all = [&](Tuning& to, const std::string& before) {
        for (int t = 0; t < kTypes; ++t) {
            if (t == TAnimal) continue; // not tuned: older files' Type.Animals is ignored
            GetPrivateProfileStringA(g_section, (before + type_key(t)).c_str(), "", v, sizeof v, g_ini);
            parse_tune(v, to.types[t]);
        }
        for (int w = 0; w < kWeaponCount; ++w) {
            GetPrivateProfileStringA(g_section, (before + weapon_key(w)).c_str(), "", v, sizeof v, g_ini);
            parse_tune(v, to.weapons[w]);
        }
    };
    read_all(g_tune, "");
    g_cfg.your_tuning = read_bool("YourTuning", false);
    GetPrivateProfileStringA(g_section, ("Your." + type_key(TPistol)).c_str(), "", v, sizeof v, g_ini);
    g_yours_made = v[0] != 0;
    copy_to_yours();
    if (!g_yours_made) { g_yours_made = g_cfg.your_tuning; return; } // turned on by hand: starts as a copy, kept from the next save on
    { const OnSet on(&g_yours); apply_style(Rockstar); }
    read_all(g_yours, "Your.");
    settle_yours();
}
void read_config()
{
    g_cfg.world_impact_damage = read_bool("WorldImpactDamage", true);
    g_cfg.exit_momentum = read_bool("PreserveExitMomentum", true);
    g_cfg.impact_min_speed = read_float("ImpactMinSpeed", 8.f, 3.f, 50.f);
    g_cfg.occupant_impact_strength = read_float("OccupantImpactStrength", .35f, 0.f, 3.f);
    g_cfg.world_impact_strength = read_float("WorldImpactStrength", 1.f, 0.f, 3.f);
    g_cfg.enabled = read_bool("Dismemberment", read_bool("Enabled", true)); // (Enabled: its name before 2.0)
    g_cfg.share = read_float("HealthShare", .5f, .05f, 1.f);
    g_cfg.explosion_radius = read_float("ExplosionRadius", 8.f, 1.f, 50.f);
    g_cfg.burst_radius = read_float("DirectBlastRadius", 3.f, 0.f, 50.f);
    g_cfg.fatal_cuts = read_bool("FatalCuts", true);
    g_cfg.bleed_seconds = read_float("BleedOutSeconds", 15.f, 2.f, 120.f);
    g_cfg.your_bleed = read_float("YourBleedOutSeconds", 0.f, 0.f, 120.f);
    if (g_cfg.your_bleed > 0 && g_cfg.your_bleed < 1) g_cfg.your_bleed = 1;
    g_cfg.animals = read_bool("AnimalDismemberment", true);
    g_cfg.wounds = read_bool("Wounds", false);
    {
        char v[16];
        GetPrivateProfileStringA(g_section, "PlayerGore", kPlayerGoreKeys[0], v, sizeof v, g_ini);
        g_cfg.player_gore = 0;
        for (int a = 0; a < 3; ++a) if (_stricmp(v, kPlayerGoreKeys[a]) == 0) g_cfg.player_gore = a;
    }
    g_cfg.blood_pools = read_bool("BloodPools", true);
    g_cfg.blood_amount = int(read_float("BloodAmount", 6.f, 1.f, 20.f));
    g_cfg.dying = read_bool("DyingState", true);
    g_cfg.survive_small = read_float("SurviveHandFoot", 100.f, 0.f, 100.f);
    g_cfg.survive_large = read_float("SurviveLimb", 0.f, 0.f, 100.f);
    g_cfg.body_seconds = int(read_float("BodyTime", 0.f, -1.f, 3600.f));
    g_cfg.max_bodies = int(read_float("MaxBodies", 0.f, 0.f, 100.f));
    g_cfg.gore_seconds = int(read_float("GoreTime", 0.f, 0.f, 600.f));
    g_cfg.dying_level = int(read_float("DyingInjuryLevel", 5.f, 0.f, 6.f));
    g_cfg.slowmo_speed = read_float("KillSlowMoSpeed", .15f, .05f, .9f);
    g_cfg.slowmo_seconds = read_float("KillSlowMoSeconds", .65f, .1f, 3.f);
    g_cfg.slowmo_recover = read_float("KillSlowMoRecover", .25f, .05f, 2.f);
    g_cfg.slowmo_cooldown = read_float("KillSlowMoCooldown", 2.f, 0.f, 30.f);
    g_cfg.cam_under_other = read_bool("KillCamDuringOtherSlowMo", true);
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
    read_tuning();
    g_cfg.log = read_bool("Logging", false);
    { // never from a preset, which does not hold it: loading one would open the setup guide again
        char v[16];
        GetPrivateProfileStringA("overkill", "SetupDone", "false", v, sizeof v, g_ini);
        g_setup_done = std::atof(v) >= 2; // (1.x wrote true: the setup is new since, so it opens once more)
    }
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
// Runs one of Overkill's own writes to overkill.ini. A hand edit saved just before it, or still waiting to be applied,
// stays unseen, so it is noticed rather than taken for Overkill's own.
template <class F> void own_write(F&& write)
{
    const bool seen = !g_ini_pending && ini_stamp() == g_ini_seen;
    write();
    if (seen) g_ini_seen = ini_stamp();
}
// Every setting as ini key and text, through w(key, value).
template <class W> void emit_config(W&& w)
{
    auto f = [&](const char* k, float v) { char b[32]; std::snprintf(b, sizeof b, "%.2f", v); w(k, b); };
    w("Dismemberment", g_cfg.enabled ? "true" : "false");
    w("WorldImpactDamage", g_cfg.world_impact_damage ? "true" : "false");
    w("PreserveExitMomentum", g_cfg.exit_momentum ? "true" : "false");
    f("ImpactMinSpeed", g_cfg.impact_min_speed);
    f("OccupantImpactStrength", g_cfg.occupant_impact_strength);
    f("WorldImpactStrength", g_cfg.world_impact_strength);
    f("ExplosionRadius", g_cfg.explosion_radius);
    f("DirectBlastRadius", g_cfg.burst_radius);
    w("FatalCuts", g_cfg.fatal_cuts ? "true" : "false");
    f("BleedOutSeconds", g_cfg.bleed_seconds);
    f("YourBleedOutSeconds", g_cfg.your_bleed);
    w("AnimalDismemberment", g_cfg.animals ? "true" : "false");
    w("Wounds", g_cfg.wounds ? "true" : "false");
    w("PlayerGore", kPlayerGoreKeys[g_cfg.player_gore]);
    w("BloodPools", g_cfg.blood_pools ? "true" : "false");
    { char b[16]; std::snprintf(b, sizeof b, "%d", g_cfg.blood_amount); w("BloodAmount", b); }
    w("DyingState", g_cfg.dying ? "true" : "false");
    f("SurviveHandFoot", g_cfg.survive_small);
    f("SurviveLimb", g_cfg.survive_large);
    { char b[16]; std::snprintf(b, sizeof b, "%d", g_cfg.body_seconds); w("BodyTime", b); }
    { char b[16]; std::snprintf(b, sizeof b, "%d", g_cfg.max_bodies); w("MaxBodies", b); }
    { char b[16]; std::snprintf(b, sizeof b, "%d", g_cfg.gore_seconds); w("GoreTime", b); }
    { char b[16]; std::snprintf(b, sizeof b, "%d", g_cfg.dying_level); w("DyingInjuryLevel", b); }
    f("KillSlowMoSpeed", g_cfg.slowmo_speed);
    f("KillSlowMoSeconds", g_cfg.slowmo_seconds);
    f("KillSlowMoRecover", g_cfg.slowmo_recover);
    f("KillSlowMoCooldown", g_cfg.slowmo_cooldown);
    w("KillCamDuringOtherSlowMo", g_cfg.cam_under_other ? "true" : "false");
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
    w("Logging", g_cfg.log ? "true" : "false");
    w("IniChanges", kIniChangesKeys[g_cfg.ini_changes]);
    w("Tuning", kModeKeys[g_tune.mode]);
    w("Simple", tune_text(g_tune.simple, false).c_str());
    for (int t = 0; t < kTypes; ++t) if (t != TAnimal) w(type_key(t).c_str(), tune_text(g_tune.types[t], true).c_str());
    for (int i = 0; i < kWeaponCount; ++i) w(weapon_key(i).c_str(), tune_text(g_tune.weapons[i], true).c_str());
    w("YourTuning", g_cfg.your_tuning ? "true" : "false");
    if (!g_yours_made) return;
    for (int t = 0; t < kTypes; ++t) if (t != TAnimal) w(("Your." + type_key(t)).c_str(), tune_text(g_yours.types[t], true).c_str());
    for (int i = 0; i < kWeaponCount; ++i) w(("Your." + weapon_key(i)).c_str(), tune_text(g_yours.weapons[i], true).c_str());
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
    if (now == before) return;
    own_write([&] {
        for (size_t i = 0; i < now.size() && i < before.size(); ++i)
            if (now[i].second != before[i].second)
                WritePrivateProfileStringA("overkill", now[i].first.c_str(), now[i].second.c_str(), g_ini);
    });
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
    int32_t(VISE_CALL* is_open)(); // 1.1
    // 1.2: page, name, description, value, lowest, highest, step
    vise_status_t(VISE_CALL* whole)(const char*, const char*, const char*, int32_t, int32_t, int32_t, int32_t, void(VISE_CALL*)(void*, int32_t), void*, uint64_t*);
    vise_status_t(VISE_CALL* real)(const char*, const char*, const char*, float, float, float, float, void(VISE_CALL*)(void*, float), void*, uint64_t*);
    vise_status_t(VISE_CALL* list)(const char*, const char*, const char*, const char* const*, uint32_t, int32_t, void(VISE_CALL*)(void*, int32_t), void*, uint64_t*);
    vise_status_t(VISE_CALL* heading)(const char*, const char*, uint64_t*);
    vise_status_t(VISE_CALL* set_whole)(uint64_t, int32_t);
    vise_status_t(VISE_CALL* set_real)(uint64_t, float);
    vise_status_t(VISE_CALL* set_list)(uint64_t, int32_t);
    vise_status_t(VISE_CALL* info)(const char*, const char*, const char*, uint64_t*);
    vise_status_t(VISE_CALL* set_info)(uint64_t, const char*);
    vise_status_t(VISE_CALL* set_label)(uint64_t, const char*);
    vise_status_t(VISE_CALL* set_about)(uint64_t, const char*);
    vise_status_t(VISE_CALL* set_visible)(uint64_t, int32_t);
};

namespace guide { bool available(); void open(); }

namespace menu {
// In the order shown, page by page. The main page holds what is on or off; the other pages, how it works.
enum Row { // Overkill
           IniApply, IniAlwaysApply, IniStopAsking, Guide, Enabled, Wounds, PlayerGore, KillCam,
           // Dismemberment
           TuneRealism, TuneScaled, TuneOverkill, Animals, TMode, TType, TWeapon, TOwn, TCut, TChance,
           TPartFirst, TPartLast = TPartFirst + kTuneParts - 1, TFallTo, TFallFrom, TFallMin,
           // Jason and Lucia: their bleed-out time, then the same rows again, for their own tuning
           YourBleed, YourTuning, YRealism, YScaled, YOverkill, YType, YWeapon, YOwn, YCut, YChance,
           YPartFirst, YPartLast = YPartFirst + kTuneParts - 1, YFallTo, YFallFrom, YFallMin,
           // Injuries
           SurviveSmall, SurviveLarge, BleedTime, Dying,
           // Crashes and impacts: three groups, each under a heading row
           HeadInjury, WorldDamage, WorldStrength, OccupantStrength, ImpactMinimum,
           HeadExit, ExitMomentum,
           HeadGore, ImpactType, ImpactCut, ImpactChance, ImpactPartFirst, ImpactPartLast = ImpactPartFirst + kTuneParts - 1, ImpactReset,
           // Bodies and blood
           BodyTime, BodyMax, GoreTime, Blood,
           // Kill cam
           CamKind, CamFirst, CamLast = CamFirst + 5 * 5 - 1, CamRange, SlowSpeed, Cooldown, CamOther, CamMore, AdvLongFrom, AdvHold, AdvFreeze, AdvFly,
           // Presets and files
           PresetSlot, PresetFirst, PresetLast = PresetFirst + 2 * kPresets - 1, IniMode, Logging, Count };
// kill cam rows come in fives (on, advanced, approach, chance, length), in KillKind order
inline int cam_kind(int row) { return row >= CamFirst && row <= CamLast ? (row - CamFirst) / 5 : -1; }
inline bool cam_adv_row(int row) { return cam_kind(row) >= 0 && (row - CamFirst) % 5 == 1; }
inline bool cam_approach_row(int row) { return cam_kind(row) >= 0 && (row - CamFirst) % 5 == 2; }
inline bool cam_chance_row(int row) { return cam_kind(row) >= 0 && (row - CamFirst) % 5 == 3; }
inline bool cam_length_row(int row) { return cam_kind(row) >= 0 && (row - CamFirst) % 5 == 4; }
// preset rows come in pairs (save, load)
int sel_cam = 1;        // kill cam page: which kind of kill is shown (headshots first)
bool cam_more = false;  // kill cam page: the long-shot and fly-in rows shown
int sel_preset = 0;     // presets page: which slot is shown
inline int preset_slot(int row) { return row >= PresetFirst && row <= PresetLast ? (row - PresetFirst) / 2 : -1; }
const MenuApi* api = nullptr;
struct Page { const char* id; const char* title; const char* about; int first; }; // first: its first row; it ends where the next begins
enum { MainPage, DismemberPage, YourPage, InjuryPage, ImpactPage, BodyPage, CamPage, PresetPage, kPages };
constexpr Page kPageList[kPages] = {
    {"overkill_settings", "Overkill", "Turn each feature on or off.", IniApply},
    {"overkill_tuning", "Overkill: Dismemberment", "What each weapon takes off, and how easily.", TuneRealism},
    {"overkill_yours", "Overkill: Jason and Lucia", "How long they bleed out, and a dismemberment tuning of their own.", YourBleed},
    {"overkill_injuries", "Overkill: Injuries", "What happens to people who are badly hurt.", SurviveSmall},
    {"overkill_impacts", "Overkill: Crashes and impacts", "Damage and lost limbs from crashes, falls and cars.", HeadInjury},
    {"overkill_bodies", "Overkill: Bodies and blood", "How long bodies, gore and blood stay.", BodyTime},
    {"overkill_killcam", "Overkill: Kill cam", "Which kills get one, and how it looks.", CamKind},
    {"overkill_presets", "Overkill: Presets and files", "Save your setup, settings file and log.", PresetSlot},
};
uint64_t pages[kPages]{};
inline int page_of(int row)
{
    int p = 0;
    while (p + 1 < kPages && row >= kPageList[p + 1].first) ++p;
    return p;
}
void remove_pages(const MenuApi* a)
{
    for (uint64_t& p : pages) { if (p && a && a->remove_submenu) a->remove_submenu(p); p = 0; }
}

// ---- weapon tuning page: which tune is being edited
int sel_type = TPistol;
int sel_weapon = -1; // -1: the type itself
// ---- the same rows on Jason and Lucia's page, on their tuning
int other_type = TPistol, other_weapon = -1; // what the page not being worked on has picked
bool on_yours() { return g_set == &g_yours; }
bool your_row(int r) { return r >= YRealism && r <= YFallMin; }
int same_row(int r) { return !your_row(r) ? r : r <= YOverkill ? r - YRealism + TuneRealism : r - YType + TType; }
struct OnRow { // for as long as it lives: that row of the dismemberment page, on the tuning it is for
    int row;
    bool swapped;
    OnSet set;
    explicit OnRow(int r) : row(same_row(r)), swapped(your_row(r) && !on_yours()), set(your_row(r) ? &g_yours : g_set) { flip(); }
    ~OnRow() { flip(); }
    void flip() const { if (swapped) { std::swap(sel_type, other_type); std::swap(sel_weapon, other_weapon); } }
};
// ---- vehicles and impacts page: which impact's gore is being edited. Its own record, never the guns' settings.
int sel_impact = TWorld;
inline bool impact_heading(int row) { return row == HeadInjury || row == HeadExit || row == HeadGore; }
void next_impact() { sel_impact = sel_impact == TWorld ? TCrash : sel_impact == TCrash ? TVehicle : TWorld; }
// what the impact gore rows show: the impact's own settings, or its built-in default
const Tune& impact_shown()
{
    const Tune& t = g_tune.types[sel_impact];
    return t.own ? t : impact_default(sel_impact);
}
// the impact's own settings (a copy of its default before the first change)
Tune& impact_edit()
{
    Tune& t = g_tune.types[sel_impact];
    if (!t.own) { t = impact_default(sel_impact); t.own = true; }
    return t;
}
// the weapons page's type list leaves the impacts to their own page; yours has them all
void next_type()
{
    do sel_type = (sel_type + 1) % kTypes; while ((impact_type(sel_type) && !on_yours()) || sel_type == TAnimal);
    sel_weapon = -1;
}
int sel_w() { return g_set->mode == ModeWeapon ? sel_weapon : -1; }
Tune* target()
{
    if (g_set->mode == ModeSimple) return &g_set->simple;
    if (sel_w() >= 0) return &g_set->weapons[sel_weapon];
    return &g_set->types[sel_type];
}
// what the rows show: the target's own settings, or what it falls back on
const Tune& shown_tune()
{
    const Tune* t = target();
    if (g_set->mode == ModeSimple || t->own) return *t;
    return inherited(sel_type, sel_w());
}
// the target, given its own settings (a copy of what it showed) before a change
Tune& edit_target()
{
    Tune* t = target();
    if (g_set->mode != ModeSimple && !t->own) {
        *t = inherited(sel_type, sel_w());
        t->own = true;
    }
    return *t;
}
bool type_has_weapons(int type)
{
    for (int w = 0; w < kWeaponCount; ++w) if (listed_type(w) == type) return true;
    return false;
}
void next_weapon()
{
    for (int w = sel_weapon + 1; w < kWeaponCount; ++w)
        if (listed_type(w) == sel_type) { sel_weapon = w; return; }
    sel_weapon = -1;
}
// press: the next step up, wrapping round to the first
void cycle(float& v, std::initializer_list<float> steps)
{
    float next = *steps.begin();
    for (float st : steps) if (st > v + .001f) { next = st; break; }
    v = next;
}
// a body part's threshold: 5% .. 100%, then never (the body always keeps one), then back to 5%
void step_need(float& v, bool body)
{
    if (v >= kNever - .01f) v = .05f;
    else if (v >= .99f) v = body ? .05f : kNever;
    else cycle(v, {.05f, .1f, .15f, .2f, .25f, .3f, .35f, .4f, .5f, .6f, .75f, .9f, 1.f});
}
// a share in tens: 0% .. 100%, then back to 0%
void step_tenths(float& v)
{
    if (v >= .99f) v = 0;
    else cycle(v, {0.f, .1f, .2f, .3f, .4f, .5f, .6f, .7f, .8f, .9f, 1.f});
}
bool fatal_note(int row) { return row == BleedTime && !g_cfg.fatal_cuts; } // that row only says so then
bool s_own[2] = {}, s_cut[2] = {}; // toggle states of the tune's own and cut rows: everyone's, yours
bool impact_cut = false;           // toggle state of the impact page's cut row

#include "menu_values.hpp"
std::array<float, Count> sent{}; // what the menu shows on each slider and list, so it is only told what it does not know
float value_of(int r) { return kind(r) == Slider ? slide_value(r) : float(chosen(r)); }

std::array<uint64_t, Count> items{};
std::string shown;
double retry = 0;
double next_refresh = 0;  // the rows' text is made again then, or at once after a press
bool refreshed = true;    // it was this tick (Kerosene's pages follow)
std::mutex mutex;
std::vector<std::pair<int, float>> pending; // row, and the value it was set to (below 0: pressed)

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
    case WorldDamage: return &g_cfg.world_impact_damage;
    case ExitMomentum: return &g_cfg.exit_momentum;
    case ImpactCut: return &impact_cut;
    case TOwn: return &s_own[0];
    case TCut: return &s_cut[0];
    case YOwn: return &s_own[1];
    case YCut: return &s_cut[1];
    case YourTuning: return &g_cfg.your_tuning;
    case Dying: return &g_cfg.dying;
    case KillCam: return &g_cfg.kill_cam;
    case Animals: return &g_cfg.animals;
    case Wounds: return &g_cfg.wounds;
    case Blood: return &g_cfg.blood_pools;
    case Logging: return &g_cfg.log;
    case CamOther: return &g_cfg.cam_under_other;
    default: return nullptr;
    }
}
void VISE_CALL on_real(void* user, float value)
{
    std::lock_guard l(mutex);
    pending.push_back({int(reinterpret_cast<intptr_t>(user)) - 1, value});
}
void VISE_CALL on_toggle(void* user, int32_t on) { on_real(user, float(on)); } // sliders and lists too
void VISE_CALL on_action(void* user) { on_toggle(user, -1); }

// after a switch that does nothing while the main one is off
const char* master_off() { return g_cfg.enabled ? "" : " (dismemberment is off)"; }
// one body part's row: how much of someone's health a hit must take
std::string part_label(int k, float need, const char* unused)
{
    static const char* parts[kTuneParts] = {"Head", "Hand", "Forearm", "Whole arm", "Foot", "Lower leg", "Whole leg", ""};
    char b[96];
    if (k == TpTorso) std::snprintf(b, sizeof b, "   Body hit causes bleed-out: at %.0f%% damage", need * 100);
    else if (need >= kNever) std::snprintf(b, sizeof b, "      %s: never comes off%s", parts[k], unused);
    else std::snprintf(b, sizeof b, "      %s: comes off at %.0f%% damage%s", parts[k], need * 100, unused);
    return b;
}
void fill_tuning_labels(std::array<std::string, Count>& l)
{
    char b[96];
    static const char* modes[3] = {"All weapons together", "By weapon type", "Each weapon"};
    l[TMode] = std::string("Tune: ") + modes[g_set->mode];
    const Tune& t = shown_tune();
    s_own[on_yours()] = g_set->mode == ModeSimple || target()->own;
    s_cut[on_yours()] = t.cut;
    if (g_set->mode != ModeSimple) {
        std::snprintf(b, sizeof b, "Weapon type: %s", kTypeNames[sel_type]);
        l[TType] = b;
        if (g_set->mode == ModeWeapon && type_has_weapons(sel_type)) {
            if (sel_weapon >= 0) std::snprintf(b, sizeof b, "Weapon: %s", kWeapons[sel_weapon].name);
            else std::snprintf(b, sizeof b, "Weapon: All of this type");
            l[TWeapon] = b;
        }
        if (!on_yours() || sel_w() >= 0) l[TOwn] = sel_w() >= 0 ? "   Different from its type" : "   Different from shared settings";
    }
    l[TCut] = std::string("   Can take body parts off") + master_off();
    if (t.cut) {
        std::snprintf(b, sizeof b, "   Chance a part comes off: %.0f%%", t.chance * 100);
        l[TChance] = b;
    }
    for (int k = 0; k < kTuneParts; ++k)
        if (k == TpTorso ? !on_yours() : t.cut) l[TPartFirst + k] = part_label(k, t.need[k], ""); // nothing comes off: only the body row matters (not on yours: only a body hit that would kill takes you down, whatever this says)
    if (on_yours() && impact_type(sel_type)) return; // no distance
    if (t.fall_to > 0) {
        std::snprintf(b, sizeof b, "   Weaker with distance: until %.0f m", t.fall_to);
        l[TFallTo] = b;
        std::snprintf(b, sizeof b, "      Full strength up to: %.0f m", t.fall_from);
        l[TFallFrom] = b;
        std::snprintf(b, sizeof b, "      Strength left after %.0f m: %.0f%%", t.fall_to, t.fall_min <= .001f ? 0.f : t.fall_min * 100);
        l[TFallMin] = b;
    } else l[TFallTo] = "   Weaker with distance: Off";
}

void fill_your_labels(std::array<std::string, Count>& l)
{
    const char* unused = g_cfg.player_gore ? "" : " (gore on you is off)";
    if (g_cfg.fatal_cuts) {
        char b[96];
        if (g_cfg.your_bleed > 0) std::snprintf(b, sizeof b, "Time to bleed out: %.0f s", g_cfg.your_bleed);
        else std::snprintf(b, sizeof b, "Time to bleed out: Same as everyone");
        l[YourBleed] = b;
    }
    l[YourTuning] = std::string("Separate tuning") + unused;
    if (!g_cfg.your_tuning) return;
    const OnRow on(YType);
    std::array<std::string, Count> same;
    fill_tuning_labels(same);
    for (int r = YRealism; r <= YOverkill; ++r) l[r] = std::string("Start from: ") + kStyleNames[r - YRealism];
    for (int r = YType; r <= YFallMin; ++r) l[r] = same[same_row(r)];
}

// The vehicles and impacts page. Every row stays in place: a setting that does nothing right now says so in its
// label instead of disappearing, so the rows below it never move.
void fill_impact_labels(std::array<std::string, Count>& l)
{
    char b[112];
    l[HeadInjury] = "--- Extra damage ---";
    l[WorldDamage] = "Extra damage from falls and hard hits";
    std::snprintf(b, sizeof b, "   Amount: %.0f%%%s", g_cfg.world_impact_strength * 100, g_cfg.world_impact_damage ? "" : " (off)");
    l[WorldStrength] = b;
    if (g_cfg.occupant_impact_strength <= .001f) std::snprintf(b, sizeof b, "Extra damage inside crashing cars: Off");
    else std::snprintf(b, sizeof b, "Extra damage inside crashing cars: %.0f%%", g_cfg.occupant_impact_strength * 100);
    l[OccupantStrength] = b;
    std::snprintf(b, sizeof b, "Only impacts harder than: %.0f km/h", g_cfg.impact_min_speed * 3.6f);
    l[ImpactMinimum] = b;
    l[HeadExit] = "--- Getting out of moving cars ---";
    l[ExitMomentum] = "Keep the car's speed";
    l[HeadGore] = "--- Dismemberment from impacts ---";
    static const char* kinds[3] = {"Hitting the ground or walls", "Inside a crashing car", "Hit by a car"};
    const int kind = sel_impact == TWorld ? 0 : sel_impact == TCrash ? 1 : 2;
    std::snprintf(b, sizeof b, "Impact: %s", kinds[kind]);
    l[ImpactType] = b;
    const Tune& t = impact_shown();
    impact_cut = t.cut;
    l[ImpactCut] = std::string("   Can take body parts off") + master_off();
    const char* unused = t.cut ? "" : " (off)";
    std::snprintf(b, sizeof b, "   Chance a part comes off: %.0f%%%s", t.chance * 100, unused);
    l[ImpactChance] = b;
    for (int k = 0; k < kTuneParts; ++k) l[ImpactPartFirst + k] = part_label(k, t.need[k], unused);
    l[ImpactReset] = g_tune.types[sel_impact].own ? "   Reset this impact" : "   Reset this impact (already default)";
}

std::array<std::string, Count> labels()
{
    std::array<std::string, Count> l;
    char b[96];
    if (guide::available()) l[Guide] = "Quick setup";
    l[Enabled] = "Dismemberment";
    l[Wounds] = "Wounds";
    static const char* you[3] = {"Off", "On the killing blow", "On every hit"};
    l[PlayerGore] = std::string("Gore on you: ") + you[g_cfg.player_gore];
    l[KillCam] = "Kill cam";
    l[Animals] = std::string("Animals take body parts off") + master_off();
    fill_impact_labels(l);
    fill_your_labels(l);
    if (g_cfg.fatal_cuts) {
        std::snprintf(b, sizeof b, "Survive losing a hand or foot: %.0f%%", g_cfg.survive_small);
        l[SurviveSmall] = b;
        std::snprintf(b, sizeof b, "Survive losing an arm or lower leg: %.0f%%", g_cfg.survive_large);
        l[SurviveLarge] = b;
        std::snprintf(b, sizeof b, "Time to bleed out: %.0f s", g_cfg.bleed_seconds);
        l[BleedTime] = b;
        l[Dying] = "Injured people crawl and writhe";
    } else l[BleedTime] = "Left to the game (FatalCuts in overkill.ini)";
    std::snprintf(b, sizeof b, "Range, except gunshots: %.0f m", g_cfg.killcam_range);
    l[CamRange] = b;
    std::snprintf(b, sizeof b, "Slow motion speed: %.0f%%", g_cfg.slowmo_speed * 100);
    l[SlowSpeed] = b;
    std::snprintf(b, sizeof b, "Time between kill cams: %.2g s", g_cfg.slowmo_cooldown);
    l[Cooldown] = b;
    l[CamOther] = "Also during other slow motion";
    if (g_cfg.adv_long_from > 0) std::snprintf(b, sizeof b, "   Long shots start at: %.0f m", g_cfg.adv_long_from);
    else std::snprintf(b, sizeof b, "   Long shots start at: Off");
    l[AdvLongFrom] = b;
    std::snprintf(b, sizeof b, "      Pause on the zoom: %.2g s", g_cfg.adv_long_hold);
    l[AdvHold] = b;
    std::snprintf(b, sizeof b, "      Pause on the close-up: %.2g s", g_cfg.adv_freeze);
    l[AdvFreeze] = b;
    std::snprintf(b, sizeof b, "   Fly-in speed: %.2gx", g_cfg.adv_fly_speed);
    l[AdvFly] = b;
    static const char* what[5] = {"Running someone over", "Headshots", "Other gunshots", "Explosions", "Bleeding out"};
    std::snprintf(b, sizeof b, "Kill type: %s", what[sel_cam]);
    l[CamKind] = b;
    l[CamMore] = cam_more ? "Fewer camera settings" : "More camera settings";
    for (int k = 0; k < 5; ++k) {
        static const char* approach[4] = {"By distance", "Always fly", "Zoom, then cut", "Straight cut"};
        l[CamFirst + 5 * k] = "   Use the kill cam";
        l[CamFirst + 5 * k + 1] = "   Freeze time and fly to them";
        std::snprintf(b, sizeof b, "      Camera path: %s", approach[g_cfg.cam_approach[k]]);
        l[CamFirst + 5 * k + 2] = b;
        std::snprintf(b, sizeof b, "   Chance: %.0f%%", g_cfg.cam_chance[k]);
        l[CamFirst + 5 * k + 3] = b;
        std::snprintf(b, sizeof b, "   Length: %.2g s", g_cfg.cam_seconds[k]);
        l[CamFirst + 5 * k + 4] = b;
        // only the chosen kind; its settings only while it is on; the approach only for the advanced kill cam
        if (k != sel_cam) for (int j = 0; j < 5; ++j) l[CamFirst + 5 * k + j].clear();
        else if (!g_cfg.cam_on[k]) for (int j = 1; j < 5; ++j) l[CamFirst + 5 * k + j].clear();
        else if (!g_cfg.cam_adv[k]) l[CamFirst + 5 * k + 2].clear();
    }
    if (!cam_more) for (int r = AdvLongFrom; r <= AdvFly; ++r) l[r].clear();
    else if (g_cfg.adv_long_from <= 0) { l[AdvHold].clear(); l[AdvFreeze].clear(); }
    l[Blood] = "Blood pools from lost body parts";
    if (g_cfg.body_seconds == 0) std::snprintf(b, sizeof b, "Bodies stay: Game default");
    else if (g_cfg.body_seconds < 0) std::snprintf(b, sizeof b, "Bodies stay: Until the limit below");
    else if (g_cfg.body_seconds < 60) std::snprintf(b, sizeof b, "Bodies stay: %d s", g_cfg.body_seconds);
    else std::snprintf(b, sizeof b, "Bodies stay: %d min", g_cfg.body_seconds / 60);
    l[BodyTime] = b;
    if (g_cfg.max_bodies > 0) std::snprintf(b, sizeof b, "Most bodies at once: %d", g_cfg.max_bodies);
    else if (g_cfg.body_seconds != 0) std::snprintf(b, sizeof b, "Most bodies at once: %d (safety limit)", bodies::kBodySafety);
    else std::snprintf(b, sizeof b, "Most bodies at once: Game default");
    l[BodyMax] = b;
    if (!g_cfg.gore_seconds) std::snprintf(b, sizeof b, "Loose gore stays: Game default");
    else if (g_cfg.gore_seconds < 60) std::snprintf(b, sizeof b, "Loose gore stays: %d s", g_cfg.gore_seconds);
    else std::snprintf(b, sizeof b, "Loose gore stays: %d min", g_cfg.gore_seconds / 60);
    l[GoreTime] = b;
    if (g_ini_pending) {
        l[IniApply] = "Apply edits to overkill.ini";
        l[IniAlwaysApply] = "   Apply, and always do so";
        l[IniStopAsking] = "   Not now, and stop asking";
    }
    static const char* ini_mode[3] = {"Ask me", "Apply at once", "Wait for a script reload"};
    l[IniMode] = std::string("When overkill.ini is edited: ") + ini_mode[g_cfg.ini_changes];
    l[Logging] = "Write details to the log";
    fill_tuning_labels(l);
    l[TuneRealism] = "Start from: Realistic";
    l[TuneScaled] = "Start from: Rockstar";
    l[TuneOverkill] = "Start from: Overkill";
    std::snprintf(b, sizeof b, "Preset: %d of %d%s", sel_preset + 1, kPresets, preset_saved(sel_preset) ? "" : ", empty");
    l[PresetSlot] = b;
    for (int k = 0; k < kPresets; ++k) {
        if (k != sel_preset) continue;
        std::snprintf(b, sizeof b, "   Save my settings here%s", preset_saved(k) ? " (replaces it)" : "");
        l[PresetFirst + 2 * k] = b;
        if (preset_saved(k)) l[PresetFirst + 2 * k + 1] = "   Load this preset";
    }
    return l;
}
const char* describe(int row)
{
    if (row >= YRealism && row <= YOverkill) return "Replaces everything on this page. Everyone else's tuning stays.";
    row = same_row(row);
    if ((row >= ImpactPartFirst && row < ImpactPartLast) || (row >= TPartFirst && row < TPartLast))
        return "Share of full health one hit must take. Lower comes off more easily. Past 100, never.";
    if (cam_kind(row) >= 0) {
        if (cam_approach_row(row)) return "How the camera gets to them. Past 200 m it always zooms, then cuts.";
        if (cam_adv_row(row)) return "Time stops while the camera flies in, then the kill plays in slow motion.";
        if (cam_length_row(row)) return "How long the camera stays on the kill.";
        if (cam_chance_row(row)) return "How often this kind of kill gets one.";
        return "Turn it on or off for this kind of kill.";
    }
    if (const int k = preset_slot(row); k >= 0)
        return (row - PresetFirst) % 2 == 0 ? "Saves every Overkill setting, from all pages." : "Replaces your current settings with these.";
    switch (row) {
    case Guide: return "Walks you through the main settings.";
    case Enabled: return "Heads and limbs can come off. Off stops every cut from bullets, including the game's own. Nothing else is affected.";
    case Wounds: return "Hits leave the game's wounds, with or without dismemberment. The game cleans them off as it always does.";
    case PlayerGore: return "Dismemberment and wounds on you and your companion. You bleed out from a lost body part, or from a hit that would have killed you, unless it was to the head or heart.";
    case KillCam: return "Slow motion and a camera on your kills.";
    case IniApply: return "The file was changed outside the game. Use the new settings now.";
    case IniAlwaysApply: return "Use the new settings now, and don't ask again.";
    case IniStopAsking: return "Edits wait until the scripts are reloaded.";
    case IniMode: return "For edits made outside the game. Changes in this menu always apply at once.";
    case Logging: return "For finding problems. Lists hits, cuts and wounds in vise.log.";
    case YourBleed: return "From going down to death, for you and your companion. 0 uses everyone else's time.";
    case YourTuning: return "Off: hits on you and your companion go by the same tuning as everyone else.";
    case TuneScaled: return "Now and then, from weapons that hit hard. Replaces weapon and impact tuning.";
    case TuneRealism: return "Rare. Small guns never do. Replaces weapon and impact tuning.";
    case TuneOverkill: return "Often, from nearly anything. Replaces weapon and impact tuning.";
    case Animals: return "They tear off what they hold when they let go. Never the head.";
    case TMode: return "Use one set of values for all weapons, one per type, or one per weapon.";
    case TType: return "Which weapons the settings below are for.";
    case TWeapon: return "Pick one weapon, or change the whole type.";
    case TOwn: return "Off uses the wider settings again. Changing a value turns this on.";
    case TCut: return "Off: this never takes a body part off.";
    case ImpactCut: return "Off: this impact never takes a body part off.";
    case ImpactChance: case TChance: return "When a hit is hard enough, how often the part really comes off.";
    case ImpactPartLast: return "The hit that sends them down to bleed out. Also used when the game can't tell what was hit.";
    case TPartLast: return "The body hit that sends them down to bleed out, as a share of full health.";
    case TFallTo: return "Hits count for less the further away you are, down to this distance.";
    case TFallFrom: return "Closer than this, hits count in full.";
    case TFallMin: return "How much a hit still counts beyond that distance.";
    case SurviveSmall: case SurviveLarge: return "Chance to live on, hurt. The rest bleed out, as do you and anyone who loses a whole leg.";
    case BleedTime: return g_cfg.fatal_cuts ? "From losing a body part, or a heavy body hit, to death." : "Set FatalCuts=true in overkill.ini to use this page.";
    case Dying: return "Off: they lie still instead. The same for you, but you never crawl.";
    case WorldDamage: return "On foot, or thrown from a car, when the game's own damage is too light.";
    case WorldStrength: return "How much it hurts. 100% is full strength.";
    case OccupantStrength: return "Lighter by default, because the car protects them.";
    case ImpactMinimum: return "How sudden the stop must be. Braking and bumps don't count.";
    case ExitMomentum: return "People stepping out of a moving car keep moving instead of stopping dead.";
    case ImpactType: return "Which impact the settings below are for. Your weapon tuning is separate.";
    case ImpactReset: return "Puts this impact back to its defaults.";
    case BodyTime: return "Bodies that belong to a mission are left alone.";
    case BodyMax: return "The oldest go first. With a time set, there are never more than 40 unless you choose more.";
    case GoreTime: return "Fingers, eyes, brain and bone on the ground.";
    case Blood: return "Blood spreads where someone who lost a body part lies.";
    case CamKind: return "Which kills the settings below are for.";
    case CamRange: return "Kills further away get none. Gunshots have no limit.";
    case SlowSpeed: return "Lower is slower.";
    case Cooldown: return "The shortest gap between two.";
    case CamOther: return "When the game is already slowed, only the camera is used.";
    case CamMore: return "Long shots and camera speed.";
    case AdvLongFrom: return "From here, time stays stopped while the far scene loads.";
    case AdvHold: return "Time stopped on the zoom before moving to them.";
    case AdvFreeze: return "Time stopped on the close-up before it plays.";
    case AdvFly: return "How fast the camera flies to them.";
    case PresetSlot: return "Pick a slot, then save to it or load it.";
    default: return "";
    }
}
void build()
{
    auto l = labels();
    const bool rich = api->size >= sizeof(MenuApi) && api->whole && api->real && api->list && api->heading && api->set_whole && api->set_real && api->set_list && api->set_label;
    std::string snap; // the rows are made again when this changes; with sliders, a new text or value alone does not
    for (int r = 0; r < Count; ++r) {
        if (!rich) { snap += l[r] + '\n'; continue; }
        snap += l[r].empty() ? '-' : char('0' + kind(r));
        if (!l[r].empty() && kind(r) == List) for (const auto& o : options(r)) snap += o + '\n';
        l[r] = row_label(r, l[r]);
    }
    static std::array<std::string, Count> text;
    if (snap == shown) {
        for (int r = 0; r < Count; ++r) {
            if (!items[r]) continue;
            const Kind is = kind(r);
            if (is == Switch) api->set_toggle(items[r], *flag(r));
            if (!rich) continue;
            if (l[r] != text[r]) { api->set_label(items[r], l[r].c_str()); text[r] = l[r]; }
            if (is != Slider && is != List) continue;
            const float v = value_of(r);
            if (std::fabs(v - sent[r]) < .001f) continue;
            sent[r] = v;
            Slide s{};
            if (is == List) api->set_list(items[r], int(v));
            else if (slide(r, s) && s.whole) api->set_whole(items[r], int(v));
            else api->set_real(items[r], v);
        }
        return;
    }
    text = l;
    for (auto& it : items) if (it) api->remove_item(it);
    items.fill(0);
    for (int r = 0; r < Count; ++r) {
        if (l[r].empty()) continue; // hidden (the edit prompt when there is nothing to apply)
        void* user = reinterpret_cast<void*>(intptr_t(r + 1));
        const char *page = kPageList[page_of(r)].id, *name = l[r].c_str(), *about = describe(r);
        const Kind is = rich ? kind(r) : Press;
        if (is == Slider) {
            Slide s{};
            slide(r, s);
            const float v = sent[r] = slide_value(r);
            if (s.whole) api->whole(page, name, about, int(v), int(s.lo), int(s.hi), int(s.step), on_toggle, user, &items[r]);
            else api->real(page, name, about, v, s.lo, s.hi, s.step, on_real, user, &items[r]);
        } else if (is == List) {
            const auto all = options(r);
            std::vector<const char*> each;
            for (const auto& o : all) each.push_back(o.c_str());
            sent[r] = float(chosen(r));
            api->list(page, name, about, each.data(), uint32_t(each.size()), chosen(r), on_toggle, user, &items[r]);
        } else if (is == Heading) api->heading(page, name, &items[r]);
        else if (bool* f = flag(r)) api->toggle(kPageList[page_of(r)].id, l[r].c_str(), describe(r), *f, on_toggle, user, &items[r]);
        else api->action(kPageList[page_of(r)].id, l[r].c_str(), describe(r), on_action, user, &items[r]);
    }
    shown = snap;
}
void tick()
{
    const MenuApi* now = resolve();
    if (now != api) { api = nullptr; remove_pages(nullptr); items.fill(0); shown.clear(); }
    if (!api && now && g_time >= retry) {
        bool made = true;
        for (int p = 0; p < kPages && made; ++p) made = now->submenu(kPageList[p].id, kPageList[p].title, kPageList[p].about, &pages[p]) == VISE_OK;
        if (made) api = now;
        else {
            remove_pages(now);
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
    std::vector<std::pair<int, float>> todo;
    { std::lock_guard l(mutex); todo.swap(pending); }
    for (auto [row, value] : todo) {
        if (row < 0 || row >= Count || impact_heading(row) || fatal_note(row)) continue; // headings and notes do nothing
        if (const Kind is = kind(row); value >= 0 && (is == Slider || is == List)) {
            const ConfigText before = config_text();
            sent[row] = value;
            if (is == Slider) slide_set(row, value);
            else choose(row, int(value));
            save_changed(before);
            continue;
        }
        const OnRow on(row);
        row = on.row;
        // which tune is shown: nothing saved
        if (row == ImpactType) { next_impact(); continue; }
        if (row == TType) { next_type(); continue; }
        if (row == CamKind) { sel_cam = (sel_cam + 1) % 5; continue; }
        if (row == CamMore) { cam_more = !cam_more; continue; }
        if (row == PresetSlot) { sel_preset = (sel_preset + 1) % kPresets; continue; }
        if (row == Guide) { guide::open(); continue; }
        if (row == TWeapon) { next_weapon(); continue; }
        const ConfigText before = config_text();
        if (row == TMode) g_tune.mode = (g_tune.mode + 1) % 3;
        else if (row == YourTuning) {
            g_cfg.your_tuning = value != 0;
            if (g_cfg.your_tuning && !g_yours_made) { copy_to_yours(); g_yours_made = true; } // starts as what you had
        }
        else if (row == TOwn) {
            if (value != 0) edit_target();
            else if (g_set->mode != ModeSimple) target()->own = false;
        }
        else if (row == TCut) edit_target().cut = value != 0;
        else if (row >= TPartFirst && row <= TPartLast) step_need(edit_target().need[row - TPartFirst], row == TPartLast);
        else if (row == ImpactCut) impact_edit().cut = value != 0;
        else if (row >= ImpactPartFirst && row <= ImpactPartLast) step_need(impact_edit().need[row - ImpactPartFirst], row == ImpactPartLast);
        else if (row == ImpactChance) step_tenths(impact_edit().chance);
        else if (row == ImpactReset) g_tune.types[sel_impact].own = false;
        else if (row == TFallTo) {
            Tune& t = edit_target();
            if (t.fall_to >= 999.f) t.fall_to = 0;
            else {
                do cycle(t.fall_to, {8.f, 10.f, 12.f, 15.f, 18.f, 20.f, 30.f, 45.f, 60.f, 80.f, 100.f, 150.f, 200.f, 300.f, 400.f, 500.f, 800.f, 1000.f});
                while (t.fall_to <= t.fall_from && t.fall_to < 999.f);
                if (t.fall_to <= t.fall_from) t.fall_from = 0;
            }
        }
        else if (row == TFallFrom) {
            Tune& t = edit_target();
            cycle(t.fall_from, {0.f, 2.f, 3.f, 5.f, 7.f, 10.f, 15.f, 20.f, 25.f, 30.f, 50.f, 75.f, 100.f, 150.f, 200.f, 300.f, 500.f});
            if (t.fall_from >= t.fall_to) t.fall_from = 0;
        }
        else if (row == TFallMin) {
            Tune& t = edit_target();
            if (t.fall_min >= .99f) t.fall_min = 0;
            else cycle(t.fall_min, {0.f, .1f, .2f, .3f, .4f, .5f, .6f, .7f, .8f, .9f, 1.f});
        }
        else if (row == TChance) step_tenths(edit_target().chance);
        else if (row >= TuneRealism && row <= TuneOverkill) {
            apply_style(Style(row - TuneRealism));
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: loaded the %s tuning%s", kStyleNames[row - TuneRealism], on_yours() ? " for Jason and Lucia" : "");
        }
        else if (row == ImpactMinimum || row == OccupantStrength || row == WorldStrength) {
            float& value = row == ImpactMinimum ? g_cfg.impact_min_speed : row == OccupantStrength ? g_cfg.occupant_impact_strength : g_cfg.world_impact_strength;
            auto cycle = [](float& value, std::initializer_list<float> steps) {
                float next = *steps.begin();
                for (float v : steps) if (v > value + .001f) { next = v; break; }
                value = next;
            };
            if (row == ImpactMinimum) cycle(value, {5, 8, 12, 16, 20, 30});
            else cycle(value, {0, .25f, .35f, .5f, .75f, 1, 1.5f, 2, 3});
        }
        else if (row == BodyTime) {
            constexpr int steps[] = {0, 30, 60, 120, 300, 600, 1800, -1};
            int k = 0;
            while (k < 8 && steps[k] != g_cfg.body_seconds) ++k;
            g_cfg.body_seconds = steps[k < 8 ? (k + 1) % 8 : 1];
        }
        else if (row == PlayerGore) g_cfg.player_gore = (g_cfg.player_gore + 1) % 3;
        else if (row == GoreTime) {
            constexpr int steps[] = {0, 30, 60, 120, 300, 600};
            int k = 0;
            while (k < 6 && steps[k] != g_cfg.gore_seconds) ++k;
            g_cfg.gore_seconds = steps[k < 6 ? (k + 1) % 6 : 1];
        }
        else if (row == BodyMax) {
            constexpr int steps[] = {0, 5, 10, 20, 30, 50, 75, 100};
            int k = 0;
            while (k < 8 && steps[k] != g_cfg.max_bodies) ++k;
            g_cfg.max_bodies = steps[k < 8 ? (k + 1) % 8 : 1];
        }
        else if (row == YourBleed) cycle(g_cfg.your_bleed, {0.f, 5.f, 10.f, 15.f, 20.f, 30.f, 45.f, 60.f, 90.f, 120.f});
        else if (row == BleedTime) cycle(g_cfg.bleed_seconds, {5.f, 10.f, 15.f, 20.f, 30.f, 45.f, 60.f, 90.f, 120.f});
        else if (row == SurviveSmall || row == SurviveLarge) {
            float& v = row == SurviveSmall ? g_cfg.survive_small : g_cfg.survive_large;
            cycle(v, {0.f, 10.f, 25.f, 50.f, 75.f, 90.f, 100.f});
        }
        else if (bool* f = flag(row)) *f = value != 0;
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
        else if (row == SlowSpeed || row == Cooldown || (row >= AdvLongFrom && row <= AdvFly)) {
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
        save_changed(before);
    }
    refreshed = !todo.empty() || shown.empty() || g_time >= next_refresh;
    if (!refreshed) return;
    next_refresh = g_time + .2;
    if (api) build();
}
} // namespace menu

// ------------------------------------------------------------------ Kerosene menu
// Under Kerosene (no vise-menu), the same rows as Kerosene addon pages: every row made once, then its label,
// visibility and switch kept in step with the VISE rows' text each frame.
namespace kero {
const KeroseneApiV1* api = nullptr;
KeroMenu pages[menu::kPages]{}; // the first is the root
std::array<KeroItem, menu::Count> item{};
std::array<std::string, menu::Count> label;
std::array<int8_t, menu::Count> tog{}, vis{};
std::array<menu::Kind, menu::Count> made_as{}; // its rows are made once: a slider stays one
// a list here cannot get other choices later, so the weapons are picked by pressing
menu::Kind kind(int r) { const auto k = menu::kind(r); return k == menu::Heading || r == menu::TWeapon ? menu::Press : k; }
std::string text_of(int r, const std::string& full) { return made_as[r] == menu::Slider || made_as[r] == menu::List ? menu::row_label(r, full) : full; }
bool built = false;

void reset() { built = false; item.fill(0); for (KeroMenu& p : pages) p = 0; }
void attach(const KeroseneApiV1* a)
{
    if (a && !KEROSENE_API_HAS(a, item_set_description)) {
        logf(VISE_LOG_WARN, "overkill: this Kerosene is too old for Overkill's pages (needs addon ABI 1.1, Kerosene 0.10 or later)");
        a = nullptr;
    }
    if (a != api) { api = a; reset(); }
}
std::string clip(const std::string& t) { return t.size() > 96 ? t.substr(0, 93) + "..." : t; }
const char* text_or(const char* t) { return t ? t : ""; }
void build()
{
    void* c = api->context;
    bool made = true;
    for (int p = 0; p < menu::kPages; ++p) made &= (pages[p] = api->menu_create(c, menu::kPageList[p].title)) != 0;
    if (!made) {
        logf(VISE_LOG_WARN, "overkill: Kerosene would not make Overkill's pages");
        api = nullptr;
        return;
    }
    const auto l = menu::labels();
    for (int r = 0; r < menu::Count; ++r) {
        void* user = reinterpret_cast<void*>(intptr_t(r + 1));
        made_as[r] = kind(r);
        const std::string text = clip(l[r].empty() ? std::string("-") : text_of(r, l[r]));
        const char* about = text_or(menu::describe(r));
        if (made_as[r] == menu::Slider) {
            menu::Slide s{};
            menu::slide(r, s);
            const float v = menu::sent[r] = menu::slide_value(r);
            item[r] = s.whole ? api->add_int(c, pages[menu::page_of(r)], text.c_str(), about, int(v), int(s.lo), int(s.hi), int(s.step), "%d",
                                             reinterpret_cast<KeroIntFn>(&menu::on_toggle), user)
                              : api->add_float(c, pages[menu::page_of(r)], text.c_str(), about, v, s.lo, s.hi, s.step, "%.2f",
                                               reinterpret_cast<KeroFloatFn>(&menu::on_real), user);
        } else if (made_as[r] == menu::List) {
            const auto all = menu::options(r);
            std::vector<const char*> each;
            for (const auto& o : all) each.push_back(o.c_str());
            menu::sent[r] = float(menu::chosen(r));
            item[r] = api->add_list(c, pages[menu::page_of(r)], text.c_str(), about, each.data(), uint32_t(each.size()), menu::chosen(r),
                                    reinterpret_cast<KeroIntFn>(&menu::on_toggle), user);
        } else if (bool* f = menu::flag(r)) {
            item[r] = api->add_toggle(c, pages[menu::page_of(r)], text.c_str(), text_or(menu::describe(r)), *f ? 1 : 0,
                                      reinterpret_cast<KeroToggleFn>(&menu::on_toggle), user);
            tog[r] = *f ? 1 : 0;
        } else {
            item[r] = api->add_action(c, pages[menu::page_of(r)], text.c_str(), text_or(menu::describe(r)),
                                      reinterpret_cast<KeroActionFn>(&menu::on_action), user);
        }
        label[r] = text_of(r, l[r]);
        vis[r] = 1;
        if (l[r].empty() && item[r]) { api->item_set_visible(c, item[r], 0); vis[r] = 0; }
    }
    for (int p = 1; p < menu::kPages; ++p) api->add_link(c, pages[0], menu::kPageList[p].title, menu::kPageList[p].about, pages[p]);
    built = true;
    logf(VISE_LOG_INFO, "overkill: settings pages added to Kerosene (Addons > Overkill)");
}
void sync()
{
    if (!api) return;
    if (!built) { build(); if (!built) return; }
    if (!menu::refreshed) return;
    void* c = api->context;
    auto l = menu::labels();
    for (int r = 0; r < menu::Count; ++r) {
        if (!item[r]) continue;
        l[r] = text_of(r, l[r]);
        if (const auto is = kind(r); is == made_as[r] && (is == menu::Slider || is == menu::List)) {
            const float now = menu::value_of(r);
            menu::Slide s{};
            if (std::fabs(now - menu::sent[r]) >= .001f) {
                menu::sent[r] = now;
                if (is == menu::List) api->item_set_list(c, item[r], int(now));
                else if (menu::slide(r, s) && s.whole) api->item_set_int(c, item[r], int(now));
                else api->item_set_float(c, item[r], now);
            }
        }
        if (l[r] != label[r]) {
            if (!l[r].empty()) {
                api->item_set_label(c, item[r], clip(l[r]).c_str());
                api->item_set_description(c, item[r], text_or(menu::describe(r)));
            }
            label[r] = l[r];
        }
        const int8_t v = l[r].empty() ? 0 : 1;
        if (v != vis[r]) { api->item_set_visible(c, item[r], v); vis[r] = v; }
        if (bool* f = menu::flag(r)) {
            const int8_t t = *f ? 1 : 0;
            if (t != tog[r]) { api->item_set_toggle(c, item[r], t); tog[r] = t; }
        }
    }
}
} // namespace kero

// ------------------------------------------------------------------ setup guide
// A window over the game that walks through the main settings, one step at a time, using the menu's own rows
// (their text, explanation and press), so a choice here is the same as one in the menu. Opens by itself once,
// on the first run, and from the menu any time. Drawn with ViceHook's overlay (Kerosene's ViceHook, or VISE's
// ViceHook bridge). Keyboard: arrows, Enter, Backspace, Esc. Pad: d-pad, A, B.
namespace guide {
using namespace menu;
struct Step { const char* title; const char* text; std::vector<int> rows; };
const std::vector<Step>& steps()
{
    static const std::vector<Step> s = [] {
        auto from = [](std::vector<int> v, int first, int last) { for (int r = first; r <= last; ++r) v.push_back(r); return v; };
        std::vector<Step> v = {
            {"What do you want?",
             "Turn each part of Overkill on or off.",
             {Enabled, Wounds, PlayerGore, KillCam}},
            {"Dismemberment",
             "Pick a starting point. You can stop there: the next page is optional.",
             {TuneRealism, TuneScaled, TuneOverkill, Animals}},
            {"Weapon tuning (optional)",
             "Pick a weapon, then what it takes off.",
             from({}, TMode, TFallMin)},
            {"Jason and Lucia",
             "Only used with Gore on you on.",
             from({}, YourBleed, YFallMin)},
            {"Injuries",
             "What happens to people who are badly hurt.",
             {SurviveSmall, SurviveLarge, BleedTime, Dying}},
            {"Crashes and impacts",
             "Extra damage, and getting out of moving cars.",
             {WorldDamage, WorldStrength, OccupantStrength, ImpactMinimum, ExitMomentum}},
            {"Dismemberment from impacts",
             "Pick an impact, then what it does.",
             from({}, ImpactType, ImpactReset)},
            {"Bodies and blood",
             "How long bodies, gore and blood stay.",
             {BodyTime, BodyMax, GoreTime, Blood}},
            {"Kill cam",
             "How it looks and how often it plays.",
             from({}, CamRange, AdvFly)},
            {"Kill types",
             "Pick a kind of kill, then set its kill cam.",
             from({}, CamKind, CamLast)},
            {"Presets and files",
             "Save this setup to a slot if you like. It is already in use.",
             from({}, PresetSlot, Logging)},
            {"Ready",
             "Your settings are saved. Change them any time in the Overkill menu pages.",
             {}},
        };
        return v;
    }();
    return s;
}

// A page with more rows than fit shows some of them: where those start, moved no further than the chosen row needs.
constexpr int kRoom = 7;
int first_row(int top, int chosen_row, int rows)
{
    if (rows <= kRoom) return 0;
    if (chosen_row < rows) top = std::clamp(top, chosen_row - kRoom + 1, chosen_row);
    return std::clamp(top, 0, rows - kRoom);
}

bool is_open = false;
int step = 0, sel = 0, top_row = 0;
bool auto_tried = false;
double flash_until = 0;
std::string flash;
enum Key { KUp, KDown, KLeft, KRight, KOk, KBack, KClose, KCount };
bool prev[KCount]{};
double next_repeat[KCount]{};
// Keys and pad buttons as ViceHook's key handler sees them: under ViceHook, blocking the game's keyboard (below)
// also hides it from GetAsyncKeyState, but the handler still gets every key, and pad buttons as VK_GAMEPAD_*.
bool g_key[256]{};
bool g_handler = false;
void on_key(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL up)
{
    if (key < 256) g_key[key] = !up;
}
// The game's own controls, turned off each frame while the guide is open, as VISE's menu does while it is open
// (the same set, pads 0 and 2). Under Kerosene, ViceHook's blockGameInput also holds the keyboard and pad.
constexpr int32_t kControls[] = {-1860390754, 1141111167, -1384133541, 1710877787, 1138488863, 814057702, -69749786, -875187602, 285921746, 1662638961, 97156178, -1503741260, -558677229, -944425974, 359624985, 1840825903, 2080465600, 1291350480, -578604409, 1477198963, -824104112, -640622144, -1879280170, -822242784, -17122892, 130948705, -128997553, 559666674, 1925351654, -485697785, -1404316431, -1220818313, -719620017, -562475458, -197984200, -674562833, 1671483992, 1708280984};
void disable_controls()
{
    for (int32_t pad : {0, 2})
        for (int32_t c : kControls) g_inv.invoke_void(vise::natives::PAD::DISABLE_CONTROL_ACTION, pad, c, true);
}
void hook_keys(bool on)
{
    if (on == g_handler) return;
    if (on && vh::api.keyboardHandlerRegister) { vh::api.keyboardHandlerRegister(on_key); g_handler = true; }
    else if (!on && g_handler) {
        if (vh::api.keyboardHandlerUnregister) vh::api.keyboardHandlerUnregister(on_key);
        g_handler = false;
        std::memset(g_key, 0, sizeof g_key);
    }
}

bool available() { return vh::api.can_draw(); }
void open()
{
    if (!available()) return;
    is_open = true;
    step = 0;
    sel = 0;
    top_row = 0;
    for (bool& p : prev) p = true; // the key that opened it does not act at once
    hook_keys(true);
}
void close()
{
    is_open = false;
    hook_keys(false);
    if (!g_setup_done) {
        g_setup_done = true;
        own_write([] { WritePrivateProfileStringA("overkill", "SetupDone", "2", g_ini); });
    }
}

// a row's menu text without the menu's "(press ...)" hints, and with its switch state
std::string shown_text(int r, const std::string& l)
{
    std::string t = l;
    for (size_t p; (p = t.find(" (press")) != std::string::npos;) {
        const size_t e = t.find(')', p);
        t.erase(p, e == std::string::npos ? std::string::npos : e - p + 1);
    }
    const size_t b = t.find_first_not_of(' ');
    t = b == std::string::npos ? std::string() : t.substr(b);
    if (bool* f = flag(r)) t += *f ? ":  On" : ":  Off";
    return t;
}

struct Entry { int row; int kind; std::string text; }; // kind 0 row, 1 next/finish, 2 back, 3 close
std::vector<Entry> entries(const std::array<std::string, Count>& l)
{
    std::vector<Entry> e;
    const Step& s = steps()[step];
    for (int r : s.rows) if (!l[r].empty()) e.push_back({r, 0, shown_text(r, l[r])});
    const bool last = step + 1 == int(steps().size());
    e.push_back({-1, 1, last ? "Finish" : "Next"});
    if (step > 0) e.push_back({-1, 2, "Back"});
    if (!last) e.push_back({-1, 3, "Close"});
    return e;
}

bool focused()
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
void poll(bool down[KCount])
{
    const bool f = focused();
    auto k = [f](int vk) { return g_key[vk] || (f && (GetAsyncKeyState(vk) & 0x8000) != 0); };
    down[KUp] = k(VK_UP) || g_key[0xCB] || g_key[0xD3];    // VK_GAMEPAD_DPAD_UP, left stick up
    down[KDown] = k(VK_DOWN) || g_key[0xCC] || g_key[0xD4];
    down[KLeft] = k(VK_LEFT) || g_key[0xCD] || g_key[0xD6];
    down[KRight] = k(VK_RIGHT) || g_key[0xCE] || g_key[0xD5];
    down[KOk] = k(VK_RETURN) || g_key[0xC3];               // VK_GAMEPAD_A
    down[KBack] = k(VK_BACK) || g_key[0xC4];               // VK_GAMEPAD_B
    down[KClose] = k(VK_ESCAPE);
    VhPad p{};
    if (vh::api.getPadState && vh::api.getPadState(&p)) {
        down[KUp] |= (p.buttons & 0x0001) != 0 || p.thumbLY > 16000;
        down[KDown] |= (p.buttons & 0x0002) != 0 || p.thumbLY < -16000;
        down[KLeft] |= (p.buttons & 0x0004) != 0 || p.thumbLX < -16000;
        down[KRight] |= (p.buttons & 0x0008) != 0 || p.thumbLX > 16000;
        down[KOk] |= (p.buttons & 0x1000) != 0;   // A / cross
        down[KBack] |= (p.buttons & 0x2000) != 0; // B / circle
    }
}
// pressed this frame, with repeats while up/down/left/right are held
bool pressed(int k, const bool down[KCount])
{
    const double now = GetTickCount64() / 1000.0;
    bool hit = false;
    if (down[k] && !prev[k]) { hit = true; next_repeat[k] = now + .4; }
    else if (down[k] && k <= KRight && now >= next_repeat[k]) { hit = true; next_repeat[k] = now + .12; }
    return hit;
}

void press_row(int r, int way) // way: -1 left, 1 right, 0 Enter
{
    void* user = reinterpret_cast<void*>(intptr_t(r + 1));
    Slide s{};
    if (way && kind(r) == Slider && slide(r, s)) on_real(user, std::clamp(slide_value(r) + float(way) * s.step, s.lo, s.hi));
    else if (way && kind(r) == List) { const int n = int(options(r).size()); on_toggle(user, (chosen(r) + way + n) % n); }
    else if (bool* f = flag(r)) on_toggle(user, *f ? 0 : 1);
    else on_action(user);
    if (const int same = same_row(r); same >= TuneRealism && same <= TuneOverkill) {
        flash = std::string(kStyleNames[same - TuneRealism]) + " loaded";
        flash_until = g_time + 2.5;
    }
}
void go(int to)
{
    if (to >= int(steps().size())) { close(); return; }
    step = (std::max)(0, to);
    sel = 0;
    top_row = 0;
}

float text_width(const std::string& t, float size)
{
    const float w = vh::api.getTextWidth ? vh::api.getTextWidth(t.c_str(), size) : 0.f;
    return w > 0.f ? w : float(t.size()) * size * .3f;
}
std::vector<std::string> wrap(const std::string& text, float size, float max_w)
{
    std::vector<std::string> out;
    std::string line, word;
    auto flush_word = [&] {
        if (word.empty()) return;
        const std::string tryline = line.empty() ? word : line + " " + word;
        if (!line.empty() && text_width(tryline, size) > max_w) { out.push_back(line); line = word; }
        else line = tryline;
        word.clear();
    };
    for (char ch : text) {
        if (ch == ' ') flush_word();
        else word += ch;
    }
    flush_word();
    if (!line.empty()) out.push_back(line);
    return out;
}

void draw(const std::vector<Entry>& e)
{
    auto& d = vh::api;
    const float x = .27f, w = .46f, y = .13f, h = .74f, pad = .02f, inner = w - 2 * pad;
    d.drawRect(x, y, w, h, 0x0C0E13EEu);
    d.drawRect(x, y, w, .006f, 0xB3202AFFu);
    char head[64];
    std::snprintf(head, sizeof head, "OVERKILL SETUP   %d / %d", step + 1, int(steps().size()));
    d.drawText(head, x + pad, y + .022f, .015f, 0x8A909CFFu, 0);
    const Step& s = steps()[step];
    d.drawText(s.title, x + pad, y + .045f, .03f, 0xFFFFFFFFu, 0);
    float cy = y + .095f;
    for (const auto& line : wrap(s.text, .018f, inner)) { d.drawText(line.c_str(), x + pad, cy, .018f, 0xD2D6DEFFu, 0); cy += .025f; }
    cy += .02f;
    int rows = 0;
    for (const Entry& x : e) rows += x.kind == 0;
    top_row = first_row(top_row, sel, rows);
    if (rows > kRoom) {
        char part[32];
        std::snprintf(part, sizeof part, "%d to %d of %d", top_row + 1, top_row + kRoom, rows);
        d.drawText(part, x + w - pad, y + .055f, .015f, 0x8A909CFFu, 2);
    }
    for (int i = 0; i < int(e.size()); ++i) {
        if (e[i].kind == 0 && (i < top_row || i >= top_row + kRoom)) continue;
        const bool on = i == sel;
        const float rh = .036f;
        if (e[i].kind != 0 && (i == 0 || e[i - 1].kind == 0)) cy += .012f; // a gap before the buttons
        if (on) {
            d.drawRect(x + pad - .006f, cy - .006f, inner + .012f, rh, 0x2A303CFFu);
            d.drawRect(x + pad - .006f, cy - .006f, .003f, rh, 0xB3202AFFu);
        }
        const uint32_t col = e[i].kind == 0 ? (on ? 0xFFFFFFFFu : 0xC8CCD4FFu) : (on ? 0xFFFFFFFFu : 0x9CA3B0FFu);
        d.drawText(e[i].text.c_str(), x + pad + .006f, cy, .02f, col, 0);
        cy += rh + .004f;
    }
    // what the chosen row does
    const char* about = nullptr;
    if (sel < int(e.size())) {
        if (e[sel].kind == 0) about = describe(e[sel].row);
        else if (e[sel].kind == 1) about = step + 1 == int(steps().size()) ? "Finish setup." : "Next.";
        else if (e[sel].kind == 2) about = "Back.";
        else about = "Close setup. Changes are saved.";
    }
    float ay = y + h - .155f;
    if (about) {
        int n = 0;
        for (const auto& line : wrap(about, .016f, inner)) {
            if (++n > 4) break;
            d.drawText(line.c_str(), x + pad, ay, .016f, 0xA7AEBBFFu, 0);
            ay += .022f;
        }
    }
    if (g_time < flash_until) d.drawText(flash.c_str(), x + w - pad, y + .022f, .015f, 0x7CD992FFu, 2);
    d.drawText("Move: up / down   Change: left / right   Select: Enter / A   Back: Backspace / B   Close: Esc",
               x + w / 2, y + h - .032f, .014f, 0x707786FFu, 1);
}

void tick()
{
    if (!is_open && !g_setup_done && !auto_tried && g_time > 20 && !slowmo::active && available()) {
        // the first run: open once the player is in the world, not on a loading screen
        const auto player = vise::game::Player::local(g_inv).ped_handle();
        if (player.valid() && !g_inv.call<bool>(vise::natives::CAMERA::IS_SCREEN_FADED_OUT) &&
            !g_inv.call<bool>(vise::natives::DLC::GET_IS_LOADING_SCREEN_ACTIVE)) {
            auto_tried = true;
            open();
            if (vh::api.showNotification) vh::api.showNotification("Overkill setup - Esc to close.");
        }
    }
    if (!is_open) return;
    if (!available()) { is_open = false; hook_keys(false); return; }
    if (vh::api.blockGameInput) vh::api.blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
    if (vh::api.blockGameKey) // VISE 0.7.0+: keep every key and mouse button from the game while the guide is open
        for (int vk = 1; vk < 256; ++vk) vh::api.blockGameKey(vk);
    disable_controls();
    const auto l = labels();
    auto e = entries(l);
    sel = std::clamp(sel, 0, int(e.size()) - 1);
    bool down[KCount]{};
    poll(down);
    bool hit[KCount];
    for (int k = 0; k < KCount; ++k) hit[k] = pressed(k, down);
    for (int k = 0; k < KCount; ++k) prev[k] = down[k];
    if (hit[KClose]) { close(); return; }
    if (hit[KUp]) sel = (sel + int(e.size()) - 1) % int(e.size());
    if (hit[KDown]) sel = (sel + 1) % int(e.size());
    const Entry cur = e[sel];
    if (hit[KBack]) { if (step > 0) go(step - 1); else { close(); return; } }
    else if (hit[KOk] || hit[KLeft] || hit[KRight]) {
        if (cur.kind == 0) press_row(cur.row, hit[KOk] ? 0 : hit[KLeft] ? -1 : 1);
        else if (hit[KLeft] && !hit[KOk]) { if (step > 0) go(step - 1); }
        else if (cur.kind == 1) { go(step + 1); if (!is_open) return; }
        else if (cur.kind == 2) go(step - 1);
        else if (hit[KOk]) { close(); return; }
    }
    draw(entries(l));
}
} // namespace guide

// ------------------------------------------------------------------ lifecycle

bool g_started = false;
bool g_bundled = false;
bool g_deferring = false;   // bundled copy standing down for the standalone plugin
double g_defer_check = -1;
bool g_own_timer = false;   // this copy lifts the engine's minimum slowed step itself (standalone, or a bundling
                            // host that does not do it)
double g_timer_retry = 0;
constexpr char kBodiesHandover[] = "OVERKILL_BODIES"; // bodies::hand_over, from a copy that was unloaded
bool g_bodies_taken = false; // looked for that already
bool g_switches_on = false; // the game's own gore switches (native_gore)
constexpr wchar_t kStandaloneMarker[] = L"OVERKILL_STANDALONE_ACTIVE";
// Which bundled copy runs when the standalone plugin is absent: the first to claim it (its module address).
constexpr wchar_t kBundledMarker[] = L"OVERKILL_BUNDLED_ACTIVE";

HMODULE own_module()
{
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&g_started), &m);
    return m;
}
// True if this bundled copy holds (or now takes) the claim; false if another loaded copy holds it.
bool claim_bundled()
{
    wchar_t v[32]{}, mine[32];
    std::swprintf(mine, 32, L"%llX", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(own_module())));
    if (GetEnvironmentVariableW(kBundledMarker, v, 32) > 0 && std::wcscmp(v, mine) != 0) {
        // held by another copy: still loaded? (a module that went without releasing it leaves a stale claim)
        HMODULE other = nullptr;
        const auto addr = static_cast<uintptr_t>(std::wcstoull(v, nullptr, 16));
        if (addr && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       reinterpret_cast<LPCWSTR>(addr), &other) &&
            reinterpret_cast<uintptr_t>(other) == addr)
            return false;
    }
    SetEnvironmentVariableW(kBundledMarker, mine);
    return true;
}
void release_bundled()
{
    wchar_t v[32]{}, mine[32];
    std::swprintf(mine, 32, L"%llX", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(own_module())));
    if (GetEnvironmentVariableW(kBundledMarker, v, 32) > 0 && std::wcscmp(v, mine) == 0)
        SetEnvironmentVariableW(kBundledMarker, nullptr);
}

void drop_menu()
{
    if (menu::api) {
        for (auto it : menu::items) if (it) menu::api->remove_item(it);
    }
    menu::remove_pages(menu::api);
    menu::api = nullptr;
    menu::items.fill(0);
    menu::shown.clear();
}

bool standalone_active()
{
    wchar_t v[4];
    return GetEnvironmentVariableW(kStandaloneMarker, v, 4) > 0;
}

// The bite, in the copy that is running.
int64_t bite_here(const vise::NativeHandle& ped, const vise::NativeHandle& attacker, const vise::Vec3& at, float radius,
                  uint32_t flags)
{
    if (!g_cfg.enabled) return 0;
    if (!game::available) return -1;
    if (!ped.valid() || !(radius > 0.f) || !std::isfinite(radius) || !std::isfinite(at.x) || !std::isfinite(at.y) ||
        !std::isfinite(at.z))
        return 0;
    const auto player = vise::game::Player::local(g_inv).ped_handle();
    if (player.valid() && ped.lo == player.lo && ped.hi == player.hi) return 0;
    if (!g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, ped) || !g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, ped))
        return 0;
    if (spared(ped)) return 0; // the player, their companion, actual story characters
    // the ped's (and the attacker's) pool ids: the dismemberment request takes those
    game::Pool pool{};
    if (!game::read_pool(pool)) return -1;
    if (g_peds.size() < pool.capacity) g_peds.resize(pool.capacity);
    uint32_t index = 0, id = game::invalid_ped, by = game::invalid_ped;
    for (uint32_t i = 0; i < pool.capacity && (id == game::invalid_ped || (attacker.valid() && by == game::invalid_ped)); ++i) {
        uint32_t pid = 0;
        if (!game::pool_id(pool, i, pid)) continue;
        vise::NativeHandle h{};
        if (!game::to_handle(reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride)), h)) continue;
        if (h.lo == ped.lo && h.hi == ped.hi) { index = i; id = pid; }
        if (attacker.valid() && h.lo == attacker.lo && h.hi == attacker.hi) by = pid;
    }
    if (id == game::invalid_ped) return 0;
    Tracked& t = g_peds[index];
    if (t.id != id) { // not seen by the scan yet
        owned_forget(t.self);
        t = Tracked{};
        t.id = id;
        t.max_health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, ped);
        t.health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, ped);
        t.self = ped;
        if (t.health <= 0) t.dead_at = g_time; // a body: later hits on it count as such
    }
    // in reach: the torso means the whole body; otherwise every listed part whose bone is close
    uint64_t limbs = 0;
    bool whole = false;
    const float r2 = radius * radius;
    for (const auto& b : kBones) {
        vise::Vec3 p{};
        if (!bone_position(ped, b.bone, p)) continue;
        const float dx = p.x - at.x, dy = p.y - at.y, dz = p.z - at.z;
        if (dx * dx + dy * dy + dz * dz > r2) continue;
        if (b.limb < 0) whole = true;
        else limbs |= 1ull << b.limb;
    }
    if (whole) limbs = game::burst_mask;
    else {
        // a whole arm or leg in reach takes its lower parts with it; a forearm or calf its hand or foot
        auto covers = [&](int upper, int a, int b) { if (limbs & (1ull << upper)) limbs &= ~((1ull << a) | (1ull << b)); };
        covers(game::LUpperArm, game::LHand, game::LForearm);
        covers(game::RUpperArm, game::RHand, game::RForearm);
        covers(game::LThigh, game::LFoot, game::LCalf);
        covers(game::RThigh, game::RFoot, game::RCalf);
        covers(game::LForearm, game::LHand, game::LHand);
        covers(game::RForearm, game::RHand, game::RHand);
        covers(game::LCalf, game::LFoot, game::LFoot);
        covers(game::RCalf, game::RFoot, game::RFoot);
    }
    limbs &= ~t.cut;
    t.hold_until = g_time + 1.5;
    if (!limbs) {
        if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: bite (%.2f m): nothing (more) in reach", radius);
        return 0;
    }
    const int32_t health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, ped);
    const int result = game::submit(id, by, limbs, cut_push::make({}, whole ? 4.8f : 3.2f, .2f));
    if (g_cfg.log)
        logf(result >= 0 ? VISE_LOG_INFO : VISE_LOG_WARN, "overkill: bite (%.2f m): limbs 0x%llX%s: %s", radius,
             static_cast<unsigned long long>(limbs), whole ? " (whole body)" : "",
             result == 1 ? "accepted" : result == 0 ? "rejected" : result == -1 ? "unavailable" : "faulted (disabled)");
    if (result != 1) return result < 0 ? result : 0;
    t.cut |= limbs;
    ++g_bursts;
    const bool alive = health > 0;
    queue_aftermath(ped, limbs, whole, alive);
    if ((flags & OVERKILL_BITE_KILL) && alive) {
        // as fatal cuts do: a tick after the cut, once the dismemberment request has gone through
        if (!g_falls.empty() && g_falls.back().ped.lo == ped.lo && g_falls.back().ped.hi == ped.hi) g_falls.back().kill = true;
        else kill_now(ped);
    }
    return static_cast<int64_t>(limbs);
}
int64_t VISE_CALL bite_abi(const OverkillHandle* ped, const OverkillHandle* attacker, const OverkillVec3* at, float radius,
                           uint32_t flags)
{
    if (!ped || !at) return 0;
    return bite_here(vise::NativeHandle{ped->lo, ped->hi}, vise::NativeHandle{attacker ? attacker->lo : 0, attacker ? attacker->hi : 0},
                     vise::Vec3{at->x, at->y, at->z}, radius, flags);
}
const OverkillGoreV1 g_gore_table{sizeof(OverkillGoreV1), OVERKILL_GORE_REVISION_CURRENT, &bite_abi};

} // namespace

// plugins\overkill.ini beside the given module (the .asi that hosts Overkill)
inline void ini_beside(HMODULE module, char* out, size_t size)
{
    wchar_t wpath[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(module, wpath, MAX_PATH * 2);
    std::wstring p(wpath, n);
    p.resize(p.find_last_of(L"\\/"));
    // VISE reloads a shadow DLL in plugins/.vise-hot. Settings still belong to plugins,
    // otherwise live menu changes disappear on the next normal game launch.
    const auto parent = p.find_last_of(L"\\/");
    if (parent != std::wstring::npos && _wcsicmp(p.c_str()+parent+1,L".vise-hot") == 0) p.resize(parent);
    p += L"\\overkill.ini";
    WideCharToMultiByte(CP_ACP, 0, p.c_str(), -1, out, static_cast<int>(size), nullptr, nullptr);
}

// image_base 0: find larp-image-*.dll. Returns false (and logs why) if Overkill cannot run.
// bundled: a plugin that builds this file in. host_owns_timer: that host lifts the engine's minimum slowed step
// itself, asking kill_cam_running(); otherwise the running copy does it.
inline bool start(const vise_host_api_v1* host, uintptr_t image_base, const char* ini_path, bool bundled,
                  bool host_owns_timer = true)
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
    for (const auto& l : places::kLists) // before the game gets that far
        logf(VISE_LOG_INFO, "%s: room for script-made things, %s to %u: %s", who, l.name, l.want, places::raise(g_base, l));
    if (!game::verify()) {
        logf(VISE_LOG_ERROR, "%s: game code differs from 1.0.2.1 (dismemberment signatures); disabled", who);
        return false;
    }
    if (!bundled) SetEnvironmentVariableW(kStandaloneMarker, L"1");
    g_own_timer = !bundled || !host_owns_timer;
    if (!bundled) fine_time::install();
    g_started = true;
    logf(VISE_LOG_INFO, "%s %s: dismemberment signatures verified; tuning=%s kill_cam=%d dying=%d",
         who, kVersion, kModeKeys[g_tune.mode], g_cfg.kill_cam, g_cfg.dying);
    return true;
}

// How full the game's lists of script-made things are (places.hpp): logged once they exist and at every further tenth.
inline void places_tick()
{
    static double next = 0;
    static int told = -1;
    if (g_time < next) return;
    next = g_time + 1;
    const int now = places::tenths(g_base);
    if (now <= told) return;
    told = now;
    places::Table t[places::kMany];
    for (int i = 0; i < places::kMany; ++i) t[i] = places::look(g_base, places::kLists[i]);
    logf(now >= 8 ? VISE_LOG_WARN : VISE_LOG_INFO, "overkill: script-made things %d of %d, entries %d of %d, handles %d of %d",
         t[0].used, t[0].many, t[1].used, t[1].many, t[2].used, t[2].many);
}

// Keeps the game's loaded gore effects at the wanted lifetime (gore_life.hpp). The file can come and go as the game
// streams it, so it is looked up before every write.
inline void loose_gore_tick(int seconds, bool now = false)
{
    static gore_life::State state;
    static double next = 0;
    static int code = -1; // the game code the lookup relies on: 1 as expected, 0 not
    if (code < 0) {
        if (!g_base || (!seconds && !now)) return;
        code = gore_life::verify(g_base) ? 1 : 0;
        if (!code) logf(VISE_LOG_WARN, "overkill: gore lifetime unavailable: game code differs");
    }
    if (!code || (!now && g_time < next)) return;
    next = g_time + .5;
    if (!seconds && !state.seconds) return;
    const uintptr_t before = state.file;
    state.look(gore_life::find_file(g_base));
    if (state.file && state.file != before)
        logf(VISE_LOG_INFO, state.usable ? "overkill: gore effects found (%d values)" : "overkill: gore effects are not as expected; left alone (%d)", int(state.edits.size()));
    if (state.usable && state.seconds != float(seconds)) {
        state.set(float(seconds));
        logf(VISE_LOG_INFO, seconds ? "overkill: loose gore stays %d s" : "overkill: loose gore back to the game's lifetime (%d)", seconds);
    }
}

inline void tick(double dt)
{
    if (!g_started) return;
    g_time += dt;
    if (g_bundled && g_time >= g_defer_check) {
        // one copy runs: the standalone plugin if loaded, else the first bundled copy to claim it
        g_defer_check = g_time + 1;
        const bool standalone = standalone_active();
        const bool defer = standalone || !claim_bundled();
        static bool reported = false;
        if (defer != g_deferring || !reported) {
            reported = true;
            if (defer != g_deferring) {
                g_deferring = defer;
                if (defer) { // let go of the camera, the game speed and the keyboard too
                    vehicle_impacts::clear(); slowmo::stop(); drop_menu(); fine_time::remove();
                    guide::is_open = false; guide::hook_keys(false);
                }
            }
            logf(VISE_LOG_INFO, !defer ? "overkill (bundled): running (no other copy of Overkill is)"
                 : standalone ? "overkill (bundled): standalone overkill.asi is loaded; the bundled copy stands down"
                              : "overkill (bundled): another plugin's copy of Overkill is running; this copy stands down");
        }
    }
    if (g_own_timer && !g_deferring && !fine_time::ready && g_time >= g_timer_retry) {
        g_timer_retry = g_time + 5; // another copy may still hold the sites for a moment
        fine_time::install();
    }
    {
        // The game's own gore switches follow Dismemberment (and stand down with the bundled copy).
        static bool full = false, late = false, cuts = false; // as switched on: a preset or an ini edit can change them
        const bool want = !g_deferring && game::available;
        if (g_switches_on && (!want || cuts != g_cfg.enabled || full != g_cfg.full_limbs || late != g_cfg.post_mortem)) {
            native_gore::disable();
            g_switches_on = false;
        }
        if (want && !g_switches_on) {
            full = g_cfg.full_limbs;
            late = g_cfg.post_mortem;
            cuts = g_cfg.enabled;
            if (cuts) native_gore::enable(full, late, bullet_roll());
            else native_gore::block();
            g_switches_on = true;
        }
        if (want && g_cfg.fatal_cuts) mortal_hook::enable();
        else mortal_hook::disable();
    }
    if (!g_deferring) places_tick();
    loose_gore_tick(!g_deferring && game::available ? g_cfg.gore_seconds : 0);
    if (g_deferring) return;
    if (!g_bodies_taken) {
        g_bodies_taken = true;
        static char text[32767];
        if (const DWORD n = GetEnvironmentVariableA(kBodiesHandover, text, 32767); n > 0 && n < 32767) {
            bodies::take_over(text);
            SetEnvironmentVariableA(kBodiesHandover, nullptr);
        }
    }
    menu::tick();
    kero::sync();
    guide::tick();
    if (!game::available) { vehicle_impacts::clear(); slowmo::stop(); bodies::tick(false); return; }
    slowmo::tick();
    aftermath_tick();
    vehicle_impacts::tick();
    wounds::tick(); // before the scan, which forgets who did the damage
    scan();
    bleed_tick(); // after the scan: it tops survivors up, which would hide the hits on them
    grip_tick();
    leave_downed_tick();
    player_gore::tick(g_inv.call<bool>(vise::natives::DLC::GET_IS_LOADING_SCREEN_ACTIVE), g_inv.call<bool>(vise::natives::CAMERA::IS_SCREEN_FADED_OUT));
    if (const float a = player_gore::cover(); !black_window::set(a) && a > 0 && vh::api.load() && vh::api.drawRect) vh::api.drawRect(0, 0, 1, 1, uint32_t(a * 255.f)); // 0xRRGGBBAA
    bodies::tick();
}

// Kerosene's addon table (kerosene_addon_init), or NULL when it goes (kerosene_addon_shutdown).
inline void kerosene_attach(const KeroseneApiV1* api) { kero::attach(api); }

// For a host that bundles Overkill and owns the engine's minimum slowed step: true while the kill cam runs,
// when that minimum should be made tiny so the slowed world moves every frame.
inline bool kill_cam_running() { return g_started && !g_deferring && slowmo::active; }

inline void stop()
{
    if (g_started && !g_deferring) player_gore::stop();
    black_window::stop();
    vehicle_impacts::clear();
    mortal_hook::disable();
    fire_voice::allow(false);
    native_gore::disable();
    g_switches_on = false;
    loose_gore_tick(0, true);
    slowmo::stop();
    fine_time::remove();
    drop_menu();
    guide::is_open = false;
    guide::hook_keys(false);
    kero::reset();
    g_falls.clear();
    g_bleeders.clear();
    wounds::clear();
    if (g_started && !g_deferring) {
        const std::string left = bodies::hand_over();
        if (!left.empty()) SetEnvironmentVariableA(kBodiesHandover, left.c_str());
    }
    bodies::g_bodies.clear();
    g_bodies_taken = false;
    if (g_started && !g_bundled) SetEnvironmentVariableW(kStandaloneMarker, nullptr);
    if (g_started && g_bundled) release_bundled();
    g_started = false;
}

// This copy's gore table if it is the one running, else NULL (see OVERKILL_EXPORT_GORE_API).
inline const OverkillGoreV1* gore_table() { return g_started && !g_deferring ? &g_gore_table : nullptr; }

// Bite through whichever copy of Overkill is running: this one, or another module's (standalone overkill.asi or
// another plugin that bundles it). Returns as OverkillGoreV1::bite; -1 if no copy is running. Game thread only.
inline int64_t bite(const vise::NativeHandle& ped, const vise::NativeHandle& attacker, const vise::Vec3& at, float radius,
                    uint32_t flags = 0)
{
    if (g_started && !g_deferring) return bite_here(ped, attacker, at, radius, flags);
    const HMODULE self = own_module();
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return -1;
    const OverkillGoreV1* api = nullptr;
    MODULEENTRY32W me{};
    me.dwSize = sizeof me;
    for (BOOL ok = Module32FirstW(snap, &me); ok && !api; ok = Module32NextW(snap, &me)) {
        if (me.hModule == self) continue;
        const auto get = reinterpret_cast<OverkillGoreGetV1>(GetProcAddress(me.hModule, "overkill_gore_get_v1"));
        const OverkillGoreV1* t = get ? get() : nullptr;
        if (t && t->version >= 1 && t->size >= sizeof(OverkillGoreV1) && t->bite) api = t;
    }
    CloseHandle(snap);
    if (!api) return -1;
    const OverkillHandle p{ped.lo, ped.hi}, a{attacker.lo, attacker.hi};
    const OverkillVec3 w{at.x, at.y, at.z};
    return api->bite(&p, &a, &w, radius, flags);
}

} // namespace overkill

// Put this once, at file scope, in the .cpp of every plugin that builds Overkill in, so other plugins can find
// the running copy's gore table.
#define OVERKILL_EXPORT_GORE_API()                                                                                    \
    extern "C" __declspec(dllexport) const OverkillGoreV1* VISE_CALL overkill_gore_get_v1() { return overkill::gore_table(); }
