#pragma once
// VERO Engine v0.6.1 — XPBD 2D Cloth Solver (Flags, Curtains, Tarps) + Wind + breakTension Tearing + BLAS Refit Mesh
#include "physics_world.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace vero {

struct ClothParticle {
    Vec3 pos{0.0f, 0.0f, 0.0f};
    Vec3 prevPos{0.0f, 0.0f, 0.0f};
    Vec3 vel{0.0f, 0.0f, 0.0f};
    float invMass = 1.0f; // 0 = pinned
};

struct ClothConstraint {
    uint32_t a = 0;
    uint32_t b = 0;
    float restLen = 0.2f;
    float compliance = 0.0005f;
    bool broken = false;
};

struct ClothMeshData {
    std::vector<Vec3> positions;
    std::vector<Vec3> prevPositions; // for gbuffer.comp Object Motion Vectors
    std::vector<Vec3> normals;
    std::vector<uint32_t> indices;
};

struct ClothConfig {
    int widthVerts = 12;
    int heightVerts = 10;
    float widthM = 2.4f;
    float heightM = 1.8f;
    bool pinTopEdge = true;
    bool pinTopCornersOnly = false;
    float breakTension = 0.0f; // 0 = unbreakable; >0 = max stretch ratio / tension before tearing
    float damping = 0.992f;
};

struct ClothInstance {
    uint32_t entityId = 0;
    ClothConfig cfg;
    std::vector<ClothParticle> particles;
    std::vector<ClothConstraint> constraints;
    ClothMeshData mesh;
    uint32_t tornConstraintCount = 0;
};

class XpbdClothSolver final : public ICustomSolver {
public:
    std::unordered_map<uint32_t, ClothInstance> cloths;
    Vec3 gravity{0.0f, -9.81f, 0.0f};
    Vec3 wind{2.0f, 0.0f, 0.5f};

    const char* name() const override { return "XpbdClothSolver"; }

    ClothInstance& createCloth(uint32_t entityId, const Vec3& origin, const ClothConfig& cfg) {
        ClothInstance ci{};
        ci.entityId = entityId;
        ci.cfg = cfg;
        int w = std::clamp(cfg.widthVerts, 3, 48);
        int h = std::clamp(cfg.heightVerts, 3, 48);
        ci.cfg.widthVerts = w;
        ci.cfg.heightVerts = h;
        ci.particles.resize(size_t(w) * size_t(h));

        float dx = cfg.widthM / float(w - 1);
        float dy = cfg.heightM / float(h - 1);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                size_t i = size_t(y) * size_t(w) + size_t(x);
                Vec3 p{origin.x + float(x) * dx, origin.y - float(y) * dy, origin.z};
                ci.particles[i].pos = p;
                ci.particles[i].prevPos = p;
                ci.particles[i].vel = {0, 0, 0};
                bool pinned = false;
                if (y == 0) {
                    if (cfg.pinTopCornersOnly) pinned = (x == 0 || x == w - 1);
                    else if (cfg.pinTopEdge) pinned = true;
                }
                ci.particles[i].invMass = pinned ? 0.0f : 1.0f;
            }
        }

        auto addEdge = [&](int x0, int y0, int x1, int y1, float compliance) {
            uint32_t a = uint32_t(y0 * w + x0);
            uint32_t b = uint32_t(y1 * w + x1);
            Vec3 d = ci.particles[b].pos - ci.particles[a].pos;
            float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            ci.constraints.push_back({a, b, len, compliance, false});
        };

        // Structural + shear + bending constraints
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (x + 1 < w) addEdge(x, y, x + 1, y, 0.0002f);
                if (y + 1 < h) addEdge(x, y, x, y + 1, 0.0002f);
                if (x + 1 < w && y + 1 < h) {
                    addEdge(x, y, x + 1, y + 1, 0.001f);
                    addEdge(x + 1, y, x, y + 1, 0.001f);
                }
                if (x + 2 < w) addEdge(x, y, x + 2, y, 0.004f);
                if (y + 2 < h) addEdge(x, y, x, y + 2, 0.004f);
            }
        }

        rebuildMesh(ci);
        cloths[entityId] = std::move(ci);
        return cloths[entityId];
    }

    void stepCloth(ClothInstance& ci, float dt, float floorY = 0.0f, float elapsed = 0.0f) {
        const int substeps = 6;
        float h = std::clamp(dt, 1e-4f, 0.033f) / float(substeps);
        ci.mesh.prevPositions = ci.mesh.positions;

        for (int s = 0; s < substeps; ++s) {
            // 1. Predict positions with gravity + fluttering wind
            for (size_t i = 0; i < ci.particles.size(); ++i) {
                auto& p = ci.particles[i];
                if (p.invMass <= 0.0f) continue;
                float gust = 0.7f + 0.3f * std::sin(elapsed * 3.1f + p.pos.x * 1.4f + p.pos.y * 0.9f);
                Vec3 acc = gravity + wind * gust;
                p.vel = (p.vel + acc * h) * ci.cfg.damping;
                p.prevPos = p.pos;
                p.pos = p.pos + p.vel * h;
            }

            // 2. Solve distance constraints + breakTension tearing
            for (auto& c : ci.constraints) {
                if (c.broken) continue;
                auto& pa = ci.particles[c.a];
                auto& pb = ci.particles[c.b];
                float wSum = pa.invMass + pb.invMass;
                if (wSum <= 0.0f) continue;

                Vec3 diff = pb.pos - pa.pos;
                float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
                if (dist < 1e-6f) continue;

                float stretch = dist - c.restLen;
                if (ci.cfg.breakTension > 0.0f && stretch > c.restLen * ci.cfg.breakTension) {
                    c.broken = true;
                    ci.tornConstraintCount++;
                    continue;
                }

                float alpha = c.compliance / (h * h);
                float lambda = -stretch / (wSum + alpha);
                Vec3 corr = (diff * (1.0f / dist)) * lambda;
                if (pa.invMass > 0.0f) pa.pos = pa.pos - corr * pa.invMass;
                if (pb.invMass > 0.0f) pb.pos = pb.pos + corr * pb.invMass;
            }

            // 3. Floor collision + velocity update
            for (auto& p : ci.particles) {
                if (p.invMass <= 0.0f) continue;
                if (p.pos.y < floorY + 0.02f) {
                    p.pos.y = floorY + 0.02f;
                }
                p.vel = (p.pos - p.prevPos) * (1.0f / h);
            }
        }

        rebuildMesh(ci);
    }

    void step(float dt, ECSWorld& world, IPhysicsBackend& backend) override {
        (void)world; (void)backend;
        elapsed_ += dt;
        for (auto& [id, ci] : cloths) {
            stepCloth(ci, dt, 0.0f, elapsed_);
        }
    }

    static void rebuildMesh(ClothInstance& ci) {
        int w = ci.cfg.widthVerts;
        int h = ci.cfg.heightVerts;
        size_t n = ci.particles.size();
        ci.mesh.positions.resize(n);
        ci.mesh.normals.assign(n, {0.0f, 0.0f, 0.0f});
        for (size_t i = 0; i < n; ++i) ci.mesh.positions[i] = ci.particles[i].pos;
        if (ci.mesh.prevPositions.size() != n) ci.mesh.prevPositions = ci.mesh.positions;

        ci.mesh.indices.clear();
        ci.mesh.indices.reserve(size_t(w - 1) * size_t(h - 1) * 6);
        auto accumTri = [&](uint32_t a, uint32_t b, uint32_t c) {
            ci.mesh.indices.push_back(a); ci.mesh.indices.push_back(b); ci.mesh.indices.push_back(c);
            Vec3 e1 = ci.mesh.positions[b] - ci.mesh.positions[a];
            Vec3 e2 = ci.mesh.positions[c] - ci.mesh.positions[a];
            Vec3 fn = aether::cross(e1, e2);
            ci.mesh.normals[a] += fn; ci.mesh.normals[b] += fn; ci.mesh.normals[c] += fn;
        };
        for (int y = 0; y < h - 1; ++y) {
            for (int x = 0; x < w - 1; ++x) {
                uint32_t i00 = uint32_t(y * w + x);
                uint32_t i10 = uint32_t(y * w + (x + 1));
                uint32_t i01 = uint32_t((y + 1) * w + x);
                uint32_t i11 = uint32_t((y + 1) * w + (x + 1));
                accumTri(i00, i10, i11);
                accumTri(i00, i11, i01);
            }
        }
        for (auto& nm : ci.mesh.normals) {
            float l = aether::length(nm);
            nm = (l > 1e-5f) ? (nm * (1.0f / l)) : Vec3{0.0f, 0.0f, 1.0f};
        }
    }

private:
    float elapsed_ = 0.0f;
};

} // namespace vero
