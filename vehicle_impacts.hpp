// Included inside Overkill's implementation namespace, after the character-protection helpers.
// All gameplay calls run on the script tick. No debugger, injection or background thread is used.
namespace vehicle_impacts {
enum class Event { None, Occupant, World, VehicleStrike };
struct State {
    uint32_t id = 0;
    vise::NativeHandle ped{}, vehicle{};
    vise::Vec3 velocity{}, car_velocity{}, position{}, before{}; // before: how they were moving when the last impact came
    float body_health = 1;
    int health = 0;
    bool seated = false, airborne = false, sampled = false;
    bool ped_collided = false, car_collided = false, ragdoll = false;
    int recent_native_damage = 0;
    double damaged_at = -100;
    double sampled_at = 0, event_until = 0;
    impact_rules::Cooldowns cooldown;
    Event event = Event::None;
    bool event_vehicle_bone = false;
};
std::vector<State> states;
double next_sample = 0;
float previous_scale = 1;
bool same(vise::NativeHandle a, vise::NativeHandle b) { return a.lo == b.lo && a.hi == b.hi; }
impact_rules::Vector vector(vise::Vec3 v) { return {v.x, v.y, v.z}; }
bool seated(vise::NativeHandle h) { return g_inv.call<bool>(vise::natives::PED::IS_PED_SITTING_IN_ANY_VEHICLE, h); }
void clear()
{
    states.clear(); next_sample = 0;
}
Event event_for(uint32_t slot)
{
    return slot < states.size() && g_time <= states[slot].event_until ? states[slot].event : Event::None;
}
vise::Vec3 motion_before(uint32_t slot) { return slot < states.size() && g_time <= states[slot].event_until ? states[slot].before : vise::Vec3{}; }
void consume(uint32_t slot) { if (slot < states.size()) states[slot].event = Event::None; }
bool vehicle_bone(uint32_t slot) { return slot < states.size() && states[slot].event_vehicle_bone; }
void tick()
{
    if (g_time < next_sample) return;
    next_sample = g_time + .05; // 20 Hz; collision policy uses velocity changes, not frame-rate-dependent acceleration.
    if (g_time < g_settle_until || g_inv.call<bool>(vise::natives::DLC::GET_IS_LOADING_SCREEN_ACTIVE) ||
        g_inv.call<bool>(vise::natives::CAMERA::IS_SCREEN_FADED_OUT)) { clear(); return; }
    float scale = 1;
    slowmo::read_scale(scale);
    const bool resample = scale < .02f || std::fabs(scale - previous_scale) > .05f;
    previous_scale = scale;
    game::Pool pool{};
    if (!game::read_pool(pool)) return;
    if (states.size() < pool.capacity) states.resize(pool.capacity);
    const auto player = vise::game::Player::local(g_inv).ped_handle();
    const auto partner = vise::game::Protagonist(g_inv).get_partner_ped();
    for (uint32_t i = 0; i < pool.capacity; ++i) {
        State& s = states[i];
        uint32_t id = 0;
        if (!game::pool_id(pool, i, id)) { s = {}; continue; }
        if (s.id != id) s = {};
        vise::NativeHandle h{};
        if (!game::to_handle(reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride)), h)) continue;
        const int health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
        // A lethal crash still counts as a crash for someone sampled alive in their seat.
        if ((health <= 0 && !(s.sampled && s.seated)) ||
            !g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, h)) { s.sampled = false; continue; }
        const bool is_player = player.valid() && same(h, player);
        // Added collision injuries must not interfere with the named cast's mission state, nor a mission's own people.
        // (Decided ahead of any crash, without asking who did it. Once against you, a mission's ped stays eligible, so this
        // does not flip back and forth with combat.)
        if (!is_player && spared(h, partner, player, false, "crash injuries")) { s.sampled = false; continue; }
        s.id = id; s.ped = h;
        const bool in_seat = seated(h);
        if (s.seated && !in_seat && g_cfg.log) logf(VISE_LOG_INFO, "overkill: ped left vehicle; subsequent contacts use outside impact handling");
        const auto vehicle = in_seat ? g_inv.call<vise::NativeHandle>(vise::natives::PED::GET_VEHICLE_PED_IS_USING, h, false) : vise::NativeHandle{};
        auto velocity = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_VELOCITY, h, int32_t(0));
        const auto position = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, h, true);
        const bool airborne = g_inv.call<bool>(vise::natives::ENTITY::IS_ENTITY_IN_AIR, h);
        const bool ragdoll = !in_seat && g_inv.call<bool>(vise::natives::PED::IS_PED_RAGDOLL, h);
        const bool ped_collided = !in_seat && g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING, h);
        vise::Vec3 car_velocity{};
        float body_health = 1;
        bool car_collided = false;
        if (in_seat && vehicle.valid()) {
            car_velocity = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_VELOCITY, vehicle, int32_t(0));
            body_health = g_inv.call<float>(vise::natives::VEHICLE::GET_VEHICLE_BODY_HEALTH, vehicle);
            car_collided = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING, vehicle);
        }
        const double dt = g_time - s.sampled_at;
        const float moved = impact_rules::speed_change(vector(s.position), vector(position));
        const bool continuous = s.sampled && !resample && dt > 0 && dt <= .25 &&
                                impact_rules::finite(vector(velocity)) &&
                                moved < 10.f + impact_rules::length(vector(s.velocity))*float(dt)*2.f;
        // A collision can spread its native damage across adjacent samples. Credit that short window too.
        if (!continuous || g_time - s.damaged_at > .25) s.recent_native_damage = 0;
        if (continuous && s.health > health) { s.recent_native_damage += s.health - health; s.damaged_at = g_time; }
        // This assists an ordinary exit only; never replace the game's own ragdoll or windscreen launch.
        if (continuous && !in_seat && !ragdoll && g_cfg.exit_momentum &&
            impact_rules::inherit_motion(s.seated, ped_collided, vector(s.car_velocity), vector(velocity))) {
            g_inv.invoke_void(vise::natives::ENTITY::SET_ENTITY_VELOCITY, h, s.car_velocity);
            velocity = s.car_velocity;
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: ordinary vehicle exit, inherited %.1f m/s before contact", impact_rules::length(vector(s.car_velocity)));
        }
        if (continuous && s.cooldown.ready(in_seat, g_time)) {
            bool hit = false;
            float impact = 0, strength = 0;
            Event event = Event::None;
            if (in_seat && s.seated && same(vehicle, s.vehicle)) {
                const bool collided = impact_rules::new_contact(car_collided, s.car_collided);
                hit = impact_rules::hard_crash(vector(s.car_velocity), vector(car_velocity), collided,
                                              s.body_health-body_health, g_cfg.impact_min_speed);
                impact = impact_rules::speed_change(vector(s.car_velocity), vector(car_velocity));
                strength = g_cfg.occupant_impact_strength; event = Event::Occupant;
            } else if (!in_seat) {
                const bool collided = impact_rules::new_contact(ped_collided, s.ped_collided, ragdoll && !s.ragdoll);
                const bool landed = s.airborne && !airborne;
                // Once outside, contact belongs to the exposed ped, including right after leaving a car.
                // Without a ped collision/landing, the car's speed loss alone cannot cause world damage.
                const auto before = s.seated ? s.car_velocity : s.velocity;
                hit = g_cfg.world_impact_damage &&
                      impact_rules::world_impact(vector(before), vector(velocity), collided, landed, g_cfg.impact_min_speed);
                impact = impact_rules::lost_speed(vector(before), vector(velocity));
                strength = g_cfg.world_impact_strength;
                event = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE, h) ? Event::VehicleStrike : Event::World;
            }
            if (hit) {
                s.cooldown.mark(in_seat, g_time);
                s.event = event; s.event_until = g_time + .25;
                s.before = s.seated ? s.car_velocity : s.velocity;
                const int max_health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, h);
                const int already_taken = s.recent_native_damage;
                s.recent_native_damage = 0;
                s.event_vehicle_bone = event == Event::VehicleStrike && already_taken > 0;
                const int wanted = impact_rules::damage(impact, max_health, strength);
                const int add = impact_rules::supplement(wanted, already_taken);
                if (add > 0)
                    g_inv.invoke_void(vise::natives::PED::APPLY_DAMAGE_TO_PED, h, int32_t(add), int32_t(0),
                                      vise::NativeHandle{}, false, joaat32("WEAPON_FALL"));
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: %s impact %.1f m/s, game damage %d, added %d",
                                   event == Event::Occupant ? "occupant crash" : "world", impact, already_taken, add);
            }
        }
        s.vehicle = vehicle; s.velocity = velocity; s.car_velocity = car_velocity; s.position = position;
        s.body_health = body_health; s.health = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
        s.seated = in_seat; s.airborne = airborne; s.sampled_at = g_time; s.sampled = !resample;
        s.ped_collided = ped_collided; s.car_collided = car_collided; s.ragdoll = ragdoll;
    }
}
} // namespace vehicle_impacts
