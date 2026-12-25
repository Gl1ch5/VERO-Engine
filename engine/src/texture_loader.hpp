#pragma once
#include "vk_loader.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_TGA
#include "stb_image.h"
#endif

namespace aether {

struct MipLevelData {
    uint32_t width = 1;
    uint32_t height = 1;
    size_t offset = 0;
    size_t size = 0;
};

struct LoadedTexture2D {
    uint32_t width = 1;
    uint32_t height = 1;
    uint32_t mipLevels = 1;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    std::vector<uint8_t> data;
    std::vector<MipLevelData> mips;
};

// Lightweight DDS (BC7/BC5/BC4/BC1/BC3/RGBA8 + mipmaps) & KTX2 (uncompressed BC7/BC5/BC4/RGBA8) loader
class CompressedTextureLoader {
public:
    static bool isBlockCompressed(VkFormat fmt) {
        switch (fmt) {
            case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
            case VK_FORMAT_BC3_UNORM_BLOCK:
            case VK_FORMAT_BC4_UNORM_BLOCK:
            case VK_FORMAT_BC5_UNORM_BLOCK:
            case VK_FORMAT_BC7_UNORM_BLOCK:
            case VK_FORMAT_BC7_SRGB_BLOCK:
                return true;
            default:
                return false;
        }
    }

    static uint32_t blockBytes(VkFormat fmt) {
        switch (fmt) {
            case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
            case VK_FORMAT_BC4_UNORM_BLOCK:
                return 8;
            case VK_FORMAT_BC3_UNORM_BLOCK:
            case VK_FORMAT_BC5_UNORM_BLOCK:
            case VK_FORMAT_BC7_UNORM_BLOCK:
            case VK_FORMAT_BC7_SRGB_BLOCK:
                return 16;
            default:
                return 4; // RGBA8
        }
    }

    static size_t calcMipBytes(uint32_t w, uint32_t h, VkFormat fmt) {
        if (isBlockCompressed(fmt)) {
            uint32_t bx = std::max(1u, (w + 3u) / 4u);
            uint32_t by = std::max(1u, (h + 3u) / 4u);
            return size_t(bx) * by * blockBytes(fmt);
        }
        return size_t(w) * h * 4;
    }

    static bool loadDDS(const std::string& path, LoadedTexture2D& out) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f.is_open()) return false;
        size_t fileSize = size_t(f.tellg());
        if (fileSize < 128) return false;
        f.seekg(0);
        std::vector<uint8_t> raw(fileSize);
        f.read(reinterpret_cast<char*>(raw.data()), std::streamsize(fileSize));

        if (std::memcmp(raw.data(), "DDS ", 4) != 0) return false;

        auto rd32 = [&](size_t off) {
            uint32_t v = 0;
            std::memcpy(&v, raw.data() + off, 4);
            return v;
        };

        uint32_t height   = rd32(12);
        uint32_t width    = rd32(16);
        uint32_t mipCount = std::max(1u, rd32(28));
        uint32_t pfFlags  = rd32(80);
        uint32_t fourCC   = rd32(84);

        size_t dataOffset = 128;
        VkFormat fmt = VK_FORMAT_R8G8B8A8_UNORM;

        if ((pfFlags & 0x4u) != 0) { // DDPF_FOURCC
            if (fourCC == 0x30315844u) { // "DX10"
                if (fileSize < 148) return false;
                uint32_t dxgiFmt = rd32(128);
                dataOffset = 148;
                switch (dxgiFmt) {
                    case 98: fmt = VK_FORMAT_BC7_UNORM_BLOCK; break; // DXGI_FORMAT_BC7_UNORM
                    case 99: fmt = VK_FORMAT_BC7_SRGB_BLOCK;  break; // DXGI_FORMAT_BC7_UNORM_SRGB
                    case 83: fmt = VK_FORMAT_BC5_UNORM_BLOCK; break; // DXGI_FORMAT_BC5_UNORM
                    case 80: fmt = VK_FORMAT_BC4_UNORM_BLOCK; break; // DXGI_FORMAT_BC4_UNORM
                    case 71: fmt = VK_FORMAT_BC1_RGBA_UNORM_BLOCK; break;
                    case 77: fmt = VK_FORMAT_BC3_UNORM_BLOCK; break;
                    case 28: fmt = VK_FORMAT_R8G8B8A8_UNORM;  break;
                    default:
                        std::cerr << "[VERO DDS] Unsupported DXGI format " << dxgiFmt << " in " << path << "\n";
                        return false;
                }
            } else if (fourCC == 0x31545844u) fmt = VK_FORMAT_BC1_RGBA_UNORM_BLOCK; // DXT1
            else if (fourCC == 0x35545844u)   fmt = VK_FORMAT_BC3_UNORM_BLOCK;      // DXT5
            else if (fourCC == 0x31495441u || fourCC == 0x55344342u) fmt = VK_FORMAT_BC4_UNORM_BLOCK; // ATI1 / BC4U
            else if (fourCC == 0x32495441u || fourCC == 0x55354342u) fmt = VK_FORMAT_BC5_UNORM_BLOCK; // ATI2 / BC5U
            else return false;
        }

        out.width = width;
        out.height = height;
        out.format = fmt;
        out.mips.clear();
        size_t cursor = dataOffset;
        uint32_t mw = width, mh = height;
        uint32_t validMips = 0;
        for (uint32_t m = 0; m < mipCount; ++m) {
            size_t sz = calcMipBytes(mw, mh, fmt);
            if (cursor + sz > fileSize) break;
            out.mips.push_back({mw, mh, cursor - dataOffset, sz});
            cursor += sz;
            mw = std::max(1u, mw >> 1);
            mh = std::max(1u, mh >> 1);
            validMips++;
        }
        if (validMips == 0) return false;
        out.mipLevels = validMips;
        out.data.assign(raw.begin() + dataOffset, raw.begin() + cursor);
        std::cout << "[VERO DDS] Loaded " << path << " (" << width << "x" << height
                  << ", " << validMips << " mips, vkFmt=" << int(fmt) << ")\n";
        return true;
    }

    static bool loadKTX2(const std::string& path, LoadedTexture2D& out) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f.is_open()) return false;
        size_t fileSize = size_t(f.tellg());
        if (fileSize < 80) return false;
        f.seekg(0);
        std::vector<uint8_t> raw(fileSize);
        f.read(reinterpret_cast<char*>(raw.data()), std::streamsize(fileSize));

        static const uint8_t ktx2Magic[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, 0x0D, 0x0A, 0x1A, 0x0A};
        if (std::memcmp(raw.data(), ktx2Magic, 12) != 0) return false;

        auto rd32 = [&](size_t off) { uint32_t v = 0; std::memcpy(&v, raw.data() + off, 4); return v; };
        auto rd64 = [&](size_t off) { uint64_t v = 0; std::memcpy(&v, raw.data() + off, 8); return v; };

        uint32_t vkFmt   = rd32(12);
        uint32_t width   = rd32(20);
        uint32_t height  = rd32(24);
        uint32_t levels  = std::max(1u, rd32(40));
        uint32_t supercp = rd32(44);
        if (supercp != 0 || vkFmt == 0 || width == 0 || height == 0) {
            std::cerr << "[VERO KTX2] Only uncompressed KTX2 (BC4/BC5/BC7/RGBA8) supported without Zstd/BasisU: " << path << "\n";
            return false;
        }
        if (80 + levels * 24 > fileSize) return false;

        out.width = width;
        out.height = height;
        out.format = VkFormat(vkFmt);
        out.mipLevels = levels;
        out.mips.clear();
        out.data.clear();
        uint32_t mw = width, mh = height;
        for (uint32_t m = 0; m < levels; ++m) {
            uint64_t off = rd64(80 + m * 24);
            uint64_t sz  = rd64(80 + m * 24 + 8);
            if (off + sz > fileSize) break;
            size_t dstOff = out.data.size();
            out.data.insert(out.data.end(), raw.begin() + off, raw.begin() + off + sz);
            out.mips.push_back({mw, mh, dstOff, size_t(sz)});
            mw = std::max(1u, mw >> 1);
            mh = std::max(1u, mh >> 1);
        }
        if (out.mips.empty()) return false;
        out.mipLevels = uint32_t(out.mips.size());
        std::cout << "[VERO KTX2] Loaded " << path << " (" << width << "x" << height
                  << ", " << out.mipLevels << " mips, vkFmt=" << vkFmt << ")\n";
        return true;
    }

    static bool loadImageStb(const std::string& path, LoadedTexture2D& out, bool isSrgb = false) {
        int w = 0, h = 0, comp = 0;
        stbi_uc* px = stbi_load(path.c_str(), &w, &h, &comp, 4);
        if (!px || w <= 0 || h <= 0) return false;

        out.width = uint32_t(w);
        out.height = uint32_t(h);
        out.format = isSrgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
        out.data.clear();
        out.mips.clear();

        // Build full box-filter mipmap chain so VERO Grid PBR textures stay crisp without aliasing
        std::vector<uint8_t> cur(px, px + size_t(w) * size_t(h) * 4);
        stbi_image_free(px);

        uint32_t mw = out.width, mh = out.height;
        while (true) {
            MipLevelData ml{};
            ml.width = mw;
            ml.height = mh;
            ml.offset = out.data.size();
            ml.size = cur.size();
            out.mips.push_back(ml);
            out.data.insert(out.data.end(), cur.begin(), cur.end());

            if (mw == 1 && mh == 1) break;
            uint32_t nw = std::max(1u, mw / 2u);
            uint32_t nh = std::max(1u, mh / 2u);
            std::vector<uint8_t> next(size_t(nw) * size_t(nh) * 4, 0);
            for (uint32_t y = 0; y < nh; ++y) {
                uint32_t sy0 = std::min(mh - 1, y * 2);
                uint32_t sy1 = std::min(mh - 1, sy0 + 1);
                for (uint32_t x = 0; x < nw; ++x) {
                    uint32_t sx0 = std::min(mw - 1, x * 2);
                    uint32_t sx1 = std::min(mw - 1, sx0 + 1);
                    size_t i00 = (size_t(sy0) * mw + sx0) * 4;
                    size_t i10 = (size_t(sy0) * mw + sx1) * 4;
                    size_t i01 = (size_t(sy1) * mw + sx0) * 4;
                    size_t i11 = (size_t(sy1) * mw + sx1) * 4;
                    size_t dst = (size_t(y) * nw + x) * 4;
                    for (int c = 0; c < 4; ++c) {
                        uint32_t sum = uint32_t(cur[i00 + c]) + cur[i10 + c] + cur[i01 + c] + cur[i11 + c];
                        next[dst + c] = uint8_t((sum + 2u) >> 2);
                    }
                }
            }
            cur.swap(next);
            mw = nw;
            mh = nh;
        }
        out.mipLevels = uint32_t(out.mips.size());
        std::cout << "[VERO TEX] Loaded " << path << " (" << out.width << "x" << out.height
                  << ", " << out.mipLevels << " mips, " << (isSrgb ? "SRGB" : "UNORM") << ")\n";
        return true;
    }

    static bool loadAny(const std::string& path, LoadedTexture2D& out, bool isSrgb = false) {
        auto endsWithCI = [&](const std::string& suf) {
            if (path.size() < suf.size()) return false;
            std::string ext = path.substr(path.size() - suf.size());
            for (char& c : ext) c = char(std::tolower((unsigned char)c));
            return ext == suf;
        };
        if (endsWithCI(".dds"))  return loadDDS(path, out);
        if (endsWithCI(".ktx2")) return loadKTX2(path, out);
        if (endsWithCI(".png") || endsWithCI(".jpg") || endsWithCI(".jpeg") ||
            endsWithCI(".bmp") || endsWithCI(".tga")) {
            return loadImageStb(path, out, isSrgb);
        }
        return false;
    }
};

// Bindless 2D Texture Array Manager (VK_EXT_descriptor_indexing, binding 38: sampler2D uBindlessTex[256])
class BindlessTextureManager {
public:
    static constexpr uint32_t MAX_TEXTURES = 256;

    struct TexSlot {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        uint32_t width = 1;
        uint32_t height = 1;
        uint32_t mipLevels = 1;
        VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    };

    VkApi* vk = nullptr;
    VkPhysicalDevice physDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;

    std::vector<TexSlot> slots;
    std::unordered_map<std::string, int> pathCache;

    uint32_t findMem(uint32_t bits, VkMemoryPropertyFlags props) const {
        VkPhysicalDeviceMemoryProperties mp{};
        vk->vkGetPhysicalDeviceMemoryProperties(physDevice, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
        }
        return 0;
    }

    bool init(VkApi* api, VkPhysicalDevice phys, VkDevice dev, VkQueue q, VkCommandBuffer cmd) {
        vk = api; physDevice = phys; device = dev; queue = q; cmdBuf = cmd;

        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = VK_FILTER_LINEAR;
        sci.minFilter = VK_FILTER_LINEAR;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.maxLod = 16.0f;
        vk->vkCreateSampler(device, &sci, nullptr, &sampler);

        // Slot 0 = 1x1 white fallback RGBA8 texture (ensures all 256 descriptors are valid!)
        LoadedTexture2D white{};
        white.width = 1; white.height = 1; white.mipLevels = 1;
        white.format = VK_FORMAT_R8G8B8A8_UNORM;
        white.data = {255, 255, 255, 255};
        white.mips = {{1, 1, 0, 4}};
        uploadTexture(white);
        return !slots.empty();
    }

    int loadOrGetTexture(const std::string& path, bool isSrgb = false) {
        if (path.empty()) return -1;
        std::string key = path + (isSrgb ? "|srgb" : "|lin");
        auto it = pathCache.find(key);
        if (it != pathCache.end()) return it->second;
        if (slots.size() >= MAX_TEXTURES) return -1;

        LoadedTexture2D tex;
        if (!CompressedTextureLoader::loadAny(path, tex, isSrgb)) return -1;
        int idx = uploadTexture(tex);
        if (idx >= 0) pathCache[key] = idx;
        return idx;
    }

    int uploadTexture(const LoadedTexture2D& tex) {
        if (slots.size() >= MAX_TEXTURES || tex.data.empty() || tex.mips.empty()) return -1;

        TexSlot slot{};
        slot.width = tex.width;
        slot.height = tex.height;
        slot.mipLevels = tex.mipLevels;
        slot.format = tex.format;

        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = tex.format;
        ci.extent = {tex.width, tex.height, 1};
        ci.mipLevels = tex.mipLevels;
        ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vk->vkCreateImage(device, &ci, nullptr, &slot.image) != VK_SUCCESS) return -1;

        VkMemoryRequirements mr{};
        vk->vkGetImageMemoryRequirements(device, slot.image, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vk->vkAllocateMemory(device, &ai, nullptr, &slot.memory) != VK_SUCCESS) return -1;
        vk->vkBindImageMemory(device, slot.image, slot.memory, 0);

        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = slot.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = tex.format;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tex.mipLevels, 0, 1};
        if (vk->vkCreateImageView(device, &vi, nullptr, &slot.view) != VK_SUCCESS) return -1;

        // Staging upload
        VkBuffer stBuf = VK_NULL_HANDLE;
        VkDeviceMemory stMem = VK_NULL_HANDLE;
        VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bci.size = tex.data.size();
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        vk->vkCreateBuffer(device, &bci, nullptr, &stBuf);
        VkMemoryRequirements bmr{};
        vk->vkGetBufferMemoryRequirements(device, stBuf, &bmr);
        VkMemoryAllocateInfo bai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        bai.allocationSize = bmr.size;
        bai.memoryTypeIndex = findMem(bmr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vk->vkAllocateMemory(device, &bai, nullptr, &stMem);
        vk->vkBindBufferMemory(device, stBuf, stMem, 0);
        void* mapped = nullptr;
        vk->vkMapMemory(device, stMem, 0, tex.data.size(), 0, &mapped);
        std::memcpy(mapped, tex.data.data(), tex.data.size());
        vk->vkUnmapMemory(device, stMem);

        vk->vkResetCommandBuffer(cmdBuf, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk->vkBeginCommandBuffer(cmdBuf, &bi);

        VkImageMemoryBarrier b1{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b1.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b1.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b1.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b1.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b1.image = slot.image;
        b1.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tex.mipLevels, 0, 1};
        b1.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vk->vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b1);

        std::vector<VkBufferImageCopy> copies;
        for (uint32_t m = 0; m < tex.mipLevels; ++m) {
            VkBufferImageCopy c{};
            c.bufferOffset = tex.mips[m].offset;
            c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1};
            c.imageExtent = {tex.mips[m].width, tex.mips[m].height, 1};
            copies.push_back(c);
        }
        vk->vkCmdCopyBufferToImage(cmdBuf, stBuf, slot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copies.size()), copies.data());

        VkImageMemoryBarrier b2 = b1;
        b2.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b2.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b2.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b2.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vk->vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b2);

        vk->vkEndCommandBuffer(cmdBuf);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmdBuf;
        vk->vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
        vk->vkQueueWaitIdle(queue);

        vk->vkDestroyBuffer(device, stBuf, nullptr);
        vk->vkFreeMemory(device, stMem, nullptr);

        int idx = int(slots.size());
        slots.push_back(slot);
        return idx;
    }

    void fillDescriptorImageInfos(std::vector<VkDescriptorImageInfo>& outInfos) const {
        outInfos.resize(MAX_TEXTURES);
        VkImageView fallbackView = slots.empty() ? VK_NULL_HANDLE : slots[0].view;
        for (uint32_t i = 0; i < MAX_TEXTURES; ++i) {
            VkImageView v = (i < slots.size()) ? slots[i].view : fallbackView;
            outInfos[i] = {sampler, v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        }
    }

    void shutdown() {
        if (!vk || !device) return;
        for (auto& s : slots) {
            if (s.view) vk->vkDestroyImageView(device, s.view, nullptr);
            if (s.image) vk->vkDestroyImage(device, s.image, nullptr);
            if (s.memory) vk->vkFreeMemory(device, s.memory, nullptr);
        }
        slots.clear();
        if (sampler) { vk->vkDestroySampler(device, sampler, nullptr); sampler = VK_NULL_HANDLE; }
    }
};

} // namespace aether
