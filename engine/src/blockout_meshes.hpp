#pragma once
// VERO Engine v0.6.1 — Parametric Blockout Primitives Generator
// Cube, Plane/Floor, Sphere, Cylinder, Cone, Torus, Ramp/Wedge, Stairs, Arch, Pipe/Tube, Corner/L-Wall

#include "../modules/csg/csg_module.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace vero::blockout {

using csg::CsgSolid;
using csg::CsgPoly;
using csg::CsgVertex;
using csg::CsgBakedMesh;
using aether::Vec2;
using aether::Vec3;
using aether::normalize;

inline aether::Mat4 makeTranslate(const Vec3& t) {
    aether::Mat4 m{};
    m.m[0] = 1; m.m[5] = 1; m.m[10] = 1; m.m[15] = 1;
    m.m[12] = t.x; m.m[13] = t.y; m.m[14] = t.z;
    return m;
}
inline aether::Mat4 makeRotateX(float rad) {
    aether::Mat4 m{};
    float c = std::cos(rad), s = std::sin(rad);
    m.m[0] = 1; m.m[5] = c; m.m[6] = s; m.m[9] = -s; m.m[10] = c; m.m[15] = 1;
    return m;
}

struct StairsParams {
    int steps = 8;
    float width = 2.0f;
    float height = 2.0f;
    float depth = 3.0f;
};

inline CsgSolid makeRamp(const Vec3& size = {2.0f, 1.0f, 3.0f}) {
    float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
    std::vector<Vec2> prof = {{-hz, -hy}, {hz, -hy}, {hz, hy}};
    CsgSolid s;
    // Extrude along X
    auto addQuad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
        Vec3 n = normalize(aether::cross(b - a, c - a));
        s.polygons.emplace_back(std::vector<CsgVertex>{
            {a, n, csg::computeWorldUV(a, n)}, {b, n, csg::computeWorldUV(b, n)},
            {c, n, csg::computeWorldUV(c, n)}, {d, n, csg::computeWorldUV(d, n)}
        });
    };
    auto addTri = [&](Vec3 a, Vec3 b, Vec3 c) {
        Vec3 n = normalize(aether::cross(b - a, c - a));
        s.polygons.emplace_back(std::vector<CsgVertex>{
            {a, n, csg::computeWorldUV(a, n)}, {b, n, csg::computeWorldUV(b, n)},
            {c, n, csg::computeWorldUV(c, n)}
        });
    };
    Vec3 bl0{-hx,-hy,-hz}, br0{hx,-hy,-hz}, bl1{-hx,-hy,hz}, br1{hx,-hy,hz}, tl1{-hx,hy,hz}, tr1{hx,hy,hz};
    addQuad(bl1, br1, br0, bl0); // bottom
    addQuad(br1, bl1, tl1, tr1); // back
    addQuad(bl0, br0, tr1, tl1); // slope
    addTri(bl0, tl1, bl1);       // left
    addTri(br0, br1, tr1);       // right
    return s;
}

inline CsgSolid makeStairs(const StairsParams& p = {}) {
    int n = std::clamp(p.steps, 2, 48);
    float stepH = p.height / float(n);
    float stepD = p.depth / float(n);
    CsgSolid out;
    for (int i = 0; i < n; ++i) {
        float h = stepH * float(i + 1);
        CsgSolid step = csg::makeCsgBox({p.width, h, stepD});
        aether::Mat4 m = makeTranslate({
            0.0f,
            -p.height * 0.5f + h * 0.5f,
            -p.depth * 0.5f + stepD * (float(i) + 0.5f)
        });
        csg::transformSolid(step, m);
        out.polygons.insert(out.polygons.end(), step.polygons.begin(), step.polygons.end());
    }
    return out;
}

inline CsgSolid makeArch(float width = 3.0f, float height = 3.5f, float depth = 0.6f, float openingW = 1.8f, float openingH = 2.4f) {
    CsgSolid wall = csg::makeCsgBox({width, height, depth});
    CsgSolid cutBox = csg::makeCsgBox({openingW, openingH * 0.65f, depth + 0.2f});
    csg::transformSolid(cutBox, makeTranslate({0.0f, -height * 0.5f + openingH * 0.325f, 0.0f}));
    CsgSolid cutCyl = csg::makeCsgCylinder(openingW * 0.5f, depth + 0.2f, 16, false);
    // Rotate cylinder around X by 90 deg so axis aligns with Z
    aether::Mat4 rx = makeRotateX(1.5707963f);
    aether::Mat4 tr = makeTranslate({0.0f, -height * 0.5f + openingH * 0.65f, 0.0f});
    csg::transformSolid(cutCyl, aether::Mat4::mul(tr, rx));
    CsgSolid res = CsgSolid::opSubtract(wall, cutBox);
    res = CsgSolid::opSubtract(res, cutCyl);
    return res;
}

inline CsgSolid makePipe(float outerR = 0.6f, float innerR = 0.45f, float height = 3.0f, int sides = 16) {
    CsgSolid outer = csg::makeCsgCylinder(outerR, height, sides, false);
    CsgSolid inner = csg::makeCsgCylinder(std::min(innerR, outerR - 0.05f), height + 0.2f, sides, false);
    return CsgSolid::opSubtract(outer, inner);
}

inline CsgSolid makeCornerLWall(float lengthA = 3.0f, float lengthB = 3.0f, float height = 3.0f, float thickness = 0.35f) {
    CsgSolid wallA = csg::makeCsgBox({lengthA, height, thickness});
    csg::transformSolid(wallA, makeTranslate({lengthA * 0.5f - thickness * 0.5f, 0.0f, 0.0f}));
    CsgSolid wallB = csg::makeCsgBox({thickness, height, lengthB});
    csg::transformSolid(wallB, makeTranslate({0.0f, 0.0f, lengthB * 0.5f - thickness * 0.5f}));
    return CsgSolid::opUnion(wallA, wallB);
}

inline CsgBakedMesh generateBlockoutMesh(const std::string& primitiveType, const Vec3& scale = {1, 1, 1}) {
    CsgSolid s;
    if (primitiveType == "Plane" || primitiveType == "Floor") s = csg::makeCsgBox({scale.x, std::max(0.05f, scale.y), scale.z});
    else if (primitiveType == "Sphere")   s = csg::makeCsgSphere(0.5f * scale.x);
    else if (primitiveType == "Cylinder") s = csg::makeCsgCylinder(0.5f * scale.x, scale.y, 18, false);
    else if (primitiveType == "Cone")     s = csg::makeCsgCylinder(0.5f * scale.x, scale.y, 18, true);
    else if (primitiveType == "Torus")    s = csg::makeCsgTorus(0.5f * scale.x, 0.16f * scale.x, 20, 12);
    else if (primitiveType == "Ramp" || primitiveType == "Wedge") s = makeRamp(scale);
    else if (primitiveType == "Stairs")   s = makeStairs({8, scale.x, scale.y, scale.z});
    else if (primitiveType == "Arch")     s = makeArch(scale.x, scale.y, scale.z);
    else if (primitiveType == "Pipe" || primitiveType == "Tube")  s = makePipe(0.5f * scale.x, 0.38f * scale.x, scale.y);
    else if (primitiveType == "Corner" || primitiveType == "L-Wall") s = makeCornerLWall(scale.x, scale.z, scale.y);
    else s = csg::makeCsgBox(scale);
    return csg::triangulateSolid(s);
}

inline std::string defaultDevMaterialForBlockout(const std::string& primitiveType) {
    if (primitiveType == "Plane" || primitiveType == "Floor") return "engine://dev_materials/vero_grid_dark.vmat";
    if (primitiveType == "Ramp" || primitiveType == "Wedge" || primitiveType == "Stairs") return "engine://dev_materials/vero_grid_orange.vmat";
    if (primitiveType == "Arch" || primitiveType == "Corner" || primitiveType == "L-Wall") return "engine://dev_materials/vero_grid_light.vmat";
    if (primitiveType == "Pipe" || primitiveType == "Tube" || primitiveType == "Cylinder") return "engine://dev_materials/vero_grid_slate.vmat";
    return "engine://dev_materials/vero_grid_blue.vmat";
}

} // namespace vero::blockout
