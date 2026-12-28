#pragma once
#include <algorithm>
#include <cmath>

// Collision policy, independent of game natives so the same rules can be exercised offline.
namespace overkill::impact_rules {
struct Vector { float x = 0, y = 0, z = 0; };
inline bool finite(Vector v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
inline float length(Vector v) { return std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z); }
inline float speed_change(Vector before, Vector after)
{
    if (!finite(before) || !finite(after)) return 0;
    return length({before.x-after.x, before.y-after.y, before.z-after.z});
}
// Only kinetic speed lost at contact: a turn at constant speed is not a new world impact.
inline float lost_speed(Vector before, Vector after)
{
    if (!finite(before) || !finite(after)) return 0;
    const float a = length(before), b = length(after);
    if (a <= b) return 0;
    return a - b;
}
inline bool new_contact(bool collided, bool previously_collided, bool new_ragdoll = false)
{
    return collided && (!previously_collided || new_ragdoll);
}
inline bool hard_crash(Vector before, Vector after, bool collision, float body_loss, float minimum)
{
    return (collision || body_loss > .001f) && speed_change(before, after) >= minimum;
}
inline bool world_impact(Vector before, Vector after, bool collision, bool landed, float minimum)
{
    return (collision || landed) && lost_speed(before, after) >= minimum;
}
enum class Contact { Occupant, VehicleStrike, World };
inline Contact contact(bool seated, bool struck_by_vehicle)
{
    if (seated) return Contact::Occupant;
    return struck_by_vehicle ? Contact::VehicleStrike : Contact::World;
}
// Damage is a share of maximum health: 15 m/s of lost speed is 50% at strength 1.
inline int damage(float impact_speed, int max_health, float strength)
{
    if (!std::isfinite(impact_speed) || !std::isfinite(strength) || impact_speed <= 0 || strength <= 0 || max_health <= 0) return 0;
    const double share = std::clamp(double(impact_speed)*impact_speed / 450.0 * strength, 0.0, 3.0);
    return int(std::min(share * max_health + .5, 1000000.0));
}
inline int supplement(int wanted, int already_taken) { return std::max(0, wanted - std::max(0, already_taken)); }
struct Cooldowns {
    double crash = 0, world = 0;
    bool ready(bool seated, double now) const { return now >= (seated ? crash : world); }
    void mark(bool seated, double now) { if (seated) crash = now + 1; else world = now + .5; }
};
// Restore inherited motion once, before the first contact. Never continuously accelerate a ragdoll through a wall.
inline bool inherit_motion(bool left_vehicle, bool collision, Vector previous, Vector current)
{
    return left_vehicle && !collision && finite(previous) && finite(current) &&
           length(previous) >= 5 && length(current) + 2 < length(previous);
}
}
