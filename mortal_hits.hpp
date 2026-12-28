// A hit that would kill, but not in the head or the heart, leaves its victim alive for a moment: they go down screaming and
// bleed out. The game works out health minus damage in one place, on whatever thread it likes; a small stub there asks
// weigh() how much of the damage counts. The scan tells it beforehand who may be spared, and learns from it afterwards.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace mortal {
constexpr uint32_t kHoldMs = 5000;  // from the first such hit nothing but the head or heart kills them this long
constexpr float kLeft = 40.f;       // health left to bleed out from (less, if they had less)
constexpr uint32_t kSlots = 2048;   // peds the game can hold at once, with room to spare

struct Slot {
    std::atomic<uint32_t> may{0};     // may be spared
    std::atomic<uint32_t> first{0};   // when they first were (ms, never 0), or 0
    std::atomic<uint32_t> pending{0}; // spared since the scan last looked
    std::atomic<uint32_t> bone{0}, weapon{0}, judged{0}; // the last killing hit, for the log
};
inline Slot slots[kSlots];

inline bool kills(float health, float damage) { return health > 0 && !(health - damage >= .0001f); }

// How much damage counts, for a hit that kills.
inline float weigh(Slot& s, uint32_t ms, bool vital, float health, float damage, uint32_t bone = 0, uint32_t weapon = 0)
{
    if (!s.may.load(std::memory_order_acquire)) return damage;
    s.bone = bone;
    s.weapon = weapon;
    s.judged = 1;
    if (vital) return damage;
    uint32_t first = s.first.load();
    if (!first && s.first.compare_exchange_strong(first, ms ? ms : 1)) first = ms ? ms : 1;
    if (int32_t(ms - first) > int32_t(kHoldMs)) return damage;
    s.pending.store(1, std::memory_order_release);
    return health - (std::min)(kLeft, (std::max)(health - 1.f, health * .5f));
}

inline void forget(uint32_t slot)
{
    if (slot >= kSlots) return;
    Slot& s = slots[slot];
    s.may = 0; s.first = 0; s.pending = 0; s.judged = 0;
}
inline void forbid(uint32_t slot) { if (slot < kSlots) slots[slot].may = 0; }
inline void allow(uint32_t slot, bool may, bool bleeding, uint32_t ms)
{
    if (slot >= kSlots) return;
    Slot& s = slots[slot];
    if (const uint32_t first = s.first; first && !bleeding && int32_t(ms - first) > int32_t(kHoldMs)) s.first = 0; // back on their feet
    s.may.store(may, std::memory_order_release);
}
inline bool take(uint32_t slot) { return slot < kSlots && slots[slot].pending.exchange(0, std::memory_order_acq_rel); }

// At the site: rbp the ped, r13 the result of the hit, r15 the hit, xmm6 their health, [rsp+4Ch] the damage. Everything the
// call may change is unused there. Does what the replaced instruction did (xmm9 = damage) and goes back.
constexpr size_t kStubSize = 80;
inline void build(uint8_t (&code)[kStubSize], uint64_t hook, uint64_t back)
{
    constexpr uint8_t body[] = {
        0x48, 0x89, 0xE9,                   // mov rcx, rbp
        0x4C, 0x89, 0xEA,                   // mov rdx, r13
        0xC5, 0xF8, 0x28, 0xD6,             // vmovaps xmm2, xmm6
        0xC5, 0xFA, 0x10, 0x5C, 0x24, 0x4C, // vmovss xmm3, [rsp+4Ch]
        0x48, 0x83, 0xEC, 0x30,             // sub rsp, 30h
        0x4C, 0x89, 0x7C, 0x24, 0x20,       // mov [rsp+20h], r15
        0xFF, 0x15, 0x1D, 0, 0, 0,          // call [hook]
        0x48, 0x83, 0xC4, 0x30,             // add rsp, 30h
        0xC5, 0xFA, 0x11, 0x44, 0x24, 0x4C, // vmovss [rsp+4Ch], xmm0
        0xC5, 0x7A, 0x10, 0x4C, 0x24, 0x4C, // vmovss xmm9, [rsp+4Ch]
        0xFF, 0x25, 0x0F, 0, 0, 0,          // jmp [back]
    };
    static_assert(sizeof body == 53);
    std::memset(code, 0xCC, sizeof code);
    std::memcpy(code, body, sizeof body);
    std::memcpy(code + 60, &hook, 8);
    std::memcpy(code + 68, &back, 8);
}
} // namespace mortal
