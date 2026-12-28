#include "impact_rules.hpp"
#include <cstdio>
#include <limits>
using namespace overkill::impact_rules;
int main()
{
    int failures = 0;
    auto check = [&](bool ok, const char* name) { std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name); if (!ok) ++failures; };
    check(contact(true, true) == Contact::Occupant, "a seated collision is an occupant crash");
    check(contact(false, false) == Contact::World, "a ped outside a car hitting the world is no longer an occupant");
    check(contact(false, true) == Contact::VehicleStrike, "a ped outside a car struck by another vehicle is a vehicle-strike victim");
    check(!hard_crash({25,0,0},{0,0,0},false,0,8), "braking alone does not qualify as a crash");
    check(!hard_crash({25,0,0},{0,0,0},new_contact(true,true),0,8), "a stale collision flag does not turn later braking into a new crash");
    check(new_contact(true,true,true), "a fresh ragdoll can identify new contact despite a stale collision flag");
    check(hard_crash({25,0,0},{0,0,0},true,0,8), "a high-speed collision qualifies as a crash");
    check(hard_crash({0,0,0},{12,0,0},false,.1f,8), "a stationary occupant can be hurt by a hard rear-end impact");
    check(!world_impact({25,0,0},{0,0,0},false,false,8), "airborne speed loss without contact does not cause impact damage");
    check(world_impact({0,0,-25},{0,0,0},false,true,8), "a fast landing qualifies as a world impact");
    check(!world_impact({2,0,0},{0,0,0},true,false,8), "walking-speed contact does not cause impact damage");
    check(!world_impact({25,0,0},{0,25,0},true,false,8), "a direction change with no kinetic speed lost does not create supplemental world damage");
    check(damage(25,150,1) > damage(12,150,1), "harder impacts do more damage");
    check(damage(25,150,.35f) < damage(25,150,1), "occupants can have gentler impact damage than exposed peds");
    check(supplement(50,35) == 15 && supplement(50,70) == 0, "game-reported damage is subtracted rather than applied twice");
    Cooldowns cooldown;
    cooldown.mark(true,10);
    check(cooldown.ready(false,10.1) && !cooldown.ready(true,10.1), "crash cooldown does not suppress a world impact right after leaving the car");
    cooldown.mark(false,10.1);
    check(!cooldown.ready(false,10.2) && cooldown.ready(false,10.7), "one surface contact does not apply impact damage every frame");
    check(inherit_motion(true,false,{25,0,0},{0,0,0}), "a bailout can inherit the car's pre-exit velocity");
    check(!inherit_motion(true,true,{25,0,0},{0,0,0}), "momentum assistance stops at collision");
    check(!inherit_motion(false,false,{25,0,0},{0,0,0}), "momentum assistance is not reapplied on later frames");
    check(!hard_crash({std::numeric_limits<float>::quiet_NaN(),0,0},{},true,1,8), "invalid velocity does not produce a crash");
    return failures ? 1 : 0;
}
