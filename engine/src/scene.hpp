#pragma once
#include "json_lite.hpp"
#include "math_types.hpp"
#include "decal_system.hpp"
#include "scatter_system.hpp"
#include <algorithm>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace aether {

struct MaterialDef {
    std::string name;
    Vec3 albedo{0.76f, 0.76f, 0.75f};
    float metallic = 0.0f;
    float roughness = 0.78f;
    float clearcoat = 0.0f;
    float transmission = 0.0f;      // > 0.5 = architectural tempered glass
    Vec3 emissive{0.0f, 0.0f, 0.0f};
    float emissiveIntensity = 0.0f;
    std::string detail = "none";    // none, white_plaster, concrete, wood_oak, brushed_metal, marble_white, dark_stone, glass, gold_brushed, grass
    std::string surface = "concrete"; // concrete, wood, metal, marble
    std::string albedoTex;
    std::string normalTex;
    std::string roughTex;
    float alphaCutoff = 0.0f;       // > 0.0 enables alpha-test cutout in rayQueryProceedEXT
    int albedoTexIdx = -1;          // Resolved Bindless slot
    int normalTexIdx = -1;
    int roughTexIdx  = -1;
    float ior        = 1.45f;
    bool worldUV     = false;
    float uvScaleX   = 1.0f;
    float uvScaleY   = 1.0f;
};

struct ObjectDef {
    std::string name;
    std::string type = "box"; // box, sphere, cylinder, mesh
    std::string meshPath;     // .glb / .gltf path when type == "mesh" 
    Vec3 position{0, 0, 0};
    Vec3 prevPosition{0, 0, 0};
    bool hasPrevPos = false;
    Vec3 size{1, 1, 1};
    float param = 0.0f;
    Vec3 rotation{0, 0, 0};
    std::string material = "default";
    std::string anim = "none";
    float animSpeed = 1.0f;
    float animAmp = 0.25f;
    bool solid = true;
};

struct LightDef {
    std::string name;
    std::string type = "point"; // point, spot
    Vec3 position{0, 4, 0};
    Vec3 color{1, 1, 1};
    float intensity = 10.0f;
    float radius = 18.0f;
    Vec3 direction{0, -1, 0};
    float innerAngleDeg = 20.0f;
    float outerAngleDeg = 38.0f;
    float flicker = 0.0f;
    float barHalfLength = 2.0f;
};

struct CameraDef {
    Vec3 position{0.0f, 1.66f, 11.2f};
    float yaw = 0.0f;
    float pitch = 0.04f;
    float roll = 0.0f;
    float fovDeg = 74.0f;

    void getBasis(Vec3& right, Vec3& up, Vec3& forward) const {
        float cp = std::cos(pitch);
        forward = normalize(Vec3(std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp));
        Vec3 baseRight = normalize(cross(forward, Vec3(0, 1, 0)));
        Vec3 baseUp = normalize(cross(baseRight, forward));

        float cr = std::cos(roll);
        float sr = std::sin(roll);
        right = normalize(baseRight * cr + baseUp * sr);
        up    = normalize(baseUp * cr - baseRight * sr);
    }
};

struct EnvironmentDef {
    std::string hdriPath = "engine://hdri/kloofendal_48d_partly_cloudy_puresky_2k.hdr";
    float hdriExposure = 1.20f;
    float hdriYaw = 0.45f;
    Vec3 sunDir{0.38f, 0.74f, -0.55f};
    float sunIntensity = 4.6f;
    Vec3 sunColor{1.0f, 0.96f, 0.89f};
    Vec3 skyTop{0.25f, 0.48f, 0.88f};
    Vec3 skyHorizon{0.78f, 0.86f, 0.95f};
    float fogDensity = 0.0028f;
    float fogHeight = 8.4f;
    float giStrength = 1.15f;
    float reflStrength = 1.0f;
    float aoStrength = 0.92f;
    int giSamples = 16;
    float exposure = 0.96f;
    float bloomStrength = 0.07f;
    float temporalAlpha = 0.22f;
    int debugMode = 0; // 0=Final, 1=GI, 2=Refl, 3=AO, 4=Normals, 5=Albedo, 6=Direct
    ProceduralSkySettings sky;
    PhysicalCameraSettings physCam;
    PostProcessToggles postToggles;
    float rainIntensity = 0.0f;
    float wetness = 0.0f;
    bool  autoWetness = true;
    Vec3  windDirection{0.7f, 0.0f, 0.7f};
    float windStrength = 1.5f;
    // v0.6.1 WorldEnvironment extensions
    float backgroundBlur = 0.0f;
    float sunAngularSize = 0.54f; // degrees (soft shadow penumbra)
    int   tonemapper = 0;         // 0=AgX, 1=ACES, 2=PBR Neutral, 3=Reinhard
    bool  autoExposure = true;
    float contrast = 1.0f;
    float saturation = 1.0f;
    std::string lutPath;
    float bloomThreshold = 1.0f;
    float bloomRadius = 0.65f;
    Vec3  fogColor{0.68f, 0.75f, 0.84f};
    int   ptBounces = 3;
    float triplanarBlendSharpness = 4.0f;
};

enum class GameMode : int {
    FirstPerson = 0,
    Vehicle = 1,
    FreeCam = 2,
    Custom = 3
};

inline const char* gameModeToStr(GameMode m) {
    switch (m) {
        case GameMode::FirstPerson: return "FirstPerson";
        case GameMode::Vehicle:     return "Vehicle";
        case GameMode::FreeCam:     return "FreeCam";
        case GameMode::Custom:      return "Custom";
    }
    return "FirstPerson";
}

inline GameMode strToGameMode(const std::string& s) {
    if (s == "Vehicle") return GameMode::Vehicle;
    if (s == "FreeCam") return GameMode::FreeCam;
    if (s == "Custom")  return GameMode::Custom;
    return GameMode::FirstPerson;
}

// Smoothly interpolates active EnvironmentDef toward a target (for .venv transitions & EnvironmentVolume)
struct WorldEnvironmentBlender {
    EnvironmentDef target{};
    bool active = false;
    float blendTime = 1.0f;
    float elapsed = 0.0f;

    void blendTo(const EnvironmentDef& dst, float durationSec = 1.0f) {
        target = dst;
        blendTime = std::max(0.01f, durationSec);
        elapsed = 0.0f;
        active = true;
    }

    static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
    static Vec3  lerp3(const Vec3& a, const Vec3& b, float t) {
        return {lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t)};
    }

    bool step(EnvironmentDef& cur, float dt) {
        if (!active) return false;
        elapsed += std::max(0.0f, dt);
        float t = std::clamp(dt / std::max(blendTime - elapsed + dt, 0.05f), 0.0f, 1.0f);
        if (elapsed >= blendTime) { t = 1.0f; active = false; }

        cur.hdriExposure = lerpf(cur.hdriExposure, target.hdriExposure, t);
        cur.hdriYaw      = lerpf(cur.hdriYaw, target.hdriYaw, t);
        cur.backgroundBlur = lerpf(cur.backgroundBlur, target.backgroundBlur, t);
        cur.sunIntensity = lerpf(cur.sunIntensity, target.sunIntensity, t);
        cur.sunColor     = lerp3(cur.sunColor, target.sunColor, t);
        cur.sunAngularSize = lerpf(cur.sunAngularSize, target.sunAngularSize, t);
        cur.sky.sunElevationDeg = lerpf(cur.sky.sunElevationDeg, target.sky.sunElevationDeg, t);
        cur.sky.sunAzimuthDeg   = lerpf(cur.sky.sunAzimuthDeg, target.sky.sunAzimuthDeg, t);
        cur.sky.sunIntensity    = cur.sunIntensity;
        cur.sky.sunColor        = cur.sunColor;
        cur.sky.turbidity       = lerpf(cur.sky.turbidity, target.sky.turbidity, t);
        cur.sky.groundAlbedo    = lerp3(cur.sky.groundAlbedo, target.sky.groundAlbedo, t);
        cur.sunDir = cur.sky.computeSunDirection();
        cur.fogDensity   = lerpf(cur.fogDensity, target.fogDensity, t);
        cur.fogHeight    = lerpf(cur.fogHeight, target.fogHeight, t);
        cur.fogColor     = lerp3(cur.fogColor, target.fogColor, t);
        cur.giStrength   = lerpf(cur.giStrength, target.giStrength, t);
        cur.reflStrength = lerpf(cur.reflStrength, target.reflStrength, t);
        cur.exposure     = lerpf(cur.exposure, target.exposure, t);
        cur.bloomStrength  = lerpf(cur.bloomStrength, target.bloomStrength, t);
        cur.bloomThreshold = lerpf(cur.bloomThreshold, target.bloomThreshold, t);
        cur.bloomRadius    = lerpf(cur.bloomRadius, target.bloomRadius, t);
        cur.contrast     = lerpf(cur.contrast, target.contrast, t);
        cur.saturation   = lerpf(cur.saturation, target.saturation, t);
        cur.rainIntensity = lerpf(cur.rainIntensity, target.rainIntensity, t);
        cur.wetness      = lerpf(cur.wetness, target.wetness, t);
        cur.windDirection = lerp3(cur.windDirection, target.windDirection, t);
        cur.windStrength = lerpf(cur.windStrength, target.windStrength, t);
        if (t >= 0.999f) {
            cur.sky.skyMode = target.sky.skyMode;
            cur.tonemapper = target.tonemapper;
            cur.autoExposure = target.autoExposure;
            cur.autoWetness = target.autoWetness;
            if (!target.hdriPath.empty()) cur.hdriPath = target.hdriPath;
            if (!target.lutPath.empty())  cur.lutPath = target.lutPath;
        }
        return true;
    }
};

inline Vec3 jsonToVec3(const Json& j, Vec3 def) {
    if (!j.isArray() || j.aval.size() < 3) return def;
    return {j.at(0).asFloat(def.x), j.at(1).asFloat(def.y), j.at(2).asFloat(def.z)};
}

inline Json vec3ToJson(const Vec3& v) {
    Json a = Json::array();
    a.push(v.x); a.push(v.y); a.push(v.z);
    return a;
}

class Scene {
public:
    std::string title = "VERO Engine v0.6.1 Scene";
    CameraDef camera;
    EnvironmentDef env;
    GameMode gameMode = GameMode::FirstPerson;
    std::string customGameModeScript;
    WorldEnvironmentBlender envBlender;
    std::vector<MaterialDef> materials;
    std::vector<ObjectDef> objects;
    std::vector<LightDef> lights;
    std::vector<ScatterBlockDef> scatterBlocks;
    std::vector<DecalDef> decals;
    std::string baseDir = "scenes";
    bool dirty = true;
    bool transformDirty = true;
    bool materialDirty = true;
    bool geometryDirty = true;
    bool lightingDirty = true;
    bool tlasDirty = true;
    bool environmentDirty = true;
    bool historyDirty = false;
    bool hdriDirty = true;
    bool resetHistory = true;
    mutable std::mutex mtx;

    static int primTypeToInt(const std::string& s) {
        if (s == "sphere") return 1;
        if (s == "cylinder") return 2;
        if (s == "mesh") return 3;
        return 0;
    }

    static int detailToInt(const std::string& s) {
        if (s == "white_plaster") return 1;
        if (s == "concrete") return 2;
        if (s == "wood_oak") return 3;
        if (s == "brushed_metal") return 4;
        if (s == "marble_white") return 5;
        if (s == "dark_stone") return 6;
        if (s == "glass") return 7;
        if (s == "gold_brushed") return 8;
        if (s == "pbr_fabric") return 10;
        if (s == "pbr_wood") return 11;
        if (s == "pbr_brick") return 12;
        if (s == "pbr_metal") return 13;
        if (s == "pbr_leather") return 14;
        if (s == "pbr_mosaic") return 15;
        if (s == "water") return 9;
        if (s == "grass") return 16;
        return 0;
    }

    static int animToInt(const std::string& s) {
        if (s == "bob") return 1;
        if (s == "orbit") return 2;
        if (s == "spin") return 3;
        if (s == "pulse") return 4;
        return 0;
    }

    static int lightTypeToInt(const std::string& s) {
        if (s == "spot") return 1;
        return 0;
    }

    const MaterialDef* findMaterial(const std::string& name) const {
        for (const auto& m : materials) {
            if (m.name == name) return &m;
        }
        return materials.empty() ? nullptr : &materials[0];
    }

    bool loadFromJson(const Json& root) {
        std::lock_guard<std::mutex> lock(mtx);
        title = root["title"].asStr("Aether Scene");

        if (root.has("camera")) {
            const auto& c = root["camera"];
            camera.position = jsonToVec3(c["position"], camera.position);
            camera.yaw = c["yaw"].asFloat(camera.yaw);
            camera.pitch = c["pitch"].asFloat(camera.pitch);
            camera.roll = c["roll"].asFloat(0.0f);
            camera.fovDeg = c["fov"].asFloat(74.0f);
        }

        if (root.has("environment")) {
            const auto& e = root["environment"];
            std::string newHdri = e["hdri"].asStr(env.hdriPath);
            if (newHdri != env.hdriPath) {
                env.hdriPath = newHdri;
                hdriDirty = true;
            }
            env.hdriExposure = e["hdriExposure"].asFloat(env.hdriExposure);
            env.hdriYaw = e["hdriYaw"].asFloat(env.hdriYaw);
            env.sunDir = normalize(jsonToVec3(e["sunDir"], env.sunDir));
            env.sunIntensity = e["sunIntensity"].asFloat(env.sunIntensity);
            env.sunColor = jsonToVec3(e["sunColor"], env.sunColor);
            env.skyTop = jsonToVec3(e["skyTop"], env.skyTop);
            env.skyHorizon = jsonToVec3(e["skyHorizon"], env.skyHorizon);
            env.fogDensity = e["fogDensity"].asFloat(env.fogDensity);
            env.fogHeight = e["fogHeight"].asFloat(env.fogHeight);
            env.giStrength = e["giStrength"].asFloat(env.giStrength);
            env.reflStrength = e["reflStrength"].asFloat(env.reflStrength);
            env.aoStrength = e["aoStrength"].asFloat(env.aoStrength);
            env.giSamples = std::clamp(e["giSamples"].asInt(env.giSamples), 4, 32);
            env.exposure = e["exposure"].asFloat(env.exposure);
            env.bloomStrength = e["bloomStrength"].asFloat(env.bloomStrength);
            env.temporalAlpha = e["temporalAlpha"].asFloat(env.temporalAlpha);
            env.debugMode = e["debugMode"].asInt(env.debugMode);
        }

        materials.clear();
        MaterialDef defMat;
        defMat.name = "default";
        materials.push_back(defMat);

        if (root["materials"].isArray()) {
            for (const auto& jm : root["materials"].aval) {
                MaterialDef m;
                m.name = jm["name"].asStr("mat");
                m.albedo = jsonToVec3(jm["albedo"], m.albedo);
                m.metallic = jm["metallic"].asFloat(0.0f);
                m.roughness = jm["roughness"].asFloat(0.75f);
                m.clearcoat = jm["clearcoat"].asFloat(0.0f);
                m.transmission = jm["transmission"].asFloat(0.0f);
                m.emissive = jsonToVec3(jm["emissive"], {0, 0, 0});
                m.emissiveIntensity = jm["emissiveIntensity"].asFloat(0.0f);
                m.detail = jm["detail"].asStr("none");
                m.surface = jm["surface"].asStr("concrete");
                m.albedoTex = jm["albedoTex"].asStr("");
                m.normalTex = jm["normalTex"].asStr("");
                m.roughTex = jm["roughTex"].asStr("");
                m.alphaCutoff = jm["alphaCutoff"].asFloat(0.0f);
                materials.push_back(m);
            }
        }

        // Ensure built-in grass_blade material exists for scatter grass
        bool hasGrassMat = false;
        for (const auto& m : materials) if (m.name == "grass_blade") hasGrassMat = true;
        if (!hasGrassMat) {
            MaterialDef gm{};
            gm.name = "grass_blade";
            gm.albedo = Vec3(0.16f, 0.34f, 0.09f);
            gm.metallic = 0.0f;
            gm.roughness = 0.58f;
            gm.detail = "grass";
            gm.surface = "grass";
            materials.push_back(gm);
        }

        scatterBlocks.clear();
        decals.clear();

        auto parseScatterEntry = [&](const Json& js) {
            ScatterBlockDef sb{};
            sb.id = js["id"].asStr("scatter_" + std::to_string(scatterBlocks.size()));
            sb.mesh = js["mesh"].asStr("grass_cluster");
            if (js.has("area")) {
                sb.areaMin = jsonToVec3(js["area"]["min"], sb.areaMin);
                sb.areaMax = jsonToVec3(js["area"]["max"], sb.areaMax);
            }
            sb.density = js["density"].asFloat(0.45f);
            if (js["scaleRange"].isArray() && js["scaleRange"].aval.size() >= 2) {
                sb.scaleMin = js["scaleRange"].at(0).asFloat(0.8f);
                sb.scaleMax = js["scaleRange"].at(1).asFloat(1.3f);
            }
            if (js["rotationRange"].isArray() && js["rotationRange"].aval.size() >= 2) {
                sb.rotMin = js["rotationRange"].at(0).asFloat(0.0f);
                sb.rotMax = js["rotationRange"].at(1).asFloat(6.2831853f);
            }
            sb.seed = uint32_t(js["seed"].asInt(1337));
            sb.maxDist = js["maxDist"].asFloat(22.0f);
            sb.material = js["material"].asStr("grass_blade");
            scatterBlocks.push_back(sb);
        };

        auto parseDecalEntry = [&](const Json& jd) {
            DecalDef d{};
            d.name = jd["name"].asStr("decal_" + std::to_string(decals.size()));
            d.position = jsonToVec3(jd["position"], d.position);
            d.size = jsonToVec3(jd["size"], d.size);
            d.rotation = jsonToVec3(jd["rotation"], d.rotation);
            d.albedo = jsonToVec3(jd["albedo"], d.albedo);
            d.opacity = jd["opacity"].asFloat(0.85f);
            d.roughness = jd["roughness"].asFloat(0.03f);
            d.metallic = jd["metallic"].asFloat(0.0f);
            d.blendFlags = jd["blendFlags"].asInt(7);
            decals.push_back(d);
        };

        objects.clear();
        if (root["objects"].isArray()) {
            for (const auto& jo : root["objects"].aval) {
                std::string t = jo["type"].asStr("box");
                if (t == "scatter") {
                    parseScatterEntry(jo);
                    continue;
                }
                ObjectDef o;
                o.name = jo["name"].asStr("obj");
                o.type = t;
                o.meshPath = jo["mesh"].asStr("");
                o.position = jsonToVec3(jo["position"], o.position);
                o.size = jsonToVec3(jo["size"], o.size);
                o.param = jo["param"].asFloat(0.0f);
                o.rotation = jsonToVec3(jo["rotation"], o.rotation);
                o.material = jo["material"].asStr("default");
                o.anim = jo["anim"].asStr("none");
                o.animSpeed = jo["animSpeed"].asFloat(1.0f);
                o.animAmp = jo["animAmp"].asFloat(0.25f);
                o.solid = jo["solid"].asBool(true);
                objects.push_back(o);
            }
        }
        if (root["scatter"].isArray()) {
            for (const auto& js : root["scatter"].aval) parseScatterEntry(js);
        }
        if (root["decals"].isArray()) {
            for (const auto& jd : root["decals"].aval) parseDecalEntry(jd);
        }

        // Load modular JSON includes (e.g. "includes": ["scatter.json"])
        auto mergeIncludeFile = [&](const std::string& incPath) {
            std::ifstream inf(incPath);
            if (!inf.is_open()) return;
            std::stringstream iss;
            iss << inf.rdbuf();
            try {
                Json inc = Json::parse(iss.str());
                if (inc["scatter"].isArray()) {
                    for (const auto& js : inc["scatter"].aval) parseScatterEntry(js);
                }
                if (inc["decals"].isArray()) {
                    for (const auto& jd : inc["decals"].aval) parseDecalEntry(jd);
                }
                if (inc["objects"].isArray()) {
                    for (const auto& jo : inc["objects"].aval) {
                        if (jo["type"].asStr("") == "scatter") parseScatterEntry(jo);
                    }
                }
            } catch (...) {}
        };
        if (root["includes"].isArray()) {
            for (const auto& ji : root["includes"].aval) {
                std::string rel = ji.asStr("");
                if (!rel.empty()) mergeIncludeFile(baseDir + "/" + rel);
            }
        } else {
            // Auto-load sibling scatter.json if present
            mergeIncludeFile(baseDir + "/scatter.json");
        }
        if (decals.empty()) {
            decals = DecalSystem::makeDefaultShowcaseDecals();
        }

        lights.clear();
        if (root["lights"].isArray()) {
            for (const auto& jl : root["lights"].aval) {
                LightDef l;
                l.name = jl["name"].asStr("light");
                l.type = jl["type"].asStr("point");
                l.position = jsonToVec3(jl["position"], l.position);
                l.color = jsonToVec3(jl["color"], l.color);
                l.intensity = jl["intensity"].asFloat(10.0f);
                l.radius = jl["radius"].asFloat(18.0f);
                l.direction = normalize(jsonToVec3(jl["direction"], {0, -1, 0}));
                l.innerAngleDeg = jl["innerAngle"].asFloat(20.0f);
                l.outerAngleDeg = jl["outerAngle"].asFloat(38.0f);
                l.flicker = jl["flicker"].asFloat(0.0f);
                l.barHalfLength = jl["barHalfLength"].asFloat(2.0f);
                lights.push_back(l);
            }
        }

        dirty = true;
        resetHistory = true;
        return true;
    }

    bool loadFromFile(const std::string& path, std::string& errOut) {
        size_t sl = path.find_last_of("/\\");
        baseDir = (sl != std::string::npos) ? path.substr(0, sl) : ".";
        std::ifstream f(path);
        if (!f.is_open()) {
            errOut = "Cannot open scene file: " + path;
            return false;
        }
        std::stringstream ss;
        ss << f.rdbuf();
        try {
            Json root = Json::parse(ss.str());
            return loadFromJson(root);
        } catch (const std::exception& e) {
            errOut = e.what();
            return false;
        }
    }

    Json toJson() const {
        std::lock_guard<std::mutex> lock(mtx);
        Json root = Json::object();
        root["title"] = Json(title);
        Json cam = Json::object();
        cam["position"] = vec3ToJson(camera.position);
        cam["yaw"] = Json(camera.yaw);
        cam["pitch"] = Json(camera.pitch);
        cam["roll"] = Json(camera.roll);
        cam["fov"] = Json(camera.fovDeg);
        root["camera"] = cam;

        Json e = Json::object();
        e["hdri"] = Json(env.hdriPath);
        e["hdriExposure"] = Json(env.hdriExposure);
        e["sunIntensity"] = Json(env.sunIntensity);
        e["fogDensity"] = Json(env.fogDensity);
        e["giStrength"] = Json(env.giStrength);
        e["reflStrength"] = Json(env.reflStrength);
        e["aoStrength"] = Json(env.aoStrength);
        e["exposure"] = Json(env.exposure);
        e["debugMode"] = Json(env.debugMode);
        root["environment"] = e;
        return root;
    }

    Json applyCommand(const Json& cmd) {
        std::lock_guard<std::mutex> lock(mtx);
        std::string op = cmd["op"].asStr("");
        Json res = Json::object();
        res["ok"] = Json(true);
        res["op"] = Json(op);

        if (op == "set_camera") {
            if (cmd.has("position")) camera.position = jsonToVec3(cmd["position"], camera.position);
            if (cmd.has("yaw")) camera.yaw = cmd["yaw"].asFloat(camera.yaw);
            if (cmd.has("pitch")) camera.pitch = cmd["pitch"].asFloat(camera.pitch);
            if (cmd.has("fov")) camera.fovDeg = cmd["fov"].asFloat(camera.fovDeg);
            resetHistory = true;
        } else if (op == "set_environment") {
            if (cmd.has("hdri")) { env.hdriPath = cmd["hdri"].asStr(env.hdriPath); hdriDirty = true; }
            if (cmd.has("hdriExposure")) env.hdriExposure = cmd["hdriExposure"].asFloat(env.hdriExposure);
            if (cmd.has("sunIntensity")) env.sunIntensity = cmd["sunIntensity"].asFloat(env.sunIntensity);
            if (cmd.has("fogDensity")) env.fogDensity = cmd["fogDensity"].asFloat(env.fogDensity);
            if (cmd.has("giStrength")) env.giStrength = cmd["giStrength"].asFloat(env.giStrength);
            if (cmd.has("reflStrength")) env.reflStrength = cmd["reflStrength"].asFloat(env.reflStrength);
            if (cmd.has("aoStrength")) env.aoStrength = cmd["aoStrength"].asFloat(env.aoStrength);
            if (cmd.has("exposure")) env.exposure = cmd["exposure"].asFloat(env.exposure);
            if (cmd.has("debugMode")) env.debugMode = cmd["debugMode"].asInt(env.debugMode);
            resetHistory = true;
        } else if (op == "spawn") {
            ObjectDef o;
            o.name = cmd["name"].asStr("agent_obj_" + std::to_string(objects.size()));
            o.type = cmd["type"].asStr("box");
            o.position = jsonToVec3(cmd["position"], {0, 1, 0});
            o.size = jsonToVec3(cmd["size"], {0.5f, 0.5f, 0.5f});
            o.rotation = jsonToVec3(cmd["rotation"], {0, 0, 0});
            o.material = cmd["material"].asStr("default");
            o.solid = cmd["solid"].asBool(true);
            objects.push_back(o);
            dirty = true;
            resetHistory = true;
        } else if (op == "remove") {
            std::string name = cmd["name"].asStr("");
            objects.erase(std::remove_if(objects.begin(), objects.end(),
                          [&](const ObjectDef& o) { return o.name == name; }), objects.end());
            dirty = true;
            resetHistory = true;
        } else {
            res["ok"] = Json(false);
            res["error"] = Json("Unknown op: " + op);
        }
        return res;
    }

    
    static void computeObjectAabb(const GpuObject& o, Vec3& outMin, Vec3& outMax) {
        int pType = int(o.pos_type.w + 0.5f);
        Vec3 pos(o.pos_type.x, o.pos_type.y, o.pos_type.z);
        Vec3 sz(o.size_param.x, o.size_param.y, o.size_param.z);
        Vec3 halfExt = sz;
        if (pType == 0) {
            Vec3 rot(o.rot_matId.x, o.rot_matId.y, o.rot_matId.z);
            if (rot.x * rot.x + rot.y * rot.y + rot.z * rot.z > 1e-6f) {
                float cx = std::cos(rot.x), sx = std::sin(rot.x);
                float cy = std::cos(rot.y), sy = std::sin(rot.y);
                float cz = std::cos(rot.z), szr = std::sin(rot.z);
                // R = Rz * Ry * Rx
                float r00 = cz * cy, r01 = cz * sy * sx - szr * cx, r02 = cz * sy * cx + szr * sx;
                float r10 = szr * cy, r11 = szr * sy * sx + cz * cx, r12 = szr * sy * cx - cz * sx;
                float r20 = -sy,      r21 = cy * sx,                 r22 = cy * cx;
                halfExt.x = std::abs(r00) * sz.x + std::abs(r01) * sz.y + std::abs(r02) * sz.z;
                halfExt.y = std::abs(r10) * sz.x + std::abs(r11) * sz.y + std::abs(r12) * sz.z;
                halfExt.z = std::abs(r20) * sz.x + std::abs(r21) * sz.y + std::abs(r22) * sz.z;
            }
        } else if (pType == 1) {
            halfExt = Vec3(sz.x, sz.x, sz.x);
        } else if (pType == 2) {
            halfExt = Vec3(sz.x, sz.y, sz.x);
        }
        const float eps = 0.002f;
        outMin = Vec3(pos.x - halfExt.x - eps, pos.y - halfExt.y - eps, pos.z - halfExt.z - eps);
        outMax = Vec3(pos.x + halfExt.x + eps, pos.y + halfExt.y + eps, pos.z + halfExt.z + eps);
    }

    static void buildLinearBvh(std::vector<GpuObject>& objs, std::vector<GpuBvhNode>& nodes) {
        nodes.clear();
        int n = int(objs.size());
        if (n == 0) {
            GpuBvhNode empty{};
            empty.aabbMin_leftFirst = Vec4(0, 0, 0, 0);
            empty.aabbMax_primCount = Vec4(0, 0, 0, 0);
            nodes.push_back(empty);
            return;
        }
        struct PrimRef {
            Vec3 bMin, bMax, centroid;
            GpuObject obj;
        };
        std::vector<PrimRef> refs(n);
        for (int i = 0; i < n; ++i) {
            refs[i].obj = objs[i];
            computeObjectAabb(objs[i], refs[i].bMin, refs[i].bMax);
            refs[i].centroid = (refs[i].bMin + refs[i].bMax) * 0.5f;
        }
        nodes.reserve(n * 2);

        struct Builder {
            std::vector<PrimRef>& refs;
            std::vector<GpuBvhNode>& nodes;
            int build(int start, int count) {
                int nodeIdx = int(nodes.size());
                nodes.push_back(GpuBvhNode{});
                Vec3 bMin(1e30f, 1e30f, 1e30f), bMax(-1e30f, -1e30f, -1e30f);
                Vec3 cMin(1e30f, 1e30f, 1e30f), cMax(-1e30f, -1e30f, -1e30f);
                for (int i = start; i < start + count; ++i) {
                    const auto& r = refs[i];
                    bMin.x = std::min(bMin.x, r.bMin.x); bMin.y = std::min(bMin.y, r.bMin.y); bMin.z = std::min(bMin.z, r.bMin.z);
                    bMax.x = std::max(bMax.x, r.bMax.x); bMax.y = std::max(bMax.y, r.bMax.y); bMax.z = std::max(bMax.z, r.bMax.z);
                    cMin.x = std::min(cMin.x, r.centroid.x); cMin.y = std::min(cMin.y, r.centroid.y); cMin.z = std::min(cMin.z, r.centroid.z);
                    cMax.x = std::max(cMax.x, r.centroid.x); cMax.y = std::max(cMax.y, r.centroid.y); cMax.z = std::max(cMax.z, r.centroid.z);
                }
                if (count <= 2) {
                    nodes[nodeIdx].aabbMin_leftFirst = Vec4(bMin, float(start));
                    nodes[nodeIdx].aabbMax_primCount = Vec4(bMax, float(count));
                    return nodeIdx;
                }
                Vec3 ext = cMax - cMin;
                int axis = 0;
                if (ext.y > ext.x && ext.y >= ext.z) axis = 1;
                else if (ext.z > ext.x && ext.z > ext.y) axis = 2;

                int mid = start + count / 2;
                std::nth_element(refs.begin() + start, refs.begin() + mid, refs.begin() + start + count,
                    [axis](const PrimRef& a, const PrimRef& b) {
                        if (axis == 0) return a.centroid.x < b.centroid.x;
                        if (axis == 1) return a.centroid.y < b.centroid.y;
                        return a.centroid.z < b.centroid.z;
                    });

                int leftIdx = build(start, mid - start);
                int rightIdx = build(mid, start + count - mid);
                (void)rightIdx; // Right child is implicitly stored? No! Pre-order left=nodeIdx+1, right=rightIdx -> store rightIdx!
                // Wait: in flat BVH, left child is ALWAYS nodeIdx + 1, so we store rightIdx in leftFirst!
                // Even cleaner: store leftIdx = nodeIdx + 1 implicitly? Let's store rightIdx in aabbMin_leftFirst.w!
                nodes[nodeIdx].aabbMin_leftFirst = Vec4(bMin, float(rightIdx));
                nodes[nodeIdx].aabbMax_primCount = Vec4(bMax, 0.0f);
                return nodeIdx;
            }
        };
        Builder b{refs, nodes};
        b.build(0, n);
        for (int i = 0; i < n; ++i) objs[i] = refs[i].obj;
    }

    void packGpuBuffers(std::vector<GpuObject>& gpuObjs,
                        std::vector<GpuMaterial>& gpuMats,
                        std::vector<GpuLight>& gpuLights) const {
        std::lock_guard<std::mutex> lock(mtx);
        std::unordered_map<std::string, int> matMap;
        gpuMats.clear();
        for (size_t i = 0; i < materials.size(); ++i) {
            matMap[materials[i].name] = int(i);
            GpuMaterial gm{};
            gm.albedo_metallic = Vec4(materials[i].albedo, materials[i].metallic);
            gm.emissive_strength = Vec4(materials[i].emissive, materials[i].emissiveIntensity);
            gm.pbr_params = Vec4(materials[i].roughness, materials[i].clearcoat,
                                 materials[i].transmission, float(detailToInt(materials[i].detail)));
            gm.texIndices = Vec4(float(materials[i].albedoTexIdx), float(materials[i].normalTexIdx),
                                 float(materials[i].roughTexIdx), materials[i].alphaCutoff);
            gm.uvParams   = Vec4(materials[i].worldUV ? 1.0f : 0.0f,
                                 materials[i].uvScaleX, materials[i].uvScaleY, materials[i].ior);
            gpuMats.push_back(gm);
        }
        if (gpuMats.empty()) {
            GpuMaterial def{};
            def.albedo_metallic = Vec4(0.76f, 0.76f, 0.75f, 0.0f);
            def.pbr_params = Vec4(0.75f, 0.0f, 0.0f, 0.0f);
            def.uvParams   = Vec4(0.0f, 1.0f, 1.0f, 1.45f);
            gpuMats.push_back(def);
        }

        gpuObjs.clear();
        for (const auto& o : objects) {
            GpuObject go{};
            int mid = 0;
            auto it = matMap.find(o.material);
            if (it != matMap.end()) mid = it->second;
            go.pos_type = Vec4(o.position, float(primTypeToInt(o.type)));
            go.size_param = Vec4(o.size, o.param);
            go.rot_matId = Vec4(o.rotation, float(mid));
            go.anim_flags = Vec4(float(animToInt(o.anim)), o.animSpeed, o.animAmp, o.solid ? 1.0f : 0.0f);
            go.prevPos_pad = Vec4(o.hasPrevPos ? o.prevPosition : o.position, o.hasPrevPos ? 1.0f : 0.0f);
            gpuObjs.push_back(go);
        }

        gpuLights.clear();
        for (const auto& l : lights) {
            GpuLight gl{};
            gl.pos_radius = Vec4(l.position, l.radius);
            gl.color_intensity = Vec4(l.color, l.intensity);
            gl.dir_type = Vec4(normalize(l.direction), float(lightTypeToInt(l.type)));
            gl.extra = Vec4(std::cos(l.innerAngleDeg * 3.14159265f / 180.0f),
                            std::cos(l.outerAngleDeg * 3.14159265f / 180.0f),
                            l.flicker, l.barHalfLength);
            gpuLights.push_back(gl);
        }
    }
};

} // namespace aether
