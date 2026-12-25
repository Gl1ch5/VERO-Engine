#pragma once
#include "math_types.hpp"
#include "vk_loader.hpp"
#include "gltf_loader.hpp"
#include "scatter_system.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <vector>

namespace aether {

struct RtGpuBuf {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void* mapped = nullptr;
    VkDeviceAddress deviceAddress = 0;
};

struct RtMeshData {
    std::vector<float> positions;   // xyz packed (3 floats per vertex)
    std::vector<uint32_t> indices;  // 3 indices per triangle
    std::vector<Vec4> triNormals;   // 3 Vec4 normals per triangle (indexed by primIdx * 3 + {0,1,2})
};

struct CustomBlasSlot {
    std::string path;
    VkAccelerationStructureKHR blas = VK_NULL_HANDLE;
    RtGpuBuf blasBuf{};
    VkDeviceAddress blasAddr = 0;
    uint32_t triOffset = 0;       // Offset into normalBuf & meshAttrBuf (in triangles)
    uint32_t triCount = 0;
    bool alphaCutout = false;     // If true, geometry is NON-OPAQUE so rayQueryProceedEXT invokes alpha test
};

// Hardware Ray Tracing Acceleration Structure Manager (BLAS + TLAS for VK_KHR_ray_query)
// v4.4:
//  - 3 canonical unit BLASes (0=Box, 1=Sphere, 2=Cylinder)
//  - 4 shared updatable opaque Grass Cluster BLASes (refit via ALLOW_UPDATE_BIT for cheap wind!)
//  - Dynamic cgltf (.glb/.gltf) mesh BLASes with normals, tangents, UVs, and optional alpha-cutout
//  - TLAS supports up to 1024 instances: scene objects (0x01 opaque, 0x02 water/glass), grass clusters (0x04, camera-culled 15-25m)
class RtAccelManager {
public:
    static constexpr uint32_t BOX_TRI_OFFSET      = 0;
    static constexpr uint32_t SPHERE_TRI_OFFSET   = 12;
    static constexpr uint32_t CYLINDER_TRI_OFFSET = 972; // 12 + 960
    static constexpr uint32_t BASE_TRI_COUNT      = 1100; // 12 + 960 + 128

    // Instance custom index encoding for shader lookup:
    //   0 .. 0x3FFFFF: normal scene object index (objects[idx])
    //   0x800000 | matId: procedural grass cluster instance (uses grass materialId)
    static constexpr uint32_t GRASS_INST_FLAG = 0x800000u;

    VkApi* vk = nullptr;
    VkPhysicalDevice physDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};

    // 3 canonical unit BLASes: 0=Box, 1=Sphere, 2=Cylinder
    VkAccelerationStructureKHR blas[3] = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE};
    RtGpuBuf blasBuf[3]{};
    VkDeviceAddress blasAddr[3] = {0, 0, 0};

    // 4 shared updatable procedural grass cluster BLASes (for cheap wind refit!)
    GrassClusterGeo grassGeo[ScatterSystem::NUM_GRASS_CLUSTERS]{};
    VkAccelerationStructureKHR grassBlas[ScatterSystem::NUM_GRASS_CLUSTERS]{};
    RtGpuBuf grassBlasBuf[ScatterSystem::NUM_GRASS_CLUSTERS]{};
    RtGpuBuf grassVertBuf[ScatterSystem::NUM_GRASS_CLUSTERS]{};
    RtGpuBuf grassIdxBuf[ScatterSystem::NUM_GRASS_CLUSTERS]{};
    RtGpuBuf grassScratchBuf[ScatterSystem::NUM_GRASS_CLUSTERS]{};
    VkDeviceAddress grassBlasAddr[ScatterSystem::NUM_GRASS_CLUSTERS]{};
    uint32_t grassTriCount[ScatterSystem::NUM_GRASS_CLUSTERS]{};

    // Custom cgltf meshes
    std::vector<CustomBlasSlot> customMeshes;
    std::vector<Vec4> allNormalsCpu;
    std::vector<RtMeshVertexAttr> allMeshAttrsCpu;

    // Per-triangle vertex normals (binding 35) + cgltf/mesh full attributes (binding 41)
    RtGpuBuf normalBuf{};
    RtGpuBuf meshAttrBuf{};
    uint32_t normalBufCapacity = 65536; // in Vec4 entries
    uint32_t attrBufCapacity = 65536;   // in RtMeshVertexAttr entries

    // Top-Level Acceleration Structure (binding 34)
    VkAccelerationStructureKHR tlas = VK_NULL_HANDLE;
    RtGpuBuf tlasBuf{};
    RtGpuBuf tlasInstBuf{};
    RtGpuBuf tlasScratchBuf{};
    uint32_t maxInstances = 1024;
    uint32_t lastActiveGrassInstances = 0;

    uint32_t findMemType(uint32_t bits, VkMemoryPropertyFlags props) const {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
            if ((bits & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & props) == props) return i;
        }
        return 0;
    }

    bool createRtBuffer(RtGpuBuf& b, VkDeviceSize sz, VkBufferUsageFlags usage,
                        VkMemoryPropertyFlags props, bool needDeviceAddr) {
        b.size = sz;
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size = sz;
        ci.usage = usage | (needDeviceAddr ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT : 0);
        ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vk->vkCreateBuffer(device, &ci, nullptr, &b.buffer) != VK_SUCCESS) return false;

        VkMemoryRequirements req{};
        vk->vkGetBufferMemoryRequirements(device, b.buffer, &req);

        VkMemoryAllocateFlagsInfo flagsInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
        flagsInfo.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;

        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = findMemType(req.memoryTypeBits, props);
        if (needDeviceAddr) ai.pNext = &flagsInfo;

        if (vk->vkAllocateMemory(device, &ai, nullptr, &b.memory) != VK_SUCCESS) return false;
        vk->vkBindBufferMemory(device, b.buffer, b.memory, 0);

        if (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            vk->vkMapMemory(device, b.memory, 0, sz, 0, &b.mapped);
        }
        if (needDeviceAddr) {
            VkBufferDeviceAddressInfo bdai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
            bdai.buffer = b.buffer;
            b.deviceAddress = vk->vkGetBufferDeviceAddress(device, &bdai);
        }
        return true;
    }

    void destroyRtBuffer(RtGpuBuf& b) {
        if (b.mapped) { vk->vkUnmapMemory(device, b.memory); b.mapped = nullptr; }
        if (b.buffer) { vk->vkDestroyBuffer(device, b.buffer, nullptr); b.buffer = VK_NULL_HANDLE; }
        if (b.memory) { vk->vkFreeMemory(device, b.memory, nullptr); b.memory = VK_NULL_HANDLE; }
        b.deviceAddress = 0;
    }

    static RtMeshData buildUnitBox() {
        RtMeshData m;
        struct Face { Vec3 n; Vec3 v[4]; };
        const Face faces[6] = {
            {{ 1, 0, 0}, {{ 1,-1,-1}, { 1, 1,-1}, { 1, 1, 1}, { 1,-1, 1}}},
            {{-1, 0, 0}, {{-1,-1, 1}, {-1, 1, 1}, {-1, 1,-1}, {-1,-1,-1}}},
            {{ 0, 1, 0}, {{-1, 1,-1}, {-1, 1, 1}, { 1, 1, 1}, { 1, 1,-1}}},
            {{ 0,-1, 0}, {{-1,-1, 1}, {-1,-1,-1}, { 1,-1,-1}, { 1,-1, 1}}},
            {{ 0, 0, 1}, {{-1,-1, 1}, { 1,-1, 1}, { 1, 1, 1}, {-1, 1, 1}}},
            {{ 0, 0,-1}, {{ 1,-1,-1}, {-1,-1,-1}, {-1, 1,-1}, { 1, 1,-1}}}
        };
        for (int f = 0; f < 6; ++f) {
            uint32_t base = uint32_t(m.positions.size() / 3);
            for (int k = 0; k < 4; ++k) {
                m.positions.push_back(faces[f].v[k].x);
                m.positions.push_back(faces[f].v[k].y);
                m.positions.push_back(faces[f].v[k].z);
            }
            const uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
            for (int k = 0; k < 6; ++k) m.indices.push_back(base + idx[k]);
            for (int k = 0; k < 6; ++k) m.triNormals.push_back(Vec4(faces[f].n, 0.0f));
        }
        return m;
    }

    static RtMeshData buildUnitSphere(int slices = 32, int stacks = 16) {
        RtMeshData m;
        const float PI = 3.14159265359f;
        std::vector<Vec3> verts;
        for (int j = 0; j <= stacks; ++j) {
            float v = float(j) / float(stacks);
            float theta = v * PI;
            float st = std::sin(theta), ct = std::cos(theta);
            for (int i = 0; i <= slices; ++i) {
                float u = float(i) / float(slices);
                float phi = u * 2.0f * PI;
                Vec3 p(st * std::cos(phi), ct, st * std::sin(phi));
                verts.push_back(p);
                m.positions.push_back(p.x);
                m.positions.push_back(p.y);
                m.positions.push_back(p.z);
            }
        }
        int row = slices + 1;
        auto pushTri = [&](uint32_t a, uint32_t b, uint32_t c) {
            m.indices.push_back(a); m.indices.push_back(b); m.indices.push_back(c);
            m.triNormals.push_back(Vec4(verts[a], 0.0f));
            m.triNormals.push_back(Vec4(verts[b], 0.0f));
            m.triNormals.push_back(Vec4(verts[c], 0.0f));
        };
        for (int j = 0; j < stacks; ++j) {
            for (int i = 0; i < slices; ++i) {
                uint32_t a = uint32_t(j * row + i);
                uint32_t b = uint32_t((j + 1) * row + i);
                uint32_t c = uint32_t((j + 1) * row + i + 1);
                uint32_t d = uint32_t(j * row + i + 1);
                if (j > 0) pushTri(a, b, d);
                if (j < stacks - 1) pushTri(b, c, d);
            }
        }
        return m;
    }

    static RtMeshData buildUnitCylinder(int segs = 32) {
        RtMeshData m;
        const float PI = 3.14159265359f;
        auto addV = [&](const Vec3& p) {
            m.positions.push_back(p.x); m.positions.push_back(p.y); m.positions.push_back(p.z);
        };
        addV(Vec3(0, -1, 0));
        addV(Vec3(0,  1, 0));
        std::vector<Vec3> radial(segs);
        for (int i = 0; i < segs; ++i) {
            float a = (float(i) / float(segs)) * 2.0f * PI;
            radial[i] = Vec3(std::cos(a), 0.0f, std::sin(a));
            addV(Vec3(radial[i].x, -1.0f, radial[i].z));
        }
        for (int i = 0; i < segs; ++i) {
            addV(Vec3(radial[i].x, 1.0f, radial[i].z));
        }
        for (int i = 0; i < segs; ++i) {
            int ni = (i + 1) % segs;
            uint32_t b0 = 2 + i, b1 = 2 + ni;
            uint32_t t0 = 2 + segs + i, t1 = 2 + segs + ni;
            m.indices.push_back(b0); m.indices.push_back(t0); m.indices.push_back(t1);
            m.triNormals.push_back(Vec4(radial[i], 0)); m.triNormals.push_back(Vec4(radial[i], 0)); m.triNormals.push_back(Vec4(radial[ni], 0));
            m.indices.push_back(b0); m.indices.push_back(t1); m.indices.push_back(b1);
            m.triNormals.push_back(Vec4(radial[i], 0)); m.triNormals.push_back(Vec4(radial[ni], 0)); m.triNormals.push_back(Vec4(radial[ni], 0));
        }
        for (int i = 0; i < segs; ++i) {
            int ni = (i + 1) % segs;
            m.indices.push_back(1); m.indices.push_back(2 + segs + ni); m.indices.push_back(2 + segs + i);
            for (int k = 0; k < 3; ++k) m.triNormals.push_back(Vec4(0, 1, 0, 0));
        }
        for (int i = 0; i < segs; ++i) {
            int ni = (i + 1) % segs;
            m.indices.push_back(0); m.indices.push_back(2 + i); m.indices.push_back(2 + ni);
            for (int k = 0; k < 3; ++k) m.triNormals.push_back(Vec4(0, -1, 0, 0));
        }
        return m;
    }

    void submitOneShot(const std::function<void(VkCommandBuffer)>& fn) {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = cmdPool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        vk->vkAllocateCommandBuffers(device, &ai, &cmd);

        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk->vkBeginCommandBuffer(cmd, &bi);
        fn(cmd);
        vk->vkEndCommandBuffer(cmd);

        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        vk->vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
        vk->vkQueueWaitIdle(queue);
        if (cmd && vk->vkFreeCommandBuffers) {
            vk->vkFreeCommandBuffers(device, cmdPool, 1, &cmd);
        }
    }

    bool buildSingleBlas(int slot, const RtMeshData& mesh) {
        if (mesh.positions.size() < 9 || mesh.indices.size() < 3) return false;
        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        RtGpuBuf vBuf{}, iBuf{}, scratchBuf{};
        if (!createRtBuffer(vBuf, mesh.positions.size() * sizeof(float),
                            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, hostProps, true) ||
            !createRtBuffer(iBuf, mesh.indices.size() * sizeof(uint32_t),
                            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, hostProps, true) ||
            !vBuf.mapped || !iBuf.mapped) {
            destroyRtBuffer(vBuf); destroyRtBuffer(iBuf);
            return false;
        }
        std::memcpy(vBuf.mapped, mesh.positions.data(), mesh.positions.size() * sizeof(float));
        std::memcpy(iBuf.mapped, mesh.indices.data(), mesh.indices.size() * sizeof(uint32_t));

        uint32_t triCount = uint32_t(mesh.indices.size() / 3);
        uint32_t vertCount = uint32_t(mesh.positions.size() / 3);

        VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
        geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        geom.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        geom.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        geom.geometry.triangles.vertexData.deviceAddress = vBuf.deviceAddress;
        geom.geometry.triangles.vertexStride = sizeof(float) * 3;
        geom.geometry.triangles.maxVertex = vertCount - 1;
        geom.geometry.triangles.indexType = VK_INDEX_TYPE_UINT32;
        geom.geometry.triangles.indexData.deviceAddress = iBuf.deviceAddress;

        VkAccelerationStructureBuildGeometryInfoKHR bgi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        bgi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bgi.geometryCount = 1;
        bgi.pGeometries = &geom;

        VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        vk->vkGetAccelerationStructureBuildSizesKHR(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                                    &bgi, &triCount, &sizes);

        createRtBuffer(blasBuf[slot], sizes.accelerationStructureSize,
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
        createRtBuffer(scratchBuf, sizes.buildScratchSize + 256,
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);

        VkAccelerationStructureCreateInfoKHR asci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        asci.buffer = blasBuf[slot].buffer;
        asci.size = sizes.accelerationStructureSize;
        asci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        if (vk->vkCreateAccelerationStructureKHR(device, &asci, nullptr, &blas[slot]) != VK_SUCCESS) return false;

        bgi.dstAccelerationStructure = blas[slot];
        bgi.scratchData.deviceAddress = (scratchBuf.deviceAddress + 255) & ~VkDeviceAddress(255);

        VkAccelerationStructureBuildRangeInfoKHR range{};
        range.primitiveCount = triCount;
        const VkAccelerationStructureBuildRangeInfoKHR* pRange = &range;

        submitOneShot([&](VkCommandBuffer cmd) {
            vk->vkCmdBuildAccelerationStructuresKHR(cmd, 1, &bgi, &pRange);
        });

        VkAccelerationStructureDeviceAddressInfoKHR adai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
        adai.accelerationStructure = blas[slot];
        blasAddr[slot] = vk->vkGetAccelerationStructureDeviceAddressKHR(device, &adai);

        destroyRtBuffer(vBuf);
        destroyRtBuffer(iBuf);
        destroyRtBuffer(scratchBuf);
        return true;
    }

    // Build 1 updatable opaque Grass Cluster BLAS (ALLOW_UPDATE_BIT for real-time wind refit)
    bool buildGrassClusterBlas(int cIdx) {
        grassGeo[cIdx] = ScatterSystem::buildProceduralGrassCluster(cIdx, 84);
        const auto& g = grassGeo[cIdx];
        grassTriCount[cIdx] = uint32_t(g.indices.size() / 3);
        uint32_t vertCount = uint32_t(g.basePositions.size() / 3);

        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        createRtBuffer(grassVertBuf[cIdx], g.animPositions.size() * sizeof(float),
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, hostProps, true);
        createRtBuffer(grassIdxBuf[cIdx], g.indices.size() * sizeof(uint32_t),
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, hostProps, true);
        std::memcpy(grassVertBuf[cIdx].mapped, g.animPositions.data(), g.animPositions.size() * sizeof(float));
        std::memcpy(grassIdxBuf[cIdx].mapped, g.indices.data(), g.indices.size() * sizeof(uint32_t));

        VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR; // Pure opaque blades — ZERO alpha-test cost!
        geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        geom.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        geom.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        geom.geometry.triangles.vertexData.deviceAddress = grassVertBuf[cIdx].deviceAddress;
        geom.geometry.triangles.vertexStride = sizeof(float) * 3;
        geom.geometry.triangles.maxVertex = vertCount - 1;
        geom.geometry.triangles.indexType = VK_INDEX_TYPE_UINT32;
        geom.geometry.triangles.indexData.deviceAddress = grassIdxBuf[cIdx].deviceAddress;

        VkAccelerationStructureBuildGeometryInfoKHR bgi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        bgi.flags = VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bgi.geometryCount = 1;
        bgi.pGeometries = &geom;

        VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        vk->vkGetAccelerationStructureBuildSizesKHR(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                                    &bgi, &grassTriCount[cIdx], &sizes);

        createRtBuffer(grassBlasBuf[cIdx], sizes.accelerationStructureSize,
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
        VkDeviceSize scratchSz = std::max(sizes.buildScratchSize, sizes.updateScratchSize) + 256;
        createRtBuffer(grassScratchBuf[cIdx], scratchSz,
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);

        VkAccelerationStructureCreateInfoKHR asci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        asci.buffer = grassBlasBuf[cIdx].buffer;
        asci.size = sizes.accelerationStructureSize;
        asci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        if (vk->vkCreateAccelerationStructureKHR(device, &asci, nullptr, &grassBlas[cIdx]) != VK_SUCCESS) return false;

        bgi.dstAccelerationStructure = grassBlas[cIdx];
        bgi.scratchData.deviceAddress = (grassScratchBuf[cIdx].deviceAddress + 255) & ~VkDeviceAddress(255);

        VkAccelerationStructureBuildRangeInfoKHR range{};
        range.primitiveCount = grassTriCount[cIdx];
        const VkAccelerationStructureBuildRangeInfoKHR* pRange = &range;

        submitOneShot([&](VkCommandBuffer cmd) {
            vk->vkCmdBuildAccelerationStructuresKHR(cmd, 1, &bgi, &pRange);
        });

        VkAccelerationStructureDeviceAddressInfoKHR adai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
        adai.accelerationStructure = grassBlas[cIdx];
        grassBlasAddr[cIdx] = vk->vkGetAccelerationStructureDeviceAddressKHR(device, &adai);
        return true;
    }

    // Cheap wind animation: refit ONLY the 4 shared grass cluster BLASes (VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR)
    void refitGrassBlases(VkCommandBuffer cmd, float time, float windStrength, float windSpeed) {
        if (!grassBlas[0] || windStrength <= 1e-4f) return;
        for (int c = 0; c < ScatterSystem::NUM_GRASS_CLUSTERS; ++c) {
            ScatterSystem::animateGrassCluster(grassGeo[c], c, time, windStrength, windSpeed);
            std::memcpy(grassVertBuf[c].mapped, grassGeo[c].animPositions.data(),
                        grassGeo[c].animPositions.size() * sizeof(float));

            VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
            geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
            geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
            geom.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
            geom.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
            geom.geometry.triangles.vertexData.deviceAddress = grassVertBuf[c].deviceAddress;
            geom.geometry.triangles.vertexStride = sizeof(float) * 3;
            geom.geometry.triangles.maxVertex = uint32_t(grassGeo[c].animPositions.size() / 3) - 1;
            geom.geometry.triangles.indexType = VK_INDEX_TYPE_UINT32;
            geom.geometry.triangles.indexData.deviceAddress = grassIdxBuf[c].deviceAddress;

            VkAccelerationStructureBuildGeometryInfoKHR bgi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
            bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            bgi.flags = VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
            bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR;
            bgi.srcAccelerationStructure = grassBlas[c];
            bgi.dstAccelerationStructure = grassBlas[c];
            bgi.geometryCount = 1;
            bgi.pGeometries = &geom;
            bgi.scratchData.deviceAddress = (grassScratchBuf[c].deviceAddress + 255) & ~VkDeviceAddress(255);

            VkAccelerationStructureBuildRangeInfoKHR range{};
            range.primitiveCount = grassTriCount[c];
            const VkAccelerationStructureBuildRangeInfoKHR* pRange = &range;
            vk->vkCmdBuildAccelerationStructuresKHR(cmd, 1, &bgi, &pRange);
        }

        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        mb.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        vk->vkCmdPipelineBarrier(cmd,
            VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            0, 1, &mb, 0, nullptr, 0, nullptr);
    }

    // Load a .glb/.gltf mesh via cgltf into a hardware BLAS and append its normals/tangents/UVs
    int addCustomMeshBlas(const std::string& filePath) {
        for (size_t i = 0; i < customMeshes.size(); ++i) {
            if (customMeshes[i].path == filePath) return int(i);
        }
        LoadedGltfMesh loaded;
        if (!GltfLoader::load(filePath, loaded)) return -1;

        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        RtGpuBuf vBuf{}, iBuf{}, scratchBuf{};
        createRtBuffer(vBuf, loaded.positions.size() * sizeof(float),
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, hostProps, true);
        createRtBuffer(iBuf, loaded.indices.size() * sizeof(uint32_t),
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, hostProps, true);
        std::memcpy(vBuf.mapped, loaded.positions.data(), loaded.positions.size() * sizeof(float));
        std::memcpy(iBuf.mapped, loaded.indices.data(), loaded.indices.size() * sizeof(uint32_t));

        uint32_t triCount = loaded.triCount();
        uint32_t vertCount = loaded.vertCount();

        VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        // Non-opaque when alpha-cutout is enabled so rayQueryProceedEXT invokes alpha test!
        geom.flags = (loaded.alphaCutoff > 0.0f) ? 0u : VK_GEOMETRY_OPAQUE_BIT_KHR;
        geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        geom.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        geom.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        geom.geometry.triangles.vertexData.deviceAddress = vBuf.deviceAddress;
        geom.geometry.triangles.vertexStride = sizeof(float) * 3;
        geom.geometry.triangles.maxVertex = vertCount - 1;
        geom.geometry.triangles.indexType = VK_INDEX_TYPE_UINT32;
        geom.geometry.triangles.indexData.deviceAddress = iBuf.deviceAddress;

        VkAccelerationStructureBuildGeometryInfoKHR bgi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        bgi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bgi.geometryCount = 1;
        bgi.pGeometries = &geom;

        VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        vk->vkGetAccelerationStructureBuildSizesKHR(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                                    &bgi, &triCount, &sizes);

        CustomBlasSlot slot{};
        slot.path = filePath;
        slot.triOffset = uint32_t(allMeshAttrsCpu.size() / 3);
        slot.triCount = triCount;
        slot.alphaCutout = (loaded.alphaCutoff > 0.0f);

        createRtBuffer(slot.blasBuf, sizes.accelerationStructureSize,
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
        createRtBuffer(scratchBuf, sizes.buildScratchSize + 256,
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);

        VkAccelerationStructureCreateInfoKHR asci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        asci.buffer = slot.blasBuf.buffer;
        asci.size = sizes.accelerationStructureSize;
        asci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        if (vk->vkCreateAccelerationStructureKHR(device, &asci, nullptr, &slot.blas) != VK_SUCCESS) {
            destroyRtBuffer(slot.blasBuf);
            destroyRtBuffer(vBuf); destroyRtBuffer(iBuf); destroyRtBuffer(scratchBuf);
            return -1;
        }

        bgi.dstAccelerationStructure = slot.blas;
        bgi.scratchData.deviceAddress = (scratchBuf.deviceAddress + 255) & ~VkDeviceAddress(255);
        VkAccelerationStructureBuildRangeInfoKHR range{};
        range.primitiveCount = triCount;
        const VkAccelerationStructureBuildRangeInfoKHR* pRange = &range;

        submitOneShot([&](VkCommandBuffer cmd) {
            vk->vkCmdBuildAccelerationStructuresKHR(cmd, 1, &bgi, &pRange);
        });

        VkAccelerationStructureDeviceAddressInfoKHR adai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
        adai.accelerationStructure = slot.blas;
        slot.blasAddr = vk->vkGetAccelerationStructureDeviceAddressKHR(device, &adai);

        destroyRtBuffer(vBuf);
        destroyRtBuffer(iBuf);
        destroyRtBuffer(scratchBuf);

        // Append triangle attributes (up to buffer capacity)
        for (const auto& attr : loaded.triAttrs) {
            if (allMeshAttrsCpu.size() < attrBufCapacity) allMeshAttrsCpu.push_back(attr);
        }
        if (meshAttrBuf.mapped && !allMeshAttrsCpu.empty()) {
            std::memcpy(meshAttrBuf.mapped, allMeshAttrsCpu.data(), allMeshAttrsCpu.size() * sizeof(RtMeshVertexAttr));
        }

        customMeshes.push_back(slot);
        return int(customMeshes.size() - 1);
    }

    bool init(VkApi* api, VkPhysicalDevice phys, VkDevice dev, VkQueue q, VkCommandPool pool, uint32_t maxInst = 1024) {
        vk = api; physDevice = phys; device = dev; queue = q; cmdPool = pool;
        maxInstances = maxInst;
        vk->vkGetPhysicalDeviceMemoryProperties(physDevice, &memProps);

        RtMeshData box = buildUnitBox();
        RtMeshData sph = buildUnitSphere(32, 16);
        RtMeshData cyl = buildUnitCylinder(32);

        if (!buildSingleBlas(0, box)) return false;
        if (!buildSingleBlas(1, sph)) return false;
        if (!buildSingleBlas(2, cyl)) return false;

        for (int c = 0; c < ScatterSystem::NUM_GRASS_CLUSTERS; ++c) {
            if (!buildGrassClusterBlas(c)) return false;
        }

        allNormalsCpu.clear();
        allNormalsCpu.insert(allNormalsCpu.end(), box.triNormals.begin(), box.triNormals.end());
        allNormalsCpu.insert(allNormalsCpu.end(), sph.triNormals.begin(), sph.triNormals.end());
        allNormalsCpu.insert(allNormalsCpu.end(), cyl.triNormals.begin(), cyl.triNormals.end());

        VkMemoryPropertyFlags hostProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        createRtBuffer(normalBuf, normalBufCapacity * sizeof(Vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps, false);
        std::memcpy(normalBuf.mapped, allNormalsCpu.data(), allNormalsCpu.size() * sizeof(Vec4));

        // Pre-allocate RtMeshVertexAttr buffer (binding 41) with 1 dummy entry so descriptor is always valid
        allMeshAttrsCpu.clear();
        RtMeshVertexAttr dummy{};
        dummy.normal_u = Vec4(0, 1, 0, 0);
        dummy.tangent_v = Vec4(1, 0, 0, 0);
        allMeshAttrsCpu.push_back(dummy);
        createRtBuffer(meshAttrBuf, attrBufCapacity * sizeof(RtMeshVertexAttr), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostProps, false);
        std::memcpy(meshAttrBuf.mapped, allMeshAttrsCpu.data(), allMeshAttrsCpu.size() * sizeof(RtMeshVertexAttr));

        createRtBuffer(tlasInstBuf, sizeof(VkAccelerationStructureInstanceKHR) * maxInstances,
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, hostProps, true);

        VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
        geom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        geom.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        geom.geometry.instances.arrayOfPointers = VK_FALSE;
        geom.geometry.instances.data.deviceAddress = tlasInstBuf.deviceAddress;

        VkAccelerationStructureBuildGeometryInfoKHR bgi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        bgi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bgi.geometryCount = 1;
        bgi.pGeometries = &geom;

        VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        vk->vkGetAccelerationStructureBuildSizesKHR(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                                    &bgi, &maxInstances, &sizes);

        createRtBuffer(tlasBuf, sizes.accelerationStructureSize,
                       VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
        createRtBuffer(tlasScratchBuf, sizes.buildScratchSize + 256,
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);

        VkAccelerationStructureCreateInfoKHR asci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        asci.buffer = tlasBuf.buffer;
        asci.size = sizes.accelerationStructureSize;
        asci.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        if (vk->vkCreateAccelerationStructureKHR(device, &asci, nullptr, &tlas) != VK_SUCCESS) return false;

        std::cout << "[Aether RT] Built 3 Unit BLASes + 4 Updatable Grass Cluster BLASes (84 blades each, opaque) + TLAS (max "
                  << maxInstances << " inst).\n";
        return true;
    }

    void buildTlas(const std::vector<GpuObject>& objs, const std::vector<GpuMaterial>& mats,
                   const ScatterSystem* scatter = nullptr, const Vec3& camPos = Vec3(0, 1.6f, 10.0f),
                   VkCommandBuffer externalCmd = VK_NULL_HANDLE) {
        if (!tlas) return;
        auto* insts = reinterpret_cast<VkAccelerationStructureInstanceKHR*>(tlasInstBuf.mapped);
        uint32_t outCount = 0;

        // 1. Scene objects (primitives + cgltf meshes)
        uint32_t objLimit = uint32_t(std::min<size_t>(objs.size(), maxInstances));
        for (uint32_t i = 0; i < objLimit && outCount < maxInstances; ++i) {
            const GpuObject& o = objs[i];
            int pType = int(o.pos_type.w + 0.5f);
            int mid = int(o.rot_matId.w + 0.5f);
            bool isGlassOrWater = (mid >= 0 && mid < int(mats.size()) && mats[mid].pbr_params.z > 0.5f);
            bool isAlphaCutout = (mid >= 0 && mid < int(mats.size()) && mats[mid].texIndices.w > 0.01f);

            VkDeviceAddress targetBlas = blasAddr[0];
            Vec3 sc(o.size_param.x, o.size_param.y, o.size_param.z);
            if (pType == 1) {
                targetBlas = blasAddr[1];
                sc = Vec3(o.size_param.x, o.size_param.x, o.size_param.x);
            } else if (pType == 2) {
                targetBlas = blasAddr[2];
                sc = Vec3(o.size_param.x, o.size_param.y, o.size_param.x);
            } else if (pType == 3) {
                int customSlot = int(o.size_param.w + 0.5f);
                if (customSlot >= 0 && customSlot < int(customMeshes.size())) {
                    targetBlas = customMeshes[customSlot].blasAddr;
                    if (customMeshes[customSlot].alphaCutout) isAlphaCutout = true;
                }
            }

            Vec3 pos(o.pos_type.x, o.pos_type.y, o.pos_type.z);
            Vec3 rot(o.rot_matId.x, o.rot_matId.y, o.rot_matId.z);
            float cx = std::cos(rot.x), sx = std::sin(rot.x);
            float cy = std::cos(rot.y), sy = std::sin(rot.y);
            float cz = std::cos(rot.z), szr = std::sin(rot.z);
            float r00 = cz * cy, r01 = cz * sy * sx - szr * cx, r02 = cz * sy * cx + szr * sx;
            float r10 = szr * cy, r11 = szr * sy * sx + cz * cx, r12 = szr * sy * cx - cz * sx;
            float r20 = -sy,      r21 = cy * sx,                 r22 = cy * cx;

            VkAccelerationStructureInstanceKHR inst{};
            inst.transform.matrix[0][0] = r00 * sc.x; inst.transform.matrix[0][1] = r01 * sc.y; inst.transform.matrix[0][2] = r02 * sc.z; inst.transform.matrix[0][3] = pos.x;
            inst.transform.matrix[1][0] = r10 * sc.x; inst.transform.matrix[1][1] = r11 * sc.y; inst.transform.matrix[1][2] = r12 * sc.z; inst.transform.matrix[1][3] = pos.y;
            inst.transform.matrix[2][0] = r20 * sc.x; inst.transform.matrix[2][1] = r21 * sc.y; inst.transform.matrix[2][2] = r22 * sc.z; inst.transform.matrix[2][3] = pos.z;
            inst.instanceCustomIndex = i & 0x007FFFFFu;
            inst.mask = isGlassOrWater ? 0x02u : 0x01u;
            inst.instanceShaderBindingTableRecordOffset = 0;
            inst.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR
                       | (isAlphaCutout ? VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR : 0u);
            inst.accelerationStructureReference = targetBlas;
            insts[outCount++] = inst;
        }

        // 2. Camera-culled opaque Grass Cluster instances (mask 0x04, radius 15-25m)
        lastActiveGrassInstances = 0;
        if (scatter && scatter->enabled && !scatter->instances.empty()) {
            float maxR = std::clamp(scatter->grassMaxDist, 5.0f, 35.0f);
            float maxR2 = maxR * maxR;
            for (const auto& si : scatter->instances) {
                if (outCount >= maxInstances) break;
                Vec3 d = si.position - camPos;
                float dist2 = d.x * d.x + d.y * d.y + d.z * d.z;
                float effR = std::min(maxR, si.maxDist);
                if (dist2 > effR * effR || dist2 > maxR2) continue;

                int cIdx = std::clamp(si.clusterIndex, 0, ScatterSystem::NUM_GRASS_CLUSTERS - 1);
                float cy = std::cos(si.yaw), sy = std::sin(si.yaw);
                float sc = si.scale;

                VkAccelerationStructureInstanceKHR inst{};
                inst.transform.matrix[0][0] =  cy * sc; inst.transform.matrix[0][1] = 0.0f; inst.transform.matrix[0][2] = sy * sc; inst.transform.matrix[0][3] = si.position.x;
                inst.transform.matrix[1][0] =  0.0f;    inst.transform.matrix[1][1] = sc;   inst.transform.matrix[1][2] = 0.0f;    inst.transform.matrix[1][3] = si.position.y;
                inst.transform.matrix[2][0] = -sy * sc; inst.transform.matrix[2][1] = 0.0f; inst.transform.matrix[2][2] = cy * sc; inst.transform.matrix[2][3] = si.position.z;
                inst.instanceCustomIndex = GRASS_INST_FLAG | (uint32_t(si.materialId) & 0x007FFFFFu);
                inst.mask = 0x04u; // Grass layer mask!
                inst.instanceShaderBindingTableRecordOffset = 0;
                inst.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR
                           | VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR;
                inst.accelerationStructureReference = grassBlasAddr[cIdx];
                insts[outCount++] = inst;
                lastActiveGrassInstances++;
            }
        }

        VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
        geom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        geom.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        geom.geometry.instances.arrayOfPointers = VK_FALSE;
        geom.geometry.instances.data.deviceAddress = tlasInstBuf.deviceAddress;

        VkAccelerationStructureBuildGeometryInfoKHR bgi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        bgi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bgi.dstAccelerationStructure = tlas;
        bgi.geometryCount = 1;
        bgi.pGeometries = &geom;
        bgi.scratchData.deviceAddress = (tlasScratchBuf.deviceAddress + 255) & ~VkDeviceAddress(255);

        VkAccelerationStructureBuildRangeInfoKHR range{};
        range.primitiveCount = outCount;
        const VkAccelerationStructureBuildRangeInfoKHR* pRange = &range;

        if (externalCmd) {
            vk->vkCmdBuildAccelerationStructuresKHR(externalCmd, 1, &bgi, &pRange);
            VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            mb.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
            mb.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
            vk->vkCmdPipelineBarrier(externalCmd,
                VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                0, 1, &mb, 0, nullptr, 0, nullptr);
        } else {
            submitOneShot([&](VkCommandBuffer cmd) {
                vk->vkCmdBuildAccelerationStructuresKHR(cmd, 1, &bgi, &pRange);
            });
        }
    }

    void shutdown() {
        if (!vk || !device) return;
        if (tlas) { vk->vkDestroyAccelerationStructureKHR(device, tlas, nullptr); tlas = VK_NULL_HANDLE; }
        destroyRtBuffer(tlasBuf);
        destroyRtBuffer(tlasInstBuf);
        destroyRtBuffer(tlasScratchBuf);
        destroyRtBuffer(normalBuf);
        destroyRtBuffer(meshAttrBuf);
        for (int i = 0; i < 3; ++i) {
            if (blas[i]) { vk->vkDestroyAccelerationStructureKHR(device, blas[i], nullptr); blas[i] = VK_NULL_HANDLE; }
            destroyRtBuffer(blasBuf[i]);
        }
        for (int c = 0; c < ScatterSystem::NUM_GRASS_CLUSTERS; ++c) {
            if (grassBlas[c]) { vk->vkDestroyAccelerationStructureKHR(device, grassBlas[c], nullptr); grassBlas[c] = VK_NULL_HANDLE; }
            destroyRtBuffer(grassBlasBuf[c]);
            destroyRtBuffer(grassVertBuf[c]);
            destroyRtBuffer(grassIdxBuf[c]);
            destroyRtBuffer(grassScratchBuf[c]);
        }
        for (auto& cm : customMeshes) {
            if (cm.blas) { vk->vkDestroyAccelerationStructureKHR(device, cm.blas, nullptr); cm.blas = VK_NULL_HANDLE; }
            destroyRtBuffer(cm.blasBuf);
        }
        customMeshes.clear();
    }
};

} // namespace aether
