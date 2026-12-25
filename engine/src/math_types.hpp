#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace aether {

struct Vec2 {
    float x = 0.0f, y = 0.0f;
    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
};

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
};

inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(const Vec3& v) {
    float l = length(v);
    return (l > 1e-6f) ? (v / l) : Vec3(0, 1, 0);
}

struct alignas(16) Vec4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
    Vec4() = default;
    Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    Vec4(const Vec3& v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
};

// Column-major 4x4 matrix matching GLSL mat4
struct alignas(16) Mat4 {
    float m[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };

    static Mat4 viewMatrix(const Vec3& eye, const Vec3& right, const Vec3& up, const Vec3& forward) {
        Mat4 v{};
        v.m[0] = right.x;    v.m[4] = right.y;    v.m[8]  = right.z;    v.m[12] = -dot(right, eye);
        v.m[1] = up.x;       v.m[5] = up.y;       v.m[9]  = up.z;       v.m[13] = -dot(up, eye);
        v.m[2] = -forward.x; v.m[6] = -forward.y; v.m[10] = -forward.z; v.m[14] = dot(forward, eye);
        v.m[3] = 0.0f;       v.m[7] = 0.0f;       v.m[11] = 0.0f;       v.m[15] = 1.0f;
        return v;
    }

    static Mat4 projMatrix(float tanHalfFov, float aspect, float zNear = 0.1f, float zFar = 200.0f) {
        Mat4 p{};
        std::memset(p.m, 0, sizeof(p.m));
        float f = 1.0f / tanHalfFov;
        p.m[0]  = f / aspect;
        p.m[5]  = f;
        p.m[10] = (zFar + zNear) / (zNear - zFar);
        p.m[11] = -1.0f;
        p.m[14] = (2.0f * zFar * zNear) / (zNear - zFar);
        return p;
    }

    static Mat4 mul(const Mat4& a, const Mat4& b) {
        Mat4 out{};
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + r] * b.m[c * 4 + k];
                out.m[c * 4 + r] = sum;
            }
        }
        return out;
    }


    static Mat4 inverse(const Mat4& a) {
        const float* m = a.m;
        float inv[16];
        inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
        inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
        inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
        inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
        inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
        inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
        inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
        inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
        inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
        inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
        inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
        inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
        inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
        inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
        inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
        inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
        float det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
        Mat4 out{};
        if (std::abs(det) < 1e-12f) return out;
        float invDet = 1.0f / det;
        for (int i = 0; i < 16; ++i) out.m[i] = inv[i] * invDet;
        return out;
    }

    static Mat4 lookAtPerspective(const Vec3& eye, const Vec3& right, const Vec3& up,
                                  const Vec3& forward, float tanHalfFov, float aspect,
                                  float zNear = 0.1f, float zFar = 200.0f) {
        return mul(projMatrix(tanHalfFov, aspect, zNear, zFar), viewMatrix(eye, right, up, forward));
    }
};

struct alignas(16) GpuObject {
    Vec4 pos_type;    // xyz = center, w = type (0=box, 1=sphere, 2=cylinder)
    Vec4 size_param;  // xyz = halfExtents / radius, w = extra
    Vec4 rot_matId;   // xyz = euler rad, w = matId
    Vec4 anim_flags;  // x = animType, y = animSpeed, z = animAmp, w = solidFlag
    Vec4 prevPos_pad; // xyz = previous frame center (Object Motion Vectors), w = hasPrev (1.0)
};

struct alignas(16) GpuMaterial {
    Vec4 albedo_metallic;    // rgb = albedo, w = metallic
    Vec4 emissive_strength;  // rgb = emissive, w = emissiveIntensity
    Vec4 pbr_params;         // x = roughness, y = clearcoat, z = transmission/glass, w = detailId
    Vec4 texIndices;         // x = albedoTexIdx (-1=none), y = normalTexIdx, z = roughTexIdx, w = alphaCutoff
    Vec4 uvParams;           // x = worldUV (0/1), y = uvScale.x, z = uvScale.y, w = ior
};

struct alignas(16) GpuLight {
    Vec4 pos_radius;
    Vec4 color_intensity;
    Vec4 dir_type;
    Vec4 extra;
};

// 3D Radiance Cascade Probe (6-direction ambient cube = 6 * vec4 = 96 bytes)


enum class ReconstructMode : uint32_t {
    DlssRR = 0, // NVIDIA DLSS Ray Reconstruction (sl.dlss_d)
    Svgf   = 1, // Built-in Temporal + Spatial Path Tracing Denoiser
    Off    = 2  // Raw unbiased Path Tracing (no denoiser)
};

inline const char* reconstructModeName(ReconstructMode m) {
    switch (m) {
        case ReconstructMode::DlssRR: return "DLSS RR";
        case ReconstructMode::Svgf:   return "SVGF";
        default:                      return "OFF";
    }
}

enum class RrPreset : uint32_t {
    Default = 0,
    PresetD = 1,
    PresetE = 2,
    PresetF = 3
};

inline const char* rrPresetName(RrPreset p) {
    switch (p) {
        case RrPreset::PresetD: return "PRESET D";
        case RrPreset::PresetE: return "PRESET E";
        case RrPreset::PresetF: return "PRESET F";
        default:                return "DEFAULT";
    }
}

enum class RenderMode : uint32_t {
    Hybrid = 0,      // v3.2 Hybrid (Screen Probes + 3D RC + Roughness-Split Refl + DLSS SR)
    PathTraceRR = 1  // v3.3 Path Tracing 1 spp + NVIDIA DLSS Ray Reconstruction
};

inline const char* renderModeName(RenderMode m) {
    return (m == RenderMode::PathTraceRR) ? "PT+RR" : "HYBRID";
}

// Flat Linear BVH Node (32 bytes, std430-aligned)
struct alignas(16) GpuBvhNode {
    Vec4 aabbMin_leftFirst; // xyz = aabbMin, w = leftChild (if primCount==0) or firstPrim (if primCount>0)
    Vec4 aabbMax_primCount; // xyz = aabbMax, w = primCount (0 = internal node, >0 = leaf)
};
static_assert(sizeof(GpuBvhNode) == 32, "GpuBvhNode must be 32 bytes");

struct alignas(16) GpuProbe {
    Vec4 dir[6]; // +X, -X, +Y, -Y, +Z, -Z
};

enum class ToneMapMode : int {
    AgX = 0,
    AcesFilmic = 1,
    KhronosNeutral = 2,
    Reinhard = 3
};

inline const char* toneMapModeName(ToneMapMode m) {
    switch (m) {
        case ToneMapMode::AcesFilmic:     return "ACES Filmic";
        case ToneMapMode::KhronosNeutral: return "Khronos PBR Neutral";
        case ToneMapMode::Reinhard:       return "Reinhard";
        default:                          return "AgX";
    }
}

struct ColorGradingSettings {
    ToneMapMode toneMapMode = ToneMapMode::AgX;
    float manualEV          = 0.0f;   // Exposure compensation in EV stops (-4..+4)
    bool autoExposure       = false;  // Compute log-luminance auto-exposure
    float adaptSpeedUp      = 2.2f;   // Bright-to-dark / brightening adaptation speed
    float adaptSpeedDown    = 1.2f;   // Dark-to-bright / darkening adaptation speed
    float minEV             = -3.0f;
    float maxEV             = 4.0f;
    float targetLuminance   = 0.18f;  // Middle grey key
    float lutIntensity      = 1.0f;   // 0..1 blend
    int selectedLutIndex    = 0;      // 0 = None, 1..N = assets/luts/*.cube
};

struct WaterSettings {
    float waveAmp           = 0.028f; // 0.005..0.08
    float waveSpeed         = 1.0f;   // 0.0..3.0
    float absorptionScale   = 1.0f;   // 0.2..3.0
    float causticStrength   = 1.45f;  // 0.0..3.0
};

struct ProceduralSkySettings {
    std::string skyMode = "procedural"; // "procedural" | "hdri"
    float sunElevationDeg = 38.0f;
    float sunAzimuthDeg   = 135.0f;
    float sunIntensity    = 4.6f;
    Vec3  sunColor        = {1.0f, 0.96f, 0.89f};
    float turbidity       = 2.6f;
    Vec3  groundAlbedo    = {0.18f, 0.19f, 0.21f};

    Vec3 computeSunDirection() const {
        constexpr float D2R = 3.14159265358979323846f / 180.0f;
        float el = sunElevationDeg * D2R;
        float az = sunAzimuthDeg * D2R;
        float ce = std::cos(el);
        return normalize(Vec3(ce * std::sin(az), std::sin(el), -ce * std::cos(az)));
    }
};

struct PhysicalCameraSettings {
    bool  enabled      = false;
    float iso          = 100.0f;
    float aperture     = 4.0f;
    float shutterSpeed = 1.0f / 125.0f;

    float computeEV100() const {
        float denom = shutterSpeed > 1e-6f ? shutterSpeed : 1e-6f;
        float ratio = (aperture * aperture) / denom;
        return std::log2(ratio > 1e-6f ? ratio : 1e-6f) - std::log2((iso > 1.0f ? iso : 100.0f) / 100.0f);
    }
    float computeExposureCompensation() const {
        return 12.0f - computeEV100();
    }
};

struct PostProcessToggles {
    bool  bloomEnabled        = true;
    bool  vignetteEnabled     = false;
    bool  chromaticAbEnabled  = false;
    bool  filmGrainEnabled    = false;
    bool  lensDistortEnabled  = false;
    float vignetteStrength    = 0.22f;
    float filmGrainStrength   = 0.03f;
    float chromaticStrength   = 0.0025f;
    float lensDistortStrength = 0.04f;

    uint32_t packBitmask() const {
        uint32_t m = 0;
        if (bloomEnabled)       m |= (1u << 0);
        if (vignetteEnabled)    m |= (1u << 1);
        if (chromaticAbEnabled) m |= (1u << 2);
        if (filmGrainEnabled)   m |= (1u << 3);
        if (lensDistortEnabled) m |= (1u << 4);
        return m;
    }
};

struct alignas(16) SceneUBO {
    Vec4 camPos_fov;          // xyz = pos, w = tanHalfFov
    Vec4 camRight_aspect;     // xyz = right (with roll), w = aspect
    Vec4 camUp_time;          // xyz = up (with roll), w = time
    Vec4 camForward_frame;    // xyz = forward, w = frameIndex
    Mat4 prevViewProj;
    Mat4 currViewProj;        // Unjittered current frame ViewProj for exact static-0 MotionVectors
    Vec4 sunDir_intensity;    // xyz = sunDir, w = sunIntensity
    Vec4 sunColor_fogDensity; // rgb = sunColor, w = volumetricDensity
    Vec4 skyTop_giStrength;   // x = hdriYaw, y = jitterX, z = jitterY, w = giStrength
    Vec4 skyHorizon_reflStr;  // x = displayW, y = displayH, z = useDlss, w = reflStrength
    Vec4 renderParams;        // x = renderW, y = renderH, z = objCount, w = lightCount
    Vec4 flags;               // x = debugMode, y = giSamples, z = aoStrength, w = exposure
    Vec4 postParams;          // x = bloomStrength, y = ptBounces, z = hdriExposure, w = temporalAlpha
    Vec4 colorParams;         // x = toneMapMode, y = manualEV, z = autoExpEnabled, w = lutIntensity
    Vec4 autoExpParams;       // x = adaptSpeedUp, y = adaptSpeedDown, z = minEV, w = maxEV
    Vec4 waterParams;         // x = waveAmp, y = waveSpeed, z = absorptionScale, w = causticStrength
    Vec4 extraParams;         // x = dt, y = targetLum, z = lutSize (0 if disabled), w = unused
    Vec4 fogParams;           // x = density, y = anisotropy, z = steps (8..16), w = intensity
    Vec4 decalGrassParams;    // x = decalCount, y = decalOpacity, z = windStrength, w = grassEnabled
    Vec4 skyGround_turbidity; // xyz = groundAlbedo, w = turbidity
    Vec4 skyExtra;            // x = skyMode (0=procedural, 1=hdri), y = postMask, z = vignetteStr, w = filmGrainStr
};

static_assert(sizeof(GpuObject) == 80, "GpuObject must be 80 bytes");
static_assert(sizeof(GpuMaterial) == 80, "GpuMaterial must be 80 bytes");
static_assert(sizeof(GpuLight) == 64, "GpuLight must be 64 bytes");
static_assert(sizeof(SceneUBO) == 432, "SceneUBO must be 432 bytes");

} // namespace aether
