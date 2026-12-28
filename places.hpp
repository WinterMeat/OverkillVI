// The game keeps fixed lists for what scripts make or keep, shared by itself and every mod, and shuts down when one is full.
// Each body Overkill keeps takes an entry in all three. The game builds each list once, while starting, and asks its settings
// for the number just before: those calls are replaced with numbers of our own. Everything that uses the lists, their side
// tables included, takes its size from the list itself, so nothing else has to change. All three together stay under 1 MB.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace places {
struct List {
    const char* name;
    uintptr_t ask;       // e8 <rel32> (the answer comes back in eax), and the three bytes after it
    uint8_t orig[8];
    uintptr_t table;     // -> {memory, u32 size of one, u32 how many, u32 in use}
    uint32_t size, want;
};
constexpr List kLists[] = {
    {"things", 0x5B49F90, {0xE8, 0xAB, 0x4F, 0x58, 0xFF, 0x31, 0xC9, 0xB2}, 0x7BC4FD8, 0x78, 2000},  // the game's own: 400
    {"entries", 0x5B49D37, {0xE8, 0x04, 0x52, 0x58, 0xFF, 0x48, 0x89, 0xF1}, 0x7445E88, 0x20, 4000}, // about 500; one for each thing, and more
    {"handles", 0x5C8FE67, {0xE8, 0xD4, 0xF0, 0x43, 0xFF, 0x48, 0x89, 0xF1}, 0x98F84A0, 0x20, 6000}, // 1850; used up about twice as fast as things
};
constexpr int kMany = int(sizeof kLists / sizeof kLists[0]);

inline bool copy(void* to, uintptr_t from, size_t n)
{
    __try { std::memcpy(to, reinterpret_cast<const void*>(from), n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Before the game builds the list. It stays when Overkill is unloaded: the list is not built again while the game runs.
// A higher number another mod has put there is kept, a lower one raised.
inline const char* raise(uintptr_t base, const List& l)
{
    uintptr_t table = 0;
    uint8_t now[8]{};
    if (!base || !copy(&table, base + l.table, sizeof table) || !copy(now, base + l.ask, sizeof now)) return "unreadable";
    if (now[0] == 0xB8 && std::memcmp(now + 5, l.orig + 5, 3) == 0) { // mov eax, n
        uint32_t n = 0;
        std::memcpy(&n, now + 1, 4);
        if (n >= l.want) return "raised already";
    } else if (std::memcmp(now, l.orig, sizeof now) != 0) return "game code differs, left alone";
    if (table) return "too late, the game was already running";
    now[0] = 0xB8;
    std::memcpy(now + 1, &l.want, 4);
    LONG64 value = 0;
    std::memcpy(&value, now, 8);
    void* at = reinterpret_cast<void*>(base + l.ask);
    DWORD old = 0;
    if (!VirtualProtect(at, 8, PAGE_EXECUTE_READWRITE, &old)) return "write failed";
    InterlockedExchange64(static_cast<volatile LONG64*>(at), value);
    VirtualProtect(at, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 8);
    return "raised";
}

struct Table { int many = -1, used = -1; int left() const { return many < 0 ? -1 : many - used; } };
inline Table look(uintptr_t base, const List& l)
{
    uintptr_t table = 0;
    uint32_t n[3]{};
    if (!base || !copy(&table, base + l.table, sizeof table) || table < 0x10000 || !copy(n, table + 8, sizeof n) ||
        n[0] != l.size || n[1] < 100 || n[1] > 0x1FFFF || n[2] > n[1]) return {};
    return {int(n[1]), int(n[2])};
}
// How many more things scripts can make or keep, by the list with the least room; -1 if it can't be told.
inline int left(uintptr_t base)
{
    int least = -1;
    for (const List& l : kLists) {
        const int n = look(base, l).left();
        if (n >= 0 && (least < 0 || n < least)) least = n;
    }
    return least;
}
// How full the fullest list is, in tenths; -1 if it can't be told.
inline int tenths(uintptr_t base)
{
    int most = -1;
    for (const List& l : kLists) {
        const Table t = look(base, l);
        if (t.many > 0 && t.used * 10 / t.many > most) most = t.used * 10 / t.many;
    }
    return most;
}
} // namespace places
