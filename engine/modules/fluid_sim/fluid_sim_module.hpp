#pragma once
// VERO Engine v0.6.1 — Fluid Simulation Module (FluidVolume + BuoyancyComponent)
// Pairs with Vulkan compute shaders: fluid_advect.comp, fluid_divergence.comp,
// fluid_pressure.comp, fluid_gradient.comp. Maintains a lightweight async CPU mirror
// (64x64) for deterministic headless testing and Jolt multi-point buoyancy readback.

#include "../../src/module.hpp"
#include "../../src/math_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace vero {
using aether::Vec2;
using aether::Vec3;
using aether::Vec4;

struct FluidVolumeConfig {
    Vec3 center{0.0f, 0.5f, 0.0f};
    Vec3 extents{8.0f, 1.5f, 8.0f};   // half-extents (X, Y depth, Z)
    int resolution = 256;              // 256 or 512 on GPU; CPU readback grid 64x64
    float viscosity = 0.08f;
    float damping = 0.992f;
    float vorticity = 1.8f;
    Vec2 flowDir{0.35f, 0.0f};
    Vec3 foamColor{0.94f, 0.97f, 1.0f};
    Vec3 absorption{0.42f, 0.14f, 0.06f}; // Beer-Lambert RGB absorption
    float density = 1000.0f;
    int jacobiIterations = 16;
};

struct FluidImpulseEvent {
    Vec3 worldPos{0.0f, 0.0f, 0.0f};
    float radius = 0.6f;
    float strength = 0.45f;
    Vec2 velImpulse{0.0f, 0.0f};
    float foamBoost = 0.6f;
};

struct FluidSample {
    float surfaceY = 0.0f;
    Vec2 velocity{0.0f, 0.0f};
    float foam = 0.0f;
    float reactiveMask = 0.0f;
    bool inside = false;
};

struct BuoyancyConfig {
    std::vector<Vec3> localPoints; // 4-8 sample points; auto-generated from AABB if empty
    float buoyancyScale = 1.0f;
    float linearDrag = 2.4f;
    float angularDrag = 1.6f;
    float flowDrag = 1.8f;
};

struct BuoyancyResult {
    Vec3 totalForce{0.0f, 0.0f, 0.0f};
    Vec3 totalTorque{0.0f, 0.0f, 0.0f};
    float submergedFraction = 0.0f;
    bool inWater = false;
};

class FluidVolumeInstance {
public:
    uint32_t entityId = 0;
    FluidVolumeConfig cfg;
    static constexpr int kReadbackN = 64;

    // CPU async readback grid (mirroring RGBA16F GPU ping-pong):
    // vx, vz, height, foam
    std::vector<float> vx, vz, height, foam, div, pressure, pressureTmp, obstacle;
    std::vector<FluidImpulseEvent> pendingImpulses;

    void init(uint32_t id, const FluidVolumeConfig& c) {
        entityId = id;
        cfg = c;
        size_t sz = size_t(kReadbackN) * size_t(kReadbackN);
        vx.assign(sz, cfg.flowDir.x);
        vz.assign(sz, cfg.flowDir.y);
        height.assign(sz, 0.0f);
        foam.assign(sz, 0.0f);
        div.assign(sz, 0.0f);
        pressure.assign(sz, 0.0f);
        pressureTmp.assign(sz, 0.0f);
        obstacle.assign(sz, 0.0f);
    }

    static inline int idx(int x, int z) {
        x = std::clamp(x, 0, kReadbackN - 1);
        z = std::clamp(z, 0, kReadbackN - 1);
        return z * kReadbackN + x;
    }

    bool worldToUv(const Vec3& p, float& u, float& v) const {
        float ex = std::max(cfg.extents.x, 0.1f);
        float ez = std::max(cfg.extents.z, 0.1f);
        u = (p.x - (cfg.center.x - ex)) / (2.0f * ex);
        v = (p.z - (cfg.center.z - ez)) / (2.0f * ez);
        return (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f);
    }

    void addImpulse(const FluidImpulseEvent& imp) {
        if (pendingImpulses.size() < 128) pendingImpulses.push_back(imp);
    }

    void stampObstacleBox(const Vec3& boxCenter, const Vec3& halfExtents) {
        for (int z = 0; z < kReadbackN; ++z) {
            for (int x = 0; x < kReadbackN; ++x) {
                float u = (float(x) + 0.5f) / float(kReadbackN);
                float v = (float(z) + 0.5f) / float(kReadbackN);
                float wx = cfg.center.x - cfg.extents.x + u * 2.0f * cfg.extents.x;
                float wz = cfg.center.z - cfg.extents.z + v * 2.0f * cfg.extents.z;
                if (std::fabs(wx - boxCenter.x) <= halfExtents.x &&
                    std::fabs(wz - boxCenter.z) <= halfExtents.z) {
                    obstacle[idx(x, z)] = 1.0f;
                }
            }
        }
    }

    void step(float dt) {
        dt = std::clamp(dt, 1e-4f, 0.05f);
        const int N = kReadbackN;
        std::vector<float> nextVx(vx.size(), 0.0f);
        std::vector<float> nextVz(vz.size(), 0.0f);
        std::vector<float> nextH(height.size(), 0.0f);
        std::vector<float> nextF(foam.size(), 0.0f);

        // 1. Advection + viscosity + base flow
        for (int z = 0; z < N; ++z) {
            for (int x = 0; x < N; ++x) {
                int i = idx(x, z);
                if (obstacle[i] > 0.5f) continue;
                float bx = std::clamp(float(x) - vx[i] * dt * 2.0f, 0.0f, float(N - 1));
                float bz = std::clamp(float(z) - vz[i] * dt * 2.0f, 0.0f, float(N - 1));
                int x0 = int(bx), z0 = int(bz);
                int x1 = std::min(x0 + 1, N - 1), z1 = std::min(z0 + 1, N - 1);
                float fx = bx - float(x0), fz = bz - float(z0);
                auto bilerp = [&](const std::vector<float>& arr) {
                    float c00 = arr[idx(x0, z0)], c10 = arr[idx(x1, z0)];
                    float c01 = arr[idx(x0, z1)], c11 = arr[idx(x1, z1)];
                    return (c00 * (1 - fx) + c10 * fx) * (1 - fz) + (c01 * (1 - fx) + c11 * fx) * fz;
                };
                float avx = bilerp(vx);
                float avz = bilerp(vz);
                float ah  = bilerp(height);
                float af  = bilerp(foam);

                float lapH = 0.25f * (height[idx(x - 1, z)] + height[idx(x + 1, z)] +
                                      height[idx(x, z - 1)] + height[idx(x, z + 1)]) - ah;
                nextVx[i] = (avx + (cfg.flowDir.x - avx) * dt * 0.4f) * cfg.damping;
                nextVz[i] = (avz + (cfg.flowDir.y - avz) * dt * 0.4f) * cfg.damping;
                nextH[i]  = std::clamp((ah + lapH * 4.5f * dt) * 0.985f, -1.5f, 1.5f);
                nextF[i]  = std::max(0.0f, af * (1.0f - 0.35f * dt));
            }
        }

        // 2. Apply impulses
        for (const auto& imp : pendingImpulses) {
            float iu = 0.0f, iv = 0.0f;
            if (!worldToUv(imp.worldPos, iu, iv)) continue;
            float rUv = std::max(imp.radius / (2.0f * std::max(cfg.extents.x, 0.5f)), 0.02f);
            float invR2 = 1.0f / (rUv * rUv);
            for (int z = 0; z < N; ++z) {
                for (int x = 0; x < N; ++x) {
                    int i = idx(x, z);
                    if (obstacle[i] > 0.5f) continue;
                    float du = (float(x) + 0.5f) / float(N) - iu;
                    float dv = (float(z) + 0.5f) / float(N) - iv;
                    float w = std::exp(-(du * du + dv * dv) * invR2);
                    if (w > 0.002f) {
                        nextVx[i] += imp.velImpulse.x * w;
                        nextVz[i] += imp.velImpulse.y * w;
                        nextH[i]   = std::clamp(nextH[i] + imp.strength * w, -1.5f, 1.5f);
                        nextF[i]   = std::min(1.0f, nextF[i] + imp.foamBoost * w);
                    }
                }
            }
        }
        pendingImpulses.clear();

        // 3. Divergence
        for (int z = 0; z < N; ++z) {
            for (int x = 0; x < N; ++x) {
                int i = idx(x, z);
                if (obstacle[i] > 0.5f) { div[i] = 0.0f; continue; }
                float vL = (obstacle[idx(x - 1, z)] > 0.5f) ? -nextVx[i] : nextVx[idx(x - 1, z)];
                float vR = (obstacle[idx(x + 1, z)] > 0.5f) ? -nextVx[i] : nextVx[idx(x + 1, z)];
                float vB = (obstacle[idx(x, z - 1)] > 0.5f) ? -nextVz[i] : nextVz[idx(x, z - 1)];
                float vT = (obstacle[idx(x, z + 1)] > 0.5f) ? -nextVz[i] : nextVz[idx(x, z + 1)];
                div[i] = 0.5f * ((vR - vL) + (vT - vB));
            }
        }

        // 4. Jacobi pressure solve (12-20 iterations)
        int iters = std::clamp(cfg.jacobiIterations, 12, 20);
        std::fill(pressure.begin(), pressure.end(), 0.0f);
        for (int it = 0; it < iters; ++it) {
            for (int z = 0; z < N; ++z) {
                for (int x = 0; x < N; ++x) {
                    int i = idx(x, z);
                    if (obstacle[i] > 0.5f) { pressureTmp[i] = 0.0f; continue; }
                    float pC = pressure[i];
                    float L = (obstacle[idx(x - 1, z)] > 0.5f) ? pC : pressure[idx(x - 1, z)];
                    float R = (obstacle[idx(x + 1, z)] > 0.5f) ? pC : pressure[idx(x + 1, z)];
                    float B = (obstacle[idx(x, z - 1)] > 0.5f) ? pC : pressure[idx(x, z - 1)];
                    float T = (obstacle[idx(x, z + 1)] > 0.5f) ? pC : pressure[idx(x, z + 1)];
                    pressureTmp[i] = 0.25f * (L + R + B + T - div[i]);
                }
            }
            pressure.swap(pressureTmp);
        }

        // 5. Gradient subtract + Vorticity Confinement
        for (int z = 0; z < N; ++z) {
            for (int x = 0; x < N; ++x) {
                int i = idx(x, z);
                if (obstacle[i] > 0.5f) continue;
                float pC = pressure[i];
                float L = (obstacle[idx(x - 1, z)] > 0.5f) ? pC : pressure[idx(x - 1, z)];
                float R = (obstacle[idx(x + 1, z)] > 0.5f) ? pC : pressure[idx(x + 1, z)];
                float B = (obstacle[idx(x, z - 1)] > 0.5f) ? pC : pressure[idx(x, z - 1)];
                float T = (obstacle[idx(x, z + 1)] > 0.5f) ? pC : pressure[idx(x, z + 1)];
                nextVx[i] -= 0.5f * (R - L);
                nextVz[i] -= 0.5f * (T - B);
                float curl = 0.5f * ((nextVz[idx(x + 1, z)] - nextVz[idx(x - 1, z)]) -
                                     (nextVx[idx(x, z + 1)] - nextVx[idx(x, z - 1)]));
                nextVx[i] += cfg.vorticity * curl * 0.05f * dt;
                nextVz[i] -= cfg.vorticity * curl * 0.05f * dt;
            }
        }

        vx.swap(nextVx);
        vz.swap(nextVz);
        height.swap(nextH);
        foam.swap(nextF);
    }

    FluidSample sampleAt(const Vec3& worldPos) const {
        FluidSample s{};
        float u = 0.0f, v = 0.0f;
        if (!worldToUv(worldPos, u, v)) return s;
        float topY = cfg.center.y + cfg.extents.y;
        float botY = cfg.center.y - cfg.extents.y;
        int x = std::clamp(int(u * float(kReadbackN - 1)), 0, kReadbackN - 1);
        int z = std::clamp(int(v * float(kReadbackN - 1)), 0, kReadbackN - 1);
        int i = idx(x, z);
        s.surfaceY = topY + height[i] * 0.35f;
        s.velocity = {vx[i], vz[i]};
        s.foam = foam[i];
        float spd = std::sqrt(vx[i] * vx[i] + vz[i] * vz[i]);
        s.reactiveMask = std::clamp(s.foam * 0.8f + spd * 0.35f, 0.0f, 1.0f);
        s.inside = (worldPos.y <= s.surfaceY && worldPos.y >= botY);
        return s;
    }
};

class FluidSimModule final : public IVeroModule {
public:
    std::unordered_map<uint32_t, FluidVolumeInstance> volumes;

    std::string getName() const override { return "fluid_sim"; }
    std::string getVersion() const override { return "0.6.1"; }

    std::vector<CustomComponentDef> getCustomComponents() const override {
        aether::Json fvSchema = aether::Json::parse(R"({"resolution":256,"viscosity":0.08,"damping":0.992,"vorticity":1.8})");
        aether::Json buoySchema = aether::Json::parse(R"({"buoyancyScale":1.0,"linearDrag":2.4,"angularDrag":1.6})");

        return {
            {"FluidVolume", "2D/2.5D GPU Navier-Stokes / Shallow Water volume", fvSchema},
            {"BuoyancyComponent", "Multi-point fluid buoyancy and flow drift for Jolt RigidBody", buoySchema}
        };
    }

    FluidVolumeInstance& createOrUpdateVolume(uint32_t entityId, const FluidVolumeConfig& cfg) {
        auto it = volumes.find(entityId);
        if (it == volumes.end()) {
            FluidVolumeInstance inst;
            inst.init(entityId, cfg);
            volumes[entityId] = std::move(inst);
            return volumes[entityId];
        }
        it->second.cfg = cfg;
        return it->second;
    }

    void addWorldImpulse(const FluidImpulseEvent& imp) {
        for (auto& [id, vol] : volumes) {
            float u = 0.0f, v = 0.0f;
            if (vol.worldToUv(imp.worldPos, u, v)) {
                vol.addImpulse(imp);
            }
        }
    }

    FluidSample sampleWorld(const Vec3& worldPos) const {
        for (const auto& [id, vol] : volumes) {
            FluidSample s = vol.sampleAt(worldPos);
            if (s.inside) return s;
        }
        return FluidSample{};
    }

    // Evaluate multi-point buoyancy (4-8 points, auto-generated from halfExtents if empty)
    BuoyancyResult computeBuoyancy(const Vec3& bodyPos, const Vec3& halfExtents,
                                   const Vec3& bodyVel, float bodyMass,
                                   const BuoyancyConfig& bcfg) const {
        BuoyancyResult res{};
        if (volumes.empty()) return res;

        std::vector<Vec3> pts = bcfg.localPoints;
        if (pts.empty()) {
            // Auto-generate 8 corners of AABB
            for (int sx = -1; sx <= 1; sx += 2)
                for (int sy = -1; sy <= 1; sy += 2)
                    for (int sz = -1; sz <= 1; sz += 2)
                        pts.push_back({sx * halfExtents.x * 0.85f,
                                       sy * halfExtents.y * 0.85f,
                                       sz * halfExtents.z * 0.85f});
        }

        int submergedCount = 0;
        float perPointWeight = 1.0f / float(pts.size());
        for (const Vec3& lp : pts) {
            Vec3 wp = bodyPos + lp;
            FluidSample fs = sampleWorld(wp);
            if (!fs.inside) continue;
            submergedCount++;
            float depth = std::clamp(fs.surfaceY - wp.y, 0.0f, 2.0f);
            // Upward Archimedes force + flow drift + linear drag
            float upForce = bodyMass * 9.81f * 1.45f * bcfg.buoyancyScale * perPointWeight * (0.4f + depth * 1.35f);
            Vec3 flowVel{fs.velocity.x, 0.0f, fs.velocity.y};
            Vec3 relVel = flowVel - bodyVel;
            Vec3 dragForce = relVel * (bcfg.linearDrag * bodyMass * perPointWeight);
            Vec3 ptForce{dragForce.x + fs.velocity.x * bcfg.flowDrag * bodyMass * perPointWeight,
                         upForce + dragForce.y,
                         dragForce.z + fs.velocity.y * bcfg.flowDrag * bodyMass * perPointWeight};
            res.totalForce = res.totalForce + ptForce;
            // Torque = r x F
            Vec3 torque{
                lp.y * ptForce.z - lp.z * ptForce.y,
                lp.z * ptForce.x - lp.x * ptForce.z,
                lp.x * ptForce.y - lp.y * ptForce.x
            };
            res.totalTorque = res.totalTorque + torque * 0.35f;
        }

        res.submergedFraction = float(submergedCount) / float(pts.size());
        res.inWater = (submergedCount > 0);
        return res;
    }

    void onTick(ModuleContext& ctx) override {
        float dt = (ctx.dt > 0.0f) ? ctx.dt : (1.0f / 60.0f);
        for (auto& [id, vol] : volumes) {
            vol.step(dt);
        }
    }
};

} // namespace vero
