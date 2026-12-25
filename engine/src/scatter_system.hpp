#pragma once
#include "math_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace aether {

struct ScatterBlockDef {
    std::string id = "scatter";
    std::string mesh = "grass_cluster"; // "grass_cluster" or path to .glb
    Vec3 areaMin{-9.0f, -1.0f, -9.0f};
    Vec3 areaMax{ 9.0f,  5.0f,  9.0f};
    float density = 0.45f;              // instances per m^2
    float scaleMin = 0.8f;
    float scaleMax = 1.35f;
    float rotMin = 0.0f;
    float rotMax = 6.2831853f;
    uint32_t seed = 1337;
    float maxDist = 22.0f;              // 15..25m camera culling radius
    std::string material = "grass_blade";
};

struct ScatterInstance {
    Vec3 position{0, 0, 0};
    float yaw = 0.0f;
    float scale = 1.0f;
    int clusterIndex = 0;   // 0..3 for procedural grass clusters, or custom mesh slot
    int materialId = 0;
    float maxDist = 22.0f;
    bool isGrass = true;
};

struct GrassClusterGeo {
    std::vector<float> basePositions;   // Static rest-pose xyz (3 floats/vert)
    std::vector<float> animPositions;   // Wind-deformed xyz for BLAS refit
    std::vector<float> bladeHeights;    // Normalized 0..1 height along blade for wind bend
    std::vector<uint32_t> indices;      // 3 indices per triangle (opaque, no alpha-test!)
    std::vector<Vec4> triNormals;       // 3 Vec4 per triangle
};

class ScatterSystem {
public:
    static constexpr int NUM_GRASS_CLUSTERS = 4;

    bool enabled = true;
    float grassMaxDist = 20.0f; // 15..25m radius around camera
    float windStrength = 0.14f;
    float windSpeed = 2.1f;

    std::vector<ScatterInstance> instances;

    static uint32_t xorshift32(uint32_t& s) {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }

    static float randF(uint32_t& s) {
        return float(xorshift32(s) & 0x00FFFFFFu) / 16777216.0f;
    }

    // Build 1 procedural opaque grass cluster BLAS (64..112 blades, 3 triangles per blade, NO alpha-test)
    static GrassClusterGeo buildProceduralGrassCluster(int clusterIdx, int bladeCount = 84) {
        GrassClusterGeo g;
        uint32_t rng = 918273u + uint32_t(clusterIdx) * 48271u;
        const float clusterRadius = 0.65f;

        for (int b = 0; b < bladeCount; ++b) {
            float r = std::sqrt(randF(rng)) * clusterRadius;
            float a = randF(rng) * 6.2831853f;
            float bx = std::cos(a) * r;
            float bz = std::sin(a) * r;

            float yaw = randF(rng) * 6.2831853f;
            float height = 0.20f + randF(rng) * 0.24f;
            float halfW  = 0.016f + randF(rng) * 0.012f;
            float lean   = 0.04f + randF(rng) * 0.08f;

            float cy = std::cos(yaw), sy = std::sin(yaw);
            Vec3 right(cy, 0.0f, sy);
            Vec3 fwd(-sy, 0.0f, cy);
            Vec3 nrm = normalize(Vec3(fwd.x, 0.35f, fwd.z));

            // 5 vertices per blade -> 3 opaque triangles (base quad + tapered tip)
            Vec3 v0 = Vec3(bx, 0.0f, bz) - right * halfW;
            Vec3 v1 = Vec3(bx, 0.0f, bz) + right * halfW;
            Vec3 v2 = Vec3(bx, height * 0.52f, bz) - right * (halfW * 0.62f) + fwd * (lean * 0.35f);
            Vec3 v3 = Vec3(bx, height * 0.52f, bz) + right * (halfW * 0.62f) + fwd * (lean * 0.35f);
            Vec3 v4 = Vec3(bx, height, bz) + fwd * lean;

            uint32_t base = uint32_t(g.basePositions.size() / 3);
            Vec3 verts[5] = {v0, v1, v2, v3, v4};
            float hs[5]   = {0.0f, 0.0f, 0.52f, 0.52f, 1.0f};
            for (int k = 0; k < 5; ++k) {
                g.basePositions.push_back(verts[k].x);
                g.basePositions.push_back(verts[k].y);
                g.basePositions.push_back(verts[k].z);
                g.bladeHeights.push_back(hs[k]);
            }
            const uint32_t idx[9] = {0, 1, 2,  1, 3, 2,  2, 3, 4};
            for (int k = 0; k < 9; ++k) {
                g.indices.push_back(base + idx[k]);
                g.triNormals.push_back(Vec4(nrm, 0.0f));
            }
        }
        g.animPositions = g.basePositions;
        return g;
    }

    // Update vertex positions of a shared grass cluster for cheap BLAS refit wind animation
    static void animateGrassCluster(GrassClusterGeo& g, int clusterIdx, float time, float strength, float speed) {
        float phase = float(clusterIdx) * 1.5707963f; // 4 staggered phases
        float wx = std::sin(time * speed + phase) * strength;
        float wz = std::cos(time * speed * 0.77f + phase * 1.3f) * strength * 0.65f;
        size_t vc = g.bladeHeights.size();
        for (size_t i = 0; i < vc; ++i) {
            float h = g.bladeHeights[i];
            float bend = h * h;
            float bx = g.basePositions[i * 3 + 0];
            float by = g.basePositions[i * 3 + 1];
            float bz = g.basePositions[i * 3 + 2];
            float localWave = std::sin(time * speed * 1.3f + bx * 2.1f + bz * 1.7f + phase) * strength * 0.35f;
            g.animPositions[i * 3 + 0] = bx + (wx + localWave) * bend;
            g.animPositions[i * 3 + 1] = by - std::abs(wx) * 0.18f * bend;
            g.animPositions[i * 3 + 2] = bz + (wz + localWave * 0.5f) * bend;
        }
    }

    // Raycast downward against scene boxes to place scatter instances cleanly on surfaces
    void generateFromBlocks(const std::vector<ScatterBlockDef>& blocks,
                            const std::vector<GpuObject>& sceneObjs,
                            int defaultGrassMatId) {
        instances.clear();
        for (const auto& blk : blocks) {
            float w = std::max(0.1f, blk.areaMax.x - blk.areaMin.x);
            float d = std::max(0.1f, blk.areaMax.z - blk.areaMin.z);
            int targetCount = std::clamp(int(w * d * blk.density), 1, 180);
            uint32_t rng = blk.seed ? blk.seed : 1337u;

            for (int i = 0; i < targetCount; ++i) {
                float px = blk.areaMin.x + randF(rng) * w;
                float pz = blk.areaMin.z + randF(rng) * d;

                // Raycast straight down from areaMax.y against horizontal box tops
                float hitY = -1e9f;
                for (const auto& o : sceneObjs) {
                    if (int(o.pos_type.w + 0.5f) != 0) continue; // boxes
                    if (o.anim_flags.w < 0.5f) continue;         // solid only
                    float minX = o.pos_type.x - o.size_param.x;
                    float maxX = o.pos_type.x + o.size_param.x;
                    float minZ = o.pos_type.z - o.size_param.z;
                    float maxZ = o.pos_type.z + o.size_param.z;
                    float topY = o.pos_type.y + o.size_param.y;
                    if (px >= minX && px <= maxX && pz >= minZ && pz <= maxZ &&
                        topY <= blk.areaMax.y && topY >= blk.areaMin.y) {
                        if (topY > hitY && topY < 0.35f) { // floor surfaces
                            hitY = topY;
                        }
                    }
                }
                if (hitY < -1e8f) hitY = 0.0f;

                ScatterInstance inst{};
                inst.position = Vec3(px, hitY, pz);
                inst.yaw = blk.rotMin + randF(rng) * (blk.rotMax - blk.rotMin);
                inst.scale = blk.scaleMin + randF(rng) * (blk.scaleMax - blk.scaleMin);
                inst.clusterIndex = i % NUM_GRASS_CLUSTERS;
                inst.materialId = defaultGrassMatId;
                inst.maxDist = blk.maxDist;
                inst.isGrass = (blk.mesh == "grass_cluster" || blk.mesh.empty());
                instances.push_back(inst);
            }
        }
        if (!instances.empty()) {
            std::cout << "[VERO Scatter] Generated " << instances.size()
                      << " surface-snapped scatter instances across " << blocks.size() << " block(s).\n";
        }
    }
};

} // namespace aether
