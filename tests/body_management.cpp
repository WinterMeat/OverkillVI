#include <algorithm>
#include <cmath>
#include <string>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <cstring>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace vise {
struct NativeHandle {
    uint64_t lo = 0, hi = 0;
    bool valid() const { return lo != 0; }
};
struct Vec3 { float x = 0, y = 0, z = 0; };
namespace natives {
namespace DLC { enum { GET_IS_LOADING_SCREEN_ACTIVE = 40 }; }
namespace GRAPHICS { enum { REMOVE_DECALS_IN_RANGE = 50, REMOVE_PARTICLE_FX_IN_RANGE }; }
namespace ENTITY {
enum { GET_ENTITY_HEALTH, IS_ENTITY_A_MISSION_ENTITY, SET_ENTITY_AS_MISSION_ENTITY,
       IS_ENTITY_ON_SCREEN, GET_ENTITY_CAN_BE_DAMAGED, GET_ENTITY_COORDS, GET_ENTITY_SCRIPT,
       _GET_ENTITY_MOST_RECENT_DAMAGER, IS_ENTITY_A_VEHICLE, CLEAR_ENTITY_LAST_DAMAGE_ENTITY };
}
namespace PED { enum { IS_PED_HUMAN = 20, GET_RELATIONSHIP_BETWEEN_PEDS, IS_PED_IN_COMBAT, GET_VEHICLE_PED_IS_USING }; }
namespace SCRIPT { enum { GET_ID_OF_THIS_THREAD = 60, GET_NAME_OF_SCRIPT_WITH_THIS_ID }; }
namespace PERSCHAR { enum { _GET_PERSCHAR_INDEX_FROM_PED_INDEX = 30 }; }
}
}
struct FakePed {
    bool exists = true, mission = false, story = false, companion = false;
    bool damageable = true, human = true, on_screen = true;
    int health = 100, alpha = 255, group = 0;
    int owner = 0; bool hates_you = false, you_hate = false, fighting_you = false; // owning script thread, how you get on
    uint64_t damager = 0; // who hurt them last (a handle; 100 and up are cars)
    int cleared = 0;      // CLEAR_ENTITY_LAST_DAMAGE_ENTITY on them
    bool bleeding = false; float x = 0;
};
std::vector<FakePed> peds;
vise::NativeHandle local_player{};
int our_thread = 0; // the script thread Overkill's natives run on
uint64_t players_car = 0;
FakePed& ped(vise::NativeHandle h) { return peds.at(size_t(h.lo - 1)); }
bool is_bleeding(const vise::NativeHandle& h) { return ped(h).bleeding; }
bool loading = false;
struct Cleaned { int what; float x, range; };
std::vector<Cleaned> cleaned;
struct Config {
    int body_seconds = 0, max_bodies = 0;
    bool log = false;
} g_cfg;
double g_time = 100, g_settle_until = 0;
constexpr int VISE_LOG_INFO = 0;
void logf(int, const char*, ...) {}
struct Invoker {
    template<class T> T call(int n) { return n == vise::natives::SCRIPT::GET_ID_OF_THIS_THREAD ? T(our_thread) : T(loading); }
    template<class T> T call(int, int32_t) { return T(0xE37E6C8Fu); } // GET_NAME_OF_SCRIPT_WITH_THIS_ID: "Buddy?"
    void invoke_void(int, vise::NativeHandle h) { ++ped(h).cleared; } // CLEAR_ENTITY_LAST_DAMAGE_ENTITY
    template<class T> T call(int n, vise::NativeHandle a, vise::NativeHandle b) {
        using namespace vise::natives;
        const bool to_you = b.lo == local_player.lo, from_you = a.lo == local_player.lo;
        if (n == PED::IS_PED_IN_COMBAT) return T(to_you && ped(a).fighting_you);
        if (n != PED::GET_RELATIONSHIP_BETWEEN_PEDS) std::abort();
        return T(to_you ? (ped(a).hates_you ? 5 : 3) : from_you ? (ped(b).you_hate ? 5 : 3) : 3);
    }
    template<class T> T call(int, vise::NativeHandle h, bool) {
        if constexpr (std::is_same_v<T, vise::NativeHandle>) return {players_car, 0}; // GET_VEHICLE_PED_IS_USING
        else return {ped(h).x, 0, 0};
    }
    void invoke_void(int what, const vise::Vec3& at, float range) { cleaned.push_back({what, at.x, range}); }
    template<class T> T call(int n, vise::NativeHandle h) {
        if (n == vise::natives::ENTITY::IS_ENTITY_A_VEHICLE) return T(h.lo >= 100);
        auto& p = ped(h);
        if constexpr (std::is_same_v<T, vise::NativeHandle>) {
            if (n == vise::natives::ENTITY::_GET_ENTITY_MOST_RECENT_DAMAGER) return {p.damager, 0};
            return p.story ? vise::NativeHandle{999, 0} : vise::NativeHandle{};
        } else {
            using namespace vise::natives;
            switch (n) {
            case ENTITY::GET_ENTITY_HEALTH: return T(p.health);
            case ENTITY::IS_ENTITY_A_MISSION_ENTITY: return T(p.mission);
            case ENTITY::IS_ENTITY_ON_SCREEN: return T(p.on_screen);
            case ENTITY::GET_ENTITY_CAN_BE_DAMAGED: return T(p.damageable);
            case ENTITY::GET_ENTITY_SCRIPT: return T(p.owner);
            case PED::IS_PED_HUMAN: return T(p.human);
            default: std::abort();
            }
        }
    }
    bool invoke_void(int, vise::NativeHandle h, bool, bool) { ped(h).mission = true; return true; }
} g_inv;
namespace vise::game {
struct Player {
    static Player local(Invoker&) { return {}; }
    NativeHandle ped_handle() { return local_player; }
};
struct Protagonist {
    Protagonist(Invoker&) {}
    NativeHandle get_partner_ped() {
        for (size_t i = 0; i < peds.size(); ++i) if (peds[i].companion) return {i + 1, 0};
        return {};
    }
};
struct Ped {
    NativeHandle h;
    Ped(Invoker&, NativeHandle v) : h(v) {}
    NativeHandle get_ped_group_index() {
        return ped(h).group ? NativeHandle{uint64_t(ped(h).group), 1} : NativeHandle{};
    }
    bool delete_ped(NativeHandle& gone, bool claim) {
        auto& p = ped(h);
        if (claim) p.mission = true;
        if (!p.mission) return false;
        p.exists = false; gone = {}; return true;
    }
};
struct Entity {
    NativeHandle h;
    Entity(Invoker&, NativeHandle v) : h(v) {}
    void set_alpha(int value, bool) { ped(h).alpha = value; }
};
}
namespace game {
struct Pool { uintptr_t storage = 0x10000, stride = 8; uint32_t capacity = 0; };
bool read_pool(Pool& p) { p.capacity = uint32_t(peds.size()); return true; }
bool pool_id(const Pool&, uint32_t i, uint32_t& id) { id = 0x20000 + i; return peds[i].exists; }
bool to_handle(void* p, vise::NativeHandle& h) {
    size_t i = (uintptr_t(p) - 0x10000) / 8;
    h = {i + 1, 0}; return i < peds.size() && peds[i].exists;
}
}

uintptr_t g_base = 0;
constexpr int VISE_LOG_WARN = 1;
namespace places { // one each for a body that is a script's
int others = -1;
int left(uintptr_t) { int n = others; if (n >= 0) for (auto& p : peds) n -= p.exists && p.mission; return n; }
}
// Generated directly from overkill_core.hpp by test_body_management.py.
#include "body_management_under_test.hpp"

int failures = 0;
void expect(bool ok, const char* scenario) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", scenario);
    if (!ok) ++failures;
}
void reset(int count, bool damageable = true) {
    peds.assign(count, FakePed{});
    for (auto& p : peds) { p.health = 0; p.damageable = damageable; }
    g_cfg = {}; g_time = 100; g_settle_until = 0; local_player = {}; our_thread = 0; players_car = 0;
    g_owned.clear(); g_self_thread = -1; g_owned_pruned = 0;
    bodies::g_bodies.clear(); bodies::g_next = 0;
    places::others = -1; bodies::g_low = false; bodies::g_you_died = false; cleaned.clear(); loading = false;
}
int count() { return int(std::count_if(peds.begin(), peds.end(), [](auto& p) { return p.exists; })); }
void advance() { for (int i = 0; i < 10; ++i) { bodies::tick(); g_time += .5; } }
int main() {
    reset(8); advance(); expect(count() == 8, "game defaults leave ambient bodies alone");
    g_cfg.max_bodies = 5; advance(); expect(count() == 5, "changing the limit to five clears existing excess bodies");

    reset(8, false); advance(); g_cfg.max_bodies = 5; advance();
    expect(count() == 5, "dead ambient peds remain eligible when they cannot take more damage");
    peds.push_back(FakePed{}); peds.back().health = 0; peds.back().damageable = false;
    advance(); expect(count() == 5, "a new ambient death still enforces the five-body limit");

    reset(8, false); peds[0].mission = true; peds[1].story = true;
    g_cfg.max_bodies = 5; advance();
    expect(count() == 7 && peds[0].exists && peds[1].exists, "mission and persistent story bodies are protected separately from five ambient bodies");

    reset(2, false); g_cfg.body_seconds = 1; advance();
    expect(count() == 0, "body lifetime clears ordinary dead peds that cannot take damage");

    reset(8, false); peds[0].companion = true; g_cfg.max_bodies = 5; advance();
    expect(count() == 6 && peds[0].exists, "spared companion is retained alongside five ambient bodies");

    reset(1); g_cfg.max_bodies = 1; bodies::tick(); peds.push_back(FakePed{}); peds.back().health = 0; g_time += .5; bodies::tick();
    g_cfg.max_bodies = 0; advance(); expect(count() == 1, "a body already fading finishes when the limit is switched off");
    reset(2); g_cfg.max_bodies = 1; bodies::tick(); g_time += .5; bodies::tick(); for (auto& p : peds) p.health = 50;
    advance(); expect(count() == 2 && peds[0].alpha == 255 && peds[1].alpha == 255, "someone revived while fading comes back whole");
#ifndef OLD_CODE
    auto reload = [] { const std::string left = bodies::hand_over(); bodies::g_bodies.clear(); g_time = .02; bodies::g_next = 0; bodies::take_over(left.c_str()); };
    reset(3); g_cfg.body_seconds = 60; advance(); reload(); for (int i = 0; i < 90; ++i) { bodies::tick(); g_time += .5; }
    expect(count() == 3, "after a script reload bodies still stay until their time");
    for (int i = 0; i < 30; ++i) { bodies::tick(); g_time += .5; }
    expect(count() == 0, "after a script reload the bodies kept before are still cleared, counting the time before it");
    reset(2); g_cfg.body_seconds = 60; peds[0].mission = true; advance(); reload(); for (int i = 0; i < 200; ++i) { bodies::tick(); g_time += .5; }
    expect(count() == 1 && peds[0].exists, "a mission's body is not handed over by a reload");
    reset(3); g_cfg.body_seconds = 600; advance(); for (auto& p : peds) p.on_screen = false;
    for (int i = 0; i < 4; ++i) { bodies::tick(false); g_time += .5; }
    expect(count() == 0, "disabling Overkill still clears the bodies it took over");
#endif

#ifndef OLD_CODE
    // the game shuts down when it has no places left
    reset(30); g_cfg.body_seconds = -1; places::others = 500; advance(); expect(count() == 30, "with room to spare every body stays");
    places::others = 80; advance(); expect(count() == 20 && places::left(0) == 60, "places run low: just enough bodies make room");
    expect(peds[29].exists || peds[0].exists, "and the rest are still kept"); advance(); expect(count() == 20, "no more than that go later");
    { auto n = peds.size(); for (int i = 0; i < 5; ++i) { peds.push_back(FakePed{}); peds.back().health = 0; } advance();
      bool any = false; for (size_t i = n; i < peds.size(); ++i) any |= peds[i].mission; expect(!any && places::left(0) == 60, "new bodies are left to the game while it is low"); }
    reset(3); g_cfg.body_seconds = -1; places::others = 500; bodies::tick(); g_time += 5; peds.push_back(FakePed{}); peds.back().health = 0; g_time += .5; bodies::tick();
    places::others = 61; advance(); expect(!peds[0].exists && !peds[1].exists && !peds[2].exists && peds[3].exists, "the oldest go first");
    reset(10); g_cfg.body_seconds = -1; places::others = 500; advance(); places::others = 25; bodies::tick(); expect(count() == 0, "nearly none left: at once, in view or not");
    reset(4); peds[0].mission = peds[1].story = true; g_cfg.body_seconds = -1; places::others = 500; advance(); places::others = 10; advance();
    expect(peds[0].exists && peds[1].exists, "a mission's and story bodies never make room");
    reset(4); g_cfg.max_bodies = 100; places::others = 5; advance(); expect(count() == 4, "bodies the game itself looks after are not touched");
#endif

#ifndef OLD_CODE
    // you respawn. 1 you, 2-3 bodies, 4 mission's, 5 story, 6 companion, 7 bleeding, 8 passer-by, 9 far body, 10 dead animal
    auto fight = [&] {
        reset(10); local_player = {1, 0}; peds[3].mission = peds[4].story = peds[5].companion = peds[6].bleeding = true;
        peds[6].health = 60; peds[7].health = 100; peds[8].x = 500; peds[9].human = false;
    };
    fight(); bodies::tick(); expect(count() == 10 && cleaned.empty(), "while you lie dead nothing is cleared");
    peds[0].health = 100; peds[0].x = 900; bodies::tick();
    expect(!peds[1].exists && !peds[2].exists && !peds[6].exists && !peds[8].exists && !peds[9].exists, "you respawn: every body and everyone left bleeding goes at once");
    expect(peds[0].exists && peds[3].exists && peds[4].exists && peds[5].exists && peds[7].exists, "you, a mission's and story bodies, your companion and passers-by stay");
    { int here = 0, far = 0; for (auto& c : cleaned) { here += c.x == 0 && c.range == 200; far += c.x == 500 && c.range == 15; }
      expect(here == 2 && far == 2 && cleaned.size() == 4, "blood and loose pieces go where you died and at a body further off"); }
    peds[1].exists = true; for (int i = 0; i < 20; ++i) { bodies::tick(); g_time += .5; }
    expect(peds[1].exists && cleaned.size() == 4, "once per respawn: later bodies are left alone");
    fight(); g_cfg.body_seconds = 600; peds[0].health = 100; advance(); peds[0].health = 0; bodies::tick(); peds[0].health = 100; g_settle_until = 1e9; bodies::tick();
    expect(!peds[1].exists && !peds[8].exists && peds[3].exists, "bodies kept for ten minutes go too, without waiting for the load to settle");
    fight(); bodies::tick(); loading = true; peds[0].health = 100; bodies::tick(); expect(count() == 10, "not during a loading screen");
    loading = false; bodies::tick(); expect(count() == 5, "but right after it");
    fight(); peds[0].health = 1; peds[0].health = 100; bodies::tick(); expect(count() == 10, "nothing goes while you live");
#endif

    reset(1, false); peds[0].health = 100;
    expect(!spared({1, 0}), "an undamageable ordinary living ped is not mistaken for a story character");
    peds[0].health = 0;
    expect(!spared({1, 0}), "an undamageable ordinary corpse remains eligible for gore");
    peds[0].damageable = true;
    expect(!spared({1, 0}), "ordinary damageable pedestrians are still eligible for gore");

    reset(2, false); peds[0].story = true; peds[1].companion = true;
    expect(spared({1, 0}) && spared({2, 0}), "actual story and companion corpses remain protected");
    for (auto& p : peds) { p.health = 100; p.damageable = true; }
    expect(spared({1, 0}) && spared({2, 0}), "actual living story characters and companion remain protected");
    expect(spared({1, 0}) && spared({2, 0}), "story and companion protection is permanent");

    reset(3, false); local_player = {1, 0}; peds[0].health = 100;
    peds[0].group = 7; peds[1].group = 7; peds[2].mission = true;
    expect(!spared({2, 0}), "a random ped sharing the player group is not treated as the companion");
    expect(!spared({3, 0}), "the mission flag alone, with no script owning them, does not protect a random ped from gore");
    expect(spared({1, 0}), "the player remains protected");

    // mission characters ("Buddy?": Kyle is the job's own ped, not a persistent character): 1 you, 2 Kyle, 3 a mission
    // enemy who hates you, 4 one you hate, 5 one fighting you, 6 a body Overkill took over, 7 a passer-by. Handle 50
    // is someone else (the police), 100 a car.
    auto mission = [&] {
        reset(7); local_player = {1, 0}; our_thread = 9;
        for (auto& p : peds) { p.health = 100; p.damager = 50; }
        for (int i = 1; i < 5; ++i) { peds[i].owner = 42; peds[i].mission = true; }
        peds[2].hates_you = peds[3].you_hate = peds[4].fighting_you = true; peds[5].owner = 9; peds[5].mission = true;
    };
    mission();
    expect(spared({2, 0}), "shot by someone else, a mission's ped who is not against you is spared (Kyle and the police)");
    expect(!spared({3, 0}) && !spared({4, 0}), "a mission's enemy is not, whichever side the hatred is set on");
    expect(!spared({5, 0}), "nor is a mission's ped who is fighting you");
    expect(!spared({6, 0}), "a ped owned by the thread Overkill runs on (a body it took over) is not a mission's");
    expect(!spared({7, 0}), "a passer-by no script owns is not spared");
    peds[1].damager = 1; g_time += 1;
    expect(!spared({2, 0}), "your own hit on a mission's ped cuts as anywhere (a target you take out)");
    expect(spared({2, 0}, {}, {}, false), "asked ahead of any hit (who bleeds out, crash injuries), it is still left alone");
    peds[1].damager = 100; players_car = 100;
    expect(!spared({2, 0}), "so does your car running them over");
    players_car = 0;
    expect(spared({2, 0}), "someone else's car does not");

    mission(); expect(!spared({5, 0}), "an enemy is seen fighting you");
    peds[4].fighting_you = false; peds[4].health = 0; g_time += 1;
    expect(!spared({5, 0}), "enemy fighting you, then killed by someone else: still cut, body too");
    mission(); expect(!spared({5, 0}), "an enemy is seen fighting you again");
    peds[4].fighting_you = false; peds[4].health = 20; g_time += 1;
    expect(!spared({5, 0}), "enemy down and writhing, no longer fighting: still cut");
    owned_forget({5, 0}); g_time += 1;
    expect(spared({5, 0}), "another ped in that slot starts with a clean slate");

    mission(); expect(spared({2, 0}), "Kyle alive");
    peds[1].health = 0; g_time += 1;
    expect(spared({2, 0}), "Kyle killed by the police: his body is left alone");
    peds[1].damager = 1;
    expect(!spared({2, 0}), "a body you shoot is cut");

    mission(); local_player = {}; g_time += 1;
    expect(spared({2, 0}) && !spared({6, 0}) && !spared({7, 0}), "no player to compare with: an owned ped stays protected, nobody else is");
    g_cfg.log = true; local_player = {1, 0}; g_time += 1;
    expect(spared({2, 0}, {}, {}, true, "wound") && !spared({4, 0}, {}, {}, false, "crash injuries"), "the logged paths answer the same");

    // the records a mission's ped kept (A1): Kyle's body, still owned, then let go (owner 0) with no new hit
    mission(); peds[1].health = 0; bool kept = false;
    if (spared({2, 0})) kept = true; // as the scan does when it leaves the records in place
    peds[1].owner = 0; g_time += 1;
    expect(!spared({2, 0}) && drop_kept_records(kept, {2, 0}, {1, 0}) && !kept && peds[1].cleared == 1,
           "Kyle's body let go by the mission, no new hit: old records cleared and the pass skipped, no cut");
    expect(!drop_kept_records(kept, {2, 0}, {1, 0}) && peds[1].cleared == 1, "only once");
    kept = true; peds[1].damager = 1;
    expect(!drop_kept_records(kept, {2, 0}, {1, 0}) && !kept && peds[1].cleared == 1, "your own new hit is not skipped");
    expect(stale_records(true, false) && !stale_records(true, true) && !stale_records(false, false), "stale only when kept and not yours");

    // a body keeps what was seen (A2): the scan looks at every tracked ped, the dead too, so it is not forgotten
    mission(); expect(!spared({5, 0}), "an enemy is seen fighting you once more");
    peds[4].fighting_you = false; peds[4].health = 0;
    for (int s = 0; s < 12; ++s) { g_time += 1; owned_tick(); owned_watch({5, 0}, {1, 0}); }
    expect(!spared({5, 0}), "twelve seconds after death, hit by someone else: the enemy's body is still cut");
    for (int s = 0; s < 12; ++s) { g_time += 1; owned_tick(); }
    expect(g_owned.find({5, 0}) == g_owned.end(), "a ped the scan no longer sees is forgotten");

    { int reads = 0; auto max9000 = [&] { ++reads; return 9000; };
      expect(follow_max_health(100, 100, 9000, max9000) == 9000 && reads == 1, "Kyle raised to 9000 after he appears: max health read again");
      expect(follow_max_health(9000, 9000, 8700, max9000) == 9000 && reads == 1, "a hit does not read it");
      expect(follow_max_health(0, 0, 150, [] { return 0; }) == 150, "no max health known: the health seen"); }
    return failures ? 1 : 0;
}
