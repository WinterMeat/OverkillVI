// Overkill as a native Linux mod for PengVIn. All logic is in overkill_core.hpp, which talks to a VISE host:
// this file is that host, over PengVIn's mod ABI.
#include "overkill_core.hpp"

namespace {
namespace pv = overkill::pengvin;

struct Callbacks {
    uint32_t size;
    uintptr_t user;
    void (*tick)(uintptr_t user, uint32_t frame, double dt, bool player_ready);
    uintptr_t overlay, on_key, on_mouse, on_gamepad;
    void (*shutdown)(uintptr_t user);
};
static_assert(offsetof(Callbacks, tick) == 16 && sizeof(Callbacks) == 64);

void write_log(void*, vise_log_level_t level, vise_str_view_t message)
{
    const uint8_t to = level >= VISE_LOG_ERROR ? 0 : level == VISE_LOG_WARN ? 1 : level == VISE_LOG_INFO ? 2 : 3;
    pv::host->log(pv::host->ctx, to, {message.data, message.len});
}

vise_status_t query_capability(void*, vise_str_view_t name, int32_t* present)
{
    *present = vise::view(name) == "natives" || vise::view(name) == "script_tick";
    return VISE_OK;
}

vise_status_t invoke_native(void*, uint64_t hash, vise_native_ctx_v1* call)
{
    if (!call || call->arg_count > VISE_NATIVE_MAX_ARGS) return VISE_ERR_INVALID_ARG;
    call->return_count = 0;
    if (!pv::host->natives.invoke(hash, call->args, call->arg_count, call->returns, VISE_NATIVE_MAX_RETURNS))
        return VISE_ERR_UNAVAILABLE;
    call->return_count = VISE_NATIVE_MAX_RETURNS;
    return VISE_OK;
}

vise_host_api_v1 g_vise{};
std::string g_ini_path;

// Once the player is in the world: the first time Overkill may call the game.
void on_tick(uintptr_t, uint32_t, double dt, bool player_ready)
{
    static enum { Waiting, Running, Off } state = Waiting;
    if (state == Waiting && player_ready) {
        state = overkill::start(&g_vise, 0, g_ini_path.c_str(), false) ? Running : Off;
        if (state == Off) {
            constexpr std::string_view why = "Overkill is off: see its log";
            pv::host->toast(pv::host->ctx, {why.data(), why.size()}, 6000);
        }
    }
    if (state == Running) overkill::tick(dt);
}

void on_shutdown(uintptr_t) { overkill::stop(); }
} // namespace

extern "C" VISE_PLUGIN_EXPORT bool pengvin_mod_entry(const pv::Host* host, Callbacks* callbacks)
{
    if (!host || !callbacks || host->abi_version != pv::kAbiVersion || host->size < sizeof(pv::Host) ||
        callbacks->size < sizeof(Callbacks))
        return false;
    pv::host = host;
    g_ini_path = std::string(host->mod_dir.data, host->mod_dir.len) + "/overkill.ini";
    g_vise.size = sizeof g_vise;
    g_vise.abi_major = VISE_ABI_MAJOR;
    g_vise.abi_minor = VISE_ABI_MINOR;
    g_vise.log = write_log;
    g_vise.query_capability = query_capability;
    g_vise.invoke_native = invoke_native;
    callbacks->tick = on_tick;
    callbacks->shutdown = on_shutdown;
    return true;
}
