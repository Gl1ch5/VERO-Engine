#pragma once
// VERO Engine v0.6.0 — DebugDraw Wireframe Primitives (Lines, Boxes, Spheres, Rays)

#include <cmath>
#include <cstdint>
#include <vector>
#include "math_types.hpp"

namespace vero {

using aether::Vec3;

struct DebugLine {
    Vec3 a;
    Vec3 b;
    uint32_t abgrColor = 0xFF00FF88; // IM_COL32(r,g,b,a)
    float thickness = 1.5f;
};

class DebugDraw {
public:
    bool enabled = true;
    bool showColliders = false;
    std::vector<DebugLine> lines;

    static uint32_t packColor(float r, float g, float b, float a = 1.0f) {
        auto cl = [](float v) -> uint32_t {
            if (v < 0.0f) v = 0.0f;
            if (v > 1.0f) v = 1.0f;
            return static_cast<uint32_t>(v * 255.0f + 0.5f);
        };
        return (cl(a) << 24) | (cl(b) << 16) | (cl(g) << 8) | cl(r);
    }

    void clear() { lines.clear(); }

    void addLine(const Vec3& a, const Vec3& b, uint32_t color = 0xFF00FF88, float thickness = 1.5f) {
        if (!enabled) return;
        lines.push_back({a, b, color, thickness});
    }

    void addRay(const Vec3& origin, const Vec3& dir, float length = 2.0f, uint32_t color = 0xFF00D4FF) {
        addLine(origin, {origin.x + dir.x * length, origin.y + dir.y * length, origin.z + dir.z * length}, color, 2.0f);
    }

    void addBox(const Vec3& center, const Vec3& halfExtents, uint32_t color = 0xFF44FF44, float thickness = 1.5f) {
        if (!enabled) return;
        Vec3 c[8];
        for (int i = 0; i < 8; ++i) {
            c[i] = {
                center.x + ((i & 1) ? halfExtents.x : -halfExtents.x),
                center.y + ((i & 2) ? halfExtents.y : -halfExtents.y),
                center.z + ((i & 4) ? halfExtents.z : -halfExtents.z)
            };
        }
        static const int edges[12][2] = {
            {0,1},{2,3},{4,5},{6,7},
            {0,2},{1,3},{4,6},{5,7},
            {0,4},{1,5},{2,6},{3,7}
        };
        for (auto& e : edges) addLine(c[e[0]], c[e[1]], color, thickness);
    }

    void addSphere(const Vec3& center, float radius, uint32_t color = 0xFFFFAA00, int segments = 16) {
        if (!enabled || radius <= 0.0f) return;
        const float twoPi = 6.28318530718f;
        for (int i = 0; i < segments; ++i) {
            float a0 = (twoPi * i) / segments;
            float a1 = (twoPi * (i + 1)) / segments;
            float c0 = std::cos(a0) * radius, s0 = std::sin(a0) * radius;
            float c1 = std::cos(a1) * radius, s1 = std::sin(a1) * radius;
            addLine({center.x + c0, center.y, center.z + s0}, {center.x + c1, center.y, center.z + s1}, color);
            addLine({center.x + c0, center.y + s0, center.z}, {center.x + c1, center.y + s1, center.z}, color);
            addLine({center.x, center.y + c0, center.z + s0}, {center.x, center.y + c1, center.z + s1}, color);
        }
    }

    // Project world point using column-major 4x4 ViewProj matrix to screen coordinates
    static bool projectPoint(const Vec3& p, const float vp[16], float screenW, float screenH, float& outX, float& outY) {
        float cx = vp[0]*p.x + vp[4]*p.y + vp[8]*p.z  + vp[12];
        float cy = vp[1]*p.x + vp[5]*p.y + vp[9]*p.z  + vp[13];
        float cw = vp[3]*p.x + vp[7]*p.y + vp[11]*p.z + vp[15];
        if (cw <= 0.001f) return false;
        float nx = cx / cw;
        float ny = cy / cw;
        outX = (nx * 0.5f + 0.5f) * screenW;
        outY = (0.5f - ny * 0.5f) * screenH;
        return true;
    }
};

} // namespace vero
