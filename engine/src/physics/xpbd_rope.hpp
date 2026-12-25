#pragma once
#include "physics_world.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace vero {

struct RopeParticle {
    Vec3 pos{0.0f, 0.0f, 0.0f};
    Vec3 prevPos{0.0f, 0.0f, 0.0f};
    Vec3 vel{0.0f, 0.0f, 0.0f};
    float invMass = 1.0f; // 0 = pinned
};

struct RopeCylinderMesh {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<uint32_t> indices;
};

struct RopeInstance {
    uint32_t entityId = 0;
    std::vector<RopeParticle> particles;
    float segLen = 0.25f;
    float radius = 0.035f;
    float breakTension = 0.0f;
    std::vector<bool> brokenSegments;
    uint32_t tornSegmentCount = 0;
    RopeCylinderMesh mesh;
};

// Lightweight C++ XPBD Rope / Cable Solver with 8-16 substeps/frame,
// per-substep Jolt sphereCast collision (never tunnels through floors),
// static/dynamic body pinning, and procedural cylinder mesh output for BLAS refit.
class XpbdRopeSolver final : public ICustomSolver {
public:
    std::unordered_map<uint32_t, RopeInstance> ropes;
    Vec3 gravity{0.0f, -9.81f, 0.0f};

    const char* name() const override { return "XpbdRopeSolver"; }

    void ensureRope(Entity& e) {
        if (ropes.find(e.id) != ropes.end()) return;
        RopeInstance ri{};
        ri.entityId = e.id;
        int n = std::clamp(e.rope.segmentCount, 4, 64) + 1;
        ri.segLen = std::max(0.05f, e.rope.totalLength / float(n - 1));
        ri.radius = std::max(0.01f, e.rope.radius);
        ri.particles.resize(n);
        ri.breakTension = e.rope.breakTension;
        ri.brokenSegments.assign(size_t(n - 1), false);
        Vec3 start = e.transform.position;
        Vec3 end = start + e.rope.endOffset;
        for (int i = 0; i < n; ++i) {
            float t = float(i) / float(n - 1);
            Vec3 p = start + (end - start) * t;
            ri.particles[i].pos = p;
            ri.particles[i].prevPos = p;
            ri.particles[i].vel = {0, 0, 0};
            ri.particles[i].invMass = 1.0f;
        }
        if (e.rope.pinStart) ri.particles.front().invMass = 0.0f;
        if (e.rope.pinEnd)   ri.particles.back().invMass = 0.0f;
        buildCylinderMesh(ri, 6);
        e.rope.ropeHandle = e.id;
        ropes[e.id] = std::move(ri);
    }

    void step(float dt, ECSWorld& ecs, IPhysicsBackend& collisionWorld) override {
        if (dt <= 0.0f) return;
        for (auto& e : ecs.entities) {
            if (!e.active || !e.rope.enabled) continue;
            ensureRope(e);
            auto& rope = ropes[e.id];
            int substeps = std::clamp(e.rope.substeps, 8, 16);
            float h = dt / float(substeps);
            float distCompliance = (1.0f - std::clamp(e.rope.stiffness, 0.1f, 1.0f)) * 0.001f;
            float bendCompliance = (1.0f - std::clamp(e.rope.bendStiffness, 0.0f, 1.0f)) * 0.02f;

            // Optional pinning to static or dynamic Jolt entities
            Vec3 startPinPos = e.transform.position;
            if (!e.rope.pinStartEntityId.empty()) {
                if (auto* target = ecs.findByUid(e.rope.pinStartEntityId)) {
                    startPinPos = target->transform.position;
                }
            }
            Vec3 endPinPos = e.transform.position + e.rope.endOffset;
            if (!e.rope.pinEndEntityId.empty()) {
                if (auto* target = ecs.findByUid(e.rope.pinEndEntityId)) {
                    endPinPos = target->transform.position;
                }
            }

            size_t N = rope.particles.size();
            for (int s = 0; s < substeps; ++s) {
                // 1. Predict positions
                for (size_t i = 0; i < N; ++i) {
                    auto& pt = rope.particles[i];
                    pt.prevPos = pt.pos;
                    if (pt.invMass <= 0.0f) continue;
                    pt.vel = pt.vel + gravity * h;
                    pt.vel = pt.vel * 0.998f; // gentle air damping
                    pt.pos = pt.pos + pt.vel * h;
                }
                if (e.rope.pinStart) {
                    rope.particles.front().pos = startPinPos;
                    rope.particles.front().invMass = 0.0f;
                }
                if (e.rope.pinEnd) {
                    rope.particles.back().pos = endPinPos;
                    rope.particles.back().invMass = 0.0f;
                }

                // 2. XPBD Distance constraints
                float alphaD = distCompliance / (h * h);
                for (size_t i = 0; i + 1 < N; ++i) {
                    auto& p0 = rope.particles[i];
                    auto& p1 = rope.particles[i + 1];
                    float w = p0.invMass + p1.invMass;
                    if (w <= 0.0f) continue;
                    Vec3 diff = p1.pos - p0.pos;
                    float len = aether::length(diff);
                    if (len < 1e-6f) continue;
                    float C = len - rope.segLen;
                    Vec3 corr = (diff / len) * (-C / (w + alphaD));
                    p0.pos = p0.pos - corr * p0.invMass;
                    p1.pos = p1.pos + corr * p1.invMass;
                }

                // 3. XPBD Bending constraints (i, i+2)
                float alphaB = bendCompliance / (h * h);
                float restBend = rope.segLen * 2.0f;
                for (size_t i = 0; i + 2 < N; ++i) {
                    auto& p0 = rope.particles[i];
                    auto& p2 = rope.particles[i + 2];
                    float w = p0.invMass + p2.invMass;
                    if (w <= 0.0f) continue;
                    Vec3 diff = p2.pos - p0.pos;
                    float len = aether::length(diff);
                    if (len < 1e-6f || len >= restBend) continue;
                    float C = len - restBend;
                    Vec3 corr = (diff / len) * (-C * 0.35f / (w + alphaB));
                    p0.pos = p0.pos - corr * p0.invMass;
                    p2.pos = p2.pos + corr * p2.invMass;
                }

                // 4. Per-substep collision against Jolt world via sphereCast + floor clamp
                for (size_t i = 0; i < N; ++i) {
                    auto& pt = rope.particles[i];
                    if (pt.invMass <= 0.0f) continue;
                    Vec3 delta = pt.pos - pt.prevPos;
                    float moveLen = aether::length(delta);
                    if (moveLen > 1e-5f) {
                        RayHit hit = collisionWorld.sphereCast(pt.prevPos, delta, rope.radius, moveLen);
                        if (hit.hit) {
                            pt.pos = hit.point + hit.normal * 0.002f;
                        }
                    }
                    // Extra floor guard (matches Jolt static floor at y=0)
                    if (pt.pos.y < rope.radius) {
                        pt.pos.y = rope.radius;
                    }
                    pt.vel = (pt.pos - pt.prevPos) / h;
                }
            }

            buildCylinderMesh(rope, 6);
        }
    }

    static void buildCylinderMesh(RopeInstance& rope, int radialSides) {
        size_t N = rope.particles.size();
        rope.mesh.positions.clear();
        rope.mesh.normals.clear();
        rope.mesh.indices.clear();
        if (N < 2) return;

        rope.mesh.positions.reserve(N * radialSides);
        rope.mesh.normals.reserve(N * radialSides);
        constexpr float TWO_PI = 6.28318530718f;

        for (size_t i = 0; i < N; ++i) {
            Vec3 tang = (i + 1 < N) ? (rope.particles[i + 1].pos - rope.particles[i].pos)
                                    : (rope.particles[i].pos - rope.particles[i - 1].pos);
            float tl = aether::length(tang);
            tang = (tl > 1e-5f) ? (tang / tl) : Vec3(0.0f, -1.0f, 0.0f);
            Vec3 up = (std::abs(tang.y) < 0.95f) ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(1.0f, 0.0f, 0.0f);
            Vec3 right = aether::normalize(aether::cross(up, tang));
            Vec3 bitang = aether::cross(tang, right);

            for (int k = 0; k < radialSides; ++k) {
                float a = TWO_PI * float(k) / float(radialSides);
                Vec3 n = right * std::cos(a) + bitang * std::sin(a);
                rope.mesh.normals.push_back(n);
                rope.mesh.positions.push_back(rope.particles[i].pos + n * rope.radius);
            }
        }
        for (size_t i = 0; i + 1 < N; ++i) {
            for (int k = 0; k < radialSides; ++k) {
                uint32_t kNext = uint32_t((k + 1) % radialSides);
                uint32_t a = uint32_t(i * radialSides + k);
                uint32_t b = uint32_t(i * radialSides + kNext);
                uint32_t c = uint32_t((i + 1) * radialSides + k);
                uint32_t d = uint32_t((i + 1) * radialSides + kNext);
                rope.mesh.indices.push_back(a); rope.mesh.indices.push_back(c); rope.mesh.indices.push_back(b);
                rope.mesh.indices.push_back(b); rope.mesh.indices.push_back(c); rope.mesh.indices.push_back(d);
            }
        }
    }
};

} // namespace vero
