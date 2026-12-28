// Included inside namespace menu. The rows with a value to set: numbers are sliders and choices are lists, both changed
// with left and right. Menus too old for them (VISE's before menu interface 1.2) keep "press for the next one".
#pragma once

struct Slide { float lo, hi, step; bool whole; const char* unit; }; // in the units shown
constexpr float kNeverShown = 105; // one step past 100%: this part never comes off

int part_of(int r) // which body part's row, or -1
{
    r = same_row(r);
    if (r >= TPartFirst && r <= TPartLast) return r - TPartFirst;
    if (r >= ImpactPartFirst && r <= ImpactPartLast) return r - ImpactPartFirst;
    return -1;
}
bool slide(int r, Slide& s)
{
    r = same_row(r);
    if (const int k = part_of(r); k >= 0) { s = {5, k == TpTorso ? 100 : kNeverShown, 5, true, "%"}; return true; }
    if (cam_chance_row(r)) { s = {0, 100, 5, true, "%"}; return true; }
    if (cam_length_row(r)) { s = {.5f, 6, .25f, false, "s"}; return true; }
    switch (r) {
    case TChance: case ImpactChance: case TFallMin: case SurviveSmall: case SurviveLarge: s = {0, 100, 5, true, "%"}; return true;
    case TFallTo: s = {0, 1000, 5, true, "m, 0 = off"}; return true;
    case TFallFrom: s = {0, 500, 5, true, "m"}; return true;
    case BleedTime: if (fatal_note(r)) return false; s = {5, 120, 5, true, "s"}; return true;
    case YourBleed: s = {0, 120, 5, true, "s, 0 = same as everyone"}; return true;
    case WorldStrength: case OccupantStrength: s = {0, 300, 5, true, "%"}; return true;
    case ImpactMinimum: s = {15, 110, 5, true, "km/h"}; return true;
    case CamRange: s = {10, 500, 10, true, "m"}; return true;
    case SlowSpeed: s = {5, 50, 5, true, "%"}; return true;
    case Cooldown: s = {0, 30, 1, true, "s"}; return true;
    case AdvLongFrom: s = {0, 500, 10, true, "m, 0 = off"}; return true;
    case AdvHold: s = {.1f, 1, .05f, false, "s"}; return true;
    case AdvFreeze: s = {.1f, 3, .1f, false, "s"}; return true;
    case AdvFly: s = {.5f, 3, .1f, false, "x"}; return true;
    default: return false;
    }
}
// the setting behind a row and how many of its units make one shown; parts and distances are handled apart
float* number(int r, float& times)
{
    times = 1;
    if (cam_chance_row(r)) return &g_cfg.cam_chance[cam_kind(r)];
    if (cam_length_row(r)) return &g_cfg.cam_seconds[cam_kind(r)];
    switch (r) {
    case SurviveSmall: return &g_cfg.survive_small;
    case SurviveLarge: return &g_cfg.survive_large;
    case BleedTime: return &g_cfg.bleed_seconds;
    case YourBleed: return &g_cfg.your_bleed;
    case CamRange: return &g_cfg.killcam_range;
    case Cooldown: return &g_cfg.slowmo_cooldown;
    case AdvLongFrom: return &g_cfg.adv_long_from;
    case AdvHold: return &g_cfg.adv_long_hold;
    case AdvFreeze: return &g_cfg.adv_freeze;
    case AdvFly: return &g_cfg.adv_fly_speed;
    case ImpactMinimum: times = 3.6f; return &g_cfg.impact_min_speed;
    case WorldStrength: times = 100; return &g_cfg.world_impact_strength;
    case OccupantStrength: times = 100; return &g_cfg.occupant_impact_strength;
    case SlowSpeed: times = 100; return &g_cfg.slowmo_speed;
    default: return nullptr;
    }
}
// where the slider stands
float slide_value(int r)
{
    const OnRow on(r);
    r = on.row;
    Slide s{};
    if (!slide(r, s)) return 0;
    float v = 0, times = 1;
    if (const int k = part_of(r); k >= 0) {
        const float need = (r <= TPartLast ? shown_tune() : impact_shown()).need[k];
        v = need >= kNever ? kNeverShown : need * 100;
    }
    else if (r == TChance) v = shown_tune().chance * 100;
    else if (r == ImpactChance) v = impact_shown().chance * 100;
    else if (r == TFallTo) v = shown_tune().fall_to;
    else if (r == TFallFrom) v = shown_tune().fall_from;
    else if (r == TFallMin) v = shown_tune().fall_min * 100;
    else if (const float* f = number(r, times)) v = *f * times;
    return std::clamp(s.whole ? std::round(v) : v, s.lo, s.hi);
}
// One step from a value between the steps (from a preset, or the file) lands on the next step, not on another in between.
float snap(const Slide& s, float from, float to)
{
    const float at = (from - s.lo) / s.step, k = to > from ? std::floor(at + .01f) + 1 : std::ceil(at - .01f) - 1;
    const bool one = std::fabs(std::fabs(to - from) - s.step) < s.step * .1f;
    return std::clamp(s.lo + s.step * (one ? k : std::round((to - s.lo) / s.step)), s.lo, s.hi);
}
void slide_set(int r, float to)
{
    const OnRow on(r);
    r = on.row;
    Slide s{};
    const float from = slide_value(r);
    if (!slide(r, s) || !std::isfinite(to) || std::fabs(to - from) < s.step * .01f) return; // Enter on a slider sends it as it is
    const float v = snap(s, from, to);
    float times = 1;
    if (const int k = part_of(r); k >= 0) (r <= TPartLast ? edit_target() : impact_edit()).need[k] = v > 100 ? kNever : v / 100;
    else if (r == TChance) edit_target().chance = v / 100;
    else if (r == ImpactChance) impact_edit().chance = v / 100;
    else if (r == TFallMin) edit_target().fall_min = v / 100;
    else if (r == TFallTo) {
        Tune& t = edit_target();
        t.fall_to = v;
        if (v > 0 && t.fall_from >= v) t.fall_from = v - s.step; // full strength always ends before it
    }
    else if (r == TFallFrom) { Tune& t = edit_target(); t.fall_from = (std::min)(v, (std::max)(0.f, t.fall_to - 1)); }
    else if (float* f = number(r, times)) *f = v / times;
}

// ---- lists
constexpr int kBodyTimes[] = {0, 30, 60, 120, 300, 600, 1800, -1};
constexpr int kGoreTimes[] = {0, 30, 60, 120, 300, 600};
constexpr int kBodyCounts[] = {0, 5, 10, 20, 30, 50, 75, 100};
constexpr int kImpacts[] = {TWorld, TCrash, TVehicle};
template <size_t N> int place_in(const int (&all)[N], int v) // where v is, or the next one up
{
    for (size_t i = 0; i < N; ++i) if (all[i] == v) return int(i);
    for (size_t i = 0; i < N; ++i) if (all[i] > v) return int(i);
    return 0;
}
std::string time_text(int s) { return !s ? "Game default" : s < 0 ? "Until the limit below" : s < 60 ? std::to_string(s) + " s" : std::to_string(s / 60) + " min"; }
std::vector<int> gun_types()
{
    std::vector<int> v;
    for (int t = 0; t < kTypes; ++t) if ((!impact_type(t) || on_yours()) && t != TAnimal) v.push_back(t);
    return v;
}
std::vector<int> guns_of(int type) // -1 first: all of them
{
    std::vector<int> v{-1};
    for (int w = 0; w < kWeaponCount && v.size() < 64; ++w) if (listed_type(w) == type) v.push_back(w); // VISE takes 64 at most
    return v;
}
int index_in(const std::vector<int>& v, int x)
{
    const auto it = std::find(v.begin(), v.end(), x);
    return it == v.end() ? 0 : int(it - v.begin());
}
std::vector<std::string> options(int r) // none: not a list
{
    const OnRow on(r);
    r = on.row;
    std::vector<std::string> o;
    if (cam_approach_row(r)) return {"By distance", "Always fly", "Zoom, then cut", "Straight cut"};
    switch (r) {
    case TMode: return {"All weapons together", "By weapon type", "Each weapon"};
    case TType: for (int t : gun_types()) o.push_back(kTypeNames[t]); break;
    case TWeapon: for (int w : guns_of(sel_type)) o.push_back(w < 0 ? "All of this type" : kWeapons[w].name); break;
    case ImpactType: return {"Hitting the ground or walls", "Inside a crashing car", "Hit by a car"};
    case CamKind: return {"Running someone over", "Headshots", "Other gunshots", "Explosions", "Bleeding out"};
    case PlayerGore: return {"Off", "On the killing blow", "On every hit"};
    case BodyTime: for (int s : kBodyTimes) o.push_back(time_text(s)); break;
    case GoreTime: for (int s : kGoreTimes) o.push_back(time_text(s)); break;
    case BodyMax: for (int n : kBodyCounts) o.push_back(n ? std::to_string(n) : "Game default"); break;
    case PresetSlot: for (int k = 1; k <= kPresets; ++k) o.push_back(std::to_string(k)); break;
    case IniMode: return {"Ask me", "Apply at once", "Wait for a script reload"};
    default: break;
    }
    return o;
}
int chosen(int r)
{
    const OnRow on(r);
    r = on.row;
    if (cam_approach_row(r)) return g_cfg.cam_approach[cam_kind(r)];
    switch (r) {
    case TMode: return g_tune.mode;
    case TType: return index_in(gun_types(), sel_type);
    case TWeapon: return index_in(guns_of(sel_type), sel_weapon);
    case ImpactType: return place_in(kImpacts, sel_impact);
    case CamKind: return sel_cam;
    case PlayerGore: return g_cfg.player_gore;
    case BodyTime: return place_in(kBodyTimes, g_cfg.body_seconds);
    case GoreTime: return place_in(kGoreTimes, g_cfg.gore_seconds);
    case BodyMax: return place_in(kBodyCounts, g_cfg.max_bodies);
    case PresetSlot: return sel_preset;
    case IniMode: return g_cfg.ini_changes;
    default: return 0;
    }
}
void choose(int r, int i)
{
    const OnRow on(r);
    r = on.row;
    if (i < 0 || i >= int(options(r).size())) return;
    if (cam_approach_row(r)) { g_cfg.cam_approach[cam_kind(r)] = i; return; }
    switch (r) {
    case TMode: g_tune.mode = i; break;
    case TType: if (const int t = gun_types()[i]; t != sel_type) { sel_type = t; sel_weapon = -1; } break;
    case TWeapon: sel_weapon = guns_of(sel_type)[i]; break;
    case ImpactType: sel_impact = kImpacts[i]; break;
    case CamKind: sel_cam = i; break;
    case PlayerGore: g_cfg.player_gore = i; break;
    case BodyTime: g_cfg.body_seconds = kBodyTimes[i]; break;
    case GoreTime: g_cfg.gore_seconds = kGoreTimes[i]; break;
    case BodyMax: g_cfg.max_bodies = kBodyCounts[i]; break;
    case PresetSlot: sel_preset = i; break;
    case IniMode: g_cfg.ini_changes = i; if (i != IniAsk) g_ini_pending = false; break;
    default: break;
    }
}

enum Kind { Press, Switch, Slider, List, Heading };
bool* flag(int row);
Kind kind(int r)
{
    Slide s{};
    return flag(r) ? Switch : impact_heading(r) ? Heading : slide(r, s) ? Slider : !options(r).empty() ? List : Press;
}
// The row's text beside a slider or list, which shows the value itself. `full` is the text with the value in it.
std::string row_label(int r, const std::string& full)
{
    const Kind is = kind(r);
    const OnRow on(r);
    r = on.row;
    if (full.empty() || is == Press || is == Switch) return full;
    if (is == Heading) { // VISE draws headings its own way
        const size_t a = full.find_first_not_of("- "), b = full.find_last_not_of("- ");
        return a == std::string::npos ? full : full.substr(a, b - a + 1);
    }
    const std::string off = full.size() > 6 && full.compare(full.size() - 6, 6, " (off)") == 0 ? " (off)" : "";
    std::string name = full.substr(0, full.find(": "));
    if (is == List) return name + off;
    Slide s{};
    slide(r, s);
    if (part_of(r) >= 0 && slide_value(r) > 100) return name + ": never comes off" + off;
    if (part_of(r) >= 0) name += ": damage needed";
    if (r == TFallTo) name += " until";
    return name + " (" + s.unit + ")" + off;
}
