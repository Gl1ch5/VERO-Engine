// VERO Engine Native Addon Template — Basic ECS + Agent Command + Hot-Reload
// Build: <engine_dir>\sdk\build_addon.bat main.cpp sample_native.dll
#include "vero_addon_api.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

struct SampleState {
    float accum = 0.0f;
    uint32_t targetId = 0;
};

static int32_t onPingCmd(void* userData, const char* /*paramsJson*/, char* outBuf, int32_t bufSize) {
    auto* st = static_cast<SampleState*>(userData);
    return snprintf(outBuf, size_t(bufSize), "{\"ok\":true,\"addon\":\"sample_native\",\"accum\":%.2f}", st ? st->accum : 0.0f);
}

extern "C" {

VERO_ADDON_EXPORT void vero_addon_get_info(VeroAddonInfo* out) {
    out->structSize = sizeof(VeroAddonInfo);
    out->minApiVersion = VERO_ADDON_API_VERSION;
    out->id = "sample_native";
    out->name = "Sample Native Addon";
    out->version = "1.0.0";
    out->author = "Project";
}

VERO_ADDON_EXPORT void* vero_addon_init(const VeroHostAPI* api, void* prevState) {
    auto* st = prevState ? static_cast<SampleState*>(prevState) : new SampleState{};
    api->logInfo("sample_native", prevState ? "Hot-reloaded with preserved state" : "Initialized");
    if (api->registerAgentCommand) {
        api->registerAgentCommand(api->engineCtx, "sampleNativePing", onPingCmd, st);
    }
    return st;
}

VERO_ADDON_EXPORT void vero_addon_update(const VeroHostAPI* api, void* state, float dt) {
    auto* st = static_cast<SampleState*>(state);
    if (!st) return;
    st->accum += dt;
}

VERO_ADDON_EXPORT void* vero_addon_unload(const VeroHostAPI* api, void* state, int32_t isHotReload) {
    if (isHotReload) {
        api->logInfo("sample_native", "Preserving state for hot-reload");
        return state;
    }
    delete static_cast<SampleState*>(state);
    return nullptr;
}

} // extern "C"
