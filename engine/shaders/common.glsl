#ifndef AETHER_COMMON_GLSL
#define AETHER_COMMON_GLSL
#extension GL_EXT_nonuniform_qualifier : require
#ifdef AETHER_USE_HW_RT
#extension GL_EXT_ray_query : require
#endif

const float PI = 3.14159265359;
const float INV_PI = 0.31830988618;
const float MAX_DIST = 200.0;

// Legacy Radiance Cascade Probe Grid removed in VERO v0.6.0 (BUG-009)

struct GpuObject {
    vec4 pos_type;    // xyz = center, w = type (0=box, 1=sphere, 2=cylinder)
    vec4 size_param;  // xyz = halfExtents / radius, w = extra
    vec4 rot_matId;   // xyz = euler rad, w = matId
    vec4 anim_flags;  // x = animType, y = animSpeed, z = animAmp, w = solid
    vec4 prevPos_pad; // xyz = previous frame center (Object Motion Vectors), w = hasPrev
};

struct GpuMaterial {
    vec4 albedo_metallic;    // rgb, metallic
    vec4 emissive_strength;  // rgb, emissiveIntensity
    vec4 pbr_params;         // x = roughness, y = clearcoat, z = transmission(glass), w = detailId
    vec4 texIndices;         // x = albedoTexIdx, y = normalTexIdx, z = roughTexIdx, w = alphaCutoff
    vec4 uvParams;           // x = worldUV (0/1), y = uvScale.x, z = uvScale.y, w = ior
};

struct GpuLight {
    vec4 pos_radius;
    vec4 color_intensity;
    vec4 dir_type;
    vec4 extra;
};


layout(std140, binding = 0) uniform SceneUBO {
    vec4 camPos_fov;          // xyz = pos, w = tanHalfFov
    vec4 camRight_aspect;     // xyz = right, w = aspect
    vec4 camUp_time;          // xyz = up, w = time
    vec4 camForward_frame;    // xyz = forward, w = frameIndex
    mat4 prevViewProj;
    mat4 currViewProj;        // Unjittered current ViewProj for exact static-0 MotionVectors
    vec4 sunDir_intensity;    // xyz = sunDir, w = sunIntensity
    vec4 sunColor_fogDensity; // rgb = sunColor, w = fogDensity
    vec4 skyTop_giStrength;   // x = hdriYaw, y = jitterX, z = jitterY, w = giStrength
    vec4 skyHorizon_reflStr;  // x = displayW, y = displayH, z = useDlss, w = reflStrength
    vec4 renderParams;        // x = renderW, y = renderH, z = objCount, w = lightCount
    vec4 flags;               // x = debugMode, y = giSamples, z = aoStrength, w = exposure
    vec4 postParams;          // x = bloom, y = ptBounces, z = hdriExposure, w = temporalAlpha
    vec4 colorParams;         // x = toneMapMode, y = manualEV, z = autoExpEnabled, w = lutIntensity
    vec4 autoExpParams;       // x = adaptSpeedUp, y = adaptSpeedDown, z = minEV, w = maxEV
    vec4 waterParams;         // x = waveAmp, y = waveSpeed, z = absorptionScale, w = causticStrength
    vec4 extraParams;         // x = dt, y = targetLum, z = lutSize, w = unused
    vec4 fogParams;           // x = density, y = anisotropy, z = steps, w = intensity
    vec4 decalGrassParams;    // x = decalCount, y = decalOpacity, z = windStrength, w = grassEnabled
    vec4 skyGround_turbidity; // xyz = groundAlbedo, w = turbidity
    vec4 skyExtra;            // x = skyMode (0=procedural, 1=hdri), y = postMask, z = vignetteStr, w = filmGrainStr
} ubo;

layout(std430, binding = 1) readonly buffer ObjectBuffer   { GpuObject   objects[];   };
layout(std430, binding = 2) readonly buffer MaterialBuffer { GpuMaterial materials[]; };
layout(std430, binding = 3) readonly buffer LightBuffer    { GpuLight    lights[];    };

layout(binding = 16) uniform sampler2D uHdriMap;
layout(binding = 25) uniform sampler2DArray uPbrAlbedo;
layout(binding = 26) uniform sampler2DArray uPbrNormal;
layout(binding = 27) uniform sampler2DArray uPbrRough;


struct ScreenProbe {
    vec4 pos_valid;
    vec4 normal_depth;
    vec4 irrad;
    vec4 extra;
};

layout(std430, binding = 24) buffer ScreenProbeBuf { ScreenProbe screenProbes[]; };

struct GpuBvhNode {
    vec4 aabbMin_leftFirst; // xyz = min, w = rightChild (internal) or firstPrim (leaf)
    vec4 aabbMax_primCount; // xyz = max, w = primCount (0 = internal, >0 = leaf)
};
layout(std430, binding = 28) readonly buffer BvhBuffer { GpuBvhNode bvhNodes[]; };
#ifdef AETHER_USE_HW_RT
layout(binding = 34) uniform accelerationStructureEXT topLevelAS;
layout(std430, binding = 35) readonly buffer RtNormalBuffer { vec4 rtTriNormals[]; };
#endif
layout(std430, binding = 36) buffer AutoExpBuffer {
    float adaptedExposure;
    float avgLuminance;
    float pad0;
    float pad1;
} autoExp;
layout(binding = 37) uniform sampler3D uLut3D;
#ifdef AETHER_USE_HW_RT
#define MAX_BINDLESS_TEX 256
layout(binding = 38) uniform sampler2D uBindlessTex[MAX_BINDLESS_TEX];
vec4 sampleBindlessTex(int idx, vec2 uv) {
    return textureLod(uBindlessTex[nonuniformEXT(idx)], uv, 0.0);
}
#else
#define MAX_BINDLESS_TEX 16
layout(binding = 38) uniform sampler2D uBindlessTex[MAX_BINDLESS_TEX];
vec4 sampleBindlessTex(int idx, vec2 uv) {
    switch (clamp(idx, 0, 15)) {
        case 0:  return textureLod(uBindlessTex[0],  uv, 0.0);
        case 1:  return textureLod(uBindlessTex[1],  uv, 0.0);
        case 2:  return textureLod(uBindlessTex[2],  uv, 0.0);
        case 3:  return textureLod(uBindlessTex[3],  uv, 0.0);
        case 4:  return textureLod(uBindlessTex[4],  uv, 0.0);
        case 5:  return textureLod(uBindlessTex[5],  uv, 0.0);
        case 6:  return textureLod(uBindlessTex[6],  uv, 0.0);
        case 7:  return textureLod(uBindlessTex[7],  uv, 0.0);
        case 8:  return textureLod(uBindlessTex[8],  uv, 0.0);
        case 9:  return textureLod(uBindlessTex[9],  uv, 0.0);
        case 10: return textureLod(uBindlessTex[10], uv, 0.0);
        case 11: return textureLod(uBindlessTex[11], uv, 0.0);
        case 12: return textureLod(uBindlessTex[12], uv, 0.0);
        case 13: return textureLod(uBindlessTex[13], uv, 0.0);
        case 14: return textureLod(uBindlessTex[14], uv, 0.0);
        default: return textureLod(uBindlessTex[15], uv, 0.0);
    }
}
#endif

struct GpuDecal {
    mat4 invModel;
    vec4 color_opacity;
    vec4 texIndices_flags;
    vec4 rough_metal_pad;
};
layout(std430, binding = 39) readonly buffer DecalBuffer { GpuDecal decals[]; };
#ifdef AETHER_USE_HW_RT
struct RtMeshVertexAttr {
    vec4 normal_u;
    vec4 tangent_v;
};
layout(std430, binding = 41) readonly buffer RtMeshAttrBuffer { RtMeshVertexAttr rtMeshAttrs[]; };
#endif

float intersectAabbFast(vec3 ro, vec3 invRd, vec3 bMin, vec3 bMax, float maxT) {
    vec3 t0 = (bMin - ro) * invRd;
    vec3 t1 = (bMax - ro) * invRd;
    vec3 tmin = min(t0, t1);
    vec3 tmax = max(t0, t1);
    float tNear = max(max(tmin.x, tmin.y), tmin.z);
    float tFar  = min(min(tmax.x, tmax.y), tmax.z);
    if (tFar < max(tNear, 0.0005) || tNear > maxT) return 1e30;
    return max(tNear, 0.0);
}



// ---------------- RNG & Fibonacci Sphere ----------------
uint hashU32(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float rand01(inout uint seed) {
    seed = hashU32(seed);
    return float(seed & 0x00FFFFFFu) / 16777216.0;
}

vec3 fibonacciSphere(int idx, int count, float rotOffset) {
    float golden = 2.39996323;
    float y = 1.0 - (float(idx) + 0.5) * (2.0 / float(count));
    float r = sqrt(max(0.0, 1.0 - y * y));
    float theta = golden * float(idx) + rotOffset;
    return normalize(vec3(cos(theta) * r, y, sin(theta) * r));
}

// ---------------- Physical Procedural Skybox (Nishita / Rayleigh + Mie) + HDRI ----------------
vec3 evalProceduralSky(vec3 dir) {
    vec3 d = normalize(dir);
    vec3 sunDir = normalize(ubo.sunDir_intensity.xyz);
    float sunInt = max(ubo.sunDir_intensity.w, 0.25);
    vec3 sunCol = ubo.sunColor_fogDensity.rgb;
    float turbidity = clamp(ubo.skyGround_turbidity.w, 1.0, 10.0);
    vec3 groundAlb = ubo.skyGround_turbidity.xyz;

    if (d.y < 0.0) {
        // Physically grounded lower hemisphere with horizon scatter blend
        float horizonBlend = exp(d.y * 10.0);
        vec3 horizonCol = mix(vec3(0.55, 0.70, 0.88), vec3(0.86, 0.72, 0.56), clamp(1.0 - max(sunDir.y, 0.0) * 2.2, 0.0, 1.0));
        float sunHeight = max(sunDir.y, 0.05);
        return mix(groundAlb * (0.28 + 0.72 * sunHeight), horizonCol * 0.55, horizonBlend) * (0.6 + 0.12 * sunInt);
    }

    float mu = max(d.y, 0.004);
    float cosTheta = clamp(dot(d, sunDir), -1.0, 1.0);

    // Optical air mass approximation (Kasten & Young)
    float airMass = 1.0 / (mu + 0.15 * pow(max(d.y * 90.0 + 3.885, 0.1), -1.253));
    float sunAirMass = 1.0 / (max(sunDir.y, 0.02) + 0.15 * pow(max(sunDir.y * 90.0 + 3.885, 0.1), -1.253));

    // Rayleigh & Mie optical depth
    vec3 betaR = vec3(5.8e-3, 13.5e-3, 33.1e-3) * 14.0;
    vec3 betaM = vec3(2.1e-2) * (0.35 * turbidity);

    vec3 tauView = (betaR + betaM) * airMass * 0.45;
    vec3 tauSun  = (betaR + betaM) * sunAirMass * 0.45;
    vec3 transmittance = exp(-(tauView + tauSun));

    // Rayleigh phase function
    float phaseR = 0.75 * (1.0 + cosTheta * cosTheta);
    // Henyey-Greenstein Mie phase function
    float g = 0.76;
    float g2 = g * g;
    float phaseM = (1.0 - g2) / (4.0 * PI * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 0.01), 1.5));

    vec3 scatterR = betaR * phaseR * (1.0 - exp(-tauView)) / max(betaR + betaM, vec3(1e-4));
    vec3 scatterM = betaM * phaseM * (1.0 - exp(-tauView)) / max(betaR + betaM, vec3(1e-4));

    vec3 sky = (scatterR + scatterM) * sunCol * (sunInt * 1.15) * (0.45 + 0.55 * transmittance);

    // Zenith sky tint + warm sunset horizon glow
    float horizonFactor = pow(1.0 - clamp(d.y, 0.0, 1.0), 4.0);
    vec3 zenithCol = vec3(0.11, 0.28, 0.62) * max(sunDir.y + 0.15, 0.08);
    sky += zenithCol * (1.0 - horizonFactor) * 0.65;
    sky += vec3(0.75, 0.84, 0.96) * horizonFactor * 0.25 * max(sunDir.y + 0.2, 0.1);

    // Crisp physical solar disk + aureole
    float sunDisk = smoothstep(0.99945, 0.99988, cosTheta);
    float sunHalo = pow(max(cosTheta, 0.0), 64.0) * 0.35;
    sky += sunCol * (sunDisk * sunInt * 14.0 + sunHalo * sunInt * 0.35) * exp(-tauSun * 0.6);

    return max(sky, vec3(0.0));
}

vec3 sampleHdri(vec3 dir) {
    if (ubo.skyExtra.x < 0.5) {
        return evalProceduralSky(dir);
    }
    vec3 d = normalize(dir);
    float yaw = ubo.skyTop_giStrength.x;
    float cy = cos(yaw), sy = sin(yaw);
    vec3 rd = vec3(d.x * cy - d.z * sy, d.y, d.x * sy + d.z * cy);

    float u = atan(rd.x, -rd.z) * (0.5 * INV_PI) + 0.5;
    float v = acos(clamp(rd.y, -1.0, 1.0)) * INV_PI;
    vec3 hdr = textureLod(uHdriMap, vec2(u, v), 0.0).rgb;
    return max(hdr, vec3(0.0)) * ubo.postParams.z;
}

// Clean hemisphere sky ambient replacement (replaces legacy Radiance Cascade in v0.6.0)
vec3 sampleSkyHemisphere(vec3 n) {
    return evalProceduralSky(normalize(n)) * 0.22;
}

// ---------------- Orthonormal Basis & Sampling ----------------
void buildBasis(vec3 n, out vec3 t, out vec3 b) {
    vec3 up = abs(n.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    t = normalize(cross(up, n));
    b = cross(n, t);
}

vec3 sampleGGX(vec3 n, vec3 v, float rough, inout uint seed) {
    float a = max(rough * rough, 0.002);
    float r1 = rand01(seed);
    float r2 = rand01(seed);
    float phi = 2.0 * PI * r1;
    float cosTheta = sqrt((1.0 - r2) / (1.0 + (a * a - 1.0) * r2));
    float sinTheta = sqrt(max(0.0, 1.0 - cosTheta * cosTheta));
    vec3 t, b;
    buildBasis(n, t, b);
    vec3 h = normalize(t * (cos(phi) * sinTheta) + b * (sin(phi) * sinTheta) + n * cosTheta);
    return reflect(-v, h);
}

// ---------------- Fast Analytical Ray-Primitive Intersections ----------------
struct HitInfo {
    float t;
    vec3 normal;
    int matId;
    int objId;
    vec2 uv;
};

mat3 eulerToMat3(vec3 r) {
    float cx = cos(r.x), sx = sin(r.x);
    float cy = cos(r.y), sy = sin(r.y);
    float cz = cos(r.z), sz = sin(r.z);
    mat3 rx = mat3(1, 0, 0, 0, cx, -sx, 0, sx, cx);
    mat3 ry = mat3(cy, 0, sy, 0, 1, 0, -sy, 0, cy);
    mat3 rz = mat3(cz, -sz, 0, sz, cz, 0, 0, 0, 1);
    return ry * rx * rz;
}

bool intersectAABB(vec3 ro, vec3 invRd, vec3 bMin, vec3 bMax, float tMax, out float tHit, out vec3 nHit) {
    vec3 t0 = (bMin - ro) * invRd;
    vec3 t1 = (bMax - ro) * invRd;
    vec3 tminV = min(t0, t1);
    vec3 tmaxV = max(t0, t1);
    float tNear = max(max(tminV.x, tminV.y), tminV.z);
    float tFar  = min(min(tmaxV.x, tmaxV.y), tmaxV.z);

    if (tFar < max(tNear, 0.0005) || tNear > tMax) return false;
    tHit = (tNear > 0.0005) ? tNear : tFar;
    if (tHit > tMax) return false;

    vec3 s = step(tminV.yzx, tminV.xyz) * step(tminV.zxy, tminV.xyz);
    nHit = -sign(invRd) * s;
    return true;
}

bool intersectSphere(vec3 ro, vec3 rd, vec3 center, float rad, float tMax, out float tHit, out vec3 nHit) {
    vec3 oc = ro - center;
    float b = dot(oc, rd);
    float c = dot(oc, oc) - rad * rad;
    float h = b * b - c;
    if (h < 0.0) return false;
    h = sqrt(h);
    float t = -b - h;
    if (t < 0.0005) t = -b + h;
    if (t < 0.0005 || t > tMax) return false;
    tHit = t;
    nHit = normalize((ro + rd * t) - center);
    return true;
}

bool intersectCylinderY(vec3 ro, vec3 rd, vec3 center, float rad, float halfH, float tMax, out float tHit, out vec3 nHit) {
    vec3 oc = ro - center;
    float a = rd.x * rd.x + rd.z * rd.z;
    float b = oc.x * rd.x + oc.z * rd.z;
    float c = oc.x * oc.x + oc.z * oc.z - rad * rad;
    float bestT = tMax;
    vec3 bestN = vec3(0.0, 1.0, 0.0);
    bool hit = false;

    if (a > 1e-6) {
        float disc = b * b - a * c;
        if (disc >= 0.0) {
            float s = sqrt(disc);
            float t = (-b - s) / a;
            if (t > 0.0005 && t < bestT) {
                float y = oc.y + rd.y * t;
                if (abs(y) <= halfH) {
                    bestT = t;
                    vec3 p = oc + rd * t;
                    bestN = normalize(vec3(p.x, 0.0, p.z));
                    hit = true;
                }
            }
        }
    }
    if (abs(rd.y) > 1e-6) {
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            float capY = float(sgn) * halfH;
            float t = (capY - oc.y) / rd.y;
            if (t > 0.0005 && t < bestT) {
                vec2 xz = oc.xz + rd.xz * t;
                if (dot(xz, xz) <= rad * rad) {
                    bestT = t;
                    bestN = vec3(0.0, float(sgn), 0.0);
                    hit = true;
                }
            }
        }
    }
    if (!hit) return false;
    tHit = bestT;
    nHit = bestN;
    return true;
}

#ifdef AETHER_USE_HW_RT
// Evaluate alpha-test cutout for non-opaque cgltf foliage/leaves inside rayQueryProceedEXT
bool evalCandidateAlphaCutout(rayQueryEXT rq) {
    int customIdx = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, false);
    if ((customIdx & 0x800000) != 0) return true; // Grass clusters are always opaque
    GpuObject o = objects[customIdx];
    int mid = int(o.rot_matId.w + 0.5);
    GpuMaterial m = materials[mid];
    float cutoff = m.texIndices.w;
    int albIdx = int(floor(m.texIndices.x + 0.5));
    if (cutoff <= 0.001 || albIdx < 0 || albIdx >= 256) return true;
    int primIdx = rayQueryGetIntersectionPrimitiveIndexEXT(rq, false);
    vec2 bary = rayQueryGetIntersectionBarycentricsEXT(rq, false);
    int attrBase = (int(o.anim_flags.z + 0.5) + primIdx) * 3;
    RtMeshVertexAttr a0 = rtMeshAttrs[attrBase + 0];
    RtMeshVertexAttr a1 = rtMeshAttrs[attrBase + 1];
    RtMeshVertexAttr a2 = rtMeshAttrs[attrBase + 2];
    float w0 = 1.0 - bary.x - bary.y;
    vec2 uv = vec2(a0.normal_u.w, a0.tangent_v.w) * w0
            + vec2(a1.normal_u.w, a1.tangent_v.w) * bary.x
            + vec2(a2.normal_u.w, a2.tangent_v.w) * bary.y;
    float alpha = sampleBindlessTex(albIdx, uv).a;
    return alpha > cutoff;
}

HitInfo traceSceneEx(vec3 ro, vec3 rd, float maxT, bool skipGlass) {
    HitInfo best;
    best.t = maxT;
    best.normal = vec3(0.0, 1.0, 0.0);
    best.matId = -1;
    best.objId = -1;
    best.uv = vec2(0.0);

    // Mask: 0x01 = opaque scene, 0x02 = water/glass, 0x04 = opaque grass clusters
    uint cullMask = skipGlass ? (0x01u | 0x04u) : 0xFFu;
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq, topLevelAS, gl_RayFlagsNoneEXT, cullMask, ro, 0.0008, rd, maxT);
    while (rayQueryProceedEXT(rq)) {
        if (rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT) {
            if (evalCandidateAlphaCutout(rq)) {
                rayQueryConfirmIntersectionEXT(rq);
            }
        }
    }

    if (rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionTriangleEXT) {
        best.t = rayQueryGetIntersectionTEXT(rq, true);
        int customIdx = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, true);
        int primIdx = rayQueryGetIntersectionPrimitiveIndexEXT(rq, true);
        vec2 bary = rayQueryGetIntersectionBarycentricsEXT(rq, true);
        float w0 = 1.0 - bary.x - bary.y;

        vec3 localN = vec3(0.0, 1.0, 0.0);
        if ((customIdx & 0x800000) != 0) {
            // Procedural opaque grass cluster (mask 0x04)
            best.objId = -2;
            best.matId = customIdx & 0x7FFFFF;
            localN = normalize(vec3(0.15 * sin(float(primIdx)), 0.92, 0.15 * cos(float(primIdx))));
            best.uv = bary;
        } else {
            GpuObject o = objects[customIdx];
            best.objId = customIdx;
            best.matId = int(o.rot_matId.w + 0.5);
            int pType = int(o.pos_type.w + 0.5);
            if (pType == 3) {
                // cgltf loaded mesh with smooth normals, tangents, and UVs in rtMeshAttrs
                int attrBase = (int(o.anim_flags.z + 0.5) + primIdx) * 3;
                RtMeshVertexAttr a0 = rtMeshAttrs[attrBase + 0];
                RtMeshVertexAttr a1 = rtMeshAttrs[attrBase + 1];
                RtMeshVertexAttr a2 = rtMeshAttrs[attrBase + 2];
                localN = normalize(a0.normal_u.xyz * w0 + a1.normal_u.xyz * bary.x + a2.normal_u.xyz * bary.y);
                best.uv = vec2(a0.normal_u.w, a0.tangent_v.w) * w0
                        + vec2(a1.normal_u.w, a1.tangent_v.w) * bary.x
                        + vec2(a2.normal_u.w, a2.tangent_v.w) * bary.y;
            } else {
                int triBase = (pType == 0) ? 0 : ((pType == 1) ? 12 : 972);
                int baseIdx = (triBase + primIdx) * 3;
                vec3 n0 = rtTriNormals[baseIdx + 0].xyz;
                vec3 n1 = rtTriNormals[baseIdx + 1].xyz;
                vec3 n2 = rtTriNormals[baseIdx + 2].xyz;
                localN = normalize(n0 * w0 + n1 * bary.x + n2 * bary.y);
            }
        }

        // Exact normal transformation for arbitrary non-uniform scale/rotation: transpose(mat3(worldToObject)) * localN
        mat4x3 w2o = rayQueryGetIntersectionWorldToObjectEXT(rq, true);
        vec3 worldN = vec3(
            w2o[0][0] * localN.x + w2o[0][1] * localN.y + w2o[0][2] * localN.z,
            w2o[1][0] * localN.x + w2o[1][1] * localN.y + w2o[1][2] * localN.z,
            w2o[2][0] * localN.x + w2o[2][1] * localN.y + w2o[2][2] * localN.z
        );
        best.normal = normalize(worldN);
    }
    return best;
}

HitInfo traceScene(vec3 ro, vec3 rd, float maxT) {
    return traceSceneEx(ro, rd, maxT, false);
}

// Hardware RT-core shadow ray (mask 0x01|0x04 skips water/glass 0x02, handles alpha-test leaves!)
bool traceShadow(vec3 ro, vec3 rd, float maxT) {
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq, topLevelAS,
        gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsSkipClosestHitShaderEXT,
        0x01u | 0x04u, ro, 0.0012, rd, maxT);
    while (rayQueryProceedEXT(rq)) {
        if (rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT) {
            if (evalCandidateAlphaCutout(rq)) {
                rayQueryConfirmIntersectionEXT(rq);
            }
        }
    }
    return rayQueryGetIntersectionTypeEXT(rq, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}
#else
HitInfo traceSceneEx(vec3 ro, vec3 rd, float maxT, bool skipGlass) {
    HitInfo best;
    best.t = maxT;
    best.normal = vec3(0.0, 1.0, 0.0);
    best.matId = -1;
    best.objId = -1;
    best.uv = vec2(0.0);

    int count = int(ubo.renderParams.z);
    if (count <= 0) return best;

    vec3 safeRd = vec3(
        abs(rd.x) < 1e-6 ? 1e-6 : rd.x,
        abs(rd.y) < 1e-6 ? 1e-6 : rd.y,
        abs(rd.z) < 1e-6 ? 1e-6 : rd.z
    );
    vec3 invRd = 1.0 / safeRd;

    int stack[32];
    int sp = 0;
    float rootT = intersectAabbFast(ro, invRd, bvhNodes[0].aabbMin_leftFirst.xyz, bvhNodes[0].aabbMax_primCount.xyz, best.t);
    if (rootT < 1e29) stack[sp++] = 0;

    while (sp > 0) {
        int nodeIdx = stack[--sp];
        GpuBvhNode node = bvhNodes[nodeIdx];
        int primCount = int(node.aabbMax_primCount.w + 0.5);

        if (primCount > 0) {
            int firstPrim = int(node.aabbMin_leftFirst.w + 0.5);
            for (int k = 0; k < primCount; ++k) {
                int i = firstPrim + k;
                GpuObject o = objects[i];
                int mid = int(o.rot_matId.w + 0.5);
                if (skipGlass && materials[mid].pbr_params.z > 0.5) continue;

                int pType = int(o.pos_type.w + 0.5);
                vec3 pos = o.pos_type.xyz;
                vec3 sz = o.size_param.xyz;
                float tHit;
                vec3 nHit;
                bool ok = false;

                if (pType == 0) {
                    vec3 rot = o.rot_matId.xyz;
                    if (dot(rot, rot) < 1e-6) {
                        ok = intersectAABB(ro, invRd, pos - sz, pos + sz, best.t, tHit, nHit);
                    } else {
                        mat3 m = eulerToMat3(rot);
                        mat3 invM = transpose(m);
                        vec3 lro = invM * (ro - pos);
                        vec3 lrd = invM * rd;
                        vec3 lSafe = vec3(abs(lrd.x) < 1e-6 ? 1e-6 : lrd.x,
                                          abs(lrd.y) < 1e-6 ? 1e-6 : lrd.y,
                                          abs(lrd.z) < 1e-6 ? 1e-6 : lrd.z);
                        ok = intersectAABB(lro, 1.0 / lSafe, -sz, sz, best.t, tHit, nHit);
                        if (ok) nHit = normalize(m * nHit);
                    }
                } else if (pType == 1) {
                    ok = intersectSphere(ro, rd, pos, sz.x, best.t, tHit, nHit);
                } else if (pType == 2) {
                    ok = intersectCylinderY(ro, rd, pos, sz.x, sz.y, best.t, tHit, nHit);
                }

                if (ok && tHit < best.t) {
                    best.t = tHit;
                    best.normal = nHit;
                    best.matId = mid;
                    best.objId = i;
                }
            }
        } else {
            int leftIdx = nodeIdx + 1;
            int rightIdx = int(node.aabbMin_leftFirst.w + 0.5);
            float tL = intersectAabbFast(ro, invRd, bvhNodes[leftIdx].aabbMin_leftFirst.xyz, bvhNodes[leftIdx].aabbMax_primCount.xyz, best.t);
            float tR = intersectAabbFast(ro, invRd, bvhNodes[rightIdx].aabbMin_leftFirst.xyz, bvhNodes[rightIdx].aabbMax_primCount.xyz, best.t);
            if (tL < 1e29 && tR < 1e29) {
                if (tL < tR) {
                    if (sp < 30) { stack[sp++] = rightIdx; stack[sp++] = leftIdx; }
                } else {
                    if (sp < 30) { stack[sp++] = leftIdx; stack[sp++] = rightIdx; }
                }
            } else if (tL < 1e29) {
                if (sp < 31) stack[sp++] = leftIdx;
            } else if (tR < 1e29) {
                if (sp < 31) stack[sp++] = rightIdx;
            }
        }
    }
    return best;
}

HitInfo traceScene(vec3 ro, vec3 rd, float maxT) {
    return traceSceneEx(ro, rd, maxT, false);
}

// Shadow rays pass cleanly through tempered architectural glass (BVH-accelerated)!
bool traceShadow(vec3 ro, vec3 rd, float maxT) {
    int count = int(ubo.renderParams.z);
    if (count <= 0) return false;

    vec3 safeRd = vec3(
        abs(rd.x) < 1e-6 ? 1e-6 : rd.x,
        abs(rd.y) < 1e-6 ? 1e-6 : rd.y,
        abs(rd.z) < 1e-6 ? 1e-6 : rd.z
    );
    vec3 invRd = 1.0 / safeRd;

    int stack[32];
    int sp = 0;
    float rootT = intersectAabbFast(ro, invRd, bvhNodes[0].aabbMin_leftFirst.xyz, bvhNodes[0].aabbMax_primCount.xyz, maxT);
    if (rootT < 1e29) stack[sp++] = 0;

    while (sp > 0) {
        int nodeIdx = stack[--sp];
        GpuBvhNode node = bvhNodes[nodeIdx];
        int primCount = int(node.aabbMax_primCount.w + 0.5);

        if (primCount > 0) {
            int firstPrim = int(node.aabbMin_leftFirst.w + 0.5);
            for (int k = 0; k < primCount; ++k) {
                int i = firstPrim + k;
                GpuObject o = objects[i];
                int mid = int(o.rot_matId.w + 0.5);
                if (materials[mid].pbr_params.z > 0.5) continue; // Glass transmits sunlight!

                int pType = int(o.pos_type.w + 0.5);
                vec3 pos = o.pos_type.xyz;
                vec3 sz = o.size_param.xyz;
                float tHit;
                vec3 nHit;
                bool ok = false;

                if (pType == 0) {
                    vec3 rot = o.rot_matId.xyz;
                    if (dot(rot, rot) < 1e-6) {
                        ok = intersectAABB(ro, invRd, pos - sz, pos + sz, maxT, tHit, nHit);
                    } else {
                        mat3 m = eulerToMat3(rot);
                        mat3 invM = transpose(m);
                        vec3 lro = invM * (ro - pos);
                        vec3 lrd = invM * rd;
                        vec3 lSafe = vec3(abs(lrd.x) < 1e-6 ? 1e-6 : lrd.x,
                                          abs(lrd.y) < 1e-6 ? 1e-6 : lrd.y,
                                          abs(lrd.z) < 1e-6 ? 1e-6 : lrd.z);
                        ok = intersectAABB(lro, 1.0 / lSafe, -sz, sz, maxT, tHit, nHit);
                    }
                } else if (pType == 1) {
                    ok = intersectSphere(ro, rd, pos, sz.x, maxT, tHit, nHit);
                } else if (pType == 2) {
                    ok = intersectCylinderY(ro, rd, pos, sz.x, sz.y, maxT, tHit, nHit);
                }
                if (ok) return true;
            }
        } else {
            int leftIdx = nodeIdx + 1;
            int rightIdx = int(node.aabbMin_leftFirst.w + 0.5);
            float tL = intersectAabbFast(ro, invRd, bvhNodes[leftIdx].aabbMin_leftFirst.xyz, bvhNodes[leftIdx].aabbMax_primCount.xyz, maxT);
            float tR = intersectAabbFast(ro, invRd, bvhNodes[rightIdx].aabbMin_leftFirst.xyz, bvhNodes[rightIdx].aabbMax_primCount.xyz, maxT);
            if (tL < 1e29 && sp < 31) stack[sp++] = leftIdx;
            if (tR < 1e29 && sp < 31) stack[sp++] = rightIdx;
        }
    }
    return false;
}

#endif

// ---------------- Architectural Procedural Micro-Surface Details ----------------
float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float valueNoise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm2(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 3; ++i) {
        v += a * valueNoise2(p);
        p *= 2.07;
        a *= 0.5;
    }
    return v;
}

// ---- Smooth Architectural / HL2-Style Animated Water Waves (3 smooth layers, low amp 0.02-0.035) ----
float waterWaveHeight(vec2 xz, float t, vec3 camPos) {
    float w = 0.0;
    // 3 smooth, coherent, low-frequency wave layers for glassy reflections (no noisy static!)
    w += sin(dot(xz, vec2( 1.35,  0.95)) + t * 1.45) * 0.50;
    w += sin(dot(xz, vec2(-1.10,  1.65)) - t * 1.80) * 0.34;
    w += sin(dot(xz, vec2( 2.25, -1.75)) + t * 2.20) * 0.16;
    // Subtle smooth radial ripple if player steps close to pool
    float dCam = length(xz - camPos.xz);
    if (dCam < 4.5 && camPos.x < -14.0) {
        w += sin(dCam * 6.5 - t * 4.2) * exp(-dCam * 0.95) * 0.25;
    }
    return w;
}

vec3 waterNormal(vec3 p, float t, vec3 camPos) {
    float ts = t * max(ubo.waterParams.y, 0.0);
    float amp = clamp(ubo.waterParams.x, 0.001, 0.12);
    float eps = 0.06;
    float h0 = waterWaveHeight(p.xz, ts, camPos);
    float hx = waterWaveHeight(p.xz + vec2(eps, 0.0), ts, camPos);
    float hz = waterWaveHeight(p.xz + vec2(0.0, eps), ts, camPos);
    vec2 grad = vec2(hx - h0, hz - h0) / eps;
    return normalize(vec3(-grad.x * amp, 1.0, -grad.y * amp));
}

float waterCaustics(vec3 p, float t) {
    // Dual-layer animated Voronoi/interference caustics projected by overhead skylight
    vec2 uv1 = p.xz * 1.35 + vec2(t * 0.32, -t * 0.24);
    vec2 uv2 = p.xz * 1.85 + vec2(-t * 0.27, t * 0.36);
    float a = abs(sin(uv1.x * 3.1 + sin(uv1.y * 2.7 + t * 1.6)) * cos(uv1.y * 3.3 - cos(uv1.x * 2.5 - t * 1.4)));
    float b = abs(sin(uv2.x * 2.9 - cos(uv2.y * 3.1 - t * 1.9)) * cos(uv2.y * 2.8 + sin(uv2.x * 3.4 + t * 1.5)));
    float c = pow(clamp(1.0 - min(a, b) * 1.15, 0.0, 1.0), 3.2);
    return c;
}

void evaluateMaterialDetailEx(int detailId, vec3 p, inout vec3 n, float dist, inout vec3 albedo, inout float rough, inout float metallic) {
    if (detailId >= 10 && detailId <= 15) {
        int layer = detailId - 10;
        vec3 geomN = normalize(n);
        vec2 uv;
        vec3 T, B;
        if (abs(geomN.y) > 0.6) {
            uv = p.xz;
            T = vec3(1.0, 0.0, 0.0);
            B = vec3(0.0, 0.0, geomN.y > 0.0 ? 1.0 : -1.0);
        } else if (abs(geomN.x) > 0.6) {
            uv = p.zy;
            T = vec3(0.0, 0.0, geomN.x > 0.0 ? -1.0 : 1.0);
            B = vec3(0.0, 1.0, 0.0);
        } else {
            uv = p.xy;
            T = vec3(geomN.z > 0.0 ? 1.0 : -1.0, 0.0, 0.0);
            B = vec3(0.0, 1.0, 0.0);
        }
        // Mosaic tiles look crisp at 1.25x repeat; gallery samples at 0.95x
        float uvScale = (layer == 5) ? 1.25 : 0.95;
        uv *= uvScale;

        // Distance-Based Texture & Shading LOD (gentle curve so relief stays razor-sharp across the room!)
        bool lodOn = (int(ubo.skyHorizon_reflStr.z + 0.5) & 2) != 0;
        float mipLod = lodOn ? clamp(log2(max(dist * 0.14, 1.0)), 0.0, 5.5) : 0.0;
        float normalFade = lodOn ? clamp(1.0 - max(dist - 8.0, 0.0) * 0.025, 0.45, 1.0) : 1.0;

        // 8-Step Parallax Occlusion Mapping (POM) from real 16-bit Poly Haven Displacement map (uPbrRough.a)!
        if (dist < 16.0) {
            vec3 V = normalize(ubo.camPos_fov.xyz - p);
            vec3 viewTS = vec3(dot(V, T), dot(V, B), max(abs(dot(V, geomN)), 0.22));
            float heightScale = (layer == 2) ? 0.048 : ((layer == 3 || layer == 5) ? 0.032 : 0.026);
            heightScale *= clamp(1.0 - dist / 16.0, 0.0, 1.0);
            vec2 deltaUV = (viewTS.xy / viewTS.z) * heightScale / 8.0;
            vec2 curUV = uv;
            float curLayerDepth = 0.0;
            float curH = 1.0 - textureLod(uPbrRough, vec3(curUV, float(layer)), mipLod).a;
            for (int s = 0; s < 8; ++s) {
                if (curLayerDepth >= curH) break;
                curUV -= deltaUV;
                curLayerDepth += 0.125;
                curH = 1.0 - textureLod(uPbrRough, vec3(curUV, float(layer)), mipLod).a;
            }
            // Linear interpolation between last two POM steps for smooth relief
            vec2 prevUV = curUV + deltaUV;
            float afterD = curH - curLayerDepth;
            float beforeD = (1.0 - textureLod(uPbrRough, vec3(prevUV, float(layer)), mipLod).a) - (curLayerDepth - 0.125);
            float w = clamp(afterD / max(afterD - beforeD, 1e-4), 0.0, 1.0);
            uv = mix(curUV, prevUV, w);
        }

        // Sample ALL Poly Haven PBR maps: Albedo, Normal GL, AO, Roughness, Metallic, Displacement
        vec3 texAlb  = textureLod(uPbrAlbedo, vec3(uv, float(layer)), mipLod).rgb;
        vec4 texArmh = textureLod(uPbrRough,  vec3(uv, float(layer)), mipLod);
        float texAo    = texArmh.r;
        float texRough = texArmh.g;
        float texMetal = texArmh.b;
        float texDisp  = texArmh.a;

        // Accurate sRGB -> Linear with subtle cavity AO & height micro-shadowing for rich 3D volume
        vec3 linAlb = pow(max(texAlb, vec3(0.002)), vec3(2.2));
        float cavity = clamp(texAo * (0.78 + 0.26 * texDisp), 0.22, 1.05);
        albedo = linAlb * cavity;

        // Full dynamic range Roughness & Metallic directly from real 16-bit Poly Haven maps
        if (layer == 0) {
            // Fabric: tactile weave with real sheen contrast
            rough = clamp(texRough * 0.92 + 0.06, 0.35, 0.94);
            metallic = 0.0;
        } else if (layer == 1) {
            // Plywood: warm satin wood grain
            rough = clamp(texRough * 0.85, 0.22, 0.88);
            metallic = 0.0;
        } else if (layer == 2) {
            // Red brick: crisp matte mortar + mineral brick variation
            rough = clamp(texRough * 0.95, 0.45, 0.96);
            metallic = 0.0;
        } else if (layer == 3) {
            // Metal plate: real Poly Haven metallic + specular contrast
            rough = clamp(texRough * 0.78, 0.12, 0.75);
            metallic = clamp(texMetal * 1.35 + 0.35, 0.25, 0.96);
        } else if (layer == 4) {
            // Red leather: rich semi-glossy grain & creases
            rough = clamp(texRough * 0.82, 0.18, 0.78);
            metallic = 0.0;
        } else {
            // Layer 5: Bright light-aqua / white ceramic Pool Mosaic with crisp procedural grout
            vec2 tileCell = fract(uv * 3.0);
            float groutLine = smoothstep(0.03, 0.075, min(tileCell.x, 1.0 - tileCell.x))
                            * smoothstep(0.03, 0.075, min(tileCell.y, 1.0 - tileCell.y));
            vec2 cid = floor(uv * 3.0);
            float tileHash = fract(sin(dot(cid, vec2(127.1, 311.7))) * 43758.5453);
            vec3 brightTile = mix(vec3(0.72, 0.88, 0.92), vec3(0.86, 0.95, 0.97), tileHash);
            vec3 groutCol   = vec3(0.92, 0.94, 0.95);
            albedo = mix(groutCol, mix(brightTile, linAlb * 1.45, 0.35), groutLine);
            rough = mix(0.78, 0.14, groutLine);
            metallic = 0.0;
        }

        // Strong crisp Tangent-Space Normal Map perturbation (1.65x relief!)
        vec3 mapN = textureLod(uPbrNormal, vec3(uv, float(layer)), mipLod).xyz * 2.0 - 1.0;
        float nStr = (layer == 2 || layer == 5) ? 1.85 : 1.55;
        mapN.xy *= nStr * normalFade;
        n = normalize(T * mapN.x + B * mapN.y + geomN * max(mapN.z, 0.18));
        return;
    }

    vec2 uv = abs(n.y) > 0.6 ? p.xz : (abs(n.x) > 0.6 ? p.zy : p.xy);

    if (detailId == 1) {
        // Gallery matte white plaster with subtle micro-stucco & architectural joints
        float micro = fbm2(uv * 2.4) - 0.5;
        vec2 panel = abs(fract(uv * 0.25 + 0.5) - 0.5);
        float seam = smoothstep(0.004, 0.011, min(panel.x, panel.y));
        albedo *= mix(0.93, 1.0, seam) * (1.0 + micro * 0.04);
        rough = clamp(rough + micro * 0.05, 0.58, 0.95);
    } else if (detailId == 2) {
        // Poured architectural concrete (albedo kept 0.68-0.78 per PBR spec)
        float n1 = fbm2(uv * 0.8);
        float n2 = fbm2(uv * 4.2);
        vec2 slab = abs(fract(uv * 0.333 + 0.5) - 0.5);
        float joint = smoothstep(0.004, 0.010, min(slab.x, slab.y));
        albedo *= mix(0.82, 1.0, joint) * (0.93 + n1 * 0.11 + (n2 - 0.5) * 0.04);
        rough = clamp(rough + (n1 - 0.5) * 0.14, 0.38, 0.85);
    } else if (detailId == 3) {
        // Warm natural oak wood planks
        vec2 plankUV = vec2(uv.x * 5.0, uv.y * 0.85);
        float row = floor(plankUV.x);
        float stagger = fract(plankUV.y + hash21(vec2(row, 1.7)));
        float plankTone = 0.88 + hash21(vec2(row, floor(plankUV.y + hash21(vec2(row, 1.7))))) * 0.20;
        float grain = sin(uv.x * 55.0 + fbm2(vec2(uv.x * 6.0, uv.y * 1.2)) * 8.0) * 0.5 + 0.5;
        float gapX = smoothstep(0.012, 0.030, min(fract(plankUV.x), 1.0 - fract(plankUV.x)));
        float gapY = smoothstep(0.004, 0.012, min(stagger, 1.0 - stagger));
        albedo *= plankTone * (0.88 + grain * 0.16) * mix(0.60, 1.0, gapX * gapY);
        rough = clamp(rough + (1.0 - grain) * 0.10, 0.36, 0.68);
    } else if (detailId == 4) {
        // Brushed architectural steel / metal floor plates
        float brush = valueNoise2(vec2(uv.x * 28.0, uv.y * 2.5));
        vec2 tile = abs(fract(uv * 0.5 + 0.5) - 0.5);
        float seam = smoothstep(0.006, 0.014, min(tile.x, tile.y));
        albedo *= mix(0.76, 1.0, seam) * (0.92 + brush * 0.12);
        rough = clamp(rough + (brush - 0.5) * 0.08, 0.12, 0.32);
    } else if (detailId == 5) {
        // Polished white Carrara marble with crisp veins
        float vNoise = fbm2(uv * 1.15);
        float vein = 1.0 - smoothstep(0.0, 0.14, abs(sin((uv.x + uv.y * 0.65) * 2.2 + vNoise * 5.2)));
        vec2 tile = abs(fract(uv * 0.5 + 0.5) - 0.5);
        float seam = smoothstep(0.003, 0.008, min(tile.x, tile.y));
        albedo = mix(albedo, albedo * vec3(0.72, 0.74, 0.78), vein * 0.60) * mix(0.88, 1.0, seam);
        rough = clamp(rough + vein * 0.04, 0.08, 0.24);
    } else if (detailId == 6) {
        // Matte dark basalt stone
        float n1 = fbm2(uv * 2.4);
        albedo *= (0.86 + n1 * 0.24);
        rough = clamp(rough + (n1 - 0.5) * 0.12, 0.40, 0.80);
    } else if (detailId == 8) {
        // Brushed museum gold/brass artifact
        float brush = valueNoise2(vec2(uv.x * 32.0, uv.y * 4.0));
        albedo *= (0.94 + brush * 0.10);
        rough = clamp(rough + (brush - 0.5) * 0.06, 0.08, 0.25);
    } else if (detailId == 16) {
        // Procedural grass blade shading (darker root, bright sunlit yellow-green tip)
        float h = clamp(p.y * 2.8, 0.0, 1.0);
        float varN = valueNoise2(p.xz * 2.5);
        albedo = mix(vec3(0.08, 0.20, 0.04), vec3(0.24, 0.44, 0.10), h) * (0.82 + 0.36 * varN);
        rough = mix(0.68, 0.44, h);
    }
}

vec2 computeWorldBoxUV(vec3 p, vec3 n, vec2 uvScale) {
    vec3 an = abs(n);
    vec2 wuv;
    if (an.y >= an.x && an.y >= an.z) {
        wuv = p.xz;
    } else if (an.x >= an.z) {
        wuv = vec2(p.z, -p.y);
    } else {
        wuv = vec2(p.x, -p.y);
    }
    return wuv * max(uvScale, vec2(0.001));
}

// Soft Triplanar Weights (v0.6.1) — eliminates harsh UV seams on spheres, ramps, and curved CSG geometry
vec3 computeTriplanarWeights(vec3 n, float blendSharpness) {
    vec3 w = pow(max(abs(n), vec3(1e-4)), vec3(max(blendSharpness, 1.0)));
    return w / max(w.x + w.y + w.z, 1e-5);
}

vec4 sampleBindlessTriplanar(int texIdx, vec3 p, vec3 n, vec2 uvScale, float blendSharpness) {
    vec2 sc = max(uvScale, vec2(0.001));
    vec3 w = computeTriplanarWeights(n, blendSharpness);
    vec4 tx = sampleBindlessTex(texIdx, vec2(p.z, -p.y) * sc);
    vec4 ty = sampleBindlessTex(texIdx, p.xz * sc);
    vec4 tz = sampleBindlessTex(texIdx, vec2(p.x, -p.y) * sc);
    return tx * w.x + ty * w.y + tz * w.z;
}

// Smooth 2-layer material blending by height / mask / wetness
void blendMaterialLayerByMask(inout vec3 albedo, inout float rough, vec3 layerAlbedo, float layerRough, float mask, float edgeSmooth) {
    float t = smoothstep(0.5 - edgeSmooth, 0.5 + edgeSmooth, clamp(mask, 0.0, 1.0));
    albedo = mix(albedo, layerAlbedo, t);
    rough = mix(rough, layerRough, t);
}

void applyBindlessMaterialTextures(GpuMaterial m, vec2 uv, vec3 p, inout vec3 n, inout vec3 albedo, inout float rough) {
    bool useTriplanar = (m.uvParams.x > 0.5);
    vec2 sampleUv = useTriplanar ? computeWorldBoxUV(p, n, m.uvParams.yz)
                                 : ((dot(uv, uv) > 1e-8) ? uv : computeWorldBoxUV(p, n, vec2(0.5)));
    int albIdx = int(floor(m.texIndices.x + 0.5));
    int nrmIdx = int(floor(m.texIndices.y + 0.5));
    int rghIdx = int(floor(m.texIndices.z + 0.5));
    if (albIdx >= 0 && albIdx < MAX_BINDLESS_TEX) {
        vec3 sampledAlb = useTriplanar
            ? sampleBindlessTriplanar(albIdx, p, n, m.uvParams.yz, 4.0).rgb
            : sampleBindlessTex(albIdx, sampleUv).rgb;
        albedo *= sampledAlb;
    }
    if (rghIdx >= 0 && rghIdx < MAX_BINDLESS_TEX) {
        float sampledRgh = useTriplanar
            ? sampleBindlessTriplanar(rghIdx, p, n, m.uvParams.yz, 4.0).r
            : sampleBindlessTex(rghIdx, sampleUv).r;
        rough = clamp(sampledRgh, 0.03, 0.98);
    }
    if (nrmIdx >= 0 && nrmIdx < MAX_BINDLESS_TEX) {
        vec2 nXY = (useTriplanar
            ? sampleBindlessTriplanar(nrmIdx, p, n, m.uvParams.yz, 4.0).rg
            : sampleBindlessTex(nrmIdx, sampleUv).rg) * 2.0 - 1.0;
        float nZ = sqrt(max(1.0 - dot(nXY, nXY), 0.05));
        vec3 T, B;
        buildBasis(n, T, B);
        n = normalize(T * nXY.x + B * nXY.y + n * nZ);
    }
}

// Projected OBB Decals: applied right after primary hit P (inside local [-0.5, 0.5]^3) before lighting/PT!
void applyProjectedDecals(vec3 p, inout vec3 n, inout vec3 albedo, inout float rough, inout float metallic, inout float reactive) {
    int count = int(ubo.decalGrassParams.x + 0.5);
    float globalOp = ubo.decalGrassParams.y;
    if (count <= 0 || globalOp <= 0.001) return;

    for (int i = 0; i < count; ++i) {
        GpuDecal d = decals[i];
        vec3 lp = (d.invModel * vec4(p, 1.0)).xyz;
        if (abs(lp.x) > 0.5 || abs(lp.y) > 0.5 || abs(lp.z) > 0.5) continue;

        vec2 duv = lp.xz + 0.5;
        // Organic edge mask (radial + noise breakup for natural puddles/moss)
        vec2 centered = lp.xz * 2.0;
        float r2 = dot(centered, centered);
        float edgeN = fbm2(p.xz * 2.1 + vec2(float(i) * 3.7)) * 0.28;
        float radialMask = 1.0 - smoothstep(0.55, 1.02, sqrt(r2) + edgeN - 0.14);
        float yMask = 1.0 - smoothstep(0.35, 0.5, abs(lp.y));
        float alpha = clamp(d.color_opacity.w * globalOp * radialMask * yMask, 0.0, 1.0);
        if (alpha <= 0.005) continue;

        int flags = int(d.texIndices_flags.w + 0.5);
        vec3 dAlb = d.color_opacity.rgb;
        float dRgh = d.rough_metal_pad.x;
        int albIdx = int(floor(d.texIndices_flags.x + 0.5));
        if (albIdx >= 0 && albIdx < MAX_BINDLESS_TEX) {
            vec4 ts = sampleBindlessTex(albIdx, duv);
            dAlb *= ts.rgb;
            alpha *= ts.a;
        }
        int rghIdx = int(floor(d.texIndices_flags.z + 0.5));
        if (rghIdx >= 0 && rghIdx < MAX_BINDLESS_TEX) {
            dRgh = sampleBindlessTex(rghIdx, duv).r;
        }

        // Bit 3 = wet puddle (darkens porous substrate, flattens normal to mirror-smooth + reactive for crisp PT reflections!)
        if ((flags & 8) != 0) {
            albedo = mix(albedo, albedo * dAlb, alpha);
            rough = mix(rough, dRgh, alpha);
            n = normalize(mix(n, vec3(0.0, 1.0, 0.0), alpha * 0.92));
            reactive = max(reactive, alpha * 0.85);
        } else {
            if ((flags & 1) != 0) albedo = mix(albedo, dAlb, alpha);
            if ((flags & 4) != 0) rough = mix(rough, dRgh, alpha);
        }
    }
}

void evaluateMaterialDetail(int detailId, vec3 p, vec3 n, inout vec3 albedo, inout float rough, inout float metallic) {
    vec3 tmpN = n;
    evaluateMaterialDetailEx(detailId, p, tmpN, 4.0, albedo, rough, metallic);
}

// ---------------- PBR GGX BRDF ----------------
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float distributionGGX(vec3 N, vec3 H, float rough) {
    float a = max(rough * rough, 0.002);
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 1e-6);
}

float geometrySchlickGGX(float NdotV, float rough) {
    float r = rough + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-6);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float rough) {
    return geometrySchlickGGX(max(dot(N, V), 0.0), rough) *
           geometrySchlickGGX(max(dot(N, L), 0.0), rough);
}

vec3 evalPBR(vec3 N, vec3 V, vec3 L, vec3 albedo, float metallic, float rough, vec3 radiance) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 H = normalize(V + L);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float D = distributionGGX(N, H, rough);
    float G = geometrySmith(N, V, L, rough);
    vec3  F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 spec = (D * G * F) / max(4.0 * max(dot(N, V), 0.0) * NdotL, 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    return (kD * albedo * INV_PI + spec) * radiance * NdotL;
}


// VERO Engine v0.6.1 — FluidVolume Heightfield + Beer-Lambert Absorption + Rain Wetness
vec3 evalWaterBeerLambert(vec3 shallowCol, vec3 deepCol, vec3 absorption, float depth, float foam, vec3 foamColor) {
    vec3 transmittance = exp(-max(absorption, vec3(0.01)) * max(depth, 0.0));
    vec3 waterCol = mix(deepCol, shallowCol, transmittance);
    return mix(waterCol, foamColor, clamp(foam, 0.0, 1.0));
}

vec3 evalWaterHeightfieldNormal(vec2 uv, vec2 flowVel, float time, float heightGradX, float heightGradZ) {
    // 4-step micro-ripple flowmap perturbation combined with FluidVolume heightfield gradient
    vec2 p1 = uv * 18.0 - flowVel * time * 1.4;
    vec2 p2 = uv * 29.0 + flowVel.yx * time * 0.9;
    float rX = (sin(p1.x + cos(p1.y)) * 0.035 + cos(p2.x - p2.y) * 0.02);
    float rZ = (cos(p1.y + sin(p1.x)) * 0.035 + sin(p2.y + p2.x) * 0.02);
    return normalize(vec3(-(heightGradX + rX), 1.0, -(heightGradZ + rZ)));
}

void applySurfaceWetness(vec3 worldPos, vec3 N, float wetness, inout vec3 albedo, inout float rough) {
    if (wetness <= 0.001) return;
    float upMask = smoothstep(0.15, 0.75, N.y);
    if (upMask <= 0.001) return;
    // Short upward roof-check ray (20m) to keep covered interiors dry
    bool underRoof = traceShadow(worldPos + N * 0.04, vec3(0.0, 1.0, 0.0), 20.0);
    if (underRoof) return;
    float w = clamp(wetness * upMask, 0.0, 1.0);
    albedo *= mix(1.0, 0.55, w);
    rough = mix(rough, max(0.05, rough * 0.22), w);
}

#endif
