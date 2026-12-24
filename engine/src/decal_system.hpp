#pragma once
#include "math_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace aether {

struct DecalDef {
    std::string name = "decal";
    Vec3 position{0.0f, 0.02f, 0.0f};
    Vec3 size{2.0f, 0.25f, 2.0f};   // Full OBB extents (local [-0.5, 0.5]^3)
    Vec3 rotation{0.0f, 0.0f, 0.0f};
    Vec3 albedo{0.18f, 0.20f, 0.16f};
    float opacity = 0.85f;
    float roughness = 0.03f;
    float metallic = 0.0f;
    int blendFlags = 7;             // bit0=albedo, bit1=normal, bit2=roughness, bit3=puddle(flat normal+wet)
    int albedoTexIdx = -1;
    int normalTexIdx = -1;
    int roughTexIdx  = -1;
};

// GPU OBB Projected Decal (112 bytes, std430, binding 39)
struct alignas(16) GpuDecal {
    Mat4 invModel;             // World -> Local OBB space [-0.5, 0.5]^3
    Vec4 color_opacity;        // rgb = albedo tint, w = opacity
    Vec4 texIndices_flags;     // x = albedoTexIdx, y = normalTexIdx, z = roughTexIdx, w = blendFlags
    Vec4 rough_metal_pad;      // x = roughness, y = metallic, z = edgeFade, w = unused
};
static_assert(sizeof(GpuDecal) == 112, "GpuDecal must be 112 bytes");

class DecalSystem {
public:
    static constexpr size_t MAX_DECALS = 64;
    bool enabled = true;
    float globalOpacity = 1.0f;

    static Mat4 buildInvObbMatrix(const Vec3& pos, const Vec3& rot, const Vec3& size) {
        Vec3 s(std::max(size.x, 0.01f), std::max(size.y, 0.01f), std::max(size.z, 0.01f));
        float cx = std::cos(rot.x), sx = std::sin(rot.x);
        float cy = std::cos(rot.y), sy = std::sin(rot.y);
        float cz = std::cos(rot.z), sz = std::sin(rot.z);
        float r00 = cz * cy, r01 = cz * sy * sx - sz * cx, r02 = cz * sy * cx + sz * sx;
        float r10 = sz * cy, r11 = sz * sy * sx + cz * cx, r12 = sz * sy * cx - cz * sx;
        float r20 = -sy,     r21 = cy * sx,                r22 = cy * cx;

        Mat4 m{};
        m.m[0] = r00 * s.x; m.m[4] = r01 * s.y; m.m[8]  = r02 * s.z; m.m[12] = pos.x;
        m.m[1] = r10 * s.x; m.m[5] = r11 * s.y; m.m[9]  = r12 * s.z; m.m[13] = pos.y;
        m.m[2] = r20 * s.x; m.m[6] = r21 * s.y; m.m[10] = r22 * s.z; m.m[14] = pos.z;
        m.m[3] = 0.0f;      m.m[7] = 0.0f;      m.m[11] = 0.0f;      m.m[15] = 1.0f;
        return Mat4::inverse(m);
    }

    static std::vector<DecalDef> makeDefaultShowcaseDecals() {
        std::vector<DecalDef> out;
        // 1. Mirror-glossy water puddle near Pool Atrium doorway (demonstrates true PT reflections!)
        DecalDef puddle;
        puddle.name = "pool_doorway_puddle";
        puddle.position = Vec3(-10.5f, 0.02f, 0.4f);
        puddle.size = Vec3(3.4f, 0.30f, 2.8f);
        puddle.albedo = Vec3(0.45f, 0.48f, 0.50f);
        puddle.opacity = 0.92f;
        puddle.roughness = 0.015f;
        puddle.metallic = 0.0f;
        puddle.blendFlags = 15; // albedo + normal + roughness + puddle
        out.push_back(puddle);

        // 2. Second wet puddle in the main hall near the chrome sphere
        DecalDef puddle2;
        puddle2.name = "hall_puddle";
        puddle2.position = Vec3(-2.2f, 0.02f, 2.5f);
        puddle2.size = Vec3(2.8f, 0.30f, 2.3f);
        puddle2.albedo = Vec3(0.48f, 0.50f, 0.52f);
        puddle2.opacity = 0.88f;
        puddle2.roughness = 0.02f;
        puddle2.metallic = 0.0f;
        puddle2.blendFlags = 15;
        out.push_back(puddle2);

        // 3. Architectural moss/wear patch near skylight base
        DecalDef moss;
        moss.name = "skylight_moss";
        moss.position = Vec3(3.5f, 0.02f, -3.5f);
        moss.size = Vec3(2.6f, 0.30f, 2.6f);
        moss.albedo = Vec3(0.16f, 0.28f, 0.12f);
        moss.opacity = 0.72f;
        moss.roughness = 0.85f;
        moss.metallic = 0.0f;
        moss.blendFlags = 5; // albedo + roughness
        out.push_back(moss);

        return out;
    }

    static void packGpuDecals(const std::vector<DecalDef>& decals, std::vector<GpuDecal>& outGpu, float opacityScale = 1.0f) {
        outGpu.clear();
        size_t n = std::min(decals.size(), MAX_DECALS);
        outGpu.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            const auto& d = decals[i];
            GpuDecal g{};
            g.invModel = buildInvObbMatrix(d.position, d.rotation, d.size);
            g.color_opacity = Vec4(d.albedo, std::clamp(d.opacity * opacityScale, 0.0f, 1.0f));
            g.texIndices_flags = Vec4(float(d.albedoTexIdx), float(d.normalTexIdx), float(d.roughTexIdx), float(d.blendFlags));
            g.rough_metal_pad = Vec4(d.roughness, d.metallic, 0.25f, 0.0f);
            outGpu.push_back(g);
        }
    }
};

} // namespace aether
