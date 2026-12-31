// Included inside namespace overkill, after vehicle_impacts.hpp.
#pragma once

// The game's own wounds, put on for every kind of hit instead of the few it uses them for. Independent of the cuts.
// Nothing here ever takes them off: washing, healing and respawning are the game's own doing.
namespace wounds {
enum Area { HeadNeck, LeftChest, RightChest, LeftArm, RightArm, LeftLeg, RightLeg, kAreas };
constexpr const char* kNames[kAreas] = {"head", "left chest", "right chest", "left arm", "right arm", "left leg", "right leg"};
// The damage packs the game's blood effects (data/effects/vfxbloodinfo, 1.0.2.1) use for a hit on each of these. Their
// names are not known, only the hashes; the areas are read from the table's own body part names.
constexpr uint32_t kPacks[kAreas] = {0xCE0CA3B7, 0xDF2265B3, 0xFCAB007B, 0xB07D2348, 0xCF08606E, 0x670BF1B6, 0xF54F8E33};
constexpr double kGap = .3;     // seconds before the same area is marked again
constexpr int kMost = 4;        // times one area is marked before it is left alone...
constexpr double kForget = 20;  // ...until it has had none for this long
// Crashes, falls and being hit by a car, by the share of full health taken: a knock leaves nothing.
constexpr float kKnock = .15f;  // from here one part is marked
constexpr float kSmash = .35f;  // from here a second one
constexpr double kOneCrash = 1; // hits closer together than this are one crash

// `roll` (0 to 1) picks the side for the torso: the game names no side for a hit there.
Area area_of(const BonePart& part, float roll)
{
    switch (limb_group(part.limb < 0 ? game::Head : part.limb)) {
    case 1: return part.limb <= game::LUpperArm ? LeftArm : RightArm;
    case 2: return part.limb <= game::LThigh ? LeftLeg : RightLeg;
    default: return part.limb == game::Head ? HeadNeck : roll < .5f ? LeftChest : RightChest;
    }
}

struct Mark { double at = -100; int times = 0; };
struct Seen {
    uint32_t id = 0;
    int health = 0;
    double since = 0;
    bool person = false;
    Mark marks[kAreas];
    double crash_at = -100;             // this crash: its last hit, the health it took, the parts it marked
    int crash_taken = 0, crash_marks = 0;
};
std::vector<Seen> seen;
double hold_until = 0;
void clear() { seen.clear(); }

// Before scan(), which forgets who did the damage.
void tick()
{
    if (!g_cfg.wounds) { clear(); return; }
    game::Pool pool{};
    if (!game::read_pool(pool)) return;
    if (seen.size() < pool.capacity) seen.resize(pool.capacity);
    // spawning and loading set health directly: not damage
    if (g_inv.call<bool>(vise::natives::DLC::GET_IS_LOADING_SCREEN_ACTIVE) ||
        g_inv.call<bool>(vise::natives::CAMERA::IS_SCREEN_FADED_OUT) || player_gore::working())
        hold_until = g_time + 3.0;
    const auto player = vise::game::Player::local(g_inv).ped_handle();
    const auto partner = vise::game::Protagonist(g_inv).get_partner_ped();
    auto same = [](const vise::NativeHandle& a, const vise::NativeHandle& b) { return a.valid() && a.lo == b.lo && a.hi == b.hi; };
    for (uint32_t i = 0; i < pool.capacity; ++i) {
        uint32_t id = 0;
        Seen& s = seen[i];
        if (!game::pool_id(pool, i, id)) { s.id = 0; continue; }
        if (s.id == id && !s.person) continue;
        vise::NativeHandle h{};
        if (!game::to_handle(reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride)), h)) continue;
        const int now = g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, h);
        if (s.id != id) { // new here
            s = Seen{};
            s.id = id;
            s.health = now;
            s.since = g_time;
            s.person = g_inv.call<bool>(vise::natives::PED::IS_PED_HUMAN, h); // the wounds are made for people
            continue;
        }
        const int drop = s.health - now;
        s.health = now;
        const bool lead = same(h, player) || same(h, partner);
        if (drop <= 0 || g_time < hold_until || g_time - s.since < 3.0) continue;

        // You and your companion as player gore says (never, the killing blow, or every hit), with dismemberment off too;
        // story characters never, like the cuts.
        if (player_gore::spare(h)) continue;
        // logged for a script's ped: a wound of 5% of max health or more every time, a smaller one when the answer changes
        const char* asked = !g_cfg.log || lead ? nullptr
            : drop * 20 >= (std::max)(1, g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, h)) ? "wound" : "small wound";
        if (lead ? g_cfg.player_gore == player_gore::Off || (g_cfg.player_gore == player_gore::OnDeath && now > 1) : spared(h, partner, player, true, asked)) continue;
        const bool by_ped = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED, h);
        const bool by_vehicle = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE, h);
        const bool by_object = g_inv.call<bool>(vise::natives::ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_OBJECT, h);
        const bool contact = vehicle_impacts::event_for(i) != vehicle_impacts::Event::None;
        const auto at = g_inv.call<vise::Vec3>(vise::natives::ENTITY::GET_ENTITY_COORDS, h, true);
        const bool blast = vise::game::Fire(g_inv).is_explosion_in_sphere(vise::game::ExplosionTag::DontCare, at, g_cfg.explosion_radius);
        if (!by_ped && !by_vehicle && !by_object && !contact && !blast) continue; // a script, or bleeding out

        bool hit[kAreas]{};
        uint32_t bone = 0;
        const BonePart* part = blast || (contact && !vehicle_impacts::vehicle_bone(i)) ? nullptr : hit_part(h, bone);
        auto any = [] { return (std::min)(int(g_rng.next() * float(kAreas)), kAreas - 1); };
        if (blast) { // all over
            hit[LeftChest] = hit[RightChest] = true;
            for (bool& a : hit) if (g_rng.next() < .5f) a = true;
        } else if (by_vehicle || contact) { // cars, walls and the ground: by how hard it was
            if (g_time - s.crash_at > kOneCrash) s.crash_taken = s.crash_marks = 0;
            s.crash_at = g_time;
            s.crash_taken += drop;
            const int full = (std::max)(1, g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_MAX_HEALTH, h));
            const float share = float(s.crash_taken) / float(full);
            const int most = share >= kSmash ? 2 : share >= kKnock || now <= 1 ? 1 : 0;
            if (s.crash_marks < most) hit[part ? int(area_of(*part, g_rng.next())) : any()] = true;
            if (s.crash_marks + 1 < most) hit[any()] = true;
            s.crash_marks = (std::max)(s.crash_marks, most);
        } else hit[part ? int(area_of(*part, g_rng.next())) : any()] = true;
        // (scan() leaves you alone then: a later health change must not count as this hit)
        if (same(h, player) && player_gore::mode() == player_gore::Off) g_inv.invoke_void(vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, h);
        for (int a = 0; a < kAreas; ++a) {
            Mark& m = s.marks[a];
            if (g_time - m.at > kForget) m.times = 0;
            if (!hit[a] || g_time - m.at < kGap || m.times >= kMost) continue;
            m.at = g_time;
            ++m.times;
            // as the game's own hits do it: no delay, full strength
            g_inv.invoke_void(vise::natives::PED::APPLY_PED_DAMAGE_PACK, h, kPacks[a], 0.f, 1.f);
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: wound on the %s%s (%s)", kNames[a], !lead ? "" : same(h, player) ? " of you" : " of your companion",
                                blast ? "explosion" : by_vehicle || contact ? "impact" : by_ped ? "hit" : "object");
        }
    }
}
} // namespace wounds
