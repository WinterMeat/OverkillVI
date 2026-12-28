// The real places.hpp against a made-up game: the calls it replaces, and the lists it counts.
#include <cstdio>
#include <initializer_list>
#include "places.hpp"
int failures = 0;
void check(bool ok, const char* name) { std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name); failures += !ok; }
int main()
{
    using places::kLists;
    auto* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x9900000, MEM_RESERVE, PAGE_NOACCESS));
    const auto base = reinterpret_cast<uintptr_t>(mem);
    check(places::left(base) == -1 && places::tenths(base) == -1 && std::strcmp(places::raise(base, kLists[0]), "unreadable") == 0, "memory that is not there does no harm");
    for (auto& l : kLists) for (uintptr_t at : {l.ask, l.table}) VirtualAlloc(mem + at, 16, MEM_COMMIT, PAGE_READWRITE);
    struct Made { uintptr_t memory; uint32_t size, many, used; };
    bool raised = true, twice = true, lower = true, higher = true, differs = true, late = true, line = true;
    for (auto& l : kLists) {
        uint8_t* ask = mem + l.ask;
        auto game = [&] { std::memcpy(ask, l.orig, 8); };
        auto number = [&] { uint32_t n; std::memcpy(&n, ask + 1, 4); return ask[0] == 0xB8 && std::memcmp(ask + 5, l.orig + 5, 3) == 0 ? n : 0; };
        auto other = [&](uint32_t n) { game(); ask[0] = 0xB8; std::memcpy(ask + 1, &n, 4); };
        DWORD old;
        game(); VirtualProtect(ask, 8, PAGE_READONLY, &old);
        raised &= std::strcmp(places::raise(base, l), "raised") == 0 && number() == l.want;
        twice &= std::strcmp(places::raise(base, l), "raised already") == 0 && number() == l.want;
        VirtualProtect(ask, 8, PAGE_READWRITE, &old);
        other(1000); places::raise(base, l); lower &= number() == l.want;
        other(9000); places::raise(base, l); higher &= number() == 9000;
        game(); ask[6] ^= 1; places::raise(base, l); differs &= ask[0] == 0xE8;
        Made made{1, l.size, 1000, 0}; Made* p = &made; std::memcpy(mem + l.table, &p, 8);
        game(); places::raise(base, l); late &= ask[0] == 0xE8;
        std::memset(mem + l.table, 0, 8);
        line &= l.ask / 64 == (l.ask + 7) / 64;
    }
    check(raised, "each of the three numbers is raised, and only those five bytes change");
    check(twice, "a second copy changes nothing");
    check(lower, "another mod's lower number is raised");
    check(higher, "another mod's higher number is kept");
    check(differs, "different game code is left alone");
    check(late, "too late once the game has built its list");
    check(line, "each change is one write the processor cannot see half of");
    Made m[3] = {{1, 0x78, 2000, 496}, {1, 0x20, 500, 500}, {1, 0x20, 1850, 929}};
    for (int i = 0; i < 3; ++i) { Made* p = &m[i]; std::memcpy(mem + kLists[i].table, &p, 8); }
    check(places::left(base) == 0 && places::tenths(base) == 10, "the crash of 27 December: things had room, the entries had none, and it shows");
    m[1].many = 4000; check(places::left(base) == 921 && places::tenths(base) == 5, "then the handles have the least");
    m[2].many = 6000; check(places::left(base) == 1504 && places::tenths(base) == 2, "with all three raised, the things");
    m[0].used = 2000; check(places::left(base) == 0, "none left");
    m[0].size = 1; check(places::left(base) == 3500, "a list that looks wrong is not believed");
    return failures != 0;
}
