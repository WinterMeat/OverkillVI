// Overkill: standalone VISE plugin for GTA VI 1.0.2.1. All logic is in overkill_core.hpp,
// which other plugins can also build in (bundled mode).
#define NOMINMAX
#include "overkill_core.hpp"

OVERKILL_EXPORT_GORE_API()

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {
vise::Host g_plugin_host{nullptr};
vise_handle_t g_plugin_tick{};
void VISE_CALL on_tick(void*, double dt) { overkill::tick(dt); }
} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto s = api.check(); s != VISE_OK) return s;
    if (!api.has_capability("script_tick")) return VISE_ERR_NOT_SUPPORTED;
    if (const auto s = vise::fill_info(info, "Overkill", overkill::kVersion, "WinterMeat"); s != VISE_OK) return s;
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
