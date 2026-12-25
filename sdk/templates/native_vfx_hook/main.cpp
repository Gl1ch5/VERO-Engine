// VERO Engine Native Addon Template — Vulkan Compute & VFX Hook (Niagara-like GPU Particles)
// Hooks into VkRenderer via VeroHostAPI::getVulkanContext() + registerRenderHook().
// Build: <engine_dir>\sdk\build_addon.bat main.cpp gpu_vfx_hook.dll
#include "vero_addon_api.h"
#include <cstdio>

struct GpuVfxState {
    const VeroHostAPI* api = nullptr;
    VeroVulkanContext vk{};
    bool vkReady = false;
};

static void onComputePrePass(void* ud, const VeroRenderFrameInfo* frame) {
    auto* st = static_cast<GpuVfxState*>(ud);
    if (!st || !st->vkReady || !frame || !frame->vkCommandBuffer) return;
    // Dispatch your custom Vulkan compute shader (particle simulation / fluid / cloth) on frame->vkCommandBuffer
    // Use st->vk.vkGetDeviceProcAddr to load vkCmdBindPipeline / vkCmdDispatch dynamically!
}

static void onVfxPass(void* ud, const VeroRenderFrameInfo* frame) {
    auto* st = static_cast<GpuVfxState*>(ud);
    if (!st || !st->vkReady || !frame || !frame->vkCommandBuffer) return;
    // Draw GPU particles or volumetric VFX onto st->vk.imgHdrOutputView before PostProcess / Tonemapping
}

extern "C" {

VERO_ADDON_EXPORT void* vero_addon_init(const VeroHostAPI* api, void* prevState) {
    auto* st = prevState ? static_cast<GpuVfxState*>(prevState) : new GpuVfxState{};
    st->api = api;

    st->vk.structSize = sizeof(VeroVulkanContext);
    if (api->getVulkanContext && api->getVulkanContext(api->engineCtx, &st->vk)) {
        st->vkReady = (st->vk.vkDevice != nullptr);
        char msg[256];
        snprintf(msg, sizeof(msg), "Vulkan Bridge active: %ux%u (HDR=%p, Depth=%p, TLAS=%p)",
                 st->vk.renderWidth, st->vk.renderHeight,
                 st->vk.imgHdrOutputView, st->vk.imgDepthView, st->vk.tlasHandle);
        api->logInfo("gpu_vfx_hook", msg);
    }

    VeroRenderHookVTable hook{};
    hook.structSize = sizeof(VeroRenderHookVTable);
    hook.name = "GpuVfxNiagaraHook";
    hook.userData = st;
    hook.onComputePrePass = onComputePrePass;
    hook.onVfxPass = onVfxPass;
    hook.onPostPass = nullptr;

    if (api->registerRenderHook) {
        api->registerRenderHook(api->engineCtx, &hook);
    }
    return st;
}

VERO_ADDON_EXPORT void vero_addon_update(const VeroHostAPI* /*api*/, void* /*state*/, float /*dt*/) {}

VERO_ADDON_EXPORT void* vero_addon_unload(const VeroHostAPI* /*api*/, void* state, int32_t isHotReload) {
    if (isHotReload) return state;
    delete static_cast<GpuVfxState*>(state);
    return nullptr;
}

} // extern "C"
