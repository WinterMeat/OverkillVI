// Everything you wear, down to hair, make-up and tattoos: noted just before the first cut, put on the fresh body. Included inside
// namespace overkill, after body_double.hpp. A normal respawn keeps the body and so all of this; the game's own record of the
// character does not have every piece (the user's tattoos were gone).
// The game keeps a look as an "outfit collection". Its copy has three modes (0x1AD8E10): appearance, clothes, or both; the last one is
// used here. Loading and listing one takes VISE's own functions; without them the fresh body stays as the game made it.
#pragma once
namespace look {
using H = vise::NativeHandle;
constexpr uint64_t kLoad = 0x564953454F434C31ull; // VISE::_LOAD_OUTFIT_COLLECTION: collection -> taken
constexpr uint64_t kItem = 0x564953454F434931ull; // VISE::_GET_OUTFIT_COLLECTION_ITEM: collection, place -> piece (0: no more)
constexpr uint32_t kReady = 20;                   // parts loaded: the body has its first clothes
constexpr double kReadyLimit = 3, kLoadLimit = 5, kSettle = 1;

using Pieces = std::vector<uint64_t>;
struct Look { uint64_t model = 0; int32_t coll = -1; Pieces pieces; double at = 0; };
Look g_looks[2]; // Jason's and Lucia's

void release(int32_t coll) { if (coll != -1) g_inv.invoke_void(vise::natives::MISC::_RELEASE_OUTFIT_COLLECTION, coll); }
// The pieces, sorted; none if they cannot be listed.
Pieces list(int32_t coll)
{
    Pieces out;
    for (int32_t i = 0; i < 1024; ++i) {
        const auto piece = g_inv.try_call<uint64_t>(kItem, coll, i);
        if (!piece) return {};
        if (!*piece) break;
        out.push_back(*piece);
    }
    std::sort(out.begin(), out.end());
    return out;
}
// What someone wears now, as a new collection (-1: none).
int32_t copy(const H& ped)
{
    const auto coll = g_inv.try_call<int32_t>(vise::natives::MISC::_REQUEST_OUTFIT_COLLECTION);
    if (!coll || *coll == -1) return -1;
    if (g_inv.call<bool>(vise::natives::MISC::_COPY_PED_OUTFIT_TO_COLLECTION, ped, *coll)) return *coll;
    release(*coll);
    return -1;
}
Pieces worn(const H& ped)
{
    const int32_t coll = copy(ped);
    if (coll == -1) return {};
    Pieces out = list(coll);
    release(coll);
    return out;
}
Look* find(const H& ped)
{
    const uint64_t model = g_inv.call<uint64_t>(vise::natives::ENTITY::GET_ENTITY_MODEL, ped);
    for (Look& l : g_looks) if (l.coll != -1 && l.model == model) return &l;
    return nullptr;
}
// Right before a cut, while the body is whole: a torn one may count its gore among what it wears.
void remember(const H& ped)
{
    const int32_t coll = copy(ped);
    if (coll == -1) return;
    Look* l = find(ped);
    if (!l) l = g_looks[0].coll == -1 || (g_looks[1].coll != -1 && g_looks[0].at < g_looks[1].at) ? &g_looks[0] : &g_looks[1];
    release(l->coll);
    *l = {g_inv.call<uint64_t>(vise::natives::ENTITY::GET_ENTITY_MODEL, ped), coll, list(coll), g_time};
    if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: look: noted before the cut, %d pieces", int(l->pieces.size()));
}
// The game was loaded: it may have dropped the collections and given their numbers to others. Kept only if still the same.
void loaded()
{
    for (Look& l : g_looks) if (l.coll != -1 && (l.pieces.empty() || list(l.coll) != l.pieces)) l = Look{};
}
void forget() { for (Look& l : g_looks) { release(l.coll); l = Look{}; } }

// Logs what is missing or too much. true: the same.
bool compare(const char* when, const Pieces& want, const Pieces& have)
{
    Pieces missing, extra;
    std::set_difference(want.begin(), want.end(), have.begin(), have.end(), std::back_inserter(missing));
    std::set_difference(have.begin(), have.end(), want.begin(), want.end(), std::back_inserter(extra));
    if (g_cfg.log) {
        logf(VISE_LOG_INFO, "overkill: look: %s: %d pieces, %d missing, %d too many", when, int(have.size()), int(missing.size()), int(extra.size()));
        for (size_t i = 0; i < missing.size() && i < 8; ++i) logf(VISE_LOG_INFO, "overkill: look:   missing %016llX", static_cast<unsigned long long>(missing[i]));
        for (size_t i = 0; i < extra.size() && i < 8; ++i) logf(VISE_LOG_INFO, "overkill: look:   too many %016llX", static_cast<unsigned long long>(extra[i]));
    }
    return missing.empty() && extra.empty();
}

// Puts the noted look on a body, over a few ticks.
struct Dress {
    enum Step { Rest, Wait, Loading, Settling } step = Rest;
    H ped{};
    double since = 0;

    void start(const H& who) { ped = who; since = g_time; step = Wait; }
    // true while there is something left to do
    bool tick()
    {
        if (step == Rest) return false;
        Look* l = g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, ped) ? find(ped) : nullptr;
        if (!l) return end();
        const double t = g_time - since;
        switch (step) {
        case Rest: break;
        case Wait: {
            if (body_double::parts(ped) < kReady && t < kReadyLimit) return true;
            const Pieces now = worn(ped);
            if (!l->pieces.empty() && !now.empty() && compare("the new body", l->pieces, now)) return end();
            const auto taken = g_inv.try_call<bool>(kLoad, l->coll);
            if (!taken || !*taken) {
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: look: %s", taken ? "the game refused to load it" : "no way to load it here");
                return end();
            }
            return go(Loading);
        }
        case Loading: {
            const H request = g_inv.call<H>(vise::natives::MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION, l->coll);
            if (g_inv.call<bool>(vise::natives::MISC::_HAS_OUTFIT_REQUEST_LOADED, request)) {
                const bool ok = g_inv.call<bool>(vise::natives::INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED, ped, request, false);
                if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: look: put on after %.2fs, the game said %d", t, ok);
                return ok ? go(Settling) : end();
            }
            if (t < kLoadLimit) return true;
            if (g_cfg.log) logf(VISE_LOG_INFO, "overkill: look: did not load in time");
            return end();
        }
        case Settling: {
            if (t < .2) return true;
            const Pieces now = worn(ped);
            const bool known = !l->pieces.empty() && !now.empty();
            if (t < kSettle && (!known || now != l->pieces || body_double::parts(ped) < kReady)) return true;
            if (known) compare("after putting it on", l->pieces, now);
            return end();
        }
        }
        return end();
    }
private:
    bool go(Step s) { step = s; since = g_time; return true; }
    bool end() { step = Rest; ped = {}; return false; }
};
} // namespace look
