// The rule for hits that would kill, and the machine code that asks it, run for real.
#include "mortal_hits.hpp"
#include <windows.h>
#include <cmath>
#include <cstdio>
namespace {
uintptr_t got_ped, got_result, got_hit; float got_health, got_damage, answer; bool aligned;
float hook(uintptr_t ped, uintptr_t result, float health, float damage, uintptr_t hit)
{
    alignas(16) volatile char here[16]; here[0] = 1;
    aligned = (reinterpret_cast<uintptr_t>(_AddressOfReturnAddress()) & 15) == 8;
    got_ped = ped; got_result = result; got_health = health; got_damage = damage; got_hit = hit;
    return answer;
}
}
int main()
{
    using namespace mortal;
    int failures = 0;
    auto check = [&](bool ok, const char* text) { std::printf("%s: %s\n", ok ? "PASS" : "FAIL", text); if (!ok) ++failures; };
    check(kills(100, 100) && kills(30, 80) && !kills(100, 99) && !kills(0, 50) && !kills(100, 0), "only a hit that takes all that was left is looked at");
    static Slot s;
    check(weigh(s, 1000, false, 150, 200) == 200, "someone the scan has not cleared dies as before");
    s.may = 1;
    check(weigh(s, 1000, true, 150, 200) == 200 && !s.pending, "so does anyone hit in the head or the heart");
    check(150 - weigh(s, 1000, false, 150, 200) == kLeft && s.pending, "anywhere else leaves something to bleed out from");
    bool sound = true;
    for (float hp : {.5f, 1.f, 2.f, 12.f, 40.f, 41.f, 170.f}) { const float d = weigh(s, 1500, false, hp, 500); sound = sound && d > 0 && hp - d > .1f && hp - d <= kLeft; }
    check(sound, "never more than they had, never nothing");
    check(weigh(s, 1000 + kHoldMs, false, 40, 60) < 40 && weigh(s, 1001 + kHoldMs, false, 40, 60) == 60, "for five seconds, then a killing hit kills");
    s.first = 0; weigh(s, 0xFFFFFF00u, false, 150, 200);
    check(weigh(s, 100, false, 40, 60) < 40 && weigh(s, 8000, false, 40, 60) == 60, "also when the clock wraps round");
    allow(3, true, false, 1000); weigh(slots[3], 1000, false, 150, 200);
    allow(3, true, true, 9000); check(weigh(slots[3], 9000, false, 40, 60) == 60, "still bleeding: no second respite");
    allow(3, true, false, 9000); check(weigh(slots[3], 9000, false, 100, 200) < 100, "back on their feet: a new one");
    check(take(3) && !take(3) && !take(kSlots), "the scan is told once");
    forbid(3); check(weigh(slots[3], 9000, false, 100, 200) == 200, "no longer allowed: dies as before");

    // the stub, called from code laid out as the game's: health in xmm6, damage on the stack, the answer wanted in xmm9
    auto* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    constexpr uint8_t before[] = {
        0x55, 0x41, 0x55, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x80, 0, 0, 0,          // push rbp, r13, r15; sub rsp, 80h
        0xC5, 0xF8, 0x29, 0x74, 0x24, 0x60, 0xC5, 0x78, 0x29, 0x4C, 0x24, 0x70, // keep xmm6, xmm9
        0x48, 0x89, 0xCD, 0x49, 0x89, 0xD5, 0x4C, 0x8B, 0xBC, 0x24, 0xC0, 0, 0, 0, // rbp, r13 and r15 from the arguments
        0xC5, 0xF8, 0x28, 0xF2, 0xC5, 0xFA, 0x11, 0x5C, 0x24, 0x4C,             // xmm6 = health, [rsp+4Ch] = damage
        0xE9, 0, 0, 0, 0};                                                      // jmp stub
    constexpr uint8_t after[] = {
        0xC4, 0xC1, 0x7A, 0x58, 0xC1,             // vaddss xmm0, xmm0, xmm9   (xmm0 is cleared first, below)
        0xC5, 0xFA, 0x58, 0x44, 0x24, 0x4C,       // + [rsp+4Ch]
        0xC5, 0xFA, 0x58, 0xC6,                   // + xmm6
        0xC5, 0xF8, 0x28, 0x74, 0x24, 0x60, 0xC5, 0x78, 0x28, 0x4C, 0x24, 0x70,
        0x48, 0x81, 0xC4, 0x80, 0, 0, 0, 0x41, 0x5F, 0x41, 0x5D, 0x5D, 0xC3};
    constexpr uint8_t clear[] = {0xC5, 0xF8, 0x57, 0xC0}; // vxorps xmm0, xmm0, xmm0
    uint8_t* back = mem + 0x100; uint8_t* stub = mem + 0x200;
    std::memcpy(mem, before, sizeof before);
    const int32_t rel = int32_t(stub - (mem + sizeof before));
    std::memcpy(mem + sizeof before - 4, &rel, 4);
    std::memcpy(back, clear, sizeof clear);
    std::memcpy(back + sizeof clear, after, sizeof after);
    uint8_t code[kStubSize];
    build(code, reinterpret_cast<uint64_t>(&hook), reinterpret_cast<uint64_t>(back));
    std::memcpy(stub, code, sizeof code);
    answer = 110;
    const float sum = reinterpret_cast<float (*)(uintptr_t, uintptr_t, float, float, uintptr_t)>(mem)(0x1111222233334444, 0x5555666677778888, 150, 200, 0x9999AAAABBBBCCCC);
    check(got_ped == 0x1111222233334444 && got_result == 0x5555666677778888 && got_hit == 0x9999AAAABBBBCCCC && got_health == 150 && got_damage == 200, "the stub hands over the ped, the hit, the health and the damage");
    check(sum == 110 + 110 + 150, "its answer replaces the damage in both places, the health untouched");
    check(aligned, "with the stack as compiled code expects it");
    return failures ? 1 : 0;
}
