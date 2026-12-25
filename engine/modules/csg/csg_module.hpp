#pragma once
// VERO Engine v0.6.1 — Isolated CSG Module (Godot-style BSP Constructive Solid Geometry)
// Zero external dependencies; compiles cleanly with zig c++ -target x86_64-windows-gnu & GCC/Clang.

#include "../../src/module.hpp"
#include "../../src/math_types.hpp"
#include "../../src/ecs.hpp"
#include "../../src/logger.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace vero::csg {

using aether::Vec2;
using aether::Vec3;
using aether::Mat4;
using aether::dot;
using aether::cross;
using aether::normalize;
using aether::length;

struct CsgVertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
};

struct CsgPlane {
    Vec3 normal{0, 1, 0};
    float w = 0.0f;

    CsgPlane() = default;
    CsgPlane(const Vec3& n, float dist) : normal(n), w(dist) {}

    static CsgPlane fromPoints(const Vec3& a, const Vec3& b, const Vec3& c) {
        Vec3 n = cross(b - a, c - a);
        float len = length(n);
        if (len < 1e-6f) return CsgPlane({0, 1, 0}, 0.0f);
        n = n * (1.0f / len);
        return CsgPlane(n, dot(n, a));
    }

    void flip() {
        normal = normal * -1.0f;
        w = -w;
    }
};

struct CsgPoly {
    std::vector<CsgVertex> verts;
    CsgPlane plane;

    CsgPoly() = default;
    explicit CsgPoly(std::vector<CsgVertex> v) : verts(std::move(v)) {
        if (verts.size() >= 3) {
            plane = CsgPlane::fromPoints(verts[0].pos, verts[1].pos, verts[2].pos);
        }
    }

    void flip() {
        std::reverse(verts.begin(), verts.end());
        for (auto& v : verts) v.normal = v.normal * -1.0f;
        plane.flip();
    }
};

inline CsgVertex lerpVert(const CsgVertex& a, const CsgVertex& b, float t) {
    CsgVertex r;
    r.pos = a.pos + (b.pos - a.pos) * t;
    Vec3 n = a.normal + (b.normal - a.normal) * t;
    float nl = length(n);
    r.normal = (nl > 1e-6f) ? (n * (1.0f / nl)) : a.normal;
    r.uv = {a.uv.x + (b.uv.x - a.uv.x) * t, a.uv.y + (b.uv.y - a.uv.y) * t};
    return r;
}

inline void splitPolygon(const CsgPlane& plane, const CsgPoly& poly,
                         std::vector<CsgPoly>& coplanarFront,
                         std::vector<CsgPoly>& coplanarBack,
                         std::vector<CsgPoly>& front,
                         std::vector<CsgPoly>& back) {
    constexpr float EPS = 1e-4f;
    enum { COPLANAR = 0, FRONT = 1, BACK = 2, SPANNING = 3 };

    int polyType = 0;
    std::vector<int> types(poly.verts.size(), COPLANAR);
    for (size_t i = 0; i < poly.verts.size(); ++i) {
        float t = dot(plane.normal, poly.verts[i].pos) - plane.w;
        int tp = (t < -EPS) ? BACK : (t > EPS ? FRONT : COPLANAR);
        polyType |= tp;
        types[i] = tp;
    }

    switch (polyType) {
        case COPLANAR:
            if (dot(plane.normal, poly.plane.normal) > 0.0f) coplanarFront.push_back(poly);
            else coplanarBack.push_back(poly);
            break;
        case FRONT:
            front.push_back(poly);
            break;
        case BACK:
            back.push_back(poly);
            break;
        case SPANNING: {
            std::vector<CsgVertex> f, b;
            for (size_t i = 0; i < poly.verts.size(); ++i) {
                size_t j = (i + 1) % poly.verts.size();
                int ti = types[i], tj = types[j];
                const CsgVertex& vi = poly.verts[i];
                const CsgVertex& vj = poly.verts[j];
                if (ti != BACK) f.push_back(vi);
                if (ti != FRONT) b.push_back(vi);
                if ((ti | tj) == SPANNING) {
                    float denom = dot(plane.normal, vj.pos - vi.pos);
                    float t = (std::abs(denom) > 1e-7f) ? ((plane.w - dot(plane.normal, vi.pos)) / denom) : 0.5f;
                    t = std::clamp(t, 0.0f, 1.0f);
                    CsgVertex v = lerpVert(vi, vj, t);
                    f.push_back(v);
                    b.push_back(v);
                }
            }
            if (f.size() >= 3) front.emplace_back(std::move(f));
            if (b.size() >= 3) back.emplace_back(std::move(b));
            break;
        }
    }
}

struct BspNode {
    CsgPlane plane;
    bool hasPlane = false;
    std::unique_ptr<BspNode> front;
    std::unique_ptr<BspNode> back;
    std::vector<CsgPoly> polygons;

    void build(const std::vector<CsgPoly>& polys, int depth = 0) {
        if (polys.empty() || depth > 48) {
            polygons.insert(polygons.end(), polys.begin(), polys.end());
            return;
        }
        if (!hasPlane) {
            plane = polys[0].plane;
            hasPlane = true;
        }
        std::vector<CsgPoly> f, b;
        for (const auto& p : polys) {
            splitPolygon(plane, p, polygons, polygons, f, b);
        }
        if (!f.empty()) {
            if (!front) front = std::make_unique<BspNode>();
            front->build(f, depth + 1);
        }
        if (!b.empty()) {
            if (!back) back = std::make_unique<BspNode>();
            back->build(b, depth + 1);
        }
    }

    void invert() {
        for (auto& p : polygons) p.flip();
        plane.flip();
        if (front) front->invert();
        if (back) back->invert();
        std::swap(front, back);
    }

    std::vector<CsgPoly> clipPolygons(const std::vector<CsgPoly>& polys) const {
        if (!hasPlane) return polys;
        std::vector<CsgPoly> f, b;
        for (const auto& p : polys) {
            splitPolygon(plane, p, f, b, f, b);
        }
        if (front) f = front->clipPolygons(f);
        if (back)  b = back->clipPolygons(b);
        else       b.clear();
        f.insert(f.end(), b.begin(), b.end());
        return f;
    }

    void clipTo(const BspNode& other) {
        polygons = other.clipPolygons(polygons);
        if (front) front->clipTo(other);
        if (back)  back->clipTo(other);
    }

    void collectPolygons(std::vector<CsgPoly>& out) const {
        out.insert(out.end(), polygons.begin(), polygons.end());
        if (front) front->collectPolygons(out);
        if (back)  back->collectPolygons(out);
    }
};

struct CsgSolid {
    std::vector<CsgPoly> polygons;

    static CsgSolid opUnion(const CsgSolid& a, const CsgSolid& b) {
        if (a.polygons.empty()) return b;
        if (b.polygons.empty()) return a;
        BspNode na, nb;
        na.build(a.polygons);
        nb.build(b.polygons);
        na.clipTo(nb);
        nb.clipTo(na);
        nb.invert();
        nb.clipTo(na);
        nb.invert();
        std::vector<CsgPoly> nbPolys;
        nb.collectPolygons(nbPolys);
        na.build(nbPolys);
        CsgSolid out;
        na.collectPolygons(out.polygons);
        return out;
    }

    static CsgSolid opSubtract(const CsgSolid& a, const CsgSolid& b) {
        if (a.polygons.empty() || b.polygons.empty()) return a;
        BspNode na, nb;
        na.build(a.polygons);
        nb.build(b.polygons);
        na.invert();
        na.clipTo(nb);
        nb.clipTo(na);
        nb.invert();
        nb.clipTo(na);
        nb.invert();
        std::vector<CsgPoly> nbPolys;
        nb.collectPolygons(nbPolys);
        na.build(nbPolys);
        na.invert();
        CsgSolid out;
        na.collectPolygons(out.polygons);
        return out;
    }

    static CsgSolid opIntersect(const CsgSolid& a, const CsgSolid& b) {
        if (a.polygons.empty() || b.polygons.empty()) return {};
        BspNode na, nb;
        na.build(a.polygons);
        nb.build(b.polygons);
        na.invert();
        nb.clipTo(na);
        nb.invert();
        na.clipTo(nb);
        nb.clipTo(na);
        std::vector<CsgPoly> nbPolys;
        nb.collectPolygons(nbPolys);
        na.build(nbPolys);
        na.invert();
        CsgSolid out;
        na.collectPolygons(out.polygons);
        return out;
    }
};

struct CsgBakedMesh {
    std::vector<CsgVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Vec3> collisionPositions;
};

inline Vec2 computeWorldUV(const Vec3& p, const Vec3& n) {
    Vec3 an{std::abs(n.x), std::abs(n.y), std::abs(n.z)};
    if (an.y >= an.x && an.y >= an.z) return {p.x, p.z};
    if (an.x >= an.z) return {p.z, p.y};
    return {p.x, p.y};
}

inline CsgSolid makeCsgBox(const Vec3& size) {
    Vec3 h = size * 0.5f;
    struct Face { Vec3 n; Vec3 p[4]; };
    Face faces[6] = {
        {{ 1, 0, 0}, {{ h.x,-h.y,-h.z}, { h.x, h.y,-h.z}, { h.x, h.y, h.z}, { h.x,-h.y, h.z}}},
        {{-1, 0, 0}, {{-h.x,-h.y, h.z}, {-h.x, h.y, h.z}, {-h.x, h.y,-h.z}, {-h.x,-h.y,-h.z}}},
        {{ 0, 1, 0}, {{-h.x, h.y,-h.z}, {-h.x, h.y, h.z}, { h.x, h.y, h.z}, { h.x, h.y,-h.z}}},
        {{ 0,-1, 0}, {{-h.x,-h.y, h.z}, {-h.x,-h.y,-h.z}, { h.x,-h.y,-h.z}, { h.x,-h.y, h.z}}},
        {{ 0, 0, 1}, {{-h.x,-h.y, h.z}, { h.x,-h.y, h.z}, { h.x, h.y, h.z}, {-h.x, h.y, h.z}}},
        {{ 0, 0,-1}, {{ h.x,-h.y,-h.z}, {-h.x,-h.y,-h.z}, {-h.x, h.y,-h.z}, { h.x, h.y,-h.z}}}
    };
    CsgSolid s;
    for (const auto& f : faces) {
        std::vector<CsgVertex> v;
        for (int i = 0; i < 4; ++i) v.push_back({f.p[i], f.n, computeWorldUV(f.p[i], f.n)});
        s.polygons.emplace_back(std::move(v));
    }
    return s;
}

inline CsgSolid makeCsgCylinder(float radius, float height, int sides = 16, bool cone = false) {
    sides = std::clamp(sides, 3, 64);
    float hh = height * 0.5f;
    CsgSolid s;
    std::vector<CsgVertex> bottomCap, topCap;
    for (int i = 0; i < sides; ++i) {
        float a0 = (float(i) / float(sides)) * 6.2831853f;
        float a1 = (float((i + 1) % sides) / float(sides)) * 6.2831853f;
        Vec3 b0{std::cos(a0) * radius, -hh, std::sin(a0) * radius};
        Vec3 b1{std::cos(a1) * radius, -hh, std::sin(a1) * radius};
        Vec3 t0{std::cos(a0) * (cone ? 0.0f : radius), hh, std::sin(a0) * (cone ? 0.0f : radius)};
        Vec3 t1{std::cos(a1) * (cone ? 0.0f : radius), hh, std::sin(a1) * (cone ? 0.0f : radius)};
        Vec3 n0 = normalize(Vec3{std::cos(a0), cone ? 0.4f : 0.0f, std::sin(a0)});
        Vec3 n1 = normalize(Vec3{std::cos(a1), cone ? 0.4f : 0.0f, std::sin(a1)});
        if (cone) {
            s.polygons.emplace_back(std::vector<CsgVertex>{
                {b1, n1, computeWorldUV(b1, n1)},
                {b0, n0, computeWorldUV(b0, n0)},
                {{0, hh, 0}, {0, 1, 0}, {0.5f, 1.0f}}
            });
        } else {
            s.polygons.emplace_back(std::vector<CsgVertex>{
                {b1, n1, computeWorldUV(b1, n1)},
                {b0, n0, computeWorldUV(b0, n0)},
                {t0, n0, computeWorldUV(t0, n0)},
                {t1, n1, computeWorldUV(t1, n1)}
            });
            topCap.push_back({t0, {0, 1, 0}, computeWorldUV(t0, {0, 1, 0})});
        }
        bottomCap.push_back({b0, {0, -1, 0}, computeWorldUV(b0, {0, -1, 0})});
    }
    if (!cone && topCap.size() >= 3) {
        std::reverse(topCap.begin(), topCap.end());
        s.polygons.emplace_back(std::move(topCap));
    }
    if (bottomCap.size() >= 3) s.polygons.emplace_back(std::move(bottomCap));
    return s;
}

inline CsgSolid makeCsgSphere(float radius, int slices = 14, int stacks = 10) {
    slices = std::clamp(slices, 6, 32);
    stacks = std::clamp(stacks, 4, 24);
    CsgSolid s;
    auto pt = [&](float theta, float phi) -> CsgVertex {
        Vec3 dir{std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta)};
        Vec3 p = dir * radius;
        return {p, dir, computeWorldUV(p, dir)};
    };
    for (int i = 0; i < slices; ++i) {
        for (int j = 0; j < stacks; ++j) {
            float t0 = (float(i) / slices) * 6.2831853f;
            float t1 = (float(i + 1) / slices) * 6.2831853f;
            float p0 = (float(j) / stacks) * 3.14159265f;
            float p1 = (float(j + 1) / stacks) * 3.14159265f;
            std::vector<CsgVertex> verts;
            verts.push_back(pt(t0, p0));
            if (j > 0) verts.push_back(pt(t1, p0));
            if (j < stacks - 1) verts.push_back(pt(t1, p1));
            verts.push_back(pt(t0, p1));
            if (verts.size() >= 3) s.polygons.emplace_back(std::move(verts));
        }
    }
    return s;
}

inline CsgSolid makeCsgTorus(float majorR, float minorR, int majSegs = 18, int minSegs = 10) {
    majSegs = std::clamp(majSegs, 6, 36);
    minSegs = std::clamp(minSegs, 4, 20);
    CsgSolid s;
    auto pt = [&](int i, int j) -> CsgVertex {
        float u = (float(i % majSegs) / majSegs) * 6.2831853f;
        float v = (float(j % minSegs) / minSegs) * 6.2831853f;
        Vec3 c{std::cos(u) * majorR, 0.0f, std::sin(u) * majorR};
        Vec3 n{std::cos(u) * std::cos(v), std::sin(v), std::sin(u) * std::cos(v)};
        Vec3 p = c + n * minorR;
        return {p, normalize(n), computeWorldUV(p, n)};
    };
    for (int i = 0; i < majSegs; ++i) {
        for (int j = 0; j < minSegs; ++j) {
            s.polygons.emplace_back(std::vector<CsgVertex>{
                pt(i, j), pt(i + 1, j), pt(i + 1, j + 1), pt(i, j + 1)
            });
        }
    }
    return s;
}

inline CsgSolid makeCsgPolygonExtrude(const std::vector<Vec2>& profile, float depth) {
    if (profile.size() < 3) return makeCsgBox({1, 1, depth});
    float hz = depth * 0.5f;
    CsgSolid s;
    std::vector<CsgVertex> frontFace, backFace;
    for (size_t i = 0; i < profile.size(); ++i) {
        const Vec2& a = profile[i];
        const Vec2& b = profile[(i + 1) % profile.size()];
        frontFace.push_back({{a.x, a.y, hz}, {0, 0, 1}, {a.x, a.y}});
        backFace.push_back({{a.x, a.y, -hz}, {0, 0, -1}, {a.x, a.y}});
        Vec3 edge{b.x - a.x, b.y - a.y, 0.0f};
        Vec3 n = normalize(Vec3{edge.y, -edge.x, 0.0f});
        s.polygons.emplace_back(std::vector<CsgVertex>{
            {{a.x, a.y, -hz}, n, computeWorldUV({a.x, a.y, -hz}, n)},
            {{b.x, b.y, -hz}, n, computeWorldUV({b.x, b.y, -hz}, n)},
            {{b.x, b.y,  hz}, n, computeWorldUV({b.x, b.y,  hz}, n)},
            {{a.x, a.y,  hz}, n, computeWorldUV({a.x, a.y,  hz}, n)}
        });
    }
    s.polygons.emplace_back(std::move(frontFace));
    std::reverse(backFace.begin(), backFace.end());
    s.polygons.emplace_back(std::move(backFace));
    return s;
}

inline void transformSolid(CsgSolid& s, const Mat4& m) {
    auto xformPt = [&](const Vec3& p) -> Vec3 {
        return {
            m.m[0] * p.x + m.m[4] * p.y + m.m[8]  * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9]  * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]
        };
    };
    auto xformDir = [&](const Vec3& n) -> Vec3 {
        Vec3 r{
            m.m[0] * n.x + m.m[4] * n.y + m.m[8]  * n.z,
            m.m[1] * n.x + m.m[5] * n.y + m.m[9]  * n.z,
            m.m[2] * n.x + m.m[6] * n.y + m.m[10] * n.z
        };
        float l = length(r);
        return (l > 1e-6f) ? (r * (1.0f / l)) : Vec3{0, 1, 0};
    };
    for (auto& poly : s.polygons) {
        for (auto& v : poly.verts) {
            v.pos = xformPt(v.pos);
            v.normal = xformDir(v.normal);
            v.uv = computeWorldUV(v.pos, v.normal);
        }
        if (poly.verts.size() >= 3) {
            poly.plane = CsgPlane::fromPoints(poly.verts[0].pos, poly.verts[1].pos, poly.verts[2].pos);
        }
    }
}

inline CsgBakedMesh triangulateSolid(const CsgSolid& s) {
    CsgBakedMesh out;
    for (const auto& poly : s.polygons) {
        if (poly.verts.size() < 3) continue;
        uint32_t base = uint32_t(out.vertices.size());
        for (const auto& v : poly.verts) {
            out.vertices.push_back(v);
            out.collisionPositions.push_back(v.pos);
        }
        for (size_t i = 2; i < poly.verts.size(); ++i) {
            out.indices.push_back(base);
            out.indices.push_back(base + uint32_t(i - 1));
            out.indices.push_back(base + uint32_t(i));
        }
    }
    return out;
}

// Writes a valid glTF 2.0 binary (.glb) file for "Bake to Static Mesh"
inline bool bakeMeshToGlb(const CsgBakedMesh& mesh, const std::string& outPath) {
    if (mesh.vertices.empty() || mesh.indices.empty()) return false;
    std::filesystem::create_directories(std::filesystem::path(outPath).parent_path());

    std::vector<float> posBuf, normBuf, uvBuf;
    posBuf.reserve(mesh.vertices.size() * 3);
    normBuf.reserve(mesh.vertices.size() * 3);
    uvBuf.reserve(mesh.vertices.size() * 2);
    Vec3 bmin{1e9f, 1e9f, 1e9f}, bmax{-1e9f, -1e9f, -1e9f};
    for (const auto& v : mesh.vertices) {
        posBuf.push_back(v.pos.x); posBuf.push_back(v.pos.y); posBuf.push_back(v.pos.z);
        normBuf.push_back(v.normal.x); normBuf.push_back(v.normal.y); normBuf.push_back(v.normal.z);
        uvBuf.push_back(v.uv.x); uvBuf.push_back(v.uv.y);
        bmin.x = std::min(bmin.x, v.pos.x); bmin.y = std::min(bmin.y, v.pos.y); bmin.z = std::min(bmin.z, v.pos.z);
        bmax.x = std::max(bmax.x, v.pos.x); bmax.y = std::max(bmax.y, v.pos.y); bmax.z = std::max(bmax.z, v.pos.z);
    }

    uint32_t posBytes = uint32_t(posBuf.size() * sizeof(float));
    uint32_t normBytes = uint32_t(normBuf.size() * sizeof(float));
    uint32_t uvBytes = uint32_t(uvBuf.size() * sizeof(float));
    uint32_t idxBytes = uint32_t(mesh.indices.size() * sizeof(uint32_t));
    uint32_t binLen = posBytes + normBytes + uvBytes + idxBytes;
    uint32_t binPad = (4 - (binLen % 4)) % 4;
    uint32_t binChunkLen = binLen + binPad;

    std::ostringstream js;
    js << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"VERO Engine 0.6.1 CSG\"},"
       << "\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
       << "\"nodes\":[{\"mesh\":0,\"name\":\"CSG_Baked\"}],"
       << "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2},\"indices\":3}]}],"
       << "\"buffers\":[{\"byteLength\":" << binLen << "}],"
       << "\"bufferViews\":["
       << "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":" << posBytes << ",\"target\":34962},"
       << "{\"buffer\":0,\"byteOffset\":" << posBytes << ",\"byteLength\":" << normBytes << ",\"target\":34962},"
       << "{\"buffer\":0,\"byteOffset\":" << (posBytes + normBytes) << ",\"byteLength\":" << uvBytes << ",\"target\":34962},"
       << "{\"buffer\":0,\"byteOffset\":" << (posBytes + normBytes + uvBytes) << ",\"byteLength\":" << idxBytes << ",\"target\":34963}],"
       << "\"accessors\":["
       << "{\"bufferView\":0,\"componentType\":5126,\"count\":" << mesh.vertices.size()
       << ",\"type\":\"VEC3\",\"min\":[" << bmin.x << "," << bmin.y << "," << bmin.z
       << "],\"max\":[" << bmax.x << "," << bmax.y << "," << bmax.z << "]},"
       << "{\"bufferView\":1,\"componentType\":5126,\"count\":" << mesh.vertices.size() << ",\"type\":\"VEC3\"},"
       << "{\"bufferView\":2,\"componentType\":5126,\"count\":" << mesh.vertices.size() << ",\"type\":\"VEC2\"},"
       << "{\"bufferView\":3,\"componentType\":5125,\"count\":" << mesh.indices.size() << ",\"type\":\"SCALAR\"}]}";

    std::string jsonStr = js.str();
    while (jsonStr.size() % 4 != 0) jsonStr.push_back(' ');
    uint32_t jsonChunkLen = uint32_t(jsonStr.size());
    uint32_t totalLen = 12 + 8 + jsonChunkLen + 8 + binChunkLen;

    std::ofstream f(outPath, std::ios::binary);
    if (!f.is_open()) return false;
    auto writeU32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    writeU32(0x46546C67u); // "glTF"
    writeU32(2u);
    writeU32(totalLen);
    writeU32(jsonChunkLen);
    writeU32(0x4E4F534Au); // "JSON"
    f.write(jsonStr.data(), jsonStr.size());
    writeU32(binChunkLen);
    writeU32(0x004E4942u); // "BIN\0"
    f.write(reinterpret_cast<const char*>(posBuf.data()), posBytes);
    f.write(reinterpret_cast<const char*>(normBuf.data()), normBytes);
    f.write(reinterpret_cast<const char*>(uvBuf.data()), uvBytes);
    f.write(reinterpret_cast<const char*>(mesh.indices.data()), idxBytes);
    for (uint32_t i = 0; i < binPad; ++i) f.put('\0');
    return f.good();
}

class CsgModule : public IVeroModule {
public:
    std::string getName() const override { return "csg"; }
    std::string getVersion() const override { return "0.6.1"; }

    bool onInit(ModuleContext& ctx) override {
        (void)ctx;
        initialized = true;
        VERO_LOG_INFO("CSG", "CsgModule v0.6.1 initialized (BSP-CSG Union/Subtraction/Intersection + GLB Bake)");
        return true;
    }

    void onTick(ModuleContext& ctx) override { (void)ctx; }
    void onShutdown(ModuleContext& ctx) override { (void)ctx; initialized = false; }

    CsgSolid buildPrimitive(const std::string& shape, const Vec3& size, float radius, float height, int sides, bool cone, float innerRadius) const {
        if (shape == "CSGCylinder") return makeCsgCylinder(radius, height, sides, cone);
        if (shape == "CSGSphere")   return makeCsgSphere(radius, std::max(8, sides), std::max(6, sides / 2));
        if (shape == "CSGTorus")    return makeCsgTorus(radius, std::max(0.05f, innerRadius), std::max(12, sides), 10);
        if (shape == "CSGPolygon") {
            std::vector<Vec2> pent = {{-0.5f,-0.5f},{0.5f,-0.5f},{0.7f,0.1f},{0.0f,0.6f},{-0.7f,0.1f}};
            return makeCsgPolygonExtrude(pent, size.z > 0.01f ? size.z : 1.0f);
        }
        return makeCsgBox(size);
    }

    // Evaluates a CSG root entity and all its child CSG operations in hierarchy order
    CsgBakedMesh evaluateHierarchy(const ECSWorld& ecs, const Entity& root) const {
        CsgSolid acc;
        if (root.csg.shape != "CSGCombiner") {
            acc = buildPrimitive(root.csg.shape, root.csg.size, root.csg.radius, root.csg.height,
                                 root.csg.sides, root.csg.cone, root.csg.innerRadius);
            transformSolid(acc, root.transform.worldMatrix);
        }
        for (const auto& child : ecs.entities) {
            if (!child.active || !child.visible || !child.csg.enabled) continue;
            if (child.parentUid != root.uid) continue;
            CsgSolid cs = buildPrimitive(child.csg.shape, child.csg.size, child.csg.radius, child.csg.height,
                                         child.csg.sides, child.csg.cone, child.csg.innerRadius);
            transformSolid(cs, child.transform.worldMatrix);
            if (child.csg.operation == "Subtraction")      acc = CsgSolid::opSubtract(acc, cs);
            else if (child.csg.operation == "Intersection") acc = CsgSolid::opIntersect(acc, cs);
            else                                            acc = CsgSolid::opUnion(acc, cs);
        }
        return triangulateSolid(acc);
    }

    bool initialized = false;
};

} // namespace vero::csg
