#pragma once

#define VK_NO_PROTOTYPES
#ifdef _WIN32
  #define VK_USE_PLATFORM_WIN32_KHR
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#else
  #include <dlfcn.h>
#endif

#include <vulkan/vulkan.h>
#include <iostream>

namespace aether {

struct VkApi {
#ifdef _WIN32
    HMODULE lib = nullptr;
    HMODULE interposerLib = nullptr;
#else
    void* lib = nullptr;
    void* interposerLib = nullptr;
#endif
    PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;

    PFN_vkCreateInstance vkCreateInstance = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties vkEnumerateInstanceExtensionProperties = nullptr;

    PFN_vkDestroyInstance vkDestroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices = nullptr;
    PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties = nullptr;
    PFN_vkEnumerateDeviceExtensionProperties vkEnumerateDeviceExtensionProperties = nullptr;
    PFN_vkCreateDevice vkCreateDevice = nullptr;
    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = nullptr;
#ifdef _WIN32
    PFN_vkCreateWin32SurfaceKHR vkCreateWin32SurfaceKHR = nullptr;
    PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR vkGetPhysicalDeviceSurfacePresentModesKHR = nullptr;
#endif

    PFN_vkDestroyDevice vkDestroyDevice = nullptr;
    PFN_vkGetDeviceQueue vkGetDeviceQueue = nullptr;
    PFN_vkDeviceWaitIdle vkDeviceWaitIdle = nullptr;
    PFN_vkCreateCommandPool vkCreateCommandPool = nullptr;
    PFN_vkDestroyCommandPool vkDestroyCommandPool = nullptr;
    PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers = nullptr;
    PFN_vkFreeCommandBuffers vkFreeCommandBuffers = nullptr;
    PFN_vkBeginCommandBuffer vkBeginCommandBuffer = nullptr;
    PFN_vkEndCommandBuffer vkEndCommandBuffer = nullptr;
    PFN_vkResetCommandBuffer vkResetCommandBuffer = nullptr;
    PFN_vkQueueSubmit vkQueueSubmit = nullptr;
    PFN_vkQueueWaitIdle vkQueueWaitIdle = nullptr;
    PFN_vkCreateFence vkCreateFence = nullptr;
    PFN_vkDestroyFence vkDestroyFence = nullptr;
    PFN_vkWaitForFences vkWaitForFences = nullptr;
    PFN_vkResetFences vkResetFences = nullptr;
    PFN_vkCreateSemaphore vkCreateSemaphore = nullptr;
    PFN_vkDestroySemaphore vkDestroySemaphore = nullptr;
    PFN_vkCreateBuffer vkCreateBuffer = nullptr;
    PFN_vkDestroyBuffer vkDestroyBuffer = nullptr;
    PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements = nullptr;
    PFN_vkBindBufferMemory vkBindBufferMemory = nullptr;
    PFN_vkCreateImage vkCreateImage = nullptr;
    PFN_vkDestroyImage vkDestroyImage = nullptr;
    PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements = nullptr;
    PFN_vkBindImageMemory vkBindImageMemory = nullptr;
    PFN_vkCreateImageView vkCreateImageView = nullptr;
    PFN_vkDestroyImageView vkDestroyImageView = nullptr;
    PFN_vkCreateSampler vkCreateSampler = nullptr;
    PFN_vkDestroySampler vkDestroySampler = nullptr;
    PFN_vkAllocateMemory vkAllocateMemory = nullptr;
    PFN_vkFreeMemory vkFreeMemory = nullptr;
    PFN_vkMapMemory vkMapMemory = nullptr;
    PFN_vkUnmapMemory vkUnmapMemory = nullptr;
    PFN_vkCreateShaderModule vkCreateShaderModule = nullptr;
    PFN_vkDestroyShaderModule vkDestroyShaderModule = nullptr;
    PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout = nullptr;
    PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout = nullptr;
    PFN_vkCreatePipelineLayout vkCreatePipelineLayout = nullptr;
    PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout = nullptr;
    PFN_vkCreateComputePipelines vkCreateComputePipelines = nullptr;
    PFN_vkDestroyPipeline vkDestroyPipeline = nullptr;
    PFN_vkCreateDescriptorPool vkCreateDescriptorPool = nullptr;
    PFN_vkDestroyDescriptorPool vkDestroyDescriptorPool = nullptr;
    PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets = nullptr;
    PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets = nullptr;
    PFN_vkCmdBindPipeline vkCmdBindPipeline = nullptr;
    PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets = nullptr;
    PFN_vkCmdDispatch vkCmdDispatch = nullptr;
    PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier = nullptr;
    PFN_vkCmdBlitImage vkCmdBlitImage = nullptr;
    PFN_vkCmdCopyImageToBuffer vkCmdCopyImageToBuffer = nullptr;
    PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage = nullptr;
    // Graphics RenderPass / Framebuffer (used ONLY for native ImGui overlay when open)
    PFN_vkCreateRenderPass vkCreateRenderPass = nullptr;
    PFN_vkDestroyRenderPass vkDestroyRenderPass = nullptr;
    PFN_vkCreateFramebuffer vkCreateFramebuffer = nullptr;
    PFN_vkDestroyFramebuffer vkDestroyFramebuffer = nullptr;
    PFN_vkCmdBeginRenderPass vkCmdBeginRenderPass = nullptr;
    PFN_vkCmdEndRenderPass vkCmdEndRenderPass = nullptr;
    // Graphics Pipeline & VFX Billboards + GPU Timestamp Profiler
    PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines = nullptr;
    PFN_vkCmdSetViewport vkCmdSetViewport = nullptr;
    PFN_vkCmdSetScissor vkCmdSetScissor = nullptr;
    PFN_vkCmdDraw vkCmdDraw = nullptr;
    PFN_vkCmdPushConstants vkCmdPushConstants = nullptr;
    PFN_vkCreateQueryPool vkCreateQueryPool = nullptr;
    PFN_vkDestroyQueryPool vkDestroyQueryPool = nullptr;
    PFN_vkCmdResetQueryPool vkCmdResetQueryPool = nullptr;
    PFN_vkCmdWriteTimestamp vkCmdWriteTimestamp = nullptr;
    PFN_vkGetQueryPoolResults vkGetQueryPoolResults = nullptr;
    // Hardware Ray Tracing (Vulkan 1.2 + VK_KHR_acceleration_structure)
    PFN_vkGetBufferDeviceAddress vkGetBufferDeviceAddress = nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR vkGetAccelerationStructureBuildSizesKHR = nullptr;
    PFN_vkCreateAccelerationStructureKHR vkCreateAccelerationStructureKHR = nullptr;
    PFN_vkDestroyAccelerationStructureKHR vkDestroyAccelerationStructureKHR = nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR vkCmdBuildAccelerationStructuresKHR = nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR vkGetAccelerationStructureDeviceAddressKHR = nullptr;
#ifdef _WIN32
    PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR = nullptr;
    PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR = nullptr;
    PFN_vkQueuePresentKHR vkQueuePresentKHR = nullptr;
#endif

    bool usingStreamlineInterposer = false;

    // Routes Vulkan entrypoints directly through sl.interposer.dll when provided, else loads vulkan-1.dll / libvulkan.so.1
    bool loadLibrary(void* interposedGetInstanceProcAddr = nullptr, void* interposerModule = nullptr) {
        usingStreamlineInterposer = false;
#ifdef _WIN32
        interposerLib = reinterpret_cast<HMODULE>(interposerModule);
        if (interposerLib) {
            vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
                GetProcAddress(interposerLib, "vkGetInstanceProcAddr"));
            vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(
                GetProcAddress(interposerLib, "vkCreateInstance"));
            vkEnumerateInstanceExtensionProperties = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
                GetProcAddress(interposerLib, "vkEnumerateInstanceExtensionProperties"));
            usingStreamlineInterposer = (vkGetInstanceProcAddr != nullptr && vkCreateInstance != nullptr);
            if (usingStreamlineInterposer) {
                std::cout << "[VERO] Routing Vulkan directly through sl.interposer.dll exports (vkCreateInstance/vkCreateDevice/vkGetDeviceProcAddr).\n";
            }
        }
#endif
        if (!usingStreamlineInterposer && interposedGetInstanceProcAddr) {
            vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(interposedGetInstanceProcAddr);
            usingStreamlineInterposer = true;
            std::cout << "[VERO] Routing Vulkan through NVIDIA Streamline Interposer vkGetInstanceProcAddr.\n";
        }
        if (!vkGetInstanceProcAddr) {
#ifdef _WIN32
            lib = LoadLibraryA("vulkan-1.dll");
            if (!lib) {
                std::cerr << "[VERO] Failed to load vulkan-1.dll.\n";
                return false;
            }
            vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)GetProcAddress(lib, "vkGetInstanceProcAddr");
#else
            lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
            if (!lib) {
                std::cerr << "[VERO] Failed to load libvulkan.so.1\n";
                return false;
            }
            vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
#endif
        }
        if (!vkGetInstanceProcAddr) return false;
        if (!vkCreateInstance) {
            vkCreateInstance = (PFN_vkCreateInstance)vkGetInstanceProcAddr(nullptr, "vkCreateInstance");
        }
        if (!vkEnumerateInstanceExtensionProperties) {
            vkEnumerateInstanceExtensionProperties = (PFN_vkEnumerateInstanceExtensionProperties)vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceExtensionProperties");
        }
        return vkCreateInstance != nullptr;
    }

    void loadInstance(VkInstance inst) {
#ifdef _WIN32
        auto loadInstFn = [&](const char* name) -> void* {
            if (interposerLib) {
                if (void* p = reinterpret_cast<void*>(GetProcAddress(interposerLib, name))) {
                    return p;
                }
            }
            return reinterpret_cast<void*>(vkGetInstanceProcAddr(inst, name));
        };
        #define LOAD_I(fn) fn = reinterpret_cast<PFN_##fn>(loadInstFn(#fn))
#else
        #define LOAD_I(fn) fn = (PFN_##fn)vkGetInstanceProcAddr(inst, #fn)
#endif
        LOAD_I(vkDestroyInstance);
        LOAD_I(vkEnumeratePhysicalDevices);
        LOAD_I(vkGetPhysicalDeviceProperties);
        LOAD_I(vkGetPhysicalDeviceMemoryProperties);
        LOAD_I(vkGetPhysicalDeviceQueueFamilyProperties);
        LOAD_I(vkEnumerateDeviceExtensionProperties);
        LOAD_I(vkCreateDevice);
        LOAD_I(vkGetDeviceProcAddr);
#ifdef _WIN32
        LOAD_I(vkCreateWin32SurfaceKHR);
        LOAD_I(vkDestroySurfaceKHR);
        LOAD_I(vkGetPhysicalDeviceSurfaceSupportKHR);
        LOAD_I(vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
        LOAD_I(vkGetPhysicalDeviceSurfaceFormatsKHR);
        LOAD_I(vkGetPhysicalDeviceSurfacePresentModesKHR);
        if (interposerLib) {
            bool cdFromSL = (reinterpret_cast<void*>(vkCreateDevice) == reinterpret_cast<void*>(GetProcAddress(interposerLib, "vkCreateDevice")));
            bool gdFromSL = (reinterpret_cast<void*>(vkGetDeviceProcAddr) == reinterpret_cast<void*>(GetProcAddress(interposerLib, "vkGetDeviceProcAddr")));
            std::cout << "[VERO] Interposer verification -> vkCreateDevice: " << (cdFromSL ? "sl.interposer.dll" : "FALLBACK")
                      << " | vkGetDeviceProcAddr: " << (gdFromSL ? "sl.interposer.dll" : "FALLBACK") << "\n";
        }
#endif
        #undef LOAD_I
    }

    void loadDevice(VkDevice dev) {
#ifdef _WIN32
        // Prefer sl.interposer.dll direct exports for core + swapchain functions so SL hooks
        // (Reflex/PCL/DLSS-RR command buffer & queue tracking) are never bypassed;
        // fall back to vkGetDeviceProcAddr for RT extension functions (VK_KHR_acceleration_structure).
        auto loadDevFn = [&](const char* name) -> void* {
            if (interposerLib) {
                if (void* p = reinterpret_cast<void*>(GetProcAddress(interposerLib, name))) {
                    return p;
                }
            }
            return reinterpret_cast<void*>(vkGetDeviceProcAddr(dev, name));
        };
        #define LOAD_D(fn) fn = reinterpret_cast<PFN_##fn>(loadDevFn(#fn))
#else
        #define LOAD_D(fn) fn = (PFN_##fn)vkGetDeviceProcAddr(dev, #fn)
#endif
        LOAD_D(vkDestroyDevice);
        LOAD_D(vkGetDeviceQueue);
        LOAD_D(vkDeviceWaitIdle);
        LOAD_D(vkCreateCommandPool);
        LOAD_D(vkDestroyCommandPool);
        LOAD_D(vkAllocateCommandBuffers);
        LOAD_D(vkFreeCommandBuffers);
        LOAD_D(vkBeginCommandBuffer);
        LOAD_D(vkEndCommandBuffer);
        LOAD_D(vkResetCommandBuffer);
        LOAD_D(vkQueueSubmit);
        LOAD_D(vkQueueWaitIdle);
        LOAD_D(vkCreateFence);
        LOAD_D(vkDestroyFence);
        LOAD_D(vkWaitForFences);
        LOAD_D(vkResetFences);
        LOAD_D(vkCreateSemaphore);
        LOAD_D(vkDestroySemaphore);
        LOAD_D(vkCreateBuffer);
        LOAD_D(vkDestroyBuffer);
        LOAD_D(vkGetBufferMemoryRequirements);
        LOAD_D(vkBindBufferMemory);
        LOAD_D(vkCreateImage);
        LOAD_D(vkDestroyImage);
        LOAD_D(vkGetImageMemoryRequirements);
        LOAD_D(vkBindImageMemory);
        LOAD_D(vkCreateImageView);
        LOAD_D(vkDestroyImageView);
        LOAD_D(vkCreateSampler);
        LOAD_D(vkDestroySampler);
        LOAD_D(vkAllocateMemory);
        LOAD_D(vkFreeMemory);
        LOAD_D(vkMapMemory);
        LOAD_D(vkUnmapMemory);
        LOAD_D(vkCreateShaderModule);
        LOAD_D(vkDestroyShaderModule);
        LOAD_D(vkCreateDescriptorSetLayout);
        LOAD_D(vkDestroyDescriptorSetLayout);
        LOAD_D(vkCreatePipelineLayout);
        LOAD_D(vkDestroyPipelineLayout);
        LOAD_D(vkCreateComputePipelines);
        LOAD_D(vkDestroyPipeline);
        LOAD_D(vkCreateDescriptorPool);
        LOAD_D(vkDestroyDescriptorPool);
        LOAD_D(vkAllocateDescriptorSets);
        LOAD_D(vkUpdateDescriptorSets);
        LOAD_D(vkCmdBindPipeline);
        LOAD_D(vkCmdBindDescriptorSets);
        LOAD_D(vkCmdDispatch);
        LOAD_D(vkCmdPipelineBarrier);
        LOAD_D(vkCmdBlitImage);
        LOAD_D(vkCmdCopyImageToBuffer);
        LOAD_D(vkCmdCopyBufferToImage);
        LOAD_D(vkCreateRenderPass);
        LOAD_D(vkDestroyRenderPass);
        LOAD_D(vkCreateFramebuffer);
        LOAD_D(vkDestroyFramebuffer);
        LOAD_D(vkCmdBeginRenderPass);
        LOAD_D(vkCmdEndRenderPass);
        LOAD_D(vkCreateGraphicsPipelines);
        LOAD_D(vkCmdSetViewport);
        LOAD_D(vkCmdSetScissor);
        LOAD_D(vkCmdDraw);
        LOAD_D(vkCmdPushConstants);
        LOAD_D(vkCreateQueryPool);
        LOAD_D(vkDestroyQueryPool);
        LOAD_D(vkCmdResetQueryPool);
        LOAD_D(vkCmdWriteTimestamp);
        LOAD_D(vkGetQueryPoolResults);
        LOAD_D(vkGetBufferDeviceAddress);
        LOAD_D(vkGetAccelerationStructureBuildSizesKHR);
        LOAD_D(vkCreateAccelerationStructureKHR);
        LOAD_D(vkDestroyAccelerationStructureKHR);
        LOAD_D(vkCmdBuildAccelerationStructuresKHR);
        LOAD_D(vkGetAccelerationStructureDeviceAddressKHR);
#ifdef _WIN32
        LOAD_D(vkCreateSwapchainKHR);
        LOAD_D(vkDestroySwapchainKHR);
        LOAD_D(vkGetSwapchainImagesKHR);
        LOAD_D(vkAcquireNextImageKHR);
        LOAD_D(vkQueuePresentKHR);
#endif
        #undef LOAD_D
    }

    // Generic function resolver for ImGui_ImplVulkan_LoadFunctions (routes through sl.interposer.dll when active)
    PFN_vkVoidFunction resolveFunction(VkInstance inst, VkDevice dev, const char* name) const {
#ifdef _WIN32
        if (interposerLib) {
            if (auto p = reinterpret_cast<PFN_vkVoidFunction>(GetProcAddress(interposerLib, name))) {
                return p;
            }
        }
#endif
        if (dev && vkGetDeviceProcAddr) {
            if (auto p = vkGetDeviceProcAddr(dev, name)) return p;
        }
        if (vkGetInstanceProcAddr) {
            if (auto p = vkGetInstanceProcAddr(inst, name)) return p;
        }
        return nullptr;
    }
};

} // namespace aether
