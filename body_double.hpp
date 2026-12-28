// A second, whole body of someone: the game's own clone call, run from a tick. Included inside namespace overkill.
// The script task handling (token, holder, polling) follows VISE's vise-menu (MIT, letilav0; there credited to ACDevkit).
#pragma once
namespace body_double {
constexpr uintptr_t pin_rva = 0x0381A110, unpin_rva = 0x0205D410;
constexpr uint8_t pin_sig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x38, 0x48, 0x89, 0xd7};
constexpr uint8_t unpin_sig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x28, 0x83, 0x39, 0x00};
constexpr uintptr_t image_size = 184995840u;
constexpr uint64_t ped_task = 0x50C400F33D4A0D55ull;

// How many parts the body has loaded: about 25 when dressed, 16 while its clothes are still coming (0: not readable).
uint32_t parts(const vise::NativeHandle& want)
{
    game::Pool pool{};
    if (!want.valid() || !game::read_pool(pool)) return 0;
    for (uint32_t i = 0; i < pool.capacity; ++i) {
        uint32_t id = 0;
        vise::NativeHandle h{};
        if (!game::pool_id(pool, i, id)) continue;
        const uintptr_t ent = pool.storage + i * uintptr_t(pool.stride);
        if (!game::to_handle(reinterpret_cast<void*>(ent), h) || h.lo != want.lo || h.hi != want.hi) continue;
        uintptr_t frag = 0;
        uint64_t n = 0;
        return rd(ent + 0x28, frag) && rd(frag + 0x220, n) ? uint32_t(n) : 0;
    }
    return 0;
}

// The running script's program gives the ped task token; the task lives in that script's heap.
int slot = -1;
bool in_image(uintptr_t a) { return a >= g_base && a < g_base + image_size; }
uintptr_t tls(int s)
{
    uintptr_t b = 0;
    return s >= 0 && s < 128 && rd(uintptr_t(__readgsqword(0x58)) + size_t(s) * 8, b) && b >= 0x10000 ? b : 0;
}
uintptr_t getter(uintptr_t f, uintptr_t c)
{
    __try { return reinterpret_cast<uintptr_t (*)(uintptr_t)>(f)(c); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
uintptr_t program_at(int s)
{
    uintptr_t b = tls(s), c = 0, fb = 0, cf = 0, vt = 0, fn = 0, tab = 0;
    uint32_t n = 0;
    if (!b || !rd(b + 0x1478, c) || !rd(c + 0x40, fb) || !rd(c + 0x48, cf) || fb < 0x10000 || cf < fb) return 0;
    if (!rd(c, vt) || !in_image(vt) || !rd(vt + 0x20, fn) || !in_image(fn)) return 0;
    const uintptr_t p = getter(fn, c);
    return p >= 0x10000 && rd(p + 0x144, n) && n && n <= 64 && rd(p + 0x148, tab) && tab >= 0x10000 ? p : 0;
}
uintptr_t program()
{
    if (slot >= 0) if (const uintptr_t p = program_at(slot)) return p;
    for (int s = 0; s < 128; ++s) if (const uintptr_t p = program_at(s)) { slot = s; return p; }
    return 0;
}
uintptr_t heap() { uintptr_t b = tls(slot), h = 0; return b && rd(b + 0x1470, h) ? h : 0; }
uint32_t token(uintptr_t prog)
{
    static uintptr_t known = 0;
    static uint32_t known_token = 0; // also remembers programs without one
    if (prog == known) return known_token;
    uintptr_t tab = 0;
    uint32_t n = 0, found = 0;
    if (!rd(prog + 0x148, tab) || !rd(prog + 0x144, n)) return 0;
    for (uint32_t i = 0; i < n && i < 64 && !found; ++i) {
        struct { uintptr_t mod; uint64_t r; uint32_t from, to; } e{};
        uintptr_t rec = 0;
        if (!rd(tab + i * 24ull, e) || e.to <= e.from || e.to - e.from > 200000 || !rd(e.mod + 0x30, rec)) continue;
        for (uint32_t t = e.from; t < e.to; ++t) {
            uint64_t k = 0;
            if (!rd(rec + uint64_t(t - e.from) * 136 + 0x10, k)) break;
            if (k == ped_task) { found = t; break; }
        }
    }
    known = prog;
    known_token = found;
    return found;
}
bool pin(uint64_t* h, uintptr_t t)
{
    __try { reinterpret_cast<void (*)(void*, void*)>(g_base + pin_rva)(h, reinterpret_cast<void*>(t)); return uint32_t(h[0]) != 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void unpin(uint64_t* h)
{
    __try { reinterpret_cast<void (*)(void*, void*)>(g_base + unpin_rva)(h, nullptr); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

enum Status { Idle, Working, Done, Failed };
bool asked = false, running = false;
vise::NativeHandle source{};
double since = 0;
uint64_t holder[4]{};
uintptr_t own_heap = 0, own_program = 0;

bool available()
{
    static const bool ok = game::matches(g_base + pin_rva, pin_sig) && game::matches(g_base + unpin_rva, unpin_sig);
    return ok;
}
bool busy() { return asked || running; }
// The game puts the new body in the world, in plain sight, well before its task is done: whoever is new since the start.
std::vector<uint32_t> here;
template <class F> void each_new(F f)
{
    game::Pool pool{};
    if (!busy() || !game::read_pool(pool)) return;
    here.resize(pool.capacity);
    for (uint32_t i = 0; i < pool.capacity; ++i) {
        uint32_t id = 0;
        vise::NativeHandle h{};
        if (!game::pool_id(pool, i, id) || here[i] == id) continue;
        here[i] = id;
        if (game::to_handle(reinterpret_cast<void*>(pool.storage + i * uintptr_t(pool.stride)), h)) f(h);
    }
}
void start(const vise::NativeHandle& from)
{
    if (busy() || !available()) return;
    asked = true;
    source = from;
    since = g_time;
    each_new([](const vise::NativeHandle&) {}); // those already here
}
// Not after all, if the game has not been asked yet.
bool cancel() { const bool was = asked && !running; if (was) asked = false; return was; }
// Once a tick while busy. Done: `made` is the new body.
Status poll(vise::NativeHandle& made)
{
    if (asked) {
        if (g_time - since > 10) { asked = false; return Failed; } // no script here can create people
        if (g_inv.call<int32_t>(vise::natives::ENTITY::GET_ENTITY_HEALTH, source) <= 1) { asked = false; return Failed; } // a copy of the dead is dead
        const uintptr_t prog = program();
        const uint32_t tok = prog ? token(prog) : 0;
        const uintptr_t hp = heap();
        if (!tok || !hp) return Working; // another script's turn
        asked = false;
        // ped (2 cells), networked, the script's own, one the game never reads, copy the head, owner, token
        vise::NativeCall c{};
        c.push_u64(source.lo); c.push_u64(source.hi); c.push_u64(0); c.push_u64(1); c.push_u64(0); c.push_u64(1); c.push_u64(0); c.push_u64(tok);
        if (!g_inv.call_raw(vise::natives::PED::_CLONE_PED_ASYNC, c)) return Failed;
        const auto task = uintptr_t(c.return_u64());
        uint64_t probe = 0;
        std::memset(holder, 0, sizeof holder);
        if (!rd(task + 0x10, probe) || !pin(holder, task)) return Failed;
        own_heap = hp;
        own_program = prog;
        running = true;
        since = g_time;
        return Working;
    }
    if (!running) return Idle;
    if (g_time - since > 30) { running = false; return Failed; } // still held: never let go of a task that runs
    if (program() != own_program || heap() != own_heap) return Working; // the task handle only means something in its own script
    uintptr_t slots = 0;
    uint32_t stride = 0;
    uint64_t tagged = 0, q[8]{};
    if (!rd(own_heap + 0x1610, slots) || !rd(own_heap + 0x161C, stride) || stride < 8 || stride > 0x1000) return Working;
    if (!rd(slots + uint64_t((uint32_t(holder[0]) >> 4) & 0xFFFFFF) * stride, tagged) || !rd(uintptr_t(tagged & 0x00FFFFFFFFFFFFFFull), q)) return Working;
    const uint32_t st = uint32_t(q[2] >> 16) & 0xFF;
    if (st < 5) return Working;
    unpin(holder);
    running = false;
    made = {q[5], q[6]};
    return st == 5 && !q[4] && made.valid() ? Done : Failed;
}
} // namespace body_double
