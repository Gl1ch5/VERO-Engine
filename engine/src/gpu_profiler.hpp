#pragma once
#include "vk_loader.hpp"
#include <cstdint>
#include <cstring>

namespace vero {

struct GpuPassTimings {
    float grassTlasMs = 0.0f;
    float fluidMs     = 0.0f;
    float gbufferMs   = 0.0f;
    float pathtraceMs = 0.0f;
    float volFogMs    = 0.0f;
    float reconMs     = 0.0f;
    float vfxMs       = 0.0f;
    float postMs      = 0.0f;
    float totalGpuMs  = 0.0f;
    float cpuMs       = 0.0f;
    float fps         = 0.0f;
};

class GpuProfiler {
public:
    static constexpr uint32_t QUERY_COUNT = 9; // slots 0..8 actually written

    aether::VkApi* vk = nullptr;
    VkDevice device = VK_NULL_HANDLE;
    VkQueryPool queryPool = VK_NULL_HANDLE;
    float timestampPeriodNs = 1.0f;
    bool hasData = false;
    ~GpuProfiler() { shutdown(); }
    GpuPassTimings raw{};
    GpuPassTimings smoothed{};

    bool init(aether::VkApi* api, VkPhysicalDevice phys, VkDevice dev) {
        vk = api;
        device = dev;
        if (!vk || !vk->vkCreateQueryPool) return false;
        VkPhysicalDeviceProperties props{};
        if (vk->vkGetPhysicalDeviceProperties) {
            vk->vkGetPhysicalDeviceProperties(phys, &props);
            if (!props.limits.timestampComputeAndGraphics || props.limits.timestampPeriod <= 0.0f) {
                return false;
            }
            timestampPeriodNs = props.limits.timestampPeriod;
        }
        VkQueryPoolCreateInfo qpci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qpci.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qpci.queryCount = QUERY_COUNT;
        return vk->vkCreateQueryPool(device, &qpci, nullptr, &queryPool) == VK_SUCCESS;
    }

    void readPreviousFrame() {
        if (!queryPool || !hasData || !vk || !vk->vkGetQueryPoolResults) return;
        uint64_t ts[QUERY_COUNT] = {};
        if (vk->vkGetQueryPoolResults(device, queryPool, 0, QUERY_COUNT, sizeof(ts), ts, sizeof(uint64_t),
                                      VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) {
            return;
        }
        const double toMs = double(timestampPeriodNs) * 1e-6;
        auto dtMs = [&](uint32_t a, uint32_t b) -> float {
            return (ts[b] >= ts[a]) ? float(double(ts[b] - ts[a]) * toMs) : 0.0f;
        };
        raw.grassTlasMs = dtMs(0, 1);
        raw.fluidMs     = dtMs(1, 2);
        raw.gbufferMs   = dtMs(2, 3);
        raw.pathtraceMs = dtMs(3, 4);
        raw.volFogMs    = dtMs(4, 5);
        raw.reconMs     = dtMs(5, 6);
        raw.vfxMs       = dtMs(6, 7);
        raw.postMs      = dtMs(7, 8);
        raw.totalGpuMs  = dtMs(0, 8);

        auto ema = [](float& dst, float src) {
            dst = (dst <= 0.0001f) ? src : (dst * 0.85f + src * 0.15f);
        };
        ema(smoothed.grassTlasMs, raw.grassTlasMs);
        ema(smoothed.fluidMs,     raw.fluidMs);
        ema(smoothed.gbufferMs,   raw.gbufferMs);
        ema(smoothed.pathtraceMs, raw.pathtraceMs);
        ema(smoothed.volFogMs,    raw.volFogMs);
        ema(smoothed.reconMs,     raw.reconMs);
        ema(smoothed.vfxMs,       raw.vfxMs);
        ema(smoothed.postMs,      raw.postMs);
        ema(smoothed.totalGpuMs,  raw.totalGpuMs);
    }

    void updateCpuTiming(float frameDtSec, float cpuWorkMs) {
        raw.cpuMs = cpuWorkMs;
        raw.fps = (frameDtSec > 1e-5f) ? (1.0f / frameDtSec) : 0.0f;
        auto ema = [](float& dst, float src) {
            dst = (dst <= 0.0001f) ? src : (dst * 0.90f + src * 0.10f);
        };
        ema(smoothed.cpuMs, raw.cpuMs);
        ema(smoothed.fps,   raw.fps);
    }

    void beginFrame(VkCommandBuffer cmd) {
        if (!queryPool || !vk || !vk->vkCmdResetQueryPool) return;
        vk->vkCmdResetQueryPool(cmd, queryPool, 0, QUERY_COUNT);
        hasData = true;
    }

    void writeTimestamp(VkCommandBuffer cmd, uint32_t slot) {
        if (!queryPool || slot >= QUERY_COUNT || !vk || !vk->vkCmdWriteTimestamp) return;
        vk->vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queryPool, slot);
    }

    void shutdown() {
        if (queryPool && vk && vk->vkDestroyQueryPool && device) {
            vk->vkDestroyQueryPool(device, queryPool, nullptr);
            queryPool = VK_NULL_HANDLE;
        }
        hasData = false;
    }
};

} // namespace vero
