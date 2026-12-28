// The built-in tunings: what a hit takes, and how often, compared between them.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#define NOMINMAX
#include <windows.h>
namespace overkill {
struct { bool enabled = true, animals = true, your_tuning = false, part_thresholds = false; float share = .5f, part_share[7]{}; } g_cfg;
char g_ini[MAX_PATH];
const char* g_section = "overkill";
#include "tunings_under_test.hpp"
#include "tuning_use_under_test.hpp"
#include "tuning_file_under_test.hpp"
}
using namespace overkill;
int failures = 0;
void check(bool ok, const char* name) { std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name); if (!ok) ++failures; }
float odds(const Tune& t, int part, float hit) { return t.cut && hit >= t.need[part] ? t.chance : 0.f; }
int main()
{
    bool ordered = true, never_all = true, sane = true, same_bite = true;
    for (int c = PcNone; c <= PcWorld; ++c) {
        const Tune r = class_tune(PClass(c), Realistic), s = class_tune(PClass(c), Rockstar), o = class_tune(PClass(c), Overkill);
        for (int p = 0; p < TpTorso; ++p) for (float hit = .05f; hit <= 1.f; hit += .01f)
            if (!(odds(r, p, hit) <= odds(s, p, hit) && odds(s, p, hit) <= odds(o, p, hit))) { ordered = false; std::printf("  kind %d part %d hit %.2f: %.2f %.2f %.2f\n", c, p, hit, odds(r, p, hit), odds(s, p, hit), odds(o, p, hit)); hit = 2; }
        if (c != PcExplosive && c != PcAnimal && c != PcCrash && c != PcNone && o.chance >= 1.f) never_all = false;
        for (const Tune* t : {&r, &s, &o}) { sane &= t->own && t->chance > 0 && t->chance <= 1 && t->need[TpTorso] <= .6f; for (float n : t->need) sane &= n >= .1f && n <= kNever; }
        if (c == PcAnimal) for (int p = 0; p < kTuneParts; ++p) same_bite &= r.need[p] == o.need[p] && r.chance == o.chance;
    }
    check(ordered, "every kind of hit: Realistic takes no more than Rockstar, Rockstar no more than Overkill");
    check(never_all, "even Overkill leaves some of it to luck, blasts and bites aside");
    check(sane, "all values are usable");
    check(same_bite, "animals are the same in all three");
    const Tune car = class_tune(PcVehicle, Rockstar);
    check(!odds(car, TpThigh, .46f) && odds(car, TpThigh, .94f) == .5f, "Rockstar: a car at 46% leaves the leg on, at 94% it is one in two");
    check(odds(class_tune(PcVehicle, Overkill), TpThigh, .46f) == .8f, "Overkill: the same car mostly takes it");
    check(!class_tune(PcPistol, Realistic).cut && !class_tune(PcCrash, Overkill).cut, "small guns never cut in Realistic, a crash from inside never at all");
    check(odds(class_tune(PcPistol, Rockstar), TpUpperArm, 1) == 0 && odds(class_tune(PcPistol, Overkill), TpUpperArm, .67f) > 0, "Rockstar: no pistol takes a whole arm; Overkill: some do");
    check(odds(class_tune(PcBuck, Rockstar), TpThigh, 1) > odds(class_tune(PcMagnum, Rockstar), TpThigh, 1), "a shotgun up close beats a magnum");
    for (Style s : {Realistic, Rockstar, Overkill}) {
        apply_style(s);
        bool right = g_tune.mode == ModeWeapon;
        for (int w = 0; w < kWeaponCount; ++w) { // a weapon keeps to its type unless it is of another kind
            const Tune& t = g_tune.weapons[w].own ? g_tune.weapons[w] : g_tune.types[kWeapons[w].type];
            const Tune want = class_tune(kWeapons[w].cls, s);
            right &= t.cut == want.cut && t.chance == want.chance && std::equal(t.need, t.need + kTuneParts, want.need) && t.fall_to == want.fall_to;
        }
        check(right, "loaded: every weapon gets the values of its kind");
    }
    { const OnSet on(&g_yours); apply_style(Realistic); }
    apply_style(Overkill);
    check(g_yours.types[TPistol].chance == class_tune(PcPistol, Realistic).chance && !g_yours.types[TPistol].cut && g_tune.types[TPistol].cut && g_set == &g_tune, "a starting point for Jason and Lucia leaves everyone else's, and the reverse");
    // who is hit decides whose tuning counts
    g_cfg.your_tuning = false;
    check(&effective_on(true, TPistol, -1) == &g_tune.types[TPistol], "without a tuning of their own they go by everyone's");
    g_cfg.your_tuning = true;
    check(&effective_on(true, TPistol, -1) == &g_yours.types[TPistol] && &effective_on(false, TPistol, -1) == &g_tune.types[TPistol] && &effective_on(true, TVehicle, -1) == &g_yours.types[TVehicle], "with one, only they go by it, for cars as well");
    bool same = true;
    for (int m = 0; m < 3; ++m) { // it starts as what you had, in every mode
        apply_style(Rockstar);
        g_tune.mode = m;
        g_tune.simple.need[0] = .77f;
        copy_to_yours();
        for (int t = 0; t < kTypes; ++t) for (int w = -1; w < kWeaponCount; ++w) {
            if (t == TAnimal || (w >= 0 && kWeapons[w].type != t)) continue;
            const Tune &a = effective_on(false, t, w), &b = effective_on(true, t, w);
            same &= a.cut == b.cut && a.chance == b.chance && a.fall_to == b.fall_to && std::equal(a.need, a.need + kTuneParts, b.need);
        }
        same &= g_yours.mode == ModeWeapon;
    }
    check(same, "it starts as a copy of everyone's, whichever way that is tuned");
    // the file, through Windows' own INI calls
    GetFullPathNameA("tunings_test.ini", MAX_PATH, g_ini, nullptr);
    DeleteFileA(g_ini);
    auto put = [](const char* k, const char* v) { WritePrivateProfileStringA(g_section, k, v, g_ini); };
    auto near_to = [](float a, float b) { return std::fabs(a - b) < .006f; };
    put("Type.Pistols", "cut head=0.45 hand=0.10 forearm=0.15 upperarm=0.30 foot=0.10 calf=0.15 thigh=0.35 torso=0.35 falloff=off chance=0.65");
    read_tuning();
    check(!g_cfg.your_tuning && !g_yours_made && near_to(effective_on(true, TPistol, -1).chance, .65f), "an older file: Jason and Lucia go by the tuning in it");
    int keys = 0;
    write_tuning([&](const char* k, const char*) { keys += std::strncmp(k, "Your.", 5) == 0; });
    check(!keys, "and nothing of theirs is written until they have their own");
    put("YourTuning", "true");
    read_tuning();
    check(g_cfg.your_tuning && g_yours_made && near_to(g_yours.types[TPistol].chance, .65f), "turned on by hand it starts as a copy, and is kept");
    g_yours.types[TPistol].chance = .2f;
    g_yours.types[TWorld].need[0] = .85f;
    g_yours.weapons[0].own = true;
    g_yours.weapons[0].chance = .1f;
    write_tuning(put);
    apply_style(Overkill);
    g_yours = g_tune;
    read_tuning();
    check(near_to(g_yours.types[TPistol].chance, .2f) && near_to(g_yours.types[TWorld].need[0], .85f) && near_to(g_yours.weapons[0].chance, .1f) && near_to(g_tune.types[TPistol].chance, .65f), "saved and read back, each on its own");
    g_cfg.your_tuning = false;
    write_tuning(put);
    read_tuning();
    check(!g_cfg.your_tuning && g_yours_made && near_to(g_yours.types[TPistol].chance, .2f), "switched off, theirs is still there for later");
    DeleteFileA(g_ini);
    return failures != 0;
}
