// How long loose pieces (fingers, toes, eyes, brain, skull, bones, muscle) stay on the ground.
// They are particles of the game's "core_blood" effect file. Each piece's emitter rule holds its lifetime (min, max
// seconds), and its particle rule holds curves over that life, 0..1: the fade is its last part. A longer life would
// stretch the curves too (a finger would hang on the hand for seconds), so their keys are moved to keep their timing.
// Only data in the loaded file is changed, and it is put back when the setting is off. No game code is touched.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace gore_life {
constexpr uint32_t joaat(const char* s)
{
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}
constexpr uint32_t kFile = joaat("core_blood");
constexpr uint32_t kLife = joaat("ptxemitterrule:m_particlelifekfp");
constexpr uint32_t kColour[2] = {0xE7851995, 0xC1444D14}; // the colour behaviour's two tint curves (alpha in w)
struct Piece { uint32_t emitter, particle; };
#define OK_PIECE(e, p) {joaat("blood_dismemberment_" e), joaat("blood_dismemberment_" p)}
// Not here: what sticks to the stump (static...), flat blood chunks, sprays and mist.
constexpr Piece kPieces[] = {
    OK_PIECE("hand_finger", "hand_finger"), OK_PIECE("foot_finger", "foot_toe"), OK_PIECE("foot_finger_uw", "foot_finger_uw"),
    OK_PIECE("head_eyes", "head_eyes"), OK_PIECE("head_eyes_uw", "head_eyes_uw"), OK_PIECE("head_brain", "head_brain"),
    OK_PIECE("head_brain_uw", "head_brain_uw"), OK_PIECE("head_skull", "head_skull"), OK_PIECE("head_skull_uw", "head_skull_uw"),
    OK_PIECE("hand_bones", "hand_bones"), OK_PIECE("hand_bones_uw", "hand_bones_uw"), OK_PIECE("limb_bones", "limb_bones"),
    OK_PIECE("limb_muscle", "limb_muscle"), OK_PIECE("head_veh_chunks", "head_chunks_hard")};
#undef OK_PIECE
constexpr int kPieceCount = int(sizeof kPieces / sizeof kPieces[0]);

inline bool get(void* d, uintptr_t s, size_t n)
{
    __try { std::memcpy(d, reinterpret_cast<const void*>(s), n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class T> bool rd(uintptr_t a, T& o) { return a > 0x10000 && get(&o, a, sizeof o); }
inline bool put(uintptr_t a, float v)
{
    __try { *reinterpret_cast<volatile float*>(a) = v; return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// a rule in one of the file's name-hash tables
inline uintptr_t rule(uintptr_t dict, uint32_t name)
{
    uintptr_t hashes = 0, values = 0, r = 0; uint16_t n = 0, m = 0; uint32_t h = 0;
    if (!rd(dict + 0x20, hashes) || !rd(dict + 0x28, n) || !rd(dict + 0x30, values) || !rd(dict + 0x38, m) || n != m || n > 4096) return 0;
    for (int i = 0; i < n; ++i) if (rd(hashes + i * 4ull, h) && h == name) return rd(values + i * 8ull, r) ? r : 0;
    return 0;
}
struct Key { float t, inv, pad[2], v[4]; };
static_assert(sizeof(Key) == 32);
// A curve record: keys +0, count +8, its name twice at +0x20. False if this is not one.
inline bool curve(uintptr_t at, uint32_t& name, uintptr_t& keys, int& count)
{
    uint32_t two[2]{}; uint16_t n = 0;
    if (!rd(at + 0x20, two) || two[0] != two[1] || two[0] < 0x10000 || !rd(at, keys) || !rd(at + 8, n)) return false;
    name = two[0]; count = n;
    if (!n) return keys == 0;
    float before = -1;
    if (n > 64) return false;
    for (int i = 0; i < n; ++i) {
        Key k{};
        if (!rd(keys + i * sizeof(Key), k) || !(k.t > before) || k.t > 1.0001f || (i == 0 && k.t != 0)) return false;
        before = k.t;
    }
    return true;
}

struct Edit { uintptr_t at; float orig, now; int piece; int kind; float t, before; }; // kind: LifeMin .. TailInv
enum { LifeMin, LifeMax, HeadTime, HeadInv, TailTime, TailInv };

// Everything that would change in a loaded file, with its original values. False unless every piece is as expected.
inline bool collect(uintptr_t file, std::vector<Edit>& out, float (&life)[kPieceCount])
{
    out.clear();
    uintptr_t emitters = 0, particles = 0;
    if (!rd(file + 0x30, emitters) || !rd(file + 0x38, particles)) return false;
    for (int p = 0; p < kPieceCount; ++p) {
        const uintptr_t e = rule(emitters, kPieces[p].emitter), q = rule(particles, kPieces[p].particle);
        uint32_t name = 0; uintptr_t keys = 0, list = 0; int n = 0; uint16_t behaviours = 0; Key k{};
        if (!e || !q || !curve(e + 0xD0, name, keys, n) || name != kLife || n != 1 || !rd(keys, k)) return false;
        if (!(k.v[0] >= 1 && k.v[0] <= 30 && k.v[1] >= 1 && k.v[1] <= 30)) return false;
        life[p] = (k.v[0] + k.v[1]) / 2;
        out.push_back({keys + 16, k.v[0], k.v[0], p, LifeMin, 0, 0});
        out.push_back({keys + 20, k.v[1], k.v[1], p, LifeMax, 0, 0});
        if (!rd(q + 0x188, list) || !rd(q + 0x190, behaviours) || !behaviours || behaviours > 32) return false;
        bool fades = false;
        for (int i = 0; i < behaviours; ++i) {
            uintptr_t b = 0;
            if (!rd(list + i * 8ull, b)) return false;
            uint32_t seen[24]{}; int had = 0;
            for (uintptr_t c = b + 0x10; had < 24 && curve(c, name, keys, n); c += 0x40) {
                if (std::find(seen, seen + had, name) != seen + had) break; // into the next object
                seen[had++] = name;
                if (n < 2) continue;
                Key first{}, last{};
                if (!rd(keys, first) || !rd(keys + (n - 1) * sizeof(Key), last)) return false;
                const bool tail = (name == kColour[0] || name == kColour[1]) && last.t > .999f && last.v[3] < first.v[3];
                fades |= tail;
                float before = 0;
                for (int j = 1; j < n; ++j) {
                    if (!rd(keys + j * sizeof(Key), k)) return false;
                    out.push_back({keys + j * sizeof(Key), k.t, k.t, p, tail ? TailTime : HeadTime, k.t, before});
                    out.push_back({keys + j * sizeof(Key) + 4, k.inv, k.inv, p, tail ? TailInv : HeadInv, k.t, before});
                    before = k.t;
                }
            }
        }
        if (!fades) return false; // the fade was not found: a longer life would look wrong
    }
    return true;
}
// what an edit's value is for a lifetime of `seconds` (0: the game's own)
inline float value(const Edit& e, const float (&life)[kPieceCount], float seconds)
{
    if (seconds <= life[e.piece]) return e.orig;
    const float s = life[e.piece] / (seconds * .925f); // lives run from 85% to 100% of the setting
    auto tail = [s](float t) { return t <= 0 ? 0.f : 1 - (1 - t) * s; };
    switch (e.kind) {
    case LifeMin: return seconds * .85f;
    case LifeMax: return seconds;
    case HeadTime: return e.t * s;
    case HeadInv: return e.orig / s;
    case TailTime: return tail(e.t);
    default: { const float step = tail(e.t) - tail(e.before); return step > 0 ? 1 / step : e.orig; }
    }
}

// ---- the file in the running game (1.0.2.1): the game's table of loaded effect files
constexpr uintptr_t kFindSite = 0x02983B90, kLive = 0x07BBBC00, kBusy = 0x07BBBC20, kHashes = 0x07BBBC48, kFiles = 0x07BBC050;
constexpr uint8_t kFindCode[] = {0x4c, 0x8b, 0x01, 0x0f, 0xb7, 0xc2, 0x48, 0x8d, 0x15, 0xa3, 0x80, 0x23, 0x05, 0x8b, 0x54, 0x82, 0x08,
                                 0x45, 0x8b, 0x00, 0x44, 0x39, 0xc2, 0x75, 0x13, 0x4c, 0x8d, 0x0d, 0x98, 0x84, 0x23, 0x05, 0x48, 0x8b,
                                 0x49, 0x08, 0x49, 0x8b, 0x44, 0xc1, 0x08, 0x48, 0x89, 0x01};
inline bool verify(uintptr_t base)
{
    uint8_t got[sizeof kFindCode]{};
    return base && get(got, base + kFindSite, sizeof got) && !std::memcmp(got, kFindCode, sizeof got);
}
inline uintptr_t find_file(uintptr_t base)
{
    uint64_t live[4]{}, busy[4]{}; uint32_t hash[256]{}; uintptr_t file = 0;
    if (!rd(base + kLive, live) || !rd(base + kBusy, busy) || !rd(base + kHashes, hash)) return 0;
    for (int i = 0; i < 256; ++i)
        if (hash[i] == kFile && ((live[i / 64] & ~busy[i / 64]) >> (i % 64) & 1)) return rd(base + kFiles + i * 8ull, file) ? file : 0;
    return 0;
}

struct State {
    uintptr_t file = 0;
    bool usable = false;
    float seconds = 0; // written now, 0: the game's own
    float life[kPieceCount]{};
    std::vector<Edit> edits;

    void look(uintptr_t now)
    {
        float v = 0;
        // the same address again, but loaded afresh with the game's own values
        const bool fresh = now && now == file && usable && seconds > 0 && rd(edits[0].at, v) && v == edits[0].orig && v != edits[0].now;
        if (now == file && !fresh) return;
        file = now; seconds = 0;
        usable = now && collect(now, edits, life);
        if (!usable) edits.clear();
    }
    // Change the pieces to `want` seconds. Values that are not what was written last are left alone.
    void set(float want)
    {
        if (!usable || want == seconds) return;
        for (Edit& e : edits) {
            float v = 0; const float next = value(e, life, want);
            if (rd(e.at, v) && v == e.now && put(e.at, next)) e.now = next;
        }
        seconds = want;
    }
};
} // namespace gore_life
