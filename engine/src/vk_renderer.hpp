#pragma once
#include "hdr_loader.hpp"
#include "lut_loader.hpp"
#include "math_types.hpp"
#include "ps1_hud.hpp"
#include "scene.hpp"
#include "streamline_bridge.hpp"
#include "vk_loader.hpp"
#include "rt_accel.hpp"
#include "texture_loader.hpp"
#include "decal_system.hpp"
#include "scatter_system.hpp"
#include "vfx_pass.hpp"
#include "../../sdk/include/vero_addon_api.h"
#include <functional>
#if defined(_WIN32) && defined(AETHER_ENABLE_IMGUI)
  #ifndef IMGUI_IMPL_VULKAN_NO_PROTOTYPES
    #define IMGUI_IMPL_VULKAN_NO_PROTOTYPES
  #endif
  #include "imgui.h"
  #include "backends/imgui_impl_win32.h"
  #include "backends/imgui_impl_vulkan.h"
#endif
#include <functional>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace aether {

struct GpuImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct GpuBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

class VulkanRenderer {
public:
    VkApi vk;
    StreamlineBridge sl;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    std::string gpuName = "Unknown GPU";

    uint32_t displayW = 1280;
    uint32_t displayH = 720;
    uint32_t renderW = 1280;
    uint32_t renderH = 720;
    std::string shaderDir = "shaders";

#ifdef _WIN32
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swapFormat = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D swapExtent{1280, 720};
    std::vector<VkImage> swapImages;
    std::vector<VkImageView> swapImageViews;
    std::vector<VkFramebuffer> swapFramebuffers;
    VkRenderPass imguiRenderPass = VK_NULL_HANDLE;
    VkDescriptorPool imguiDescPool = VK_NULL_HANDLE;
    bool imguiInitialized = false;
    VkDescriptorSet viewportTexDesc = VK_NULL_HANDLE;
    bool swapchainNeedsRecreate = false;
    VkSemaphore semImageAvail = VK_NULL_HANDLE;
    VkSemaphore semRenderDone = VK_NULL_HANDLE;
#endif

    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
    VkFence renderFence = VK_NULL_HANDLE;

    // Buffers
    GpuBuffer uboBuf;
    GpuBuffer objBuf;
    GpuBuffer matBuf;
    GpuBuffer lightBuf;
    GpuBuffer probeBuf[2]; // 3D World Radiance Cache ping-pong (24x10x24 = 5,760 probes)
    GpuBuffer screenProbeBuf;
    GpuBuffer bvhBuf; // Lumen-style 16x16 Screen Probes (up to 128x72 = 9,216 probes)
    GpuBuffer readbackBuf;
    GpuBuffer hudStagingBuf;
    GpuBuffer autoExpBuf; // 16-byte SSBO: adaptedExposure, avgLuminance
    GpuBuffer decalBuf;   // OBB Projected Decals SSBO (binding 39)
    GpuImage imgVolFog;   // Half-res Volumetric Fog / God Rays (binding 40)

    BindlessTextureManager bindlessTex;
    uint32_t bindlessDescriptorSlots = BindlessTextureManager::MAX_TEXTURES;
    DecalSystem decalSystem;
    ScatterSystem scatterSystem;
    VfxPass vfxPass;
    // Native Addon Vulkan Render/Compute Hooks (zero overhead when unbound)
    std::function<bool(const VeroRenderFrameInfo&)> onAddonComputePrePass;
    std::function<bool(const VeroRenderFrameInfo&)> onAddonVfxPass;
    std::function<bool(const VeroRenderFrameInfo&)> onAddonPostPass;

    bool fillAddonVulkanContext(VeroVulkanContext* out) const {
        if (!out || out->structSize < sizeof(VeroVulkanContext) || device == VK_NULL_HANDLE) return false;
        out->vkInstance = reinterpret_cast<void*>(instance);
        out->vkPhysicalDevice = reinterpret_cast<void*>(physDevice);
        out->vkDevice = reinterpret_cast<void*>(device);
        out->vkGraphicsQueue = reinterpret_cast<void*>(queue);
        out->graphicsQueueFamily = queueFamily;
        out->vkGetDeviceProcAddr = reinterpret_cast<void*>(vk.vkGetDeviceProcAddr);
        out->renderWidth = renderW;
        out->renderHeight = renderH;
        out->displayWidth = displayW;
        out->displayHeight = displayH;
        out->imgHdrOutput = reinterpret_cast<void*>(imgHdrOutput.image);
        out->imgHdrOutputView = reinterpret_cast<void*>(imgHdrOutput.view);
        out->imgDepth = reinterpret_cast<void*>(gDepth.image);
        out->imgDepthView = reinterpret_cast<void*>(gDepth.view);
        out->imgGBufferAlbedo = reinterpret_cast<void*>(gAlbedoMetal.image);
        out->imgGBufferAlbedoView = reinterpret_cast<void*>(gAlbedoMetal.view);
        out->imgGBufferNormal = reinterpret_cast<void*>(gNormalRough.image);
        out->imgGBufferNormalView = reinterpret_cast<void*>(gNormalRough.view);
        out->uboSceneBuffer = reinterpret_cast<void*>(uboBuf.buffer);
        out->tlasHandle = hwRtSupported ? reinterpret_cast<void*>(rtAccel.tlas) : nullptr;
        return true;
    }
    VfxSettings vfxSettings;

    // GPU Timestamp Profiler (VkQueryPool)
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
    } gpuTimings{};
    VkQueryPool queryPool = VK_NULL_HANDLE;
    float timestampPeriodNs = 1.0f;
    bool queryPoolHasData = false;
    uint32_t lastDecalCount = 0;
    std::vector<GpuObject> cachedGpuObjs;
    std::vector<GpuMaterial> cachedGpuMats;

    // Render-resolution images (renderW x renderH)
    GpuImage gAlbedoMetal;
    GpuImage gNormalRough;
    GpuImage gWorldPosDepth;
    GpuImage gEmissiveCoat;
    GpuImage imgDirectIrrad;
    GpuImage imgGI;
    GpuImage imgRawRefl;
    GpuImage gDepth;
    GpuImage gMotionVec;
    GpuImage gReactiveMask;
    GpuImage imgGtaoBent;
    GpuImage imgHistRefl[2];
    GpuImage imgHdrInput;
    GpuImage gRrAlbedo;
    GpuImage gRrSpecAlbedo;
    GpuImage gRrNormals;
    GpuImage gRrRoughness;
    GpuImage gSpecHitDist;

    // Display-resolution images (displayW x displayH)
    GpuImage imgHdrOutput; // DLSS SR output
    GpuImage imgHud;       // PS1-Era Minimalist HUD overlay
    GpuImage imgFinal;     // Final swapchain output

    // Poly Haven HDRI
    GpuImage imgHdri;
    VkSampler hdriSampler = VK_NULL_HANDLE;
    std::string loadedHdriPath;

    // Poly Haven PBR Material Texture2DArrays (5 layers x 10 mip levels: Fabric, Wood, Brick, Metal, Leather)
    GpuImage imgPbrAlbedo;
    GpuImage imgPbrNormal;
    GpuImage imgPbrRough;
    VkSampler pbrSampler = VK_NULL_HANDLE;
    bool lodEnabled = true; // Distance-based Texture & Shading LODs ON by default!
    bool enableJitter = true; // Diagnostic toggle: zeros both shader jitter & sl::Constants::jitterOffset
    ReconstructMode reconstructMode = ReconstructMode::DlssRR;
    RrPreset rrPreset = RrPreset::Default;
    int ptSpp = 1;      // Path Tracing rays per pixel (1, 2, 4, 8)
    int ptBounces = 2;  // Path Tracing max bounces (1..4)
    bool hwRtSupported = false;
    RtAccelManager rtAccel;

    // Mini-ReShade (Color Grading, Auto-Exposure, 3D LUT) & Water controls
    ColorGradingSettings colorGrading;
    WaterSettings waterSettings;
    GpuImage imgLut3D;
    VkSampler lutSampler = VK_NULL_HANDLE;
    uint32_t activeLutSize = 0;
    std::vector<std::string> lutFiles;
    float lastDeltaTime = 0.016f;

    // Pipelines & Descriptors (Pure Path Tracing v4.3 — legacy hybrid archived in legacy_hybrid/)
    VkDescriptorSetLayout descLayout = VK_NULL_HANDLE;
    VkPipelineLayout pipeLayout = VK_NULL_HANDLE;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkDescriptorSet descSets[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};

    VkPipeline pipeGBuffer = VK_NULL_HANDLE;
    VkPipeline pipePathTrace = VK_NULL_HANDLE;
    VkPipeline pipePtDenoise = VK_NULL_HANDLE;
    VkPipeline pipeAutoExp = VK_NULL_HANDLE;
    VkPipeline pipeVolFog = VK_NULL_HANDLE;
    VkPipeline pipePost = VK_NULL_HANDLE;

    uint32_t frameIndex = 0;
    int pingPong = 0;
    Mat4 prevViewProj{};

    static constexpr size_t MAX_OBJECTS = 256;
    static constexpr size_t MAX_MATERIALS = 128;
    static constexpr size_t MAX_LIGHTS = 64;
    static constexpr size_t RC_PROBE_COUNT = 24 * 10 * 24; // 5,760 world probes
    static constexpr size_t MAX_SCREEN_PROBES = 128 * 72;
    static constexpr size_t MAX_BVH_NODES = 512;  // up to 2048x1152 in 16x16 tiles

    static float halton(uint32_t idx, uint32_t base) {
        float f = 1.0f, r = 0.0f;
        while (idx > 0) {
            f /= float(base);
            r += f * float(idx % base);
            idx /= base;
        }
        return r;
    }

    uint32_t findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) {
        VkPhysicalDeviceMemoryProperties mp{};
        vk.vkGetPhysicalDeviceMemoryProperties(physDevice, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((typeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) {
                return i;
            }
        }
        return 0;
    }

    bool createBuffer(GpuBuffer& buf, VkDeviceSize sz, VkBufferUsageFlags usage,
                      VkMemoryPropertyFlags props, bool mapIt = true) {
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size = sz;
        ci.usage = usage;
        ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vk.vkCreateBuffer(device, &ci, nullptr, &buf.buffer) != VK_SUCCESS) return false;

        VkMemoryRequirements mr{};
        vk.vkGetBufferMemoryRequirements(device, buf.buffer, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = findMemoryType(mr.memoryTypeBits, props);
        if (vk.vkAllocateMemory(device, &ai, nullptr, &buf.memory) != VK_SUCCESS) return false;
        vk.vkBindBufferMemory(device, buf.buffer, buf.memory, 0);
        buf.size = sz;
        if (mapIt) {
            vk.vkMapMemory(device, buf.memory, 0, sz, 0, &buf.mapped);
        }
        return true;
    }

    void destroyBuffer(GpuBuffer& buf) {
        if (buf.mapped) { vk.vkUnmapMemory(device, buf.memory); buf.mapped = nullptr; }
        if (buf.buffer) { vk.vkDestroyBuffer(device, buf.buffer, nullptr); buf.buffer = VK_NULL_HANDLE; }
        if (buf.memory) { vk.vkFreeMemory(device, buf.memory, nullptr); buf.memory = VK_NULL_HANDLE; }
    }

    bool createImage2D(GpuImage& img, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage) {
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = fmt;
        ci.extent = {w, h, 1};
        ci.mipLevels = 1;
        ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.usage = usage;
        ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vk.vkCreateImage(device, &ci, nullptr, &img.image) != VK_SUCCESS) return false;

        VkMemoryRequirements mr{};
        vk.vkGetImageMemoryRequirements(device, img.image, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = findMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vk.vkAllocateMemory(device, &ai, nullptr, &img.memory) != VK_SUCCESS) return false;
        vk.vkBindImageMemory(device, img.image, img.memory, 0);

        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = img.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = fmt;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vk.vkCreateImageView(device, &vi, nullptr, &img.view) != VK_SUCCESS) return false;
        img.format = fmt;
        img.layout = VK_IMAGE_LAYOUT_UNDEFINED;
        img.width = w;
        img.height = h;
        return true;
    }

    bool createStorageImage(GpuImage& img, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags extra = 0) {
        return createImage2D(img, w, h, fmt, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | extra);
    }

    void destroyImage(GpuImage& img) {
        if (img.view) { vk.vkDestroyImageView(device, img.view, nullptr); img.view = VK_NULL_HANDLE; }
        if (img.image) { vk.vkDestroyImage(device, img.image, nullptr); img.image = VK_NULL_HANDLE; }
        if (img.memory) { vk.vkFreeMemory(device, img.memory, nullptr); img.memory = VK_NULL_HANDLE; }
        img.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    }

    void transitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout oldL, VkImageLayout newL,
                         VkAccessFlags srcA, VkAccessFlags dstA,
                         VkPipelineStageFlags srcS, VkPipelineStageFlags dstS) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = oldL;
        b.newLayout = newL;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = srcA;
        b.dstAccessMask = dstA;
        vk.vkCmdPipelineBarrier(cmd, srcS, dstS, 0, 0, nullptr, 0, nullptr, 1, &b);
    }


    bool createPbrArrayImage(GpuImage& img, uint32_t baseSize, uint32_t layers, uint32_t mips) {
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = VK_FORMAT_R8G8B8A8_UNORM;
        ci.extent = {baseSize, baseSize, 1};
        ci.mipLevels = mips;
        ci.arrayLayers = layers;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vk.vkCreateImage(device, &ci, nullptr, &img.image) != VK_SUCCESS) return false;

        VkMemoryRequirements mr{};
        vk.vkGetImageMemoryRequirements(device, img.image, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = findMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vk.vkAllocateMemory(device, &ai, nullptr, &img.memory) != VK_SUCCESS) return false;
        vk.vkBindImageMemory(device, img.image, img.memory, 0);

        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = img.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        vi.format = VK_FORMAT_R8G8B8A8_UNORM;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
        if (vk.vkCreateImageView(device, &vi, nullptr, &img.view) != VK_SUCCESS) return false;
        img.format = VK_FORMAT_R8G8B8A8_UNORM;
        img.layout = VK_IMAGE_LAYOUT_UNDEFINED;
        img.width = baseSize;
        img.height = baseSize;
        return true;
    }

    bool loadPbrPack(const std::string& path = "assets/pbr/pbr_pack.bin") {
        uint32_t layers = 5, baseSize = 4, mips = 1;
        std::vector<uint8_t> raw;
        std::ifstream f(path, std::ios::binary);
        bool okFile = false;
        if (f.is_open()) {
            char magic[4] = {};
            uint32_t ver = 0;
            f.read(magic, 4);
            f.read(reinterpret_cast<char*>(&ver), 4);
            f.read(reinterpret_cast<char*>(&layers), 4);
            f.read(reinterpret_cast<char*>(&baseSize), 4);
            f.read(reinterpret_cast<char*>(&mips), 4);
            if (std::memcmp(magic, "APBR", 4) == 0 && layers >= 1 && baseSize >= 4 && mips >= 1) {
                size_t cur = size_t(f.tellg());
                f.seekg(0, std::ios::end);
                size_t total = size_t(f.tellg()) - cur;
                f.seekg(cur);
                raw.resize(total);
                f.read(reinterpret_cast<char*>(raw.data()), std::streamsize(total));
                okFile = true;
                std::cout << "[VERO PBR] Loaded Poly Haven PBR pack: " << path
                          << " (" << layers << " materials, " << baseSize << "x" << baseSize
                          << ", " << mips << " mip LODs)\n";
            }
        }
        if (!okFile) {
            layers = 5; baseSize = 4; mips = 1;
            raw.assign(3 * layers * baseSize * baseSize * 4, 180);
            std::cout << "[VERO PBR] Using fallback neutral PBR textures.\n";
        }

        if (!pbrSampler) {
            VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sci.magFilter = VK_FILTER_LINEAR;
            sci.minFilter = VK_FILTER_LINEAR;
            sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sci.maxLod = float(mips);
            vk.vkCreateSampler(device, &sci, nullptr, &pbrSampler);
        }

        GpuImage* targets[3] = {&imgPbrAlbedo, &imgPbrNormal, &imgPbrRough};
        for (int t = 0; t < 3; ++t) {
            createPbrArrayImage(*targets[t], baseSize, layers, mips);
        }

        GpuBuffer staging;
        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        createBuffer(staging, raw.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostProps, true);
        std::memcpy(staging.mapped, raw.data(), raw.size());

        vk.vkResetCommandBuffer(cmdBuf, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk.vkBeginCommandBuffer(cmdBuf, &bi);

        size_t byteOffset = 0;
        for (int t = 0; t < 3; ++t) {
            VkImageMemoryBarrier b1{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b1.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b1.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b1.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b1.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b1.image = targets[t]->image;
            b1.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
            b1.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vk.vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b1);

            std::vector<VkBufferImageCopy> copies;
            for (uint32_t layer = 0; layer < layers; ++layer) {
                for (uint32_t m = 0; m < mips; ++m) {
                    uint32_t sz = std::max(1u, baseSize >> m);
                    VkBufferImageCopy c{};
                    c.bufferOffset = byteOffset;
                    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, layer, 1};
                    c.imageExtent = {sz, sz, 1};
                    copies.push_back(c);
                    byteOffset += size_t(sz) * sz * 4;
                }
            }
            vk.vkCmdCopyBufferToImage(cmdBuf, staging.buffer, targets[t]->image,
                                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copies.size()), copies.data());

            VkImageMemoryBarrier b2{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b2.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b2.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b2.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b2.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b2.image = targets[t]->image;
            b2.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
            b2.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b2.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vk.vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b2);
            targets[t]->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }

        vk.vkEndCommandBuffer(cmdBuf);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmdBuf;
        vk.vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
        vk.vkQueueWaitIdle(queue);
        destroyBuffer(staging);
        return true;
    }

    std::string resolveEngineAssetPath(const std::string& raw) const {
        if (raw.empty()) return raw;
        if (raw.rfind("engine://", 0) == 0) {
            std::string sub = raw.substr(9);
            std::filesystem::path engRoot = std::filesystem::path(shaderDir).parent_path();
            std::vector<std::filesystem::path> candidates = {
                engRoot / "assets" / sub,
                engRoot / "engine" / "assets" / sub,
                engRoot / sub,
                std::filesystem::path("assets") / sub,
                std::filesystem::path("engine/assets") / sub
            };
            for (const auto& c : candidates) {
                std::error_code ec;
                if (std::filesystem::exists(c, ec)) return c.string();
            }
            return candidates[0].string();
        }
        return raw;
    }

    bool uploadHdriTexture(const std::string& path) {
        std::string resolved = resolveEngineAssetPath(path);
        HdriImage hdr;
        if (resolved.empty() || !hdr.loadRadianceHdr(resolved)) {
            hdr.createFallbackSky(256, 128);
        } else {
            std::cout << "[VERO HDRI] Loaded " << resolved << " (" << hdr.width << "x" << hdr.height << ")\n";
        }
        vk.vkDeviceWaitIdle(device);
        destroyImage(imgHdri);

        if (!createImage2D(imgHdri, hdr.width, hdr.height, VK_FORMAT_R32G32B32A32_SFLOAT,
                           VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
            return false;
        }

        VkDeviceSize sz = VkDeviceSize(hdr.width) * hdr.height * 4 * sizeof(float);
        GpuBuffer staging;
        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        if (!createBuffer(staging, sz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostProps, true)) return false;
        std::memcpy(staging.mapped, hdr.rgba.data(), size_t(sz));

        vk.vkResetCommandBuffer(cmdBuf, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk.vkBeginCommandBuffer(cmdBuf, &bi);

        transitionImage(cmdBuf, imgHdri.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        0, VK_ACCESS_TRANSFER_WRITE_BIT,
                        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy reg{};
        reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        reg.imageExtent = {hdr.width, hdr.height, 1};
        vk.vkCmdCopyBufferToImage(cmdBuf, staging.buffer, imgHdri.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
        transitionImage(cmdBuf, imgHdri.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        imgHdri.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        vk.vkEndCommandBuffer(cmdBuf);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmdBuf;
        vk.vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
        vk.vkQueueWaitIdle(queue);

        destroyBuffer(staging);
        loadedHdriPath = path;

        if (descSets[0] != VK_NULL_HANDLE) {
            updateAllDescriptorSets();
        }
        return true;
    }

    void scanLutDirectory() {
        lutFiles = CubeLut3D::scanLutDirectory("assets/luts");
    }

    bool loadLut3D(int index) {
        CubeLut3D lut;
        bool useLut = false;
        if (index > 0 && index <= int(lutFiles.size())) {
            if (lut.loadCubeFile(lutFiles[index - 1])) {
                useLut = true;
            }
        }
        if (!useLut) {
            lut.makeIdentity(2);
            activeLutSize = 0; // Disabled in shader
            colorGrading.selectedLutIndex = 0;
        } else {
            activeLutSize = lut.size;
            colorGrading.selectedLutIndex = index;
        }

        vk.vkDeviceWaitIdle(device);
        destroyImage(imgLut3D);

        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_3D;
        ci.format = VK_FORMAT_R8G8B8A8_UNORM;
        ci.extent = {lut.size, lut.size, lut.size};
        ci.mipLevels = 1;
        ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vk.vkCreateImage(device, &ci, nullptr, &imgLut3D.image) != VK_SUCCESS) return false;

        VkMemoryRequirements mr{};
        vk.vkGetImageMemoryRequirements(device, imgLut3D.image, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = findMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vk.vkAllocateMemory(device, &ai, nullptr, &imgLut3D.memory) != VK_SUCCESS) return false;
        vk.vkBindImageMemory(device, imgLut3D.image, imgLut3D.memory, 0);

        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = imgLut3D.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_3D;
        vi.format = VK_FORMAT_R8G8B8A8_UNORM;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vk.vkCreateImageView(device, &vi, nullptr, &imgLut3D.view) != VK_SUCCESS) return false;
        imgLut3D.format = VK_FORMAT_R8G8B8A8_UNORM;
        imgLut3D.width = lut.size;
        imgLut3D.height = lut.size;

        if (!lutSampler) {
            VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sci.magFilter = VK_FILTER_LINEAR;
            sci.minFilter = VK_FILTER_LINEAR;
            sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            vk.vkCreateSampler(device, &sci, nullptr, &lutSampler);
        }

        GpuBuffer staging;
        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        createBuffer(staging, lut.rgba8.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostProps, true);
        std::memcpy(staging.mapped, lut.rgba8.data(), lut.rgba8.size());

        vk.vkResetCommandBuffer(cmdBuf, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk.vkBeginCommandBuffer(cmdBuf, &bi);

        transitionImage(cmdBuf, imgLut3D.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        0, VK_ACCESS_TRANSFER_WRITE_BIT,
                        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy reg{};
        reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        reg.imageExtent = {lut.size, lut.size, lut.size};
        vk.vkCmdCopyBufferToImage(cmdBuf, staging.buffer, imgLut3D.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
        transitionImage(cmdBuf, imgLut3D.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        imgLut3D.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        vk.vkEndCommandBuffer(cmdBuf);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmdBuf;
        vk.vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
        vk.vkQueueWaitIdle(queue);
        destroyBuffer(staging);

        if (descSets[0] != VK_NULL_HANDLE) {
            updateAllDescriptorSets();
        }
        return true;
    }

    float getAdaptedExposure() const {
        if (!autoExpBuf.mapped) return 1.0f;
        const float* p = static_cast<const float*>(autoExpBuf.mapped);
        return p[0];
    }

    float getAvgLuminance() const {
        if (!autoExpBuf.mapped) return 0.18f;
        const float* p = static_cast<const float*>(autoExpBuf.mapped);
        return p[1];
    }

    bool loadSpvPipeline(const std::string& path, VkPipeline& outPipe) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f.is_open()) {
            std::cerr << "[VERO] Missing SPIR-V shader: " << path << "\n";
            return false;
        }
        size_t sz = size_t(f.tellg());
        f.seekg(0);
        std::vector<uint32_t> code((sz + 3) / 4);
        f.read(reinterpret_cast<char*>(code.data()), std::streamsize(sz));

        VkShaderModuleCreateInfo smi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        smi.codeSize = sz;
        smi.pCode = code.data();
        VkShaderModule mod = VK_NULL_HANDLE;
        if (vk.vkCreateShaderModule(device, &smi, nullptr, &mod) != VK_SUCCESS) return false;

        VkComputePipelineCreateInfo pci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pci.layout = pipeLayout;
        pci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        pci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        pci.stage.module = mod;
        pci.stage.pName = "main";

        VkPipeline newPipe = VK_NULL_HANDLE;
        VkResult r = vk.vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pci, nullptr, &newPipe);
        vk.vkDestroyShaderModule(device, mod, nullptr);
        if (r != VK_SUCCESS) return false;

        if (outPipe) vk.vkDestroyPipeline(device, outPipe, nullptr);
        outPipe = newPipe;
        return true;
    }

    bool reloadShaders() {
        vk.vkDeviceWaitIdle(device);
        bool ok = true;
        std::string sdir = hwRtSupported ? (shaderDir + "/rt") : shaderDir;
        ok &= loadSpvPipeline(sdir + "/gbuffer.comp.spv",          pipeGBuffer);
        ok &= loadSpvPipeline(sdir + "/pathtrace.comp.spv",        pipePathTrace);
        ok &= loadSpvPipeline(sdir + "/pt_denoise.comp.spv",       pipePtDenoise);
        ok &= loadSpvPipeline(sdir + "/volumetric_fog.comp.spv",   pipeVolFog);
        ok &= loadSpvPipeline(sdir + "/auto_exposure.comp.spv",    pipeAutoExp);
        ok &= loadSpvPipeline(sdir + "/postprocess.comp.spv",      pipePost);
        return ok;
    }

    void syncRenderResolution() {
        sl.updateDlssResolution(reconstructMode);
        if (sl.renderW != renderW || sl.renderH != renderH) {
            vk.vkDeviceWaitIdle(device);
            destroyRenderResTargets();
            renderW = sl.renderW;
            renderH = sl.renderH;
            createRenderResTargets();
            vfxPass.updateResources(imgHdrOutput.view, displayW, displayH,
                                    imgHdrInput.view, renderW, renderH,
                                    gDepth.view, gReactiveMask.view);
            updateAllDescriptorSets();
            frameIndex = 0;
        }
    }

    void setDlssMode(DlssMode mode) {
        if (sl.dlssMode == mode) return;
        sl.dlssMode = mode;
        syncRenderResolution();
    }

    void setReconstructMode(ReconstructMode mode) {
        if (reconstructMode == mode) return;
        reconstructMode = mode;
        syncRenderResolution();
        frameIndex = 0;
        std::cout << "[VERO] Reconstruct switched to: " << reconstructModeName(reconstructMode)
                  << (reconstructMode == ReconstructMode::DlssRR && !sl.dlssRRSupported ? " (fallback -> SVGF)" : "")
                  << "\n";
    }

    void setRrPreset(RrPreset preset) {
        if (rrPreset == preset) return;
        rrPreset = preset;
        sl.rrPreset = preset;
        syncRenderResolution();
        frameIndex = 0;
    }

    void setPtSpp(int spp) {
        ptSpp = std::clamp(spp, 1, 8);
        frameIndex = 0;
    }

    void setPtBounces(int b) {
        ptBounces = std::clamp(b, 1, 4);
        frameIndex = 0;
    }

    void setReflexMode(ReflexMode mode) {
        sl.reflexMode = mode;
        sl.applyReflexOptions();
    }

    bool init(uint32_t w, uint32_t h, const std::string& shadersPath
#ifdef _WIN32
              , HINSTANCE hInst = nullptr, HWND hwnd = nullptr
#endif
    ) {
        displayW = renderW = w;
        displayH = renderH = h;
        shaderDir = shadersPath;

        // 1. Initialize NVIDIA Streamline STRICTLY BEFORE vkCreateInstance!
        sl.initPreVulkan();
        if (!vk.loadLibrary(sl.getInterposedVkProcAddr(), sl.getInterposerModule())) {
            // Fallback to direct vulkan-1.dll if interposer failed
            if (!vk.loadLibrary(nullptr, nullptr)) return false;
        }

        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "VERO Engine v0.6.0";
        app.applicationVersion = VK_MAKE_VERSION(4, 4, 0);
        app.pEngineName = "Aether";
        app.engineVersion = VK_MAKE_VERSION(4, 4, 0);
        app.apiVersion = VK_API_VERSION_1_2;

        std::vector<const char*> instExts;
#ifdef _WIN32
        if (hwnd) {
            instExts.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
            instExts.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
        }
#endif
        VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ici.pApplicationInfo = &app;
        ici.enabledExtensionCount = uint32_t(instExts.size());
        ici.ppEnabledExtensionNames = instExts.data();
        if (vk.vkCreateInstance(&ici, nullptr, &instance) != VK_SUCCESS) {
            std::cerr << "[VERO] vkCreateInstance failed\n";
            return false;
        }
        vk.loadInstance(instance);

#ifdef _WIN32
        if (hwnd) {
            VkWin32SurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
            sci.hinstance = hInst;
            sci.hwnd = hwnd;
            if (vk.vkCreateWin32SurfaceKHR(instance, &sci, nullptr, &surface) != VK_SUCCESS) return false;
        }
#endif

        uint32_t devCount = 0;
        vk.vkEnumeratePhysicalDevices(instance, &devCount, nullptr);
        if (devCount == 0) return false;
        std::vector<VkPhysicalDevice> devs(devCount);
        vk.vkEnumeratePhysicalDevices(instance, &devCount, devs.data());

        int bestScore = -1;
        for (auto d : devs) {
            VkPhysicalDeviceProperties props{};
            vk.vkGetPhysicalDeviceProperties(d, &props);
            int score = 10;
            if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score = 1000;
            else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score = 500;
            if (score > bestScore) {
                bestScore = score;
                physDevice = d;
                gpuName = props.deviceName;
                timestampPeriodNs = (props.limits.timestampPeriod > 0.0f) ? props.limits.timestampPeriod : 1.0f;
            }
        }
        std::cout << "[VERO] Selected Vulkan GPU: " << gpuName << "\n";

        uint32_t qfCount = 0;
        vk.vkGetPhysicalDeviceQueueFamilyProperties(physDevice, &qfCount, nullptr);
        std::vector<VkQueueFamilyProperties> qfs(qfCount);
        vk.vkGetPhysicalDeviceQueueFamilyProperties(physDevice, &qfCount, qfs.data());
        bool foundQ = false;
        for (uint32_t i = 0; i < qfCount; ++i) {
            bool ok = (qfs[i].queueFlags & (VK_QUEUE_COMPUTE_BIT | VK_QUEUE_GRAPHICS_BIT)) ==
                      (VK_QUEUE_COMPUTE_BIT | VK_QUEUE_GRAPHICS_BIT);
#ifdef _WIN32
            if (ok && surface) {
                VkBool32 sup = VK_FALSE;
                vk.vkGetPhysicalDeviceSurfaceSupportKHR(physDevice, i, surface, &sup);
                ok = (sup == VK_TRUE);
            }
#endif
            if (ok) { queueFamily = i; foundQ = true; break; }
        }
        if (!foundQ) return false;

        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qci.queueFamilyIndex = queueFamily;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;

        std::vector<const char*> devExts;
#ifdef _WIN32
        if (surface) devExts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
#endif
        // Probe physical device for Hardware RT-Core extensions (VK_KHR_ray_query + VK_KHR_acceleration_structure)
        hwRtSupported = false;
        if (vk.vkEnumerateDeviceExtensionProperties) {
            uint32_t extCount = 0;
            vk.vkEnumerateDeviceExtensionProperties(physDevice, nullptr, &extCount, nullptr);
            std::vector<VkExtensionProperties> availExts(extCount);
            vk.vkEnumerateDeviceExtensionProperties(physDevice, nullptr, &extCount, availExts.data());
            auto hasExt = [&](const char* name) {
                for (const auto& e : availExts) {
                    if (std::strcmp(e.extensionName, name) == 0) return true;
                }
                return false;
            };
            if (hasExt(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
                hasExt(VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
                hasExt(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME)) {
                hwRtSupported = true;
                devExts.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
                devExts.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
                devExts.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
            }
            // Required by NVIDIA NGX / DLSS Ray Reconstruction (nvngx_dlssd.dll -> vkCreateCuModuleNVX)
            const char* ngxExts[3] = {
                "VK_NVX_binary_import",
                "VK_NVX_image_view_handle",
                "VK_KHR_push_descriptor"
            };
            std::string enabledNgx;
            for (const char* ne : ngxExts) {
                if (hasExt(ne)) {
                    devExts.push_back(ne);
                    if (!enabledNgx.empty()) enabledNgx += ", ";
                    enabledNgx += ne;
                }
            }
            if (!enabledNgx.empty()) {
                std::cout << "[VERO] Enabled NGX/DLSS-RR Vulkan extensions: " << enabledNgx << "\n";
            }
        }

        VkPhysicalDeviceDescriptorIndexingFeatures diFeat{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES};
        diFeat.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
        diFeat.descriptorBindingPartiallyBound = VK_TRUE;
        diFeat.runtimeDescriptorArray = VK_TRUE;

        VkPhysicalDeviceBufferDeviceAddressFeatures bdaFeat{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
        bdaFeat.bufferDeviceAddress = VK_TRUE;
        bdaFeat.pNext = &diFeat;
        VkPhysicalDeviceAccelerationStructureFeaturesKHR asFeat{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
        asFeat.accelerationStructure = VK_TRUE;
        asFeat.pNext = &bdaFeat;
        VkPhysicalDeviceRayQueryFeaturesKHR rqFeat{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
        rqFeat.rayQuery = VK_TRUE;
        rqFeat.pNext = &asFeat;

        VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        dci.enabledExtensionCount = uint32_t(devExts.size());
        dci.ppEnabledExtensionNames = devExts.data();
        dci.pNext = hwRtSupported ? static_cast<void*>(&rqFeat) : static_cast<void*>(&diFeat);
        VkResult devRes = vk.vkCreateDevice(physDevice, &dci, nullptr, &device);
        if (devRes != VK_SUCCESS) {
            if (hwRtSupported) {
                std::cerr << "[VERO] HW RT device creation failed (res=" << devRes << ") — retrying with SW Linear BVH fallback.\n";
                hwRtSupported = false;
                devExts.resize(devExts.size() - 3);
                dci.enabledExtensionCount = uint32_t(devExts.size());
                dci.ppEnabledExtensionNames = devExts.data();
                dci.pNext = &diFeat;
                devRes = vk.vkCreateDevice(physDevice, &dci, nullptr, &device);
            }
            if (devRes != VK_SUCCESS) {
                std::cerr << "[VERO] Device creation with descriptor_indexing failed (res=" << devRes << ") — retrying without optional pNext.\n";
                dci.pNext = nullptr;
                devRes = vk.vkCreateDevice(physDevice, &dci, nullptr, &device);
                if (devRes != VK_SUCCESS) {
                    std::cerr << "[VERO] vkCreateDevice failed (res=" << devRes << ").\n";
                    return false;
                }
            }
        }
        std::cout << "[VERO] Ray Tracing Backend: "
                  << (hwRtSupported ? "HARDWARE RT-CORES (VK_KHR_ray_query + BLAS/TLAS)" : "SOFTWARE LINEAR BVH (fallback)")
                  << "\n";
        vk.loadDevice(device);
        vk.vkGetDeviceQueue(device, queueFamily, 0, &queue);

        // 2. Hand Vulkan device to Streamline and query optimal DLSS RR render resolution!
        sl.initPostVulkan(instance, physDevice, device, queueFamily, displayW, displayH, vk.usingStreamlineInterposer);
        reconstructMode = sl.dlssRRSupported ? ReconstructMode::DlssRR : ReconstructMode::Svgf;
        sl.updateDlssResolution(reconstructMode);
        renderW = sl.renderW;
        renderH = sl.renderH;
        std::cout << "[VERO] VERO Engine v0.6.0 Pure Path Tracing | Reconstruct: " << reconstructModeName(reconstructMode)
                  << " | SPP: " << ptSpp << " | Bounces: " << ptBounces << "\n";

        VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cpci.queueFamilyIndex = queueFamily;
        vk.vkCreateCommandPool(device, &cpci, nullptr, &cmdPool);

        VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cbai.commandPool = cmdPool;
        cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cbai.commandBufferCount = 1;
        vk.vkAllocateCommandBuffers(device, &cbai, &cmdBuf);

        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vk.vkCreateFence(device, &fci, nullptr, &renderFence);

#ifdef _WIN32
        if (surface) {
            VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            vk.vkCreateSemaphore(device, &sci, nullptr, &semImageAvail);
            vk.vkCreateSemaphore(device, &sci, nullptr, &semRenderDone);
            if (!createSwapchain()) return false;
        }
#endif

        VkSamplerCreateInfo sampInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampInfo.magFilter = VK_FILTER_LINEAR;
        sampInfo.minFilter = VK_FILTER_LINEAR;
        sampInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vk.vkCreateSampler(device, &sampInfo, nullptr, &hdriSampler);

        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        createBuffer(uboBuf, sizeof(SceneUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hostProps);
        createBuffer(objBuf, sizeof(GpuObject) * MAX_OBJECTS, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps);
        createBuffer(matBuf, sizeof(GpuMaterial) * MAX_MATERIALS, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps);
        createBuffer(lightBuf, sizeof(GpuLight) * MAX_LIGHTS, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps);
        for (int i = 0; i < 2; ++i) {
            createBuffer(probeBuf[i], VkDeviceSize(64), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps);
            std::memset(probeBuf[i].mapped, 0, VkDeviceSize(64));
        }
        createBuffer(screenProbeBuf, VkDeviceSize(64) * MAX_SCREEN_PROBES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps);
        std::memset(screenProbeBuf.mapped, 0, VkDeviceSize(64) * MAX_SCREEN_PROBES);
        createBuffer(bvhBuf, sizeof(GpuBvhNode) * MAX_BVH_NODES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps);
        std::memset(bvhBuf.mapped, 0, sizeof(GpuBvhNode) * MAX_BVH_NODES);
        createBuffer(autoExpBuf, 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps);
        {
            float initAE[4] = {1.0f, 0.18f, 0.0f, 0.0f};
            std::memcpy(autoExpBuf.mapped, initAE, sizeof(initAE));
        }

        createBuffer(decalBuf, sizeof(GpuDecal) * DecalSystem::MAX_DECALS, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps);
        std::memset(decalBuf.mapped, 0, sizeof(GpuDecal) * DecalSystem::MAX_DECALS);

        if (vk.vkCreateQueryPool) {
            VkQueryPoolCreateInfo qpci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qpci.queryType = VK_QUERY_TYPE_TIMESTAMP;
            qpci.queryCount = 16;
            vk.vkCreateQueryPool(device, &qpci, nullptr, &queryPool);
        }

        createDisplayResTargets();
        createRenderResTargets();
        bindlessTex.init(&vk, physDevice, device, queue, cmdBuf);
        vfxPass.init(&vk, physDevice, device, shaderDir);
        vfxPass.updateResources(imgHdrOutput.view, displayW, displayH,
                                imgHdrInput.view, renderW, renderH,
                                gDepth.view, gReactiveMask.view);
        uploadHdriTexture("");
        loadPbrPack();
        scanLutDirectory();
        loadLut3D(0);
        if (hwRtSupported) {
            if (!rtAccel.init(&vk, physDevice, device, queue, cmdPool, 1024u)) {
                std::cerr << "[VERO RT] BLAS/TLAS init failed — falling back to Software Linear BVH.\n";
                hwRtSupported = false;
            }
        }
        {
            VkPhysicalDeviceProperties limProps{};
            vk.vkGetPhysicalDeviceProperties(physDevice, &limProps);
            uint32_t maxS = std::min(limProps.limits.maxPerStageDescriptorSamplers,
                                     limProps.limits.maxPerStageDescriptorSampledImages);
            uint32_t shaderCap = hwRtSupported ? BindlessTextureManager::MAX_TEXTURES : 16u;
            bindlessDescriptorSlots = (maxS > 8u && maxS - 8u < shaderCap) ? (maxS - 8u) : shaderCap;
        }
        createDescriptorsAndPipelines();
#if defined(_WIN32) && defined(AETHER_ENABLE_IMGUI)
        if (hwnd && swapchain) {
            initImGui(hwnd);
        }
#endif
        return reloadShaders();
    }

#ifdef _WIN32
    bool createSwapchain() {
        VkSurfaceCapabilitiesKHR caps{};
        vk.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physDevice, surface, &caps);
        uint32_t fmtCount = 0;
        vk.vkGetPhysicalDeviceSurfaceFormatsKHR(physDevice, surface, &fmtCount, nullptr);
        std::vector<VkSurfaceFormatKHR> fmts(fmtCount);
        vk.vkGetPhysicalDeviceSurfaceFormatsKHR(physDevice, surface, &fmtCount, fmts.data());
        VkSurfaceFormatKHR chosen = fmts[0];
        for (auto& f : fmts) {
            if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) { chosen = f; break; }
        }
        swapFormat = chosen.format;
        swapExtent = (caps.currentExtent.width != 0xFFFFFFFF) ? caps.currentExtent : VkExtent2D{displayW, displayH};
        if (swapExtent.width == 0 || swapExtent.height == 0) swapExtent = {displayW, displayH};

        uint32_t pmCount = 0;
        vk.vkGetPhysicalDeviceSurfacePresentModesKHR(physDevice, surface, &pmCount, nullptr);
        std::vector<VkPresentModeKHR> pms(pmCount);
        vk.vkGetPhysicalDeviceSurfacePresentModesKHR(physDevice, surface, &pmCount, pms.data());
        VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
        for (auto pm : pms) {
            if (pm == VK_PRESENT_MODE_MAILBOX_KHR) { presentMode = pm; break; }
            if (pm == VK_PRESENT_MODE_IMMEDIATE_KHR) presentMode = pm;
        }

        uint32_t imgCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount) imgCount = caps.maxImageCount;

        VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        sci.surface = surface;
        sci.minImageCount = imgCount;
        sci.imageFormat = chosen.format;
        sci.imageColorSpace = chosen.colorSpace;
        sci.imageExtent = swapExtent;
        sci.imageArrayLayers = 1;
        sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        sci.preTransform = caps.currentTransform;
        sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        sci.presentMode = presentMode;
        sci.clipped = VK_TRUE;
        if (vk.vkCreateSwapchainKHR(device, &sci, nullptr, &swapchain) != VK_SUCCESS) return false;

        uint32_t scCount = 0;
        vk.vkGetSwapchainImagesKHR(device, swapchain, &scCount, nullptr);
        swapImages.resize(scCount);
        vk.vkGetSwapchainImagesKHR(device, swapchain, &scCount, swapImages.data());
        if (!imguiRenderPass) {
            createImGuiRenderPass();
        }
        createSwapchainViewsAndFramebuffers();
        return true;
    }

    void createImGuiRenderPass() {
        VkAttachmentDescription colorAtt{};
        colorAtt.format = swapFormat;
        colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; // Preserves postprocess.comp output!
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAtt.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAtt.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rpci.attachmentCount = 1;
        rpci.pAttachments = &colorAtt;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &subpass;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        vk.vkCreateRenderPass(device, &rpci, nullptr, &imguiRenderPass);
    }

    void destroySwapchainViewsAndFramebuffers() {
        for (auto fb : swapFramebuffers) {
            if (fb) vk.vkDestroyFramebuffer(device, fb, nullptr);
        }
        swapFramebuffers.clear();
        for (auto iv : swapImageViews) {
            if (iv) vk.vkDestroyImageView(device, iv, nullptr);
        }
        swapImageViews.clear();
    }

    void createSwapchainViewsAndFramebuffers() {
        destroySwapchainViewsAndFramebuffers();
        swapImageViews.resize(swapImages.size(), VK_NULL_HANDLE);
        swapFramebuffers.resize(swapImages.size(), VK_NULL_HANDLE);
        for (size_t i = 0; i < swapImages.size(); ++i) {
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = swapImages[i];
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = swapFormat;
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vk.vkCreateImageView(device, &vi, nullptr, &swapImageViews[i]);

            VkFramebufferCreateInfo fbi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fbi.renderPass = imguiRenderPass;
            fbi.attachmentCount = 1;
            fbi.pAttachments = &swapImageViews[i];
            fbi.width = swapExtent.width;
            fbi.height = swapExtent.height;
            fbi.layers = 1;
            vk.vkCreateFramebuffer(device, &fbi, nullptr, &swapFramebuffers[i]);
        }
    }

#ifdef AETHER_ENABLE_IMGUI
    bool initImGui(HWND hwnd) {
        if (imguiInitialized || !imguiRenderPass) return imguiInitialized;

        VkDescriptorPoolSize poolSizes[] = {
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16}
        };
        VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        dpci.maxSets = 16;
        dpci.poolSizeCount = 1;
        dpci.pPoolSizes = poolSizes;
        if (vk.vkCreateDescriptorPool(device, &dpci, nullptr, &imguiDescPool) != VK_SUCCESS) return false;

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 6.0f;
        style.FrameRounding = 4.0f;
        style.GrabRounding = 4.0f;
        style.WindowBorderSize = 1.0f;
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.07f, 0.08f, 0.11f, 0.92f);

        ImGui_ImplWin32_Init(hwnd);
        ImGui_ImplVulkan_LoadFunctions([](const char* fnName, void* userData) -> PFN_vkVoidFunction {
            auto* r = static_cast<VulkanRenderer*>(userData);
            return r->vk.resolveFunction(r->instance, r->device, fnName);
        }, this);

        ImGui_ImplVulkan_InitInfo initInfo{};
        initInfo.Instance = instance;
        initInfo.PhysicalDevice = physDevice;
        initInfo.Device = device;
        initInfo.QueueFamily = queueFamily;
        initInfo.Queue = queue;
        initInfo.DescriptorPool = imguiDescPool;
        initInfo.RenderPass = imguiRenderPass;
        initInfo.MinImageCount = std::max(2u, uint32_t(swapImages.size()));
        initInfo.ImageCount = std::max(2u, uint32_t(swapImages.size()));
        initInfo.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        if (!ImGui_ImplVulkan_Init(&initInfo)) return false;

        imguiInitialized = true;
        refreshViewportTexture();
        std::cout << "[VERO UI] Native Dear ImGui (Win32 + Vulkan) initialized (VERO Studio Docking + Viewport Texture).\n";
        return true;
    }

    void clearViewportTexture() {
        if (viewportTexDesc && imguiInitialized) {
            ImGui_ImplVulkan_RemoveTexture(viewportTexDesc);
            viewportTexDesc = VK_NULL_HANDLE;
        }
    }

    void refreshViewportTexture() {
        clearViewportTexture();
        if (imguiInitialized && hdriSampler && imgFinal.view) {
            viewportTexDesc = ImGui_ImplVulkan_AddTexture(hdriSampler, imgFinal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    }

    ImTextureID getViewportTextureId() const {
        return reinterpret_cast<ImTextureID>(viewportTexDesc);
    }

    uint32_t pendingViewportW = 0;
    uint32_t pendingViewportH = 0;

    // Queue viewport resize to be applied at the start of the frame BEFORE ImGui fetches viewportTexture
    void requestViewportResize(uint32_t newW, uint32_t newH) {
        newW = std::max(64u, newW);
        newH = std::max(64u, newH);
        if (newW != displayW || newH != displayH) {
            pendingViewportW = newW;
            pendingViewportH = newH;
        }
    }

    void applyPendingViewportResize() {
        if (pendingViewportW >= 64 && pendingViewportH >= 64) {
            uint32_t w = pendingViewportW, h = pendingViewportH;
            pendingViewportW = 0;
            pendingViewportH = 0;
            resizeViewport(w, h);
        }
    }

    // Debounced viewport resize: updates display/render targets and slDLSSDGetOptimalSettings safely
    void resizeViewport(uint32_t newW, uint32_t newH) {
        newW = std::max(64u, newW);
        newH = std::max(64u, newH);
        if (newW == displayW && newH == displayH) return;
        vk.vkDeviceWaitIdle(device);
        displayW = newW;
        displayH = newH;
        sl.displayW = displayW;
        sl.displayH = displayH;
        sl.updateDlssResolution(reconstructMode);
        renderW = std::max(64u, sl.renderW);
        renderH = std::max(64u, sl.renderH);
        destroyDisplayResTargets();
        destroyRenderResTargets();
        createRenderResTargets();
        createDisplayResTargets();
        vfxPass.updateResources(imgHdrOutput.view, displayW, displayH,
                                imgHdrInput.view, renderW, renderH,
                                gDepth.view, gReactiveMask.view);
        updateAllDescriptorSets();
        frameIndex = 0;
    }

    void shutdownImGui() {
        if (!imguiInitialized) return;
        vk.vkDeviceWaitIdle(device);
        clearViewportTexture();
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        if (imguiDescPool) { vk.vkDestroyDescriptorPool(device, imguiDescPool, nullptr); imguiDescPool = VK_NULL_HANDLE; }
        imguiInitialized = false;
    }
#endif

    void destroyDisplayResTargets() {
#ifdef AETHER_ENABLE_IMGUI
        clearViewportTexture();
#endif
        destroyImage(imgHdrOutput);
        destroyImage(imgHud);
        destroyImage(imgFinal);
        destroyBuffer(readbackBuf);
        destroyBuffer(hudStagingBuf);
    }

    bool resizeDisplay(uint32_t newW, uint32_t newH, Ps1Hud* hud) {
        if (newW < 64 || newH < 64 || !surface) return false;
        vk.vkDeviceWaitIdle(device);

        destroySwapchainViewsAndFramebuffers();
        if (swapchain) {
            vk.vkDestroySwapchainKHR(device, swapchain, nullptr);
            swapchain = VK_NULL_HANDLE;
        }
        destroyDisplayResTargets();
        destroyRenderResTargets();

        displayW = newW;
        displayH = newH;
        sl.displayW = newW;
        sl.displayH = newH;

        if (!createSwapchain()) {
            std::cerr << "[VERO] Failed to recreate swapchain for " << newW << "x" << newH << "\n";
            return false;
        }
        // Sync actual swapchain extent
        displayW = swapExtent.width;
        displayH = swapExtent.height;
        sl.displayW = displayW;
        sl.displayH = displayH;

        // Re-query slDLSSDGetOptimalSettings for the new output resolution!
        sl.updateDlssResolution(reconstructMode);
        renderW = sl.renderW;
        renderH = sl.renderH;

        createDisplayResTargets();
        createRenderResTargets();
        vfxPass.updateResources(imgHdrOutput.view, displayW, displayH,
                                imgHdrInput.view, renderW, renderH,
                                gDepth.view, gReactiveMask.view);
        updateAllDescriptorSets();
        if (hud) {
            hud->init(displayW, displayH, "fonts");
        }
        frameIndex = 0;
        swapchainNeedsRecreate = false;
        std::cout << "[VERO] Resized display to " << displayW << "x" << displayH
                  << " (render " << renderW << "x" << renderH << ")\n";
        return true;
    }
#endif

    void createRenderResTargets() {
        createStorageImage(gAlbedoMetal,   renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(gNormalRough,   renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(gWorldPosDepth, renderW, renderH, VK_FORMAT_R32G32B32A32_SFLOAT);
        createStorageImage(gEmissiveCoat,  renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(imgDirectIrrad, renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(imgGI,          renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(imgRawRefl,     renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(gDepth,         renderW, renderH, VK_FORMAT_R32_SFLOAT);
        createStorageImage(gMotionVec,     renderW, renderH, VK_FORMAT_R16G16_SFLOAT);
        createStorageImage(gReactiveMask,  renderW, renderH, VK_FORMAT_R8_UNORM);
        createStorageImage(imgGtaoBent,    renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(imgHistRefl[0], renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(imgHistRefl[1], renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(imgHdrInput,    renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        createStorageImage(imgVolFog,      std::max(1u, renderW / 2), std::max(1u, renderH / 2), VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(gRrAlbedo,      renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(gRrSpecAlbedo,  renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(gRrNormals,     renderW, renderH, VK_FORMAT_R16G16B16A16_SFLOAT);
        createStorageImage(gRrRoughness,   renderW, renderH, VK_FORMAT_R16_SFLOAT);
        createStorageImage(gSpecHitDist,   renderW, renderH, VK_FORMAT_R16_SFLOAT);
    }

    void destroyRenderResTargets() {
        destroyImage(gAlbedoMetal);
        destroyImage(gNormalRough);
        destroyImage(gWorldPosDepth);
        destroyImage(gEmissiveCoat);
        destroyImage(imgDirectIrrad);
        destroyImage(imgGI);
        destroyImage(imgRawRefl);
        destroyImage(gDepth);
        destroyImage(gMotionVec);
        destroyImage(gReactiveMask);
        destroyImage(imgGtaoBent);
        destroyImage(imgHistRefl[0]);
        destroyImage(imgHistRefl[1]);
        destroyImage(imgHdrInput);
        destroyImage(imgVolFog);
        destroyImage(gRrAlbedo);
        destroyImage(gRrSpecAlbedo);
        destroyImage(gRrNormals);
        destroyImage(gRrRoughness);
        destroyImage(gSpecHitDist);
    }

    void createDisplayResTargets() {
        createStorageImage(imgHdrOutput, displayW, displayH, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        createStorageImage(imgHud,       displayW, displayH, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        createStorageImage(imgFinal,     displayW, displayH, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);

        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        createBuffer(readbackBuf,   VkDeviceSize(displayW) * displayH * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, hostProps);
        createBuffer(hudStagingBuf, VkDeviceSize(displayW) * displayH * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, hostProps);
        std::memset(hudStagingBuf.mapped, 0, VkDeviceSize(displayW) * displayH * 4);
#ifdef AETHER_ENABLE_IMGUI
        refreshViewportTexture();
#endif
    }

    void createDescriptorsAndPipelines() {
        // Bindings 0..33 (+ 34=TLAS, 35=RtNormalBuffer when hwRtSupported) + 36=AutoExp + 37=Lut3D
        std::vector<VkDescriptorSetLayoutBinding> bindings(34);
        bindings[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[2] = {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[3] = {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        for (uint32_t i = 4; i <= 15; ++i) {
            bindings[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        }
        bindings[16] = {16, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[17] = {17, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[18] = {18, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[19] = {19, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[20] = {20, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[21] = {21, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[22] = {22, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[23] = {23, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[24] = {24, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[25] = {25, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[26] = {26, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[27] = {27, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[28] = {28, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        for (uint32_t i = 29; i <= 33; ++i) {
            bindings[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        }
        if (hwRtSupported) {
            bindings.push_back({34, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
            bindings.push_back({35, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        }
        bindings.push_back({36, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        bindings.push_back({37, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        bindings.push_back({38, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, bindlessDescriptorSlots, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        bindings.push_back({39, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        bindings.push_back({40, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        if (hwRtSupported) {
            bindings.push_back({41, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        }

        VkDescriptorSetLayoutCreateInfo dlci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dlci.bindingCount = uint32_t(bindings.size());
        dlci.pBindings = bindings.data();
        vk.vkCreateDescriptorSetLayout(device, &dlci, nullptr, &descLayout);

        VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &descLayout;
        vk.vkCreatePipelineLayout(device, &plci, nullptr, &pipeLayout);

        std::vector<VkDescriptorPoolSize> sizes = {
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4},
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 64},
            {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 80},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16 + 2 * BindlessTextureManager::MAX_TEXTURES}
        };
        if (hwRtSupported) {
            sizes.push_back({VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 4});
        }
        VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpci.maxSets = 2;
        dpci.poolSizeCount = uint32_t(sizes.size());
        dpci.pPoolSizes = sizes.data();
        vk.vkCreateDescriptorPool(device, &dpci, nullptr, &descPool);

        VkDescriptorSetLayout layouts[2] = {descLayout, descLayout};
        VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dsai.descriptorPool = descPool;
        dsai.descriptorSetCount = 2;
        dsai.pSetLayouts = layouts;
        vk.vkAllocateDescriptorSets(device, &dsai, descSets);

        updateAllDescriptorSets();
    }

    void updateAllDescriptorSets() {
        for (int p = 0; p < 2; ++p) {
            int inIdx = p;
            int outIdx = 1 - p;

            VkDescriptorBufferInfo bInfos[8] = {
                {uboBuf.buffer, 0, sizeof(SceneUBO)},
                {objBuf.buffer, 0, objBuf.size},
                {matBuf.buffer, 0, matBuf.size},
                {lightBuf.buffer, 0, lightBuf.size},
                {probeBuf[inIdx].buffer, 0, probeBuf[inIdx].size},
                {probeBuf[outIdx].buffer, 0, probeBuf[outIdx].size},
                {screenProbeBuf.buffer, 0, screenProbeBuf.size},
                {bvhBuf.buffer, 0, bvhBuf.size}
            };

            VkImageView imgViews[22] = {
                gAlbedoMetal.view, gNormalRough.view, gWorldPosDepth.view, gEmissiveCoat.view, // 4..7
                imgDirectIrrad.view, imgGI.view, imgRawRefl.view,                              // 8..10
                gDepth.view, gMotionVec.view, gReactiveMask.view, imgGtaoBent.view,            // 11..14
                imgFinal.view,                                                                 // 15
                imgHistRefl[inIdx].view, imgHistRefl[outIdx].view,                             // 17..18
                imgHdrInput.view, imgHdrOutput.view, imgHud.view,                              // 21..23
                gRrAlbedo.view, gRrSpecAlbedo.view, gRrNormals.view, gRrRoughness.view, gSpecHitDist.view // 29..33
            };
            uint32_t imgBindings[22] = {4,5,6,7, 8,9,10, 11,12,13,14, 15, 17,18, 21,22,23, 29,30,31,32,33};
            VkDescriptorImageInfo iInfos[22]{};
            for (int i = 0; i < 22; ++i) iInfos[i] = {VK_NULL_HANDLE, imgViews[i], VK_IMAGE_LAYOUT_GENERAL};
            VkDescriptorImageInfo hdriInfo{hdriSampler, imgHdri.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo pbrInfos[3] = {
                {pbrSampler, imgPbrAlbedo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                {pbrSampler, imgPbrNormal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                {pbrSampler, imgPbrRough.view,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}
            };

            std::vector<VkWriteDescriptorSet> writes(hwRtSupported ? 42 : 39);
            uint32_t wi = 0;
            uint32_t bufBindings[8] = {0, 1, 2, 3, 19, 20, 24, 28};
            for (int i = 0; i < 8; ++i) {
                writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[wi].dstSet = descSets[p];
                writes[wi].dstBinding = bufBindings[i];
                writes[wi].descriptorCount = 1;
                writes[wi].descriptorType = (i == 0) ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[wi].pBufferInfo = &bInfos[i];
                wi++;
            }
            for (int i = 0; i < 22; ++i) {
                writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[wi].dstSet = descSets[p];
                writes[wi].dstBinding = imgBindings[i];
                writes[wi].descriptorCount = 1;
                writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                writes[wi].pImageInfo = &iInfos[i];
                wi++;
            }
            writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[wi].dstSet = descSets[p];
            writes[wi].dstBinding = 16;
            writes[wi].descriptorCount = 1;
            writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[wi].pImageInfo = &hdriInfo;
            wi++;

            for (int k = 0; k < 3; ++k) {
                writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[wi].dstSet = descSets[p];
                writes[wi].dstBinding = 25 + uint32_t(k);
                writes[wi].descriptorCount = 1;
                writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                writes[wi].pImageInfo = &pbrInfos[k];
                wi++;
            }
            VkWriteDescriptorSetAccelerationStructureKHR asWrite{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
            asWrite.accelerationStructureCount = 1;
            asWrite.pAccelerationStructures = &rtAccel.tlas;
            VkDescriptorBufferInfo rtNormInfo{rtAccel.normalBuf.buffer, 0, rtAccel.normalBuf.size};
            if (hwRtSupported && rtAccel.tlas != VK_NULL_HANDLE) {
                writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[wi].dstSet = descSets[p];
                writes[wi].dstBinding = 34;
                writes[wi].descriptorCount = 1;
                writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
                writes[wi].pNext = &asWrite;
                wi++;

                writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[wi].dstSet = descSets[p];
                writes[wi].dstBinding = 35;
                writes[wi].descriptorCount = 1;
                writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[wi].pBufferInfo = &rtNormInfo;
                wi++;
            }
            VkDescriptorBufferInfo aeInfo{autoExpBuf.buffer, 0, autoExpBuf.size};
            writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[wi].dstSet = descSets[p];
            writes[wi].dstBinding = 36;
            writes[wi].descriptorCount = 1;
            writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[wi].pBufferInfo = &aeInfo;
            wi++;

            VkDescriptorImageInfo lutInfo{lutSampler, imgLut3D.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[wi].dstSet = descSets[p];
            writes[wi].dstBinding = 37;
            writes[wi].descriptorCount = 1;
            writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[wi].pImageInfo = &lutInfo;
            wi++;

            std::vector<VkDescriptorImageInfo> bindlessInfos;
            bindlessTex.fillDescriptorImageInfos(bindlessInfos);
            writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[wi].dstSet = descSets[p];
            writes[wi].dstBinding = 38;
            if (bindlessInfos.size() > bindlessDescriptorSlots) bindlessInfos.resize(bindlessDescriptorSlots);
            writes[wi].descriptorCount = uint32_t(bindlessInfos.size());
            writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[wi].pImageInfo = bindlessInfos.data();
            wi++;

            VkDescriptorBufferInfo decalInfo{decalBuf.buffer, 0, decalBuf.size};
            writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[wi].dstSet = descSets[p];
            writes[wi].dstBinding = 39;
            writes[wi].descriptorCount = 1;
            writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[wi].pBufferInfo = &decalInfo;
            wi++;

            VkDescriptorImageInfo volFogInfo{VK_NULL_HANDLE, imgVolFog.view, VK_IMAGE_LAYOUT_GENERAL};
            writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[wi].dstSet = descSets[p];
            writes[wi].dstBinding = 40;
            writes[wi].descriptorCount = 1;
            writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            writes[wi].pImageInfo = &volFogInfo;
            wi++;

            VkDescriptorBufferInfo rtAttrInfo{rtAccel.meshAttrBuf.buffer, 0, rtAccel.meshAttrBuf.size};
            if (hwRtSupported && rtAccel.meshAttrBuf.buffer != VK_NULL_HANDLE) {
                writes[wi].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[wi].dstSet = descSets[p];
                writes[wi].dstBinding = 41;
                writes[wi].descriptorCount = 1;
                writes[wi].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[wi].pBufferInfo = &rtAttrInfo;
                wi++;
            }

            vk.vkUpdateDescriptorSets(device, wi, writes.data(), 0, nullptr);
        }
    }

    void syncSceneToGpu(Scene& scene, float elapsedTime, CameraDef& outCam, float& outJitterX, float& outJitterY, bool& outReset,
                        Mat4& outCurrVP, Mat4& outPrevVP) {
        std::vector<GpuObject> objs;
        std::vector<GpuMaterial> mats;
        std::vector<GpuLight> lts;
        bool needUpload = false;
        bool needHdri = false;
        std::string hdriToLoad;
        outReset = false;
        {
            std::lock_guard<std::mutex> lock(scene.mtx);
            needUpload = scene.dirty;
            if (scene.hdriDirty || scene.env.hdriPath != loadedHdriPath) {
                needHdri = true;
                hdriToLoad = scene.env.hdriPath;
                scene.hdriDirty = false;
                scene.resetHistory = true;
            }
            if (scene.resetHistory) {
                frameIndex = 0;
                outReset = true;
                scene.resetHistory = false;
            }
            scene.dirty = false;
        }
        if (needHdri) {
            if (scene.env.sky.skyMode != "procedural" || std::filesystem::exists(hdriToLoad)) {
                uploadHdriTexture(hdriToLoad);
            }
        }
        if (needUpload || frameIndex == 0) {
            // Load any bindless material textures & cgltf meshes referenced by the scene
            bool bindlessChanged = false;
            int grassMatId = 0;
            {
                std::lock_guard<std::mutex> lock(scene.mtx);
                for (size_t mi = 0; mi < scene.materials.size(); ++mi) {
                    auto& m = scene.materials[mi];
                    if (m.name == "grass_blade") grassMatId = int(mi);
                    if (!m.albedoTex.empty() && m.albedoTexIdx < 0) {
                        m.albedoTexIdx = bindlessTex.loadOrGetTexture(m.albedoTex, true);
                        bindlessChanged = true;
                    }
                    if (!m.normalTex.empty() && m.normalTexIdx < 0) {
                        m.normalTexIdx = bindlessTex.loadOrGetTexture(m.normalTex, false);
                        bindlessChanged = true;
                    }
                    if (!m.roughTex.empty() && m.roughTexIdx < 0) {
                        m.roughTexIdx = bindlessTex.loadOrGetTexture(m.roughTex, false);
                        bindlessChanged = true;
                    }
                }
                if (hwRtSupported) {
                    for (auto& o : scene.objects) {
                        if (o.type == "mesh" && !o.meshPath.empty()) {
                            int slot = rtAccel.addCustomMeshBlas(o.meshPath);
                            if (slot >= 0) {
                                o.param = float(slot);
                                o.animAmp = float(rtAccel.customMeshes[slot].triOffset);
                            }
                        }
                    }
                }
            }
            if (bindlessChanged) updateAllDescriptorSets();

            scene.packGpuBuffers(objs, mats, lts);
            if (objs.size() > MAX_OBJECTS) objs.resize(MAX_OBJECTS);

            // Generate surface-snapped scatter instances (grass clusters) & pack OBB decals
            {
                std::lock_guard<std::mutex> lock(scene.mtx);
                scatterSystem.generateFromBlocks(scene.scatterBlocks, objs, grassMatId);
                std::vector<GpuDecal> gpuDecals;
                DecalSystem::packGpuDecals(scene.decals, gpuDecals, decalSystem.enabled ? decalSystem.globalOpacity : 0.0f);
                lastDecalCount = uint32_t(gpuDecals.size());
                if (!gpuDecals.empty()) {
                    std::memcpy(decalBuf.mapped, gpuDecals.data(), gpuDecals.size() * sizeof(GpuDecal));
                }
            }

            std::vector<GpuBvhNode> bvhNodes;
            Scene::buildLinearBvh(objs, bvhNodes);
            size_t oc = objs.size();
            size_t mc = std::min(mats.size(), MAX_MATERIALS);
            size_t lc = std::min(lts.size(), MAX_LIGHTS);
            size_t bc = std::min(bvhNodes.size(), MAX_BVH_NODES);
            if (oc > 0) std::memcpy(objBuf.mapped, objs.data(), oc * sizeof(GpuObject));
            if (mc > 0) std::memcpy(matBuf.mapped, mats.data(), mc * sizeof(GpuMaterial));
            if (lc > 0) std::memcpy(lightBuf.mapped, lts.data(), lc * sizeof(GpuLight));
            if (bc > 0) std::memcpy(bvhBuf.mapped, bvhNodes.data(), bc * sizeof(GpuBvhNode));
            cachedGpuObjs = objs;
            cachedGpuMats = mats;
            // BUG-014 fix: TLAS is built once per frame inside renderFrame() cmdBuf (no extra vkQueueWaitIdle here)
            lastObjCount = uint32_t(oc);
            lastLightCount = uint32_t(lc);
        }

        EnvironmentDef env;
        {
            std::lock_guard<std::mutex> lock(scene.mtx);
            outCam = scene.camera;
            env = scene.env;
        }

        Vec3 right, up, forward;
        outCam.getBasis(right, up, forward);
        float tanHalfFov = std::tan(outCam.fovDeg * 0.5f * 3.14159265f / 180.0f);
        float aspect = float(displayW) / float(displayH);

        bool useDlssRR = (reconstructMode == ReconstructMode::DlssRR && sl.isDlssRRActive() && env.debugMode == 0);
        bool useSvgf   = (!useDlssRR && reconstructMode != ReconstructMode::Off && env.debugMode == 0);
        bool useHdrOut = (useDlssRR || useSvgf);

        // Halton(2,3) subpixel jitter in [-0.5, 0.5] px when DLSS RR is active AND enableJitter is ON
        if (useDlssRR && enableJitter) {
            uint32_t jIdx = (frameIndex % 16u) + 1u;
            outJitterX = halton(jIdx, 2u) - 0.5f;
            outJitterY = halton(jIdx, 3u) - 0.5f;
        } else {
            outJitterX = 0.0f;
            outJitterY = 0.0f;
        }

        outCurrVP = Mat4::lookAtPerspective(outCam.position, right, up, forward, tanHalfFov, aspect);
        outPrevVP = (frameIndex == 0) ? outCurrVP : prevViewProj;

        SceneUBO ubo{};
        ubo.camPos_fov = Vec4(outCam.position, tanHalfFov);
        ubo.camRight_aspect = Vec4(right, aspect);
        ubo.camUp_time = Vec4(up, elapsedTime);
        ubo.camForward_frame = Vec4(forward, float(frameIndex));
        ubo.prevViewProj = outPrevVP;
        ubo.currViewProj = outCurrVP;
        ubo.sunDir_intensity = Vec4(normalize(env.sunDir), env.sunIntensity);
        ubo.sunColor_fogDensity = Vec4(env.sunColor, env.fogDensity);
        ubo.skyTop_giStrength = Vec4(Vec3(env.hdriYaw, outJitterX, outJitterY), env.giStrength);
        // bit 0: read imgHdrOutput (DLSS RR or SVGF), bit 1: LODs ON, bit 2: Pure PT active
        float modeFlags = float((useHdrOut ? 1 : 0) + (lodEnabled ? 2 : 0) + 4);
        ubo.skyHorizon_reflStr = Vec4(Vec3(float(displayW), float(displayH), modeFlags), env.reflStrength);
        ubo.renderParams = Vec4(float(renderW), float(renderH), float(lastObjCount), float(lastLightCount));
        ubo.flags = Vec4(float(env.debugMode), float(ptSpp), env.aoStrength, env.exposure);
        ubo.postParams = Vec4(env.bloomStrength, float(ptBounces), env.hdriExposure, env.temporalAlpha);
        ubo.colorParams = Vec4(float(int(colorGrading.toneMapMode)), colorGrading.manualEV,
                               colorGrading.autoExposure ? 1.0f : 0.0f, colorGrading.lutIntensity);
        ubo.autoExpParams = Vec4(colorGrading.adaptSpeedUp, colorGrading.adaptSpeedDown,
                                 colorGrading.minEV, colorGrading.maxEV);
        ubo.waterParams = Vec4(waterSettings.waveAmp, waterSettings.waveSpeed,
                               waterSettings.absorptionScale, waterSettings.causticStrength);
        ubo.extraParams = Vec4(lastDeltaTime, colorGrading.targetLuminance, float(activeLutSize), 0.0f);
        ubo.fogParams = Vec4(vfxSettings.fogEnabled ? vfxSettings.fogDensity : 0.0f,
                             vfxSettings.fogAnisotropy, float(vfxSettings.fogSteps),
                             vfxSettings.fogEnabled ? vfxSettings.fogIntensity : 0.0f);
        ubo.decalGrassParams = Vec4(decalSystem.enabled ? float(lastDecalCount) : 0.0f,
                                    decalSystem.enabled ? decalSystem.globalOpacity : 0.0f,
                                    scatterSystem.windStrength,
                                    scatterSystem.enabled ? 1.0f : 0.0f);
        if (env.physCam.enabled) {
            ubo.colorParams.y = env.physCam.computeExposureCompensation();
            ubo.colorParams.z = 0.0f; // Manual physical EV100 overrides auto-exposure
        }
        ubo.skyGround_turbidity = Vec4(env.sky.groundAlbedo, env.sky.turbidity);
        ubo.skyExtra = Vec4(env.sky.skyMode == "hdri" ? 1.0f : 0.0f,
                            float(env.postToggles.packBitmask()),
                            env.postToggles.vignetteStrength,
                            env.postToggles.filmGrainStrength);
        std::memcpy(uboBuf.mapped, &ubo, sizeof(SceneUBO));

        prevViewProj = outCurrVP;
    }

    bool renderFrame(Scene& scene, Ps1Hud* hud, float elapsedTime, bool captureReadback = false,
                     bool drawImGui = false, float dt = 0.016f) {
        lastDeltaTime = dt;
        vk.vkWaitForFences(device, 1, &renderFence, VK_TRUE, UINT64_MAX);
        if (queryPool && queryPoolHasData && vk.vkGetQueryPoolResults) {
            constexpr uint32_t USED_TIMESTAMPS = 9; // slots 0..8 actually written in renderFrame()
            uint64_t ts[USED_TIMESTAMPS] = {};
            if (vk.vkGetQueryPoolResults(device, queryPool, 0, USED_TIMESTAMPS, sizeof(ts), ts, sizeof(uint64_t),
                                         VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
                double toMs = double(timestampPeriodNs) * 1e-6;
                auto dtMs = [&](int a, int b) {
                    return (ts[b] >= ts[a]) ? float(double(ts[b] - ts[a]) * toMs) : 0.0f;
                };
                gpuTimings.grassTlasMs = dtMs(0, 1);
                gpuTimings.fluidMs     = 0.0f; // Fluid GPU pass not dispatched in this pipeline
                gpuTimings.gbufferMs   = dtMs(2, 3);
                gpuTimings.pathtraceMs = dtMs(3, 4);
                gpuTimings.volFogMs    = dtMs(4, 5);
                gpuTimings.reconMs     = dtMs(5, 6);
                gpuTimings.vfxMs       = dtMs(6, 7);
                gpuTimings.postMs      = dtMs(7, 8);
                gpuTimings.totalGpuMs  = dtMs(0, 8);
            }
        }
        // BUG-001 fix: do NOT reset renderFence here; reset strictly after successful vkAcquireNextImageKHR right before submit!
        vfxPass.updateParticles(elapsedTime, vfxSettings);

        CameraDef cam{};
        float jx = 0.0f, jy = 0.0f;
        bool resetHist = false;
        Mat4 currVP{}, prevVPForSl{};
        syncSceneToGpu(scene, elapsedTime, cam, jx, jy, resetHist, currVP, prevVPForSl);

        bool uploadHud = false;
        if (hud && hud->dirty && hud->width == displayW && hud->height == displayH) {
            std::memcpy(hudStagingBuf.mapped, hud->rgba.data(), hud->rgba.size());
            hud->dirty = false;
            uploadHud = true;
        }

#ifdef _WIN32
        uint32_t imgIdx = 0;
        if (swapchain) {
            VkResult acq = vk.vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, semImageAvail, VK_NULL_HANDLE, &imgIdx);
            if (acq == VK_ERROR_OUT_OF_DATE_KHR) { swapchainNeedsRecreate = true; return false; }
            if (acq == VK_SUBOPTIMAL_KHR) { swapchainNeedsRecreate = true; }
            if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) return false;
        }
#endif

        vk.vkResetCommandBuffer(cmdBuf, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk.vkBeginCommandBuffer(cmdBuf, &bi);

        // Upload PS1 HUD texture if updated
        if (uploadHud) {
            transitionImage(cmdBuf, imgHud.image, imgHud.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            0, VK_ACCESS_TRANSFER_WRITE_BIT,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkBufferImageCopy reg{};
            reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            reg.imageExtent = {displayW, displayH, 1};
            vk.vkCmdCopyBufferToImage(cmdBuf, hudStagingBuf.buffer, imgHud.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
            transitionImage(cmdBuf, imgHud.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
            imgHud.layout = VK_IMAGE_LAYOUT_GENERAL;
        }

        auto ensureGeneral = [&](GpuImage& img) {
            if (img.layout != VK_IMAGE_LAYOUT_GENERAL) {
                transitionImage(cmdBuf, img.image, img.layout, VK_IMAGE_LAYOUT_GENERAL,
                                0, VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
                                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                img.layout = VK_IMAGE_LAYOUT_GENERAL;
            }
        };
        ensureGeneral(gAlbedoMetal);   ensureGeneral(gNormalRough);
        ensureGeneral(gWorldPosDepth); ensureGeneral(gEmissiveCoat);
        ensureGeneral(imgDirectIrrad); ensureGeneral(imgGI);
        ensureGeneral(imgRawRefl);     ensureGeneral(gDepth);
        ensureGeneral(gMotionVec);     ensureGeneral(gReactiveMask);
        ensureGeneral(imgGtaoBent);    ensureGeneral(imgHistRefl[0]);
        ensureGeneral(imgHistRefl[1]); ensureGeneral(imgHdrInput);
        ensureGeneral(imgHdrOutput);   ensureGeneral(imgHud);
        ensureGeneral(imgFinal);
        ensureGeneral(gRrAlbedo);      ensureGeneral(gRrSpecAlbedo);
        ensureGeneral(gRrNormals);     ensureGeneral(gRrRoughness);
        ensureGeneral(gSpecHitDist);
        ensureGeneral(imgVolFog);

        auto computeBarrier = [&]() {
            VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            vk.vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                    0, 1, &mb, 0, nullptr, 0, nullptr);
        };

        uint32_t rgx = (renderW + 7) / 8;
        uint32_t rgy = (renderH + 7) / 8;
        uint32_t dgx = (displayW + 7) / 8;
        uint32_t dgy = (displayH + 7) / 8;

        auto writeTs = [&](uint32_t slot) {
            if (queryPool && vk.vkCmdWriteTimestamp) {
                vk.vkCmdWriteTimestamp(cmdBuf, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queryPool, slot);
            }
        };
        if (queryPool && vk.vkCmdResetQueryPool) {
            vk.vkCmdResetQueryPool(cmdBuf, queryPool, 0, 9);
            queryPoolHasData = true;
        }
        writeTs(0);

        // Cheap Wind Refit (4 shared opaque grass BLASes) + camera-culled TLAS rebuild (mask 0x04)
        if (hwRtSupported && !cachedGpuObjs.empty()) {
            if (scatterSystem.enabled) {
                rtAccel.refitGrassBlases(cmdBuf, elapsedTime, scatterSystem.windStrength, scatterSystem.windSpeed);
            }
            rtAccel.buildTlas(cachedGpuObjs, cachedGpuMats, &scatterSystem, cam.position, cmdBuf);
        }
        writeTs(1);

        vk.vkCmdBindDescriptorSets(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout, 0, 1, &descSets[pingPong], 0, nullptr);

        // Pass 0: Legacy Radiance Cascades removed in v0.6.0 (BUG-009) — pure Path Tracing!
        writeTs(2);

        // Native Addon Render Frame Info (prepared lazily only if any render hook is bound)
        VeroRenderFrameInfo addonFrame{};
        if (onAddonComputePrePass || onAddonVfxPass || onAddonPostPass) {
            addonFrame.structSize = sizeof(VeroRenderFrameInfo);
            addonFrame.vkCommandBuffer = reinterpret_cast<void*>(cmdBuf);
            addonFrame.renderWidth = renderW;
            addonFrame.renderHeight = renderH;
            addonFrame.displayWidth = displayW;
            addonFrame.displayHeight = displayH;
            addonFrame.frameIndex = frameIndex;
            addonFrame.elapsedTime = elapsedTime;
            addonFrame.deltaTime = lastDeltaTime;
            std::memcpy(addonFrame.currViewProj.m, currVP.m, sizeof(addonFrame.currViewProj.m));
            std::memcpy(addonFrame.prevViewProj.m, prevVPForSl.m, sizeof(addonFrame.prevViewProj.m));
            Vec3 rV, uV, fV;
            cam.getBasis(rV, uV, fV);
            addonFrame.camera.position = {cam.position.x, cam.position.y, cam.position.z};
            addonFrame.camera.yaw = cam.yaw;
            addonFrame.camera.pitch = cam.pitch;
            addonFrame.camera.fovDeg = cam.fovDeg;
            addonFrame.camera.forward = {fV.x, fV.y, fV.z};
            addonFrame.camera.right = {rV.x, rV.y, rV.z};
            addonFrame.camera.up = {uV.x, uV.y, uV.z};
            if (onAddonComputePrePass && onAddonComputePrePass(addonFrame)) {
                computeBarrier();
                vk.vkCmdBindDescriptorSets(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout, 0, 1, &descSets[pingPong], 0, nullptr);
            }
        }

        // Pass 1: Analytical G-Buffer + OBB Decals + Glass/Water + Depth/MVec/ReactiveMask
        vk.vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipeGBuffer);
        vk.vkCmdDispatch(cmdBuf, rgx, rgy, 1);
        computeBarrier();
        writeTs(3);

        // Pass 2: Pure Multi-Bounce Path Tracing (Direct NEE + Cosine Diffuse + GGX Specular + 3D RC tail)
        vk.vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipePathTrace);
        vk.vkCmdDispatch(cmdBuf, rgx, rgy, 1);
        computeBarrier();
        writeTs(4);

        // Pass 2.5: Half-Resolution Volumetric Fog / God Rays (8-16 jittered ray-march steps)
        if (pipeVolFog) {
            uint32_t hgx = (std::max(1u, renderW / 2) + 7) / 8;
            uint32_t hgy = (std::max(1u, renderH / 2) + 7) / 8;
            vk.vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipeVolFog);
            vk.vkCmdDispatch(cmdBuf, hgx, hgy, 1);
            computeBarrier();
        }
        writeTs(5);

        // Pass 3: Reconstruction (NVIDIA DLSS Ray Reconstruction -> automatic built-in SVGF fallback)
        bool rrSucceeded = false;
#ifdef _WIN32
        if (reconstructMode == ReconstructMode::DlssRR && sl.isDlssRRActive() && scene.env.debugMode == 0) {
            GpuImage* rrInputs[9] = {
                &imgHdrInput, &gDepth, &gMotionVec, &gReactiveMask,
                &gRrAlbedo, &gRrSpecAlbedo, &gRrNormals, &gRrRoughness, &gSpecHitDist
            };
            for (GpuImage* gi : rrInputs) {
                transitionImage(cmdBuf, gi->image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                gi->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            }
            Vec3 r, u, f;
            cam.getBasis(r, u, f);
            auto mkRes = [](const GpuImage& g) {
                return StreamlineBridge::VkResDesc{g.image, g.view, g.memory, g.format, g.width, g.height};
            };
            rrSucceeded = sl.evaluateDlssRR(
                cmdBuf,
                mkRes(imgHdrInput),
                mkRes(imgHdrOutput),
                mkRes(gDepth),
                mkRes(gMotionVec),
                mkRes(gReactiveMask),
                mkRes(gRrAlbedo),
                mkRes(gRrSpecAlbedo),
                mkRes(gRrNormals),
                mkRes(gRrRoughness),
                mkRes(gSpecHitDist),
                cam.position, r, u, f,
                cam.fovDeg * 3.14159265f / 180.0f, float(displayW) / float(displayH),
                jx, jy, currVP, prevVPForSl, resetHist
            );
            computeBarrier();
            for (GpuImage* gi : rrInputs) {
                transitionImage(cmdBuf, gi->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                                VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
                                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                gi->layout = VK_IMAGE_LAYOUT_GENERAL;
            }
            vk.vkCmdBindDescriptorSets(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout, 0, 1, &descSets[pingPong], 0, nullptr);
        }
#endif
        if (!rrSucceeded && reconstructMode != ReconstructMode::Off && scene.env.debugMode == 0) {
            // Built-in SVGF Temporal + 5x5 Edge-Aware Bilateral Spatial Denoiser -> imgHdrOutput
            vk.vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipePtDenoise);
            vk.vkCmdDispatch(cmdBuf, dgx, dgy, 1);
            computeBarrier();
        }

        writeTs(6);

        // Pass 4: Lightweight Rasterized Billboard VFX Particles BEFORE Tone Mapping (depth-tested, writes ReactiveMask=0.85)
        bool hdrOutActive = (rrSucceeded || (reconstructMode != ReconstructMode::Off && scene.env.debugMode == 0));
        if (vfxSettings.particlesEnabled && vfxSettings.particleCount > 0 && scene.env.debugMode == 0) {
            GpuImage& vfxTarget = hdrOutActive ? imgHdrOutput : imgHdrInput;
            transitionImage(cmdBuf, vfxTarget.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
            Vec3 rV, uV, fV;
            cam.getBasis(rV, uV, fV);
            vfxPass.recordDraw(cmdBuf, hdrOutActive, currVP, rV, uV, elapsedTime, renderW, renderH, vfxSettings);
            vfxTarget.layout = VK_IMAGE_LAYOUT_GENERAL; // RenderPass finalLayout = GENERAL
            vk.vkCmdBindDescriptorSets(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout, 0, 1, &descSets[pingPong], 0, nullptr);
        }
        writeTs(7);

        if (onAddonVfxPass && onAddonVfxPass(addonFrame)) {
            computeBarrier();
            vk.vkCmdBindDescriptorSets(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout, 0, 1, &descSets[pingPong], 0, nullptr);
        }

        // Pass 5.5: Compute Auto-Exposure (64-bin log2 luminance histogram + smooth adaptation)
        if (pipeAutoExp) {
            vk.vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipeAutoExp);
            vk.vkCmdDispatch(cmdBuf, 1, 1, 1);
            computeBarrier();
        }

        // Pass 6: Volumetric Fog Bilateral Composite + Mini-ReShade Tone Mapping + 3D LUT + PS1 HUD Overlay
        vk.vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipePost);
        vk.vkCmdDispatch(cmdBuf, dgx, dgy, 1);
        if (onAddonPostPass) {
            computeBarrier();
            onAddonPostPass(addonFrame);
        }
        writeTs(8);

        transitionImage(cmdBuf, imgFinal.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        imgFinal.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        if (captureReadback) {
            VkBufferImageCopy reg{};
            reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            reg.imageExtent = {displayW, displayH, 1};
            vk.vkCmdCopyImageToBuffer(cmdBuf, imgFinal.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                      readbackBuf.buffer, 1, &reg);
        }

#ifdef _WIN32
        if (swapchain) {
            VkImage swImg = swapImages[imgIdx];
            transitionImage(cmdBuf, swImg, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            0, VK_ACCESS_TRANSFER_WRITE_BIT,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            blit.srcOffsets[1] = {int32_t(displayW), int32_t(displayH), 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            blit.dstOffsets[1] = {int32_t(swapExtent.width), int32_t(swapExtent.height), 1};
            vk.vkCmdBlitImage(cmdBuf, imgFinal.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              swImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
#ifdef AETHER_ENABLE_IMGUI
            bool imgFinalSampledInImGui = false;
            if (drawImGui && imguiInitialized && imgIdx < swapFramebuffers.size()) {
                // Transition postprocess.comp output (imgFinal) to SHADER_READ_ONLY_OPTIMAL so ImGui::Image samples live Path Tracing!
                if (viewportTexDesc) {
                    transitionImage(cmdBuf, imgFinal.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                    VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
                                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                    imgFinal.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                    imgFinalSampledInImGui = true;
                }
                transitionImage(cmdBuf, swImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
                VkRenderPassBeginInfo rpbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
                rpbi.renderPass = imguiRenderPass;
                rpbi.framebuffer = swapFramebuffers[imgIdx];
                rpbi.renderArea.offset = {0, 0};
                rpbi.renderArea.extent = swapExtent;
                vk.vkCmdBeginRenderPass(cmdBuf, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
                if (ImDrawData* dd = ImGui::GetDrawData()) {
                    ImGui_ImplVulkan_RenderDrawData(dd, cmdBuf);
                }
                vk.vkCmdEndRenderPass(cmdBuf); // finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
            } else
#endif
            {
                transitionImage(cmdBuf, swImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                VK_ACCESS_TRANSFER_WRITE_BIT, 0,
                                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
            }
        }
#endif

        if (imgFinal.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            transitionImage(cmdBuf, imgFinal.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                            VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        } else {
            transitionImage(cmdBuf, imgFinal.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                            VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        }
        imgFinal.layout = VK_IMAGE_LAYOUT_GENERAL;
        vk.vkEndCommandBuffer(cmdBuf);

        sl.markRenderSubmitStart();
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmdBuf;
#ifdef _WIN32
        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        if (swapchain) {
            si.waitSemaphoreCount = 1;
            si.pWaitSemaphores = &semImageAvail;
            si.pWaitDstStageMask = &waitStage;
            si.signalSemaphoreCount = 1;
            si.pSignalSemaphores = &semRenderDone;
        }
#endif
        vk.vkResetFences(device, 1, &renderFence);
        VkResult subRes = vk.vkQueueSubmit(queue, 1, &si, renderFence);
        sl.markRenderSubmitEnd();
        if (subRes != VK_SUCCESS) {
            queryPoolHasData = false;
            return false;
        }

#ifdef _WIN32
        if (swapchain) {
            sl.markPresentStart();
            VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
            pi.waitSemaphoreCount = 1;
            pi.pWaitSemaphores = &semRenderDone;
            pi.swapchainCount = 1;
            pi.pSwapchains = &swapchain;
            pi.pImageIndices = &imgIdx;
            VkResult presRes = vk.vkQueuePresentKHR(queue, &pi);
            if (presRes == VK_ERROR_OUT_OF_DATE_KHR || presRes == VK_SUBOPTIMAL_KHR) {
                swapchainNeedsRecreate = true;
            }
            sl.markPresentEnd();
        }
#endif
        if (captureReadback) {
            vk.vkWaitForFences(device, 1, &renderFence, VK_TRUE, UINT64_MAX);
        }

        pingPong = 1 - pingPong;
        frameIndex++;
        return true;
    }

    std::vector<uint8_t> encodeBmpFromReadback() const {
        const uint8_t* rgba = static_cast<const uint8_t*>(readbackBuf.mapped);
        uint32_t rowStride = ((displayW * 3 + 3) & ~3u);
        uint32_t imgSize = rowStride * displayH;
        uint32_t fileSize = 54 + imgSize;
        std::vector<uint8_t> bmp(fileSize, 0);

        bmp[0] = 'B'; bmp[1] = 'M';
        auto put32 = [&](size_t off, uint32_t v) {
            bmp[off] = v & 0xFF; bmp[off + 1] = (v >> 8) & 0xFF;
            bmp[off + 2] = (v >> 16) & 0xFF; bmp[off + 3] = (v >> 24) & 0xFF;
        };
        auto put16 = [&](size_t off, uint16_t v) {
            bmp[off] = v & 0xFF; bmp[off + 1] = (v >> 8) & 0xFF;
        };
        put32(2, fileSize); put32(10, 54); put32(14, 40);
        put32(18, displayW); put32(22, displayH);
        put16(26, 1); put16(28, 24); put32(34, imgSize);

        for (uint32_t y = 0; y < displayH; ++y) {
            uint32_t srcY = displayH - 1 - y;
            uint8_t* dstRow = bmp.data() + 54 + y * rowStride;
            const uint8_t* srcRow = rgba + srcY * displayW * 4;
            for (uint32_t x = 0; x < displayW; ++x) {
                dstRow[x * 3 + 0] = srcRow[x * 4 + 2];
                dstRow[x * 3 + 1] = srcRow[x * 4 + 1];
                dstRow[x * 3 + 2] = srcRow[x * 4 + 0];
            }
        }
        return bmp;
    }

    void shutdown() {
        if (!device) return;
        vk.vkDeviceWaitIdle(device);
        // Shutdown Streamline strictly BEFORE vkDestroyDevice (per checklist!)
        sl.shutdown();

        if (pipeGBuffer) vk.vkDestroyPipeline(device, pipeGBuffer, nullptr);
        if (pipePathTrace) vk.vkDestroyPipeline(device, pipePathTrace, nullptr);
#if defined(_WIN32) && defined(AETHER_ENABLE_IMGUI)
        shutdownImGui();
#endif
        if (pipePtDenoise) vk.vkDestroyPipeline(device, pipePtDenoise, nullptr);
        if (pipeVolFog) vk.vkDestroyPipeline(device, pipeVolFog, nullptr);
        if (pipeAutoExp) vk.vkDestroyPipeline(device, pipeAutoExp, nullptr);
        if (pipePost) vk.vkDestroyPipeline(device, pipePost, nullptr);
        if (queryPool && vk.vkDestroyQueryPool) { vk.vkDestroyQueryPool(device, queryPool, nullptr); queryPool = VK_NULL_HANDLE; }
        vfxPass.shutdown();
        bindlessTex.shutdown();
        if (descPool) vk.vkDestroyDescriptorPool(device, descPool, nullptr);
        if (pipeLayout) vk.vkDestroyPipelineLayout(device, pipeLayout, nullptr);
        if (descLayout) vk.vkDestroyDescriptorSetLayout(device, descLayout, nullptr);
        if (hdriSampler) vk.vkDestroySampler(device, hdriSampler, nullptr);
        if (pbrSampler) vk.vkDestroySampler(device, pbrSampler, nullptr);
        if (lutSampler) vk.vkDestroySampler(device, lutSampler, nullptr);

        destroyImage(imgLut3D);
        destroyImage(imgHdri);
        destroyImage(imgPbrAlbedo);
        destroyImage(imgPbrNormal);
        destroyImage(imgPbrRough);
        destroyRenderResTargets();
        destroyImage(imgHdrOutput);
        destroyImage(imgHud);
        destroyImage(imgFinal);

        destroyBuffer(uboBuf);
        destroyBuffer(objBuf);
        destroyBuffer(matBuf);
        destroyBuffer(lightBuf);
        destroyBuffer(probeBuf[0]);
        destroyBuffer(probeBuf[1]);
        destroyBuffer(screenProbeBuf);
        destroyBuffer(bvhBuf);
        if (hwRtSupported) rtAccel.shutdown();
        destroyBuffer(readbackBuf);
        destroyBuffer(hudStagingBuf);
        destroyBuffer(autoExpBuf);
        destroyBuffer(decalBuf);
#ifdef _WIN32
        destroySwapchainViewsAndFramebuffers();
        if (imguiRenderPass) vk.vkDestroyRenderPass(device, imguiRenderPass, nullptr);
        if (swapchain) vk.vkDestroySwapchainKHR(device, swapchain, nullptr);
        if (semImageAvail) vk.vkDestroySemaphore(device, semImageAvail, nullptr);
        if (semRenderDone) vk.vkDestroySemaphore(device, semRenderDone, nullptr);
        if (surface) vk.vkDestroySurfaceKHR(instance, surface, nullptr);
#endif
        if (renderFence) vk.vkDestroyFence(device, renderFence, nullptr);
        if (cmdPool) vk.vkDestroyCommandPool(device, cmdPool, nullptr);
        vk.vkDestroyDevice(device, nullptr);
        vk.vkDestroyInstance(instance, nullptr);
        device = VK_NULL_HANDLE;
    }

private:
    uint32_t lastObjCount = 0;
    uint32_t lastLightCount = 0;
};

} // namespace aether
