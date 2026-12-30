// Gore on you and on your companion (the other protagonist, when with you). Included inside namespace overkill.
// A cut limb never grows back on a protagonist's body, so the body is replaced:
//  - you: a copy is taken while you are still whole and alive (armed, or at the first wound). After the respawn, behind a black screen, you move into the copy, the cut
//    body is removed, the game is asked for a fresh body of the character (one it knows as Jason or Lucia), you move into
//    that and the copy goes. If the game makes none, you stay in the copy.
//  - your companion: nobody controls them, so the cut body is removed and the game makes a fresh one.
#pragma once
namespace player_gore {
enum Mode { Off, OnDeath, LikeNpcs };
using H = vise::NativeHandle;
constexpr double kCalm = 3;         // healthy and left alone this long: the moment for a copy
constexpr double kCalmHurt = 30;    // not healthy, and none there yet
constexpr double kLookAgain = 60;   // so often your clothes are compared with the copy's
constexpr double kCutWaits = 8;     // a cut waits this long for the copy
constexpr double kDeadWaits = 1.5;  // but not when it killed you: gore long after the blow looks wrong
constexpr double kCoverLimit = 20;  // the screen is never kept black longer than this
constexpr double kFreshLimit = 10;   // how long the game gets to make the fresh body
constexpr double kDressLimit = 3;   // a body that is there is good enough after this long, dressed or not
constexpr int kRescues = 2;         // so often the screen goes black again for a real body that came late
constexpr uint32_t kDressed = 20;
constexpr float kAway = 120;

struct Slot {
    H ped{}, copy{}, record{};  // the body, its whole copy, the character's record in the game
    uint64_t cut = 0;
    bool died = false;
    double hurt_at = -100, dead_at = 0;
    look::Pieces wears;         // what you wore when the copy was taken
    double looked_at = -100;    // and when that was last compared
};
Slot g_slots[3];
struct Waiting { bool on = false; H ped{}; uint32_t id = 0, attacker = 0; uint64_t limbs = 0; cut_push::Push push{}; bool whole = false; double since = 0; } g_wait;
H g_copy_of{};                      // who the copy being made is of
H g_making{};                       // that copy, as soon as it is in the world
bool g_said = false;                // that has been logged
bool g_owed = false;                // a copy is still to be made: someone had hold of you
double g_ready_next = 0;
double g_calm_since = 0;            // since when nothing is going on with you
int g_last_health = 0;
int g_tries = 0;                    // attempts to get rid of a cut body
enum Step { Rest, MoveIn, Moved, Remove, Fresh, Enter, Entered } g_step = Rest;
double g_step_at = 0, g_next = 0;
Slot g_job;                         // you, while bodies are changed
H g_fresh{};
double g_fresh_at = 0;              // when it was there
bool g_dressing = false;            // it is being given your look
look::Dress g_dress, g_ally_dress;  // yours, your companion's
std::vector<bool> g_flags;          // the game's switches on your old body, for the log
int g_rescues = 0;
bool g_stale = false;               // what the game hands back now was there before it was asked
int g_health = 0, g_max = 0;
uint32_t g_group = 0;
double g_cover = 0, g_uncover = 0;  // black since; fading out since
H g_loose{};                        // thawed for a moment by every script that runs: freezes are filed per script
double g_loose_until = 0;
struct Ride { H car{}; int seat = 0; } g_ride; // the game may put you in a car as you respawn: that seat is kept for the new body
H g_last_car{};
// Where the game put you. It respawns you before the ground there has loaded, and a body that is moved about sinks through it.
struct Ground { bool on = false; vise::Vec3 at{}; double put_at = -100; int times = 0; } g_ground;
double g_placed = 0;                // since when the game has left you where you are
bool g_faded = false;
struct Rescue { H record{}, body{}; double since = 0, next = 0, told = 0; } g_rescue; // you had to stay in a copy: the real body is still asked for
struct Ally { bool on = false; H record{}, old{}; double since = 0, next = 0; bool reload = false; } g_ally;
// Your own weapons belong to the character, not to a body: the game ties a real Jason or Lucia to that character's inventory
// (0xC0000003, 0xC0000002) as it makes them, and everyone else, a copy too, to an empty one. So nothing is ever given here:
// the fresh body brings them. Only looked at afterwards, for the log.
double g_hide_next = 0, g_look_next = 0, g_arms_at = 0;
int g_arms_before = 0;
struct Known { uint64_t model = 0; H record{}; } g_known[2]; // a copy has no record of its own: remembered by model

bool same(const H& a, const H& b) { return a.lo == b.lo && a.hi == b.hi; }
bool exists(const H& h) { return h.valid() && g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, h); }
int health(const H& h) { return g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h); }
bool down(const H& h) { return health(h) <= 1 || g_inv.call<bool>(vise::natives::PED::IS_PED_DEAD_OR_DYING, h, true) || is_bleeding(h); }
H player() { return vise::game::Player::local(g_inv).ped_handle(); }
int mode() { return g_cfg.enabled ? g_cfg.player_gore : Off; } // (nothing to give back while nothing can come off)
bool working() { return g_step != Rest; }
void say(const char* what) { if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: player gore: %s", what); }

H record_of(const H& ped)
{
    const uint64_t model = g_inv.call<uint64_t>(vise::natives::ENTITY::GET_ENTITY_MODEL, ped);
    const H r = g_inv.call<H>(vise::natives::PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX, ped);
    for (Known& k : g_known) if (k.model == model) { if (r.valid()) k.record = r; return k.record; }
    if (r.valid()) for (Known& k : g_known) if (!k.model) { k = {model, r}; break; }
    return r;
}
void hide(const H& h)
{
    using namespace vise::natives;
    g_inv.invoke_void(PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS, h, true);
    g_inv.invoke_void(ENTITY::FREEZE_ENTITY_POSITION, h, true);
    g_inv.invoke_void(ENTITY::SET_ENTITY_INVINCIBLE, h, true);
    g_inv.invoke_void(ENTITY::SET_ENTITY_COLLISION, h, false, false, false);
    g_inv.invoke_void(ENTITY::SET_ENTITY_VISIBLE, h, false); // (alpha alone leaves a body in plain sight)
    g_inv.invoke_void(ENTITY::SET_ENTITY_ALPHA, h, int32_t(0), false);
}
// Behind the black screen: in sight, or the game does not load its clothes, but nothing can happen to it.
void stage(const H& h)
{
    using namespace vise::natives;
    hide(h);
    g_inv.invoke_void(ENTITY::SET_ENTITY_VISIBLE, h, true);
    g_inv.invoke_void(ENTITY::RESET_ENTITY_ALPHA, h);
}
void show(const H& h)
{
    using namespace vise::natives;
    g_inv.invoke_void(PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS, h, false);
    g_inv.invoke_void(ENTITY::FREEZE_ENTITY_POSITION, h, false);
    g_inv.invoke_void(ENTITY::SET_ENTITY_INVINCIBLE, h, false);
    g_inv.invoke_void(ENTITY::SET_ENTITY_COLLISION, h, true, true, false);
    g_inv.invoke_void(ENTITY::SET_ENTITY_VISIBLE, h, true);
    g_inv.invoke_void(ENTITY::RESET_ENTITY_ALPHA, h);
}
void remove(H& h)
{
    if (exists(h) && !same(h, player())) { H gone = h; vise::game::Ped(g_inv, h).delete_ped(gone, true); }
    h = {};
}
// The cut body of a protagonist: the game does not let one be deleted, but despawns the body of a character on request.
void dismiss(const H& body, const H& record)
{
    if (!exists(body) || same(body, player())) return;
    if (record.valid() && g_tries++ % 2 == 0) g_inv.invoke_void(vise::natives::PERSCHAR::_FLAG_PERSCHAR_FOR_DESPAWN, record);
    else { H h = body; remove(h); }
}
void place(const H& h, const H& at)
{
    const auto p = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, at, true);
    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_COORDS_NO_OFFSET, h, p, false, false, false, 0.f);
    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_HEADING, h, g_inv.call<float>(vise::natives::ENTITY::GET_ENTITY_HEADING, at));
}
// In someone's hands, or someone in yours. A copy made then may be tied to them as well, and take them along to where it waits:
// people vanished right after one was made.
bool held(const H& h)
{
    return g_inv.call<bool>(vise::natives::PED::GET_PED_IS_BEING_GRAPPLED, h) || g_inv.call<bool>(vise::natives::PED::GET_PED_IS_GRAPPLING, h) || someone_has(h);
}
// Hanging on to something that a copy could be tied to as well: on top of a car, getting into one, attached to anything.
bool on_something(const H& h)
{
    using namespace vise::natives;
    return g_inv.call<bool>(ENTITY::IS_ENTITY_ATTACHED, h) || g_inv.call<bool>(PED::IS_PED_ON_VEHICLE, h, false) ||
           g_inv.call<bool>(PED::IS_PED_GETTING_INTO_A_VEHICLE, h);
}
// The same for you, and for a moment after: a grab begins and ends a little apart on the two sides.
double g_held_at = -100;
bool held_lately(const H& you)
{
    if (held(you) || (!working() && on_something(you))) g_held_at = g_time; // (a respawn may seat you in a car: handled there)
    return g_time >= g_held_at && g_time - g_held_at < .5;
}
// A copy waits high above you, frozen: out of sight whatever the game does with it.
// Whatever the reason, nothing may go along with it: who and what was near is watched for a second after the first move, and if
// anything went up too, both are put back and that copy stays where it is.
struct Near { H h{}; vise::Vec3 at{}; };
struct Move { H copy{}, free{}, stays{}; vise::Vec3 from{}; std::vector<Near> near_by; double since = -100; } g_move;
void put_away(const H& h)
{
    if (same(h, g_move.stays) || same(h, g_move.copy)) return;
    if (!same(h, g_move.free)) {
        if (held_lately(player()) || held(h) || on_something(h)) return; // hidden where it is until they let go, of the copy too
        using namespace vise::natives;
        std::vector<H> around;
        near_ones(h, around);
        g_move.copy = h;
        g_move.since = g_time;
        g_move.from = g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, h, true);
        g_move.near_by.clear();
        for (const H& n : around) if (!same(n, player())) g_move.near_by.push_back({n, g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, n, true)});
    }
    auto p = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, player(), true);
    p.z += kAway;
    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_COORDS_NO_OFFSET, h, p, false, false, false, 0.f);
}
void watch_move()
{
    if (!g_move.copy.valid()) return;
    using namespace vise::natives;
    int back = 0;
    for (const Near& n : g_move.near_by) {
        if (!exists(n.h) || g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, n.h, true).z < n.at.z + kAway / 2) continue;
        if (!back++ && exists(g_move.copy)) g_inv.invoke_void(ENTITY::SET_ENTITY_COORDS_NO_OFFSET, g_move.copy, g_move.from, false, false, false, 0.f);
        g_inv.invoke_void(ENTITY::SET_ENTITY_COORDS_NO_OFFSET, n.h, n.at, false, false, false, 0.f);
    }
    if (back) {
        logf(VISE_LOG_INFO, "overkill: player gore: the copy took %d along: put back, and it stays here", back);
        g_move.stays = g_move.copy;
    } else if (g_time - g_move.since < 1 && g_time >= g_move.since) return;
    else g_move.free = g_move.copy;
    g_move.copy = {};
}
// The game makes a character's body where it last had them: far from here (you respawn elsewhere) it may never come.
void tell_place(const H& record, const char* why)
{
    using namespace vise::natives;
    const auto a = g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, player(), true);
    if (g_cfg.log) {
        const auto b = g_inv.call<vise::Vec3>(PERSCHAR::_GET_PERSCHAR_POSITION, record);
        const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
        logf(VISE_LOG_INFO, "overkill: player gore: %s: the character's place is %.0f m from here; allowed %d, enabled %d, dead %d", why, std::sqrt(x * x + y * y + z * z),
             g_inv.call<bool>(PERSCHAR::_IS_ALLOWED_PERSISTENT_CHARACTER, record), g_inv.call<bool>(PERSCHAR::_IS_ENABLED_PERSISTENT_CHARACTER, record),
             g_inv.call<bool>(PERSCHAR::_IS_PERSISTENT_CHARACTER_DEAD, record));
    }
    g_inv.invoke_void(PERSCHAR::_SET_PERSCHAR_POSITION, record, a);
}
void remember_health(const H& you)
{
    g_health = health(you);
    g_max = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, you);
    g_group = g_inv.call<uint32_t>(vise::natives::PED::GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH, you);
}
// The game keeps a maximum of its own and multiplies it, by a half for one of the two: the setter takes the number before
// that, the getter gives the one after. Setting what was read halved it on every respawn.
void restore_health(const H& h, bool real)
{
    if (g_group) {
        g_inv.invoke_void(vise::natives::PED::SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH, h, g_group);
        g_inv.invoke_void(vise::natives::PED::SET_PED_RELATIONSHIP_GROUP_HASH, h, g_group);
    }
    if (g_max <= 0) return;
    auto most = [&] { return g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, h); };
    int now = most();
    if (!real && now != g_max) { // the copy gets your maximum; the fresh body has its own, as after any respawn
        g_inv.invoke_void(vise::natives::PED::SET_PED_MAX_HEALTH, h, g_max);
        now = most();
        if (now > 0 && now != g_max) {
            g_inv.invoke_void(vise::natives::PED::SET_PED_MAX_HEALTH, h, int32_t(std::lround(double(g_max) * g_max / now)));
            now = most();
        }
    }
    const int to = real && now > 0 ? int(std::lround(double(g_health) * now / g_max)) : g_health;
    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_HEALTH, h, (std::max)(to, 2), H{}, false, false);
}
// For the log only: how the new body differs from the one a normal respawn would have kept.
constexpr int32_t kFlags = 0x45C;
std::vector<bool> flags_of(const H& h)
{
    std::vector<bool> out(kFlags);
    for (int32_t i = 0; i < kFlags; ++i) out[i] = g_inv.call<bool>(vise::natives::PED::GET_PED_CONFIG_FLAG, h, i, true);
    return out;
}
void note_state(const H& you)
{
    g_flags.clear();
    if (!g_cfg.log) return;
    g_flags = flags_of(you);
    logf(VISE_LOG_INFO, "overkill: player gore: the old body: health %d of %d, armour %.1f", g_health, g_max, g_inv.call<float>(vise::natives::PED::_GET_PED_TOTAL_ARMOUR, you));
    if (const look::Look* l = look::find(you)) if (const auto now = look::worn(you); !l->pieces.empty() && !now.empty()) look::compare("the old body after the respawn", l->pieces, now);
}
void compare_state(const H& you)
{
    if (!g_cfg.log || g_flags.empty()) return;
    const auto now = flags_of(you);
    char text[200] = "";
    int n = 0, used = 0;
    for (int32_t i = 0; i < kFlags; ++i) {
        if (now[i] == g_flags[i]) continue;
        if (++n <= 24) used += std::snprintf(text + used, sizeof text - used, " %d%c", i, now[i] ? '+' : '-');
    }
    g_flags.clear();
    logf(VISE_LOG_INFO, "overkill: player gore: the new body: health %d of %d, armour %.1f, %d switches differ:%s", health(you),
         g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, you), g_inv.call<float>(vise::natives::PED::_GET_PED_TOTAL_ARMOUR, you), n, text);
}
H car_of(const H& h)
{
    return g_inv.call<bool>(vise::natives::PED::IS_PED_IN_ANY_VEHICLE, h, false) ? g_inv.call<H>(vise::natives::PED::GET_VEHICLE_PED_IS_USING, h, false) : H{};
}
H in_seat(const Ride& r) { return g_inv.call<H>(vise::natives::VEHICLE::GET_PED_IN_VEHICLE_SEAT, r.car, int32_t(r.seat)); }
void note_ride(const H& you)
{
    g_ride = {};
    Ride r{car_of(you), -1};
    if (!exists(r.car)) return;
    for (; r.seat < 8; ++r.seat) if (same(in_seat(r), you)) { g_ride = r; break; }
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: player gore: you are in a car, seat %d%s", r.seat, g_ride.car.valid() ? "" : " (not found)");
}
void get_out(const H& h) { if (exists(h) && !same(h, player()) && car_of(h).valid()) g_inv.invoke_void(vise::natives::TASK::CLEAR_PED_TASKS_IMMEDIATELY, h, false, true); }
// Back into the seat, once nobody else is in it. true: nothing left to do.
bool sit(const H& you)
{
    if (!g_ride.car.valid() || !exists(g_ride.car)) return true;
    if (same(car_of(you), g_ride.car)) return true;
    const H who = in_seat(g_ride);
    if (who.valid() && !same(who, you)) return false;
    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_COLLISION, you, true, true, false);
    g_inv.invoke_void(vise::natives::ENTITY::FREEZE_ENTITY_POSITION, you, false);
    g_inv.invoke_void(vise::natives::PED::SET_PED_INTO_VEHICLE, you, g_ride.car, int32_t(g_ride.seat));
    return false;
}
// While bodies are changed: no lower than where the game put you.
void keep_up(const H& you)
{
    using namespace vise::natives;
    if (!working() || !you.valid() || g_ride.car.valid() || car_of(you).valid()) return;
    const auto p = g_inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, you, true);
    Ground& g = g_ground;
    if (g_step == MoveIn) { // the game may still move you
        const float x = p.x - g.at.x, y = p.y - g.at.y;
        if (!g.on || g_faded || x * x + y * y > 9 || p.z > g.at.z) { g.on = true; g.at = p; }
        else if (g.at.z - p.z < 1.2f) { g.at.x = p.x; g.at.y = p.y; } // settling; further down is falling
        return;
    }
    if (!g.on || p.z > g.at.z - (g_step == Moved ? 1.2f : .5f)) return;
    g_inv.invoke_void(ENTITY::SET_ENTITY_COORDS_NO_OFFSET, you, g.at, false, false, false, 0.f);
    g_inv.invoke_void(ENTITY::SET_ENTITY_VELOCITY, you, 0.f, 0.f, 0.f);
    g.put_at = g_time;
    if (g_cfg.log && !g.times++) logf(VISE_LOG_INFO, "overkill: player gore: you were sinking (%.1f m down): put back", g.at.z - p.z);
}
bool enter(const H& body)
{
    show(body);
    if (g_ride.car.valid()) g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_COLLISION, body, false, false, false); // inside the car until seated
    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_INVINCIBLE, body, true); // until the change is over
    place(body, player());
    if (g_ground.on && !g_ride.car.valid()) g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_COORDS_NO_OFFSET, body, g_ground.at, false, false, false, 0.f);
    g_loose = body;
    g_loose_until = g_time + 3;
    return g_inv.call<bool>(vise::natives::PLAYER::_CHANGE_PLAYER_TO_PED, int32_t(0), body, true, false, false);
}
void go(Step s) { g_step = s; g_step_at = g_time; g_next = 0; }

Slot* find(const H& ped) { for (Slot& s : g_slots) if (s.ped.valid() && same(s.ped, ped)) return &s; return nullptr; }
Slot* slot_for(const H& ped)
{
    if (Slot* s = find(ped)) return s;
    Slot* pick = nullptr;
    for (Slot& s : g_slots) if (!s.cut && (!pick || s.hurt_at < pick->hurt_at)) pick = &s;
    if (!pick) return nullptr;
    remove(pick->copy);
    *pick = Slot{};
    pick->ped = ped;
    return pick;
}
void copy_of(const H& ped)
{
    if (body_double::busy() || !body_double::available() || health(ped) <= 1) return; // a copy of the dead is dead
    g_owed = held_lately(ped);
    if (g_owed) {
        if (g_cfg.log && !g_said) say("someone has hold of you, or you are on a car: no copy until that is over");
        g_said = true;
        return;
    }
    g_said = false;
    g_copy_of = ped;
    body_double::start(ped);
}
bool in_vehicle(const H& h) { return g_inv.call<bool>(vise::natives::PED::IS_PED_IN_ANY_VEHICLE, h, false); }

// You were hurt and are still whole: the last moment for a copy, if none is waiting yet (just loaded, or straight out of a car).
void hurt(const H& you)
{
    if (mode() == Off || working() || in_vehicle(you)) return;
    Slot* s = slot_for(you);
    if (!s || s->cut) return;
    s->hurt_at = g_time;
    if (!s->copy.valid()) copy_of(you);
}
bool has_weapon(const H& h, uint32_t weapon)
{
    return g_inv.call<bool>(vise::natives::WEAPON::HAS_PED_GOT_WEAPON, h, weapon, int32_t(0), false) ||
           g_inv.call<bool>(vise::natives::WEAPON::IS_PED_CARRYING_WEAPON, h, weapon);
}
int carried(const H& h)
{
    int n = 0;
    for (const auto& w : kWeapons) n += w.hash && has_weapon(h, w.hash);
    return n;
}
void arms_tick(const H& you)
{
    if (g_arms_at <= 0 || g_time < g_arms_at || working()) return;
    g_arms_at = 0;
    if (!g_cfg.log) return;
    const uint32_t who = g_inv.call<uint32_t>(vise::natives::PLAYER::_GET_PLAYER_CHARACTER_HASH, uint32_t(0));
    logf(VISE_LOG_INFO, "overkill: player gore: weapons carried %d, before the change %d; inventory %08X, the character's own %08X", carried(you), g_arms_before,
         uint32_t(g_inv.call<int32_t>(vise::natives::INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED, you)),
         uint32_t(g_inv.call<int32_t>(vise::natives::INVENTORY::_INVENTORY_GET_INVENTORY_OF_CHARACTER, who)));
}
// A copy nobody plays: hidden, and nobody's victim.
bool spare(const H& h)
{
    if (!h.valid()) return false;
    for (const Slot& s : g_slots) if (same(s.copy, h)) return true;
    return same(g_making, h) || same(g_job.copy, h) || (g_step == Fresh && same(g_fresh, h));
}
// Every half second: who you are, while the game still knows; copies of a body you left are cleared.
void look(const H& you)
{
    if (g_time < g_look_next && g_look_next - g_time < 5) return;
    g_look_next = g_time + .5;
    if (mode() == Off || working()) return;
    record_of(you);
    for (Slot& s : g_slots) if (!s.cut && s.ped.valid() && !same(s.ped, you)) { remove(s.copy); s = Slot{}; }
}
// The game may show a copy again (its clothes come in late, a respawn, a load): kept hidden for as long as it is one.
void keep_hidden()
{
    watch_move();
    const bool all = g_time >= g_hide_next || g_hide_next - g_time > 1;
    if (all) g_hide_next = g_time + .25;
    auto one = [&](const H& h, bool waiting) {
        if (!exists(h) || same(h, player())) return;
        if (all) hide(h);
        else g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_VISIBLE, h, false);
        if (all && waiting) put_away(h);
    };
    for (const Slot& s : g_slots) one(s.copy, true);
    one(g_making, true);
    // (what you are about to move into is on stage, not hidden)
    if (g_step > Moved) { one(g_job.copy, true); one(g_job.ped, false); }
}
// The copy is taken ahead of any trouble: while you are healthy, on foot and nobody and nothing has you. Once a minute your clothes
// are compared, and only a new look means a new copy; the old one waits until that one is there.
void ready(const H& you)
{
    if (g_time < g_ready_next && g_ready_next - g_time < 20) return;
    if (g_time - g_ready_next > 2) g_calm_since = g_time; // not looked at for a while (a load): judge from here
    g_ready_next = g_time + .5;
    using namespace vise::natives;
    const int now = health(you);
    const bool lost = now < g_last_health;
    g_last_health = now;
    if (mode() == Off || working() || g_faded || lost || in_vehicle(you) || down(you) || held_lately(you) ||
        g_inv.call<bool>(PED::IS_PED_RAGDOLL, you) || g_inv.call<bool>(PED::IS_PED_CLIMBING, you)) g_calm_since = g_time;
    if (mode() == Off || working() || body_double::busy() || in_vehicle(you) || down(you)) return;
    Slot* s = slot_for(you);
    if (!s || s->cut) return;
    const bool have = exists(s->copy);
    if (!have) s->copy = {};
    if (g_owed && !have) { copy_of(you); return; } // hurt in someone's hands without one: as soon as they let go
    const double calm = g_time >= g_calm_since ? g_time - g_calm_since : 0;
    const bool healthy = now * 10 >= g_inv.call<int32_t>(ENTITY::GET_ENTITY_MAX_HEALTH, you) * 9;
    if (calm < (healthy ? kCalm : kCalmHurt) || (have && (!healthy || g_time - s->looked_at < kLookAgain))) return;
    s->looked_at = g_time;
    auto wears = look::worn(you);
    if (have && (wears.empty() || s->wears.empty() || wears == s->wears)) return;
    if (have) say("you look different: a new copy");
    copy_of(you);
    if (body_double::busy()) s->wears = std::move(wears);
}
int cut_now(Slot& s, uint32_t id, uint32_t attacker, uint64_t limbs, const cut_push::Push& push, bool whole)
{
    const bool alive = !down(s.ped) || is_bleeding(s.ped);
    if (!s.record.valid()) s.record = record_of(s.ped);
    if (!s.cut) look::remember(s.ped);
    const int r = game::submit(id, attacker, limbs, push);
    if (r != 1) return r;
    s.cut |= limbs;
    s.died = !alive;
    if (!alive) s.dead_at = g_time;
    mark_cut(id, limbs);
    queue_aftermath(s.ped, limbs, whole, alive, true);
    return 1;
}
// Cut you or your companion. 1: done; 2: once the copy is there; else what the game said (-3: no way to give the body back).
int submit(const H& ped, bool you, uint32_t id, uint32_t attacker, uint64_t limbs, const cut_push::Push& push, bool whole)
{
    if (mode() == Off || working()) return -3;
    Slot* s = slot_for(ped);
    if (!s) return -3;
    if (!you) {
        if (!s->record.valid()) s->record = record_of(ped);
        if (!s->record.valid()) return -3;
        return cut_now(*s, id, attacker, limbs, push, whole);
    }
    s->hurt_at = g_time;
    if (s->cut || exists(s->copy)) return cut_now(*s, id, attacker, limbs, push, whole);
    s->copy = {};
    if (health(ped) <= 1 && !body_double::busy()) return -3; // killed whole, with no copy: too late
    if (in_vehicle(ped) && !body_double::busy()) return -3;
    if (g_wait.on && same(g_wait.ped, ped)) g_wait.limbs |= limbs;
    else g_wait = {true, ped, id, attacker, limbs, push, whole, g_time};
    g_wait.whole |= whole;
    copy_of(ped);
    return body_double::busy() || g_owed ? 2 : (g_wait.on = false, -3);
}

void copies_tick(const H& you)
{
    if (g_owed) held_lately(you); // when exactly they let go
    if (body_double::busy() && held_lately(g_copy_of) && body_double::cancel()) g_owed = true;
    if (g_wait.on && g_owed && !body_double::busy() && same(you, g_wait.ped)) copy_of(you); // a cut waits: as soon as they let go
    if (body_double::busy()) {
        const uint64_t model = g_inv.call<uint64_t>(vise::natives::ENTITY::GET_ENTITY_MODEL, g_copy_of);
        body_double::each_new([&](const H& h) {
            if (same(h, you) || same(h, g_copy_of) || g_inv.call<uint64_t>(vise::natives::ENTITY::GET_ENTITY_MODEL, h) != model) return;
            hide(h);
            put_away(h);
            g_making = h;
        });
        H made{};
        const auto st = body_double::poll(made);
        if (st == body_double::Done) {
            g_making = {};
            if (exists(made)) {
                g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_AS_MISSION_ENTITY, made, true, true);
                hide(made);
                put_away(made);
                Slot* s = find(g_copy_of);
                if (g_step == MoveIn && same(g_copy_of, g_job.ped)) g_job.copy = made;
                else if (s && !s->cut && s->ped.valid()) { remove(s->copy); s->copy = made; } // (a new look: the old one has waited until now)
                else remove(made);
                say("copy made");
            }
        } else if (st == body_double::Failed) {
            say("the game made no copy");
            g_wait.on = false;
            g_ready_next = g_time + 10;
            remove(g_making);
        }
    }
    if (g_wait.on) {
        Slot* s = find(g_wait.ped);
        if (!s || !exists(g_wait.ped) || g_time - g_wait.since > (health(g_wait.ped) <= 1 ? kDeadWaits : kCutWaits) || !same(you, g_wait.ped)) g_wait.on = false;
        else if (exists(s->copy)) {
            g_wait.on = false;
            cut_now(*s, g_wait.id, g_wait.attacker, g_wait.limbs, g_wait.push, g_wait.whole);
        }
    }
    for (Slot& s : g_slots)
        if (!s.cut && s.copy.valid() && mode() == Off) remove(s.copy);
}

// A missing right hand holds nothing: the game keeps you from choosing a weapon until you have a whole body again (or die: the
// next one must not inherit it). Without the left one, only what takes both hands is put away.
constexpr uint64_t kRightHand = (1ull << game::RHand) | (1ull << game::RForearm) | (1ull << game::RUpperArm);
constexpr uint64_t kLeftHand = (1ull << game::LHand) | (1ull << game::LForearm) | (1ull << game::LUpperArm);
H g_disarmed{};                     // who may not choose a weapon
double g_hands_next = 0;
void free_hands()
{
    if (!g_disarmed.valid()) return;
    using namespace vise::natives;
    const H you = player();
    if (exists(g_disarmed)) g_inv.invoke_void(WEAPON::_ENABLE_WEAPON_SELECTION_FOR_PED, g_disarmed, true);
    if (you.valid() && !same(you, g_disarmed)) g_inv.invoke_void(WEAPON::_ENABLE_WEAPON_SELECTION_FOR_PED, you, true);
    g_disarmed = {};
    say("weapons can be chosen again");
}
void hands_tick(const H& you)
{
    using namespace vise::natives;
    const Slot* s = working() ? nullptr : find(you);
    const uint64_t cut = s && !s->died && health(you) > 1 ? s->cut : 0;
    const bool none = (cut & kRightHand) != 0;
    if (g_disarmed.valid() && (!none || !same(g_disarmed, you))) free_hands();
    if (none && !g_disarmed.valid()) {
        g_inv.invoke_void(WEAPON::_DISABLE_WEAPON_SELECTION_FOR_PED, you, true, int32_t(0));
        g_disarmed = you;
        g_hands_next = 0;
        say("the right hand is gone: no weapons");
    }
    if ((!none && !(cut & kLeftHand)) || (g_time < g_hands_next && g_hands_next - g_time < 1)) return;
    g_hands_next = g_time + .1;
    if (!g_inv.call<bool>(WEAPON::IS_PED_ARMED, you, int32_t(7))) return;
    if (!none) {
        alignas(16) uint32_t held = 0;
        if (!g_inv.call<bool>(WEAPON::GET_CURRENT_PED_WEAPON, you, &held, int32_t(0), false) || !g_inv.call<bool>(WEAPON::_IS_WEAPON_TWO_HANDED, held)) return;
    }
    const uint32_t fists = g_inv.call<uint32_t>(WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH, you);
    if (fists) g_inv.invoke_void(WEAPON::SET_CURRENT_PED_WEAPON, you, fists, true, int32_t(0), false, false, int32_t(4));
}

// Your own bodies, one step at a time, behind the cover.
void job_tick(const H& you)
{
    const double t = g_time - g_step_at;
    auto done = [&](const char* how) {
        const bool moved = g_step != MoveIn && !same(you, g_job.ped);
        say(how);
        remove(g_job.copy); // (never the body you are in)
        if (moved && !same(you, g_fresh)) g_dress.start(you); // staying in the copy: that one, then
        g_job = Slot{};
        go(Rest);
        g_ground = {};
        if (g_ride.car.valid() && moved && !same(car_of(you), g_ride.car)) { // no seat: at least solid again
            sit(you);
            g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_COLLISION, you, true, true, false);
        }
        g_ride = {};
        if (moved) g_arms_at = g_time + 3;
        if (g_cover > 0 && g_uncover <= 0) g_uncover = g_time + .3;
    };
    // give the cut body back to its slot and try again later, without the cover until then
    auto later = [&](const char* how) {
        Slot keep = g_job;
        keep.copy = {};
        keep.dead_at = g_time + 15;
        remove(g_job.copy);
        if (Slot* s = slot_for(keep.ped)) *s = keep;
        done(how);
    };
    if (!you.valid()) return;
    keep_up(you);
    switch (g_step) {
    case Rest: break;
    case MoveIn:
        if (!same(you, g_job.ped)) return later("someone else is played now: left for later");
        if (!exists(g_job.copy)) {
            g_job.copy = {};
            if (t > 6) return later("no copy to move into");
            copy_of(you); // stands in for a moment only: the fresh body follows
            return;
        }
        if (t < .1 || g_time >= g_next) { g_next = g_time + .25; stage(g_job.copy); }
        if (body_double::parts(g_job.copy) < kDressed && t < 6) return;
        // let the game finish: it may fade, or put you in a car, a moment after you are up
        if (const H car = car_of(you); g_faded || !same(car, g_last_car)) { g_last_car = car; g_placed = g_time; }
        if ((t < 1 || g_time - g_placed < .5) && t < 8) return;
        note_ride(you);
        remember_health(you);
        note_state(you);
        g_arms_before = carried(you);
        if (!enter(g_job.copy)) return later("the game refused the copy");
        return go(Moved);
    case Moved:
        if (!same(you, g_job.copy)) { if (t > 5) done("the move into the copy did not take"); return; }
        if (t < .1) return; // nothing else on them in the tick of the switch
        restore_health(you, false);
        get_out(g_job.ped);
        hide(g_job.ped);
        g_tries = 0;
        return go(Remove);
    case Remove:
        if (t < .25) return;
        if (exists(g_job.ped)) {
            if (t > 5) { if (g_cfg.log) say("the old body would not go"); return done("staying in the copy"); }
            if (g_time < g_next) return;
            g_next = g_time + .5;
            dismiss(g_job.ped, g_job.record);
            return;
        }
        if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: player gore: the old body went after %.1fs, attempt %d", t, g_tries);
        if (!g_job.record.valid()) return done("no record of the character: staying in the copy");
        g_fresh = {};
        g_stale = true;
        tell_place(g_job.record, "asking for a fresh body");
        return go(Fresh);
    case Fresh:
        if (g_time < g_next) return;
        g_next = g_time + .1;
        sit(you); // (the car is not left without its driver)
        if (!exists(g_fresh)) {
            // hands back the character's body if there is one, else asks for one
            g_fresh = g_inv.call<H>(vise::natives::PERSCHAR::_FORCE_SPAWN_PERSCHAR, g_job.record);
            if (exists(g_fresh) && same(g_fresh, you)) return done("the copy counts as the character");
            if (exists(g_fresh) && g_stale) { // there already: some other old body of the character, perhaps a cut one
                hide(g_fresh);
                dismiss(g_fresh, g_job.record);
                g_fresh = {};
                return;
            }
            g_stale = false;
            if (exists(g_fresh)) { stage(g_fresh); place(g_fresh, you); g_fresh_at = g_time; g_dressing = false; }
        } else if (const uint32_t n = body_double::parts(g_fresh); g_dressing || n >= kDressed || g_time - g_fresh_at > kDressLimit) {
            if (!g_dressing) { g_dressing = true; g_dress.start(g_fresh); }
            if (g_dress.tick()) return; // (it has its own limits)
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: player gore: the fresh body took %.1fs, parts %u", t, n);
            if (enter(g_fresh)) return go(Enter);
            remove(g_fresh);
            return done("the game refused the fresh body: staying in the copy");
        }
        if (t > kFreshLimit) {
            remove(g_fresh);
            tell_place(g_job.record, "no fresh body yet");
            if (g_rescues >= kRescues) return done("no real body: staying in the copy until the next respawn");
            g_rescue = {g_job.record, you, g_time, g_time + 1, g_time};
            return done("in the copy for now, still asking for the real body");
        }
        return;
    case Enter:
        if (!same(you, g_fresh)) { if (t > 5) { remove(g_fresh); done("the move into the fresh body did not take"); } return; }
        if (t < .1) return;
        restore_health(you, true);
        if (exists(g_job.copy)) { get_out(g_job.copy); hide(g_job.copy); }
        if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: player gore: in a fresh body, character %08X, parts %u",
                            g_inv.call<uint32_t>(vise::natives::PLAYER::_GET_PLAYER_CHARACTER_HASH, uint32_t(0)), body_double::parts(you));
        return go(Entered);
    case Entered:
        if (t < .2 || (body_double::parts(you) < kDressed && t < 4)) return; // not shown before your clothes are there
        if (g_ride.car.valid()) {
            if (exists(g_job.copy)) { remove(g_job.copy); return; }
            if (t < 3 && !sit(you)) return;
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: player gore: back in the car: %d", same(car_of(you), g_ride.car));
        }
        // not before the ground holds you
        else if (g_ground.on && (t < .6 || g_time - g_ground.put_at < .6) && t < 10) return;
        compare_state(you);
        return done("done");
    }
}

// Still in the copy: go on asking, and change over as soon as the real body is there.
void rescue_tick(const H& you)
{
    if (!g_rescue.record.valid() || working() || g_time < g_rescue.next) return;
    g_rescue.next = g_time + .5;
    if (!same(you, g_rescue.body)) { // someone else is played now, or the game was loaded
        g_rescue = {};
        return;
    }
    if (down(you) || vise::game::Protagonist(g_inv).is_swap_active()) return;
    if (const H car = car_of(you); car.valid() && g_inv.call<float>(vise::natives::ENTITY::GET_ENTITY_SPEED, car) > 1.f) return; // not while driving
    if (g_time - g_rescue.told > 10) { g_rescue.told = g_time; tell_place(g_rescue.record, "still asking"); }
    const H real = g_inv.call<H>(vise::natives::PERSCHAR::_FORCE_SPAWN_PERSCHAR, g_rescue.record);
    if (!exists(real) || same(real, you)) return;
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: player gore: the real body is here after %.0fs more", g_time - g_rescue.since);
    ++g_rescues;
    stage(real);
    place(real, you);
    remember_health(you);
    note_ride(you);
    g_ground = {true, g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, you, true)};
    g_job = Slot{};
    if (Slot* s = find(you)) { remove(s->copy); *s = Slot{}; }
    g_job.copy = you;
    g_job.record = g_rescue.record;
    g_fresh = real;
    g_fresh_at = g_time;
    g_dressing = false;
    g_stale = false;
    g_rescue = {};
    g_cover = g_time;
    g_uncover = 0;
    go(Fresh);
}

void ally_tick(const H& you, bool hidden_now)
{
    if (g_ally.on) {
        if (g_time < g_ally.next) return;
        g_ally.next = g_time + .25;
        if (exists(g_ally.old) && !same(g_ally.old, you)) dismiss(g_ally.old, g_ally.record);
        else {
            const H made = g_inv.call<H>(vise::natives::PERSCHAR::_FORCE_SPAWN_PERSCHAR, g_ally.record);
            if (exists(made) && !same(made, you)) {
                const H partner = vise::game::Protagonist(g_inv).get_partner_ped();
                if (!partner.valid()) g_inv.invoke_void(vise::natives::PLAYER::_SET_PARTNER_PLAYER_PED, made);
                const auto a = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, you, true);
                const auto b = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, made, true);
                const float x = a.x - b.x, y = a.y - b.y;
                if (x * x + y * y > 30.f * 30.f && !in_vehicle(made)) { // made where they were: bring them along
                    const float dir = g_inv.call<float>(vise::natives::ENTITY::GET_ENTITY_HEADING, you);
                    const vise::Vec3 at{a.x + std::sin(dir) * 1.5f, a.y - std::cos(dir) * 1.5f, a.z};
                    g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_COORDS_NO_OFFSET, made, at, false, false, false, 0.f);
                }
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: player gore: companion in a fresh body, parts %u, partner known %d", body_double::parts(made), partner.valid());
                g_ally_dress.start(made);
                g_ally = {};
                return;
            }
        }
        if (g_time - g_ally.since > 20) { say("no fresh companion came: left to the game"); g_ally = {}; }
        return;
    }
    for (Slot& s : g_slots) {
        if (!s.cut || same(s.ped, you) || (g_step != Rest && same(s.ped, g_job.ped))) continue;
        if (!exists(s.ped)) { say("the game removed the companion's cut body itself"); remove(s.copy); s = Slot{}; continue; }
        const bool is_down = down(s.ped);
        if (is_down && health(s.ped) <= 1 && !s.died) { s.died = true; s.dead_at = g_time; }
        // up again after dying; or nobody sees it: a fade, a load, or out of view for a while
        const bool unseen = s.died && g_time - s.dead_at > 10 && !g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_ON_SCREEN, s.ped);
        if (!((s.died && !is_down) || hidden_now || g_ally.reload || unseen) || !s.record.valid() || in_vehicle(s.ped)) continue;
        remove(s.copy);
        g_ally = {true, s.record, s.ped, g_time, 0, false};
        g_tries = 0;
        tell_place(s.record, "a fresh body for your companion");
        s = Slot{};
        return;
    }
    g_ally.reload = false;
}

// loading: the game's loading screen is up; faded: the screen is black
void tick(bool loading, bool faded)
{
    static bool was_loading = false;
    g_faded = faded;
    if (loading) { was_loading = true; return; }
    const H you = player();
    if (was_loading) {
        was_loading = false;
        look::loaded();
        g_dress = {}; g_ally_dress = {};
        g_ally.reload = true;
        for (Slot& s : g_slots) if (s.cut) { s.died = true; s.dead_at = 0; } // back from a load with the same torn body: replace it
    }
    if (g_loose.valid()) {
        if (working()) g_loose_until = g_time + 3;
        if (g_time > g_loose_until || !exists(g_loose)) g_loose = {};
        else {
            g_inv.invoke_void(vise::natives::ENTITY::FREEZE_ENTITY_POSITION, g_loose, false);
            g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_INVINCIBLE, g_loose, working());
        }
    }
    if (you.valid()) { look(you); ready(you); copies_tick(you); arms_tick(you); hands_tick(you); }
    if (you.valid() && g_step == Rest) {
        if (Slot* s = find(you); s && s->cut) {
            if (down(you)) { if (health(you) <= 1 && !s->died) { s->died = true; s->dead_at = g_time; } }
            else if (s->died && g_time - s->dead_at > .5 && !vise::game::Protagonist(g_inv).is_swap_active()) {
                say("up again in the cut body: changing bodies");
                g_wait.on = false;
                g_rescue = {};
                g_rescues = 0;
                g_job = *s;
                *s = Slot{};
                g_last_car = car_of(you);
                g_placed = g_time;
                if (g_cover <= 0) { g_cover = g_time; g_uncover = 0; }
                g_ground = {};
                go(MoveIn);
            }
        }
    }
    if (you.valid()) rescue_tick(you);
    job_tick(you);
    if (!working()) g_dress.tick();
    g_ally_dress.tick();
    keep_hidden();
    if (you.valid()) ally_tick(you, faded || g_cover > 0);
}

// How black the screen is kept, 0 to 1.
float cover()
{
    if (g_cover <= 0) return 0;
    if (g_uncover <= 0 && g_time - g_cover > kCoverLimit) g_uncover = g_time;
    if (g_uncover <= 0 || g_time < g_uncover) return 1;
    const float a = 1 - float((g_time - g_uncover) / .8);
    if (a <= 0) { g_cover = g_uncover = 0; return 0; }
    return a;
}
void stop()
{
    free_hands();
    g_dress = {}; g_ally_dress = {}; g_dressing = false;
    look::forget();
    for (Slot& s : g_slots) { remove(s.copy); s = Slot{}; }
    remove(g_job.copy);
    remove(g_making);
    if (g_fresh.valid() && g_step == Fresh) remove(g_fresh);
    g_job = Slot{}; g_fresh = {}; g_wait = {}; g_ally = {}; g_rescue = {}; g_ride = {}; g_loose = {}; g_ground = {}; g_arms_at = 0;
    g_held_at = -100;
    g_calm_since = g_time;
    g_last_health = 0;
    g_move = {};
    g_owed = g_said = false;
    g_step = Rest;
    g_cover = g_uncover = 0;
}
} // namespace player_gore
