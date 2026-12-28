// Overkill: standalone plugin for GTA VI 1.0.2.1. All logic is in overkill_core.hpp, which other plugins can
// also build in (bundled mode).
//
// One overkill.asi runs under either script hook:
//  - VISE (plugins folder): VISE calls vise_plugin_init, as before.
//  - ViceHook (mods folder, as Kerosene installs it): ViceHook loads every .asi beside it; DllMain sees no VISE and
//    registers a ViceHook script that runs Overkill through a VISE-shaped host built on ViceHook's exports.
//    Kerosene, if installed, finds kerosene_addon_info/init and gets Overkill's settings pages under Addons; its
//    per-frame tick then drives Overkill (the script only stands in while Kerosene's tick is missing).
#define NOMINMAX
#include "overkill_core.hpp"

OVERKILL_EXPORT_GORE_API()

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace vh = overkill::vh;

namespace {
vise::Host g_plugin_host{nullptr};
vise_handle_t g_plugin_tick{};
void VISE_CALL on_tick(void*, double dt) { overkill::tick(dt); }

// ---------------------------------------------------------------- ViceHook host
HMODULE g_self = nullptr;
bool g_vh_mode = false;     // loaded by ViceHook, not VISE
bool g_vh_started = false;  // overkill::start succeeded
bool g_vh_failed = false;
volatile ULONGLONG g_kero_tick_ms = 0; // last frame Kerosene's tick ran Overkill
std::unordered_map<uint64_t, bool> g_exists;

void VISE_CALL vh_log(void*, vise_log_level_t level, vise_str_view_t msg)
{
    if (!vh::api.logLine) return;
    std::string line = level >= VISE_LOG_WARN ? (level >= VISE_LOG_ERROR ? "[error] " : "[warn] ") : "";
    line.append(msg.data ? msg.data : "", msg.len);
    vh::api.logLine(line.c_str());
}
vise_status_t VISE_CALL vh_register_tick(void*, vise_tick_fn, void*, vise_handle_t* out)
{
    if (out) *out = {};
    return VISE_ERR_NOT_SUPPORTED; // Overkill is ticked by the ViceHook script below
}
vise_status_t VISE_CALL vh_unregister_tick(void*, vise_handle_t) { return VISE_OK; }
vise_status_t VISE_CALL vh_query(void*, vise_str_view_t name, int32_t* present)
{
    const std::string_view n(name.data ? name.data : "", name.len);
    if (present) *present = (n == "natives" || n == "script_tick") ? 1 : 0;
    return VISE_OK;
}
vise_status_t VISE_CALL vh_register_ui(void*, vise_str_view_t, vise_ui_fn, void*, vise_handle_t*) { return VISE_ERR_NOT_SUPPORTED; }
vise_status_t VISE_CALL vh_unregister_ui(void*, vise_handle_t) { return VISE_ERR_NOT_SUPPORTED; }
vise_status_t VISE_CALL vh_invoke(void*, uint64_t hash, vise_native_ctx_v1* call)
{
    auto& a = vh::api;
    if (!call || call->arg_count > VISE_NATIVE_MAX_ARGS || !a.nativeInit || !a.nativePush64 || !a.nativeCall) return VISE_ERR_INVALID_ARG;
    auto it = g_exists.find(hash);
    if (it == g_exists.end()) it = g_exists.emplace(hash, !a.nativeExists || a.nativeExists(hash)).first;
    if (!it->second) return VISE_ERR_NOT_FOUND;
    a.nativeInit(hash);
    for (uint32_t i = 0; i < call->arg_count; ++i) a.nativePush64(call->args[i]);
    const uint64_t* r = a.nativeCall();
    for (uint32_t i = 0; i < VISE_NATIVE_MAX_RETURNS; ++i) call->returns[i] = r ? r[i] : 0;
    call->return_count = VISE_NATIVE_MAX_RETURNS;
    return VISE_OK;
}
vise_status_t VISE_CALL vh_interface(void*, uint32_t, uint32_t, vise_native_ctx_v1*) { return VISE_ERR_NOT_SUPPORTED; }
vise_status_t VISE_CALL vh_resolve(void*, vise_str_view_t, uint64_t*) { return VISE_ERR_NOT_FOUND; }

const vise_host_api_v1 g_vh_host = {sizeof(vise_host_api_v1), VISE_ABI_MAJOR, VISE_ABI_MINOR, nullptr,
                                    vh_log, vh_register_tick, vh_unregister_tick, vh_query, vh_register_ui,
                                    vh_unregister_ui, vh_invoke, vh_interface, vh_resolve};

void vh_start()
{
    if (g_vh_started || g_vh_failed) return;
    char ini[MAX_PATH * 2];
    overkill::ini_beside(g_self, ini, sizeof ini); // ViceHook runs a copy, but GetModuleFileName gives the mods folder
    const uintptr_t base = vh::api.getGameBase ? reinterpret_cast<uintptr_t>(vh::api.getGameBase()) : 0;
    g_vh_started = overkill::start(&g_vh_host, base, ini, false);
    g_vh_failed = !g_vh_started;
}
double seconds_since(LARGE_INTEGER& last)
{
    static LARGE_INTEGER freq{};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const double dt = last.QuadPart ? double(now.QuadPart - last.QuadPart) / double(freq.QuadPart) : 0.0;
    last = now;
    return (std::min)(dt, 0.25);
}
void vh_script()
{
    LARGE_INTEGER last{};
    for (;;) {
        vh_start();
        const double dt = seconds_since(last);
        // Kerosene's tick runs Overkill when it is there (Overkill's pages must be changed from Kerosene's fiber)
        if (g_vh_started && GetTickCount64() - g_kero_tick_ms > 1000) overkill::tick(dt);
        vh::api.scriptWait(0);
    }
}
void vh_unload()
{
    if (g_vh_started) overkill::stop();
    g_vh_started = false;
}

// ---------------------------------------------------------------- Kerosene
LARGE_INTEGER g_kero_last{};
void KEROSENE_CALL kero_tick(void*, double)
{
    const double dt = seconds_since(g_kero_last);
    if (!g_vh_started) return;
    g_kero_tick_ms = GetTickCount64();
    overkill::tick(dt);
}
} // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        DisableThreadLibraryCalls(module);
        // VISE loads plugins itself (and may carry its own ViceHook bridge): only a VISE-less ViceHook runs the script
        if (!GetModuleHandleW(L"vise_core.dll") && vh::api.load() && vh::api.scriptRegister && vh::api.scriptWait &&
            vh::api.nativeCall) {
            g_vh_mode = true;
            if (vh::api.getGameBase) // the script starts too late for this
                for (const auto& l : places::kLists) places::raise(reinterpret_cast<uintptr_t>(vh::api.getGameBase()), l);
            vh::api.scriptRegister(module, vh_script);
            if (vh::api.unloadHandlerRegister) vh::api.unloadHandlerRegister(module, vh_unload);
        }
    }
    return TRUE;
}

extern "C" __declspec(dllexport) int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out)
{
    if (!out) return 1;
    std::memset(out, 0, sizeof *out);
    out->size = sizeof *out;
    out->abi_major = 1;
    out->abi_minor = 1;
    std::snprintf(out->id, sizeof out->id, "overkill");
    std::snprintf(out->name, sizeof out->name, "Overkill");
    std::snprintf(out->version, sizeof out->version, "%s", overkill::kVersion);
    return KEROSENE_OK;
}

extern "C" __declspec(dllexport) int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api)
{
    if (!api || api->abi_major != 1) return KEROSENE_UNSUPPORTED_ABI;
    overkill::kerosene_attach(api);
    if (g_vh_mode) api->register_tick(api->context, kero_tick, nullptr);
    return KEROSENE_OK;
}

extern "C" __declspec(dllexport) void KEROSENE_CALL kerosene_addon_shutdown()
{
    overkill::kerosene_attach(nullptr);
    g_kero_tick_ms = 0;
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto s = api.check(); s != VISE_OK) return s;
    if (!api.has_capability("script_tick")) return VISE_ERR_NOT_SUPPORTED;
    if (const auto s = vise::fill_info(info, "Overkill", overkill::kVersion, "WinterMeat"); s != VISE_OK) return s;
    if (g_vh_mode) return VISE_ERR_ALREADY_REGISTERED; // already running under ViceHook
    char ini[MAX_PATH * 2];
    overkill::ini_beside(reinterpret_cast<HMODULE>(&__ImageBase), ini, sizeof ini);
    if (!overkill::start(host, 0, ini, false)) return VISE_ERR_NOT_SUPPORTED;
    if (const auto r = api.register_tick(&on_tick, nullptr, &g_plugin_tick); r != VISE_OK) {
        overkill::stop();
        return r;
    }
    g_plugin_host = api;
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    overkill::stop();
    if (g_plugin_host.get() && g_plugin_tick.id) g_plugin_host.unregister_tick(g_plugin_tick);
    g_plugin_tick = {};
}
