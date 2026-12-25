#pragma once
// VERO Studio v0.6.2 — JSON-RPC Dispatcher for HTML/CSS/JS WebView2 Editor
#ifdef _WIN32

#include "ecs.hpp"
#include "json_lite.hpp"
#include "logger.hpp"
#include "player_controller.hpp"
#include "project_system.hpp"
#include "scene.hpp"
#include "undo_redo.hpp"
#include "vk_renderer.hpp"
#include "blockout_meshes.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

namespace vero {

struct StudioRpcContext {
    ECSWorld* ecs = nullptr;
    ProjectSystem* proj = nullptr;
    aether::Scene* scene = nullptr;
    aether::VulkanRenderer* renderer = nullptr;
    aether::PlayerController* player = nullptr;
    UndoRedoStack* undoStack = nullptr;
    uint32_t* selectedEntityId = nullptr;
    int* playState = nullptr; // 0=Stopped, 1=Playing, 2=Paused
    float* flySpeed = nullptr;
    float* smoothFps = nullptr;
    float* smoothMs = nullptr;

    std::function<void(int, int, int, int)> onSetViewportRect;
    std::function<void()> onPlay;
    std::function<void()> onPlayHere;
    std::function<void()> onPause;
    std::function<void()> onStep;
    std::function<void()> onStop;
    std::function<void()> onSave;
    std::function<void()> onUndo;
    std::function<void()> onRedo;
    std::function<void(const std::string&)> onOpenScene;
    std::function<void(const std::string&)> onBeginMaterialDrag;
    std::function<void(const std::string&)> onBeginPrefabDrag;
    std::function<void(int)> onSetGizmoOp; // 0=Translate, 1=Rotate, 2=Scale, 3=CSG Face-Stretch
    std::function<void(bool)> onSetViewportVisible;
    std::function<void(bool, float, float, bool)> onSetSnap;
    int* gizmoOp = nullptr;
    bool* snapEnabled = nullptr;
    float* snapPos = nullptr;
    float* snapAngle = nullptr;
    bool* gizmoLocal = nullptr;
};

inline aether::Json studioVec3Json(const aether::Vec3& v) {
    aether::Json a = aether::Json::array();
    a.push(double(v.x));
    a.push(double(v.y));
    a.push(double(v.z));
    return a;
}

inline aether::Vec3 studioParseVec3(const aether::Json* j, const aether::Vec3& def) {
    if (!j || j->type != aether::Json::Array || j->aval.size() < 3) return def;
    return aether::Vec3(float(j->aval[0].asNum(def.x)),
                        float(j->aval[1].asNum(def.y)),
                        float(j->aval[2].asNum(def.z)));
}

inline std::string studioMotionToStr(BodyMotionType mt) {
    if (mt == BodyMotionType::Dynamic) return "dynamic";
    if (mt == BodyMotionType::Kinematic) return "kinematic";
    return "static";
}

inline std::string studioPlayStateStr(int ps) {
    if (ps == 1) return "Playing";
    if (ps == 2) return "Paused";
    return "Stopped";
}

inline aether::Json studioSerializeEntity(const Entity& e) {
    aether::Json o = aether::Json::object();
    o["id"] = double(e.id);
    o["uid"] = e.uid;
    o["name"] = e.name;
    o["parentUid"] = e.parentUid;
    o["active"] = e.active;
    o["position"] = studioVec3Json(e.transform.position);
    o["rotation"] = studioVec3Json(e.transform.rotationEulerDeg);
    o["scale"] = studioVec3Json(e.transform.scale);

    o["hasMesh"] = e.meshRenderer.enabled;
    o["primitive"] = e.meshRenderer.primitive;
    o["meshPath"] = e.meshRenderer.meshPath;

    o["hasMaterial"] = e.material.enabled;
    o["materialPath"] = e.material.materialPath;
    o["albedo"] = studioVec3Json(e.material.albedo);
    o["roughness"] = double(e.material.roughness);
    o["metallic"] = double(e.material.metallic);
    o["emissive"] = studioVec3Json(e.material.emissive);
    o["emissiveStrength"] = double(e.material.emissiveStrength);
    o["worldUV"] = e.material.worldUV;

    o["hasLight"] = e.light.enabled;
    o["lightType"] = e.light.lightType;
    o["lightColor"] = studioVec3Json(e.light.color);
    o["lightIntensity"] = double(e.light.intensity);

    o["hasCamera"] = e.camera.enabled;
    o["hasRigidBody"] = e.rigidBody.enabled;
    o["hasCollider"] = e.collider.enabled;
    o["motionType"] = studioMotionToStr(e.rigidBody.motionType);
    o["mass"] = double(e.rigidBody.mass);
    return o;
}

inline std::string studioReadTextFile(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    std::ostringstream oss;
    oss << f.rdbuf();
    return oss.str();
}

inline std::string studioEngineUriToAssetUrl(const std::string& uri) {
    // engine://dev_textures/vero_grid_orange/albedo.png -> https://vero.assets/dev_textures/vero_grid_orange/albedo.png
    const std::string pref = "engine://";
    if (uri.rfind(pref, 0) == 0) {
        std::string rel = uri.substr(pref.size());
        for (char& c : rel) if (c == '\\') c = '/';
        return "https://vero.assets/" + rel;
    }
    return {};
}

inline aether::Vec3 studioSystemPreviewExtents(const std::string& sysId) {
    if (sysId == "water_pool")      return {8.0f, 1.0f, 8.0f};
    if (sysId == "ocean_plane")     return {24.0f, 0.4f, 24.0f};
    if (sysId == "day_night_cycle") return {1.2f, 1.2f, 1.2f};
    if (sysId == "weather_rain")    return {8.0f, 5.0f, 8.0f};
    if (sysId == "trigger_zone")    return {3.0f, 2.5f, 3.0f};
    if (sysId == "door_system")     return {1.8f, 2.6f, 0.4f};
    if (sysId == "moving_platform") return {3.0f, 0.35f, 3.0f};
    if (sysId == "jump_pad")        return {2.0f, 0.30f, 2.0f};
    if (sysId == "teleporter_pair") return {2.0f, 2.8f, 0.6f};
    if (sysId == "checkpoint_pad")  return {2.2f, 0.35f, 2.2f};
    if (sysId == "audio_zone")      return {3.5f, 3.0f, 3.5f};
    if (sysId == "cloth_banner")    return {1.6f, 2.8f, 0.25f};
    return {1.5f, 1.5f, 1.5f};
}

inline vero::Entity* studioSpawnSystem(const std::string& sysId, vero::ECSWorld& ecs,
                                       vero::ProjectSystem& proj, const aether::Vec3& dropPos) {
    // Create clean (1,1,1) root pivot at dropPos so all children use pure local coordinates with zero scale distortion
    auto makeRoot = [&](const std::string& name) -> uint32_t {
        auto& r = ecs.createEntity(name);
        r.transform.position = dropPos;
        r.transform.scale = {1.0f, 1.0f, 1.0f};
        r.meshRenderer.enabled = false;
        return r.id;
    };
    auto makeChild = [&](const std::string& parentUid, const std::string& name, const std::string& prim,
                         const aether::Vec3& localPos, const aether::Vec3& halfExt,
                         const std::string& matUri, bool hasCollider = true) -> uint32_t {
        auto& e = ecs.createEntity(name);
        uint32_t eid = e.id;
        e.parentUid = parentUid;
        e.transform.position = localPos;
        e.transform.scale = halfExt;
        e.meshRenderer.enabled = !prim.empty();
        e.meshRenderer.primitive = prim.empty() ? "box" : prim;
        if (!matUri.empty()) proj.applyVMatToMaterial(matUri, e.material);
        if (hasCollider && !prim.empty()) {
            e.collider.enabled = true;
            e.collider.shape = (prim == "sphere") ? "sphere" : "box";
            e.collider.halfExtents = halfExt;
        }
        return eid;
    };

    uint32_t rootId = 0;
    if (sysId == "water_pool") {
        rootId = makeRoot("WaterPool_System");
        auto* root = ecs.findById(rootId);
        std::string ruid = root->uid;
        root->fluidVolume.enabled = true;
        root->fluidVolume.extents = {3.8f, 0.55f, 3.8f};
        // Real Path-Traced Water Surface (transmission = 2.0 -> Gerstner ripples, Fresnel, refraction & caustics)
        makeChild(ruid, "Pool_WaterSurface", "box", {0.0f, 0.58f, 0.0f}, {3.80f, 0.04f, 3.80f},
                  "engine://dev_materials/glass_liquids/water_pool.vmat", false);
        // Architectural ceramic pool basin + obsidian coping
        makeChild(ruid, "Pool_BasinFloor", "box", {0.0f, 0.06f, 0.0f}, {4.10f, 0.06f, 4.10f},
                  "engine://dev_materials/architecture/ceramic_tile_white.vmat", true);
        makeChild(ruid, "Pool_Wall_N", "box", {0.0f, 0.38f, -3.95f}, {4.10f, 0.36f, 0.16f},
                  "engine://dev_materials/architecture/marble_obsidian.vmat", true);
        makeChild(ruid, "Pool_Wall_S", "box", {0.0f, 0.38f,  3.95f}, {4.10f, 0.36f, 0.16f},
                  "engine://dev_materials/architecture/marble_obsidian.vmat", true);
        makeChild(ruid, "Pool_Wall_W", "box", {-3.95f, 0.38f, 0.0f}, {0.16f, 0.36f, 3.80f},
                  "engine://dev_materials/architecture/marble_obsidian.vmat", true);
        makeChild(ruid, "Pool_Wall_E", "box", { 3.95f, 0.38f, 0.0f}, {0.16f, 0.36f, 3.80f},
                  "engine://dev_materials/architecture/marble_obsidian.vmat", true);
    } else if (sysId == "ocean_plane") {
        rootId = makeRoot("Ocean_System");
        auto* root = ecs.findById(rootId);
        std::string ruid = root->uid;
        root->fluidVolume.enabled = true;
        root->fluidVolume.extents = {20.0f, 1.0f, 20.0f};
        // Deep sea floor underneath so underwater refraction + Beer-Lambert depth absorption look physically accurate!
        makeChild(ruid, "Ocean_Seabed", "box", {0.0f, -1.80f, 0.0f}, {20.0f, 0.10f, 20.0f},
                  "engine://dev_materials/architecture/asphalt_dark.vmat", false);
        makeChild(ruid, "Ocean_WaterSurface", "box", {0.0f, 0.08f, 0.0f}, {20.0f, 0.04f, 20.0f},
                  "engine://dev_materials/glass_liquids/water_ocean.vmat", false);
    } else if (sysId == "day_night_cycle") {
        rootId = makeRoot("DayNight_Controller");
        std::string ruid = ecs.findById(rootId)->uid;
        uint32_t orbId = makeChild(ruid, "SunArc_Beacon", "sphere", {0.0f, 1.2f, 0.0f}, {0.32f, 0.32f, 0.32f},
                                   "engine://dev_materials/emissive_fx/neon_amber.vmat", false);
        if (auto* e = ecs.findById(orbId)) {
            e->light.enabled = true;
            e->light.color = {1.0f, 0.88f, 0.65f};
            e->light.intensity = 10.0f;
            e->light.radius = 0.35f;
        }
    } else if (sysId == "weather_rain") {
        rootId = makeRoot("WeatherZone_Rain");
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "Weather_Pillar_1", "cylinder", {-3.5f, 0.35f, -3.5f}, {0.08f, 0.35f, 0.08f},
                  "engine://dev_materials/metals/brushed_steel.vmat", false);
        makeChild(ruid, "Weather_Pillar_2", "cylinder", { 3.5f, 0.35f,  3.5f}, {0.08f, 0.35f, 0.08f},
                  "engine://dev_materials/metals/brushed_steel.vmat", false);
        makeChild(ruid, "Weather_Beacon", "sphere", {0.0f, 2.2f, 0.0f}, {0.25f, 0.25f, 0.25f},
                  "engine://dev_materials/emissive_fx/neon_cyan.vmat", false);
    } else if (sysId == "trigger_zone") {
        rootId = makeRoot("TriggerZone_System");
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "Trigger_Pad", "box", {0.0f, 0.04f, 0.0f}, {1.50f, 0.04f, 1.50f},
                  "engine://dev_materials/metals/gunmetal_dark.vmat", false);
        makeChild(ruid, "Trigger_Field", "box", {0.0f, 1.25f, 0.0f}, {1.45f, 1.20f, 1.45f},
                  "engine://dev_materials/emissive_fx/holo_energy.vmat", false);
    } else if (sysId == "door_system") {
        rootId = makeRoot("Door_System");
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "Door_FrameTop", "box", {0.0f, 2.52f, 0.0f}, {0.92f, 0.10f, 0.17f},
                  "engine://dev_materials/metals/gunmetal_dark.vmat", true);
        makeChild(ruid, "Door_FrameL", "box", {-0.82f, 1.26f, 0.0f}, {0.10f, 1.26f, 0.16f},
                  "engine://dev_materials/metals/gunmetal_dark.vmat", true);
        makeChild(ruid, "Door_FrameR", "box", { 0.82f, 1.26f, 0.0f}, {0.10f, 1.26f, 0.16f},
                  "engine://dev_materials/metals/gunmetal_dark.vmat", true);
        makeChild(ruid, "Door_Leaf", "box", {0.0f, 1.20f, 0.0f}, {0.70f, 1.19f, 0.045f},
                  "engine://dev_materials/architecture/wood_oak.vmat", true);
        makeChild(ruid, "Door_Handle", "box", {0.52f, 1.05f, 0.07f}, {0.09f, 0.025f, 0.06f},
                  "engine://dev_materials/metals/chrome_mirror.vmat", false);
    } else if (sysId == "moving_platform") {
        rootId = makeRoot("Elevator_System");
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "Elevator_Deck", "box", {0.0f, 0.14f, 0.0f}, {1.50f, 0.14f, 1.50f},
                  "engine://dev_materials/metals/brushed_steel.vmat", true);
        makeChild(ruid, "Elevator_TrimN", "box", {0.0f, 0.29f, -1.42f}, {1.42f, 0.025f, 0.04f},
                  "engine://dev_materials/emissive_fx/neon_cyan.vmat", false);
        makeChild(ruid, "Elevator_TrimS", "box", {0.0f, 0.29f,  1.42f}, {1.42f, 0.025f, 0.04f},
                  "engine://dev_materials/emissive_fx/neon_cyan.vmat", false);
    } else if (sysId == "jump_pad") {
        rootId = makeRoot("JumpPad_System");
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "JumpPad_Base", "cylinder", {0.0f, 0.08f, 0.0f}, {0.95f, 0.08f, 0.95f},
                  "engine://dev_materials/metals/gunmetal_dark.vmat", true);
        makeChild(ruid, "JumpPad_Core", "cylinder", {0.0f, 0.18f, 0.0f}, {0.68f, 0.03f, 0.68f},
                  "engine://dev_materials/emissive_fx/neon_cyan.vmat", false);
    } else if (sysId == "teleporter_pair") {
        rootId = makeRoot("Teleporter_System");
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "Portal_A_Frame", "box", {0.0f, 1.40f, 0.0f}, {0.95f, 1.40f, 0.14f},
                  "engine://dev_materials/metals/gunmetal_dark.vmat", true);
        makeChild(ruid, "Portal_A_Field", "box", {0.0f, 1.35f, 0.0f}, {0.72f, 1.22f, 0.04f},
                  "engine://dev_materials/emissive_fx/neon_cyan.vmat", false);
        makeChild(ruid, "Portal_B_Frame", "box", {5.0f, 1.40f, 0.0f}, {0.95f, 1.40f, 0.14f},
                  "engine://dev_materials/metals/gunmetal_dark.vmat", true);
        makeChild(ruid, "Portal_B_Field", "box", {5.0f, 1.35f, 0.0f}, {0.72f, 1.22f, 0.04f},
                  "engine://dev_materials/emissive_fx/neon_amber.vmat", false);
    } else if (sysId == "checkpoint_pad") {
        rootId = makeRoot("Checkpoint_System");
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "Checkpoint_Pad", "box", {0.0f, 0.08f, 0.0f}, {1.10f, 0.08f, 1.10f},
                  "engine://dev_materials/architecture/marble_obsidian.vmat", true);
        makeChild(ruid, "Checkpoint_Ring", "cylinder", {0.0f, 0.18f, 0.0f}, {0.75f, 0.025f, 0.75f},
                  "engine://dev_materials/emissive_fx/neon_magenta.vmat", false);
    } else if (sysId == "audio_zone") {
        rootId = makeRoot("AudioZone_3D");
        auto* root = ecs.findById(rootId);
        std::string ruid = root->uid;
        root->audioSource.enabled = true;
        makeChild(ruid, "Audio_EmitterOrb", "sphere", {0.0f, 1.4f, 0.0f}, {0.32f, 0.32f, 0.32f},
                  "engine://dev_materials/emissive_fx/holo_energy.vmat", false);
    } else if (sysId == "cloth_banner") {
        rootId = makeRoot("ClothBanner_System");
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "Banner_Pole", "cylinder", {0.0f, 1.50f, 0.0f}, {0.05f, 1.50f, 0.05f},
                  "engine://dev_materials/metals/brushed_steel.vmat", true);
        makeChild(ruid, "Banner_Crossbar", "box", {0.75f, 2.88f, 0.0f}, {0.78f, 0.04f, 0.04f},
                  "engine://dev_materials/metals/brushed_steel.vmat", false);
        makeChild(ruid, "Banner_Cloth", "box", {0.76f, 1.75f, 0.0f}, {0.70f, 1.05f, 0.02f},
                  "engine://dev_materials/vero_grid_orange.vmat", false);
    } else {
        rootId = makeRoot("System_" + sysId);
        std::string ruid = ecs.findById(rootId)->uid;
        makeChild(ruid, "System_Core", "box", {0.0f, 0.50f, 0.0f}, {0.50f, 0.50f, 0.50f},
                  "engine://dev_materials/vero_grid_blue.vmat", true);
    }
    ecs.updateHierarchyTransforms();
    return ecs.findById(rootId);
}

inline std::string handleStudioRpc(StudioRpcContext& ctx, const std::string& method, const aether::Json& params) {
    using aether::Json;
    Json resp = Json::object();
    resp["ok"] = true;

    if (method == "set_viewport_rect") {
        int x = params.get("x") ? int(params.get("x")->asNum(0)) : 0;
        int y = params.get("y") ? int(params.get("y")->asNum(0)) : 0;
        int w = params.get("w") ? int(params.get("w")->asNum(640)) : 640;
        int h = params.get("h") ? int(params.get("h")->asNum(360)) : 360;
        if (ctx.onSetViewportRect) ctx.onSetViewportRect(x, y, w, h);
        return resp.dump();
    }

    if (method == "get_studio_state") {
        resp["projectName"] = ctx.proj && !ctx.proj->project.name.empty() ? ctx.proj->project.name : std::string("VERO Project");
        std::string scName = "main.vscene";
        if (ctx.proj && !ctx.proj->activeScenePath.empty()) {
            scName = std::filesystem::path(ctx.proj->activeScenePath).filename().string();
        }
        resp["sceneName"] = scName;
        resp["playState"] = studioPlayStateStr(ctx.playState ? *ctx.playState : 0);
        resp["selectedId"] = double(ctx.selectedEntityId ? *ctx.selectedEntityId : 0u);
        resp["dlssMode"] = double(ctx.renderer ? int(ctx.renderer->sl.dlssMode) : 0);
        resp["flySpeed"] = double(ctx.flySpeed ? *ctx.flySpeed : 7.0f);

        Json ents = Json::array();
        if (ctx.ecs) {
            for (const auto& e : ctx.ecs->entities) {
                ents.push(studioSerializeEntity(e));
            }
        }
        resp["entities"] = ents;

        Json env = Json::object();
        if (ctx.scene) {
            std::lock_guard<std::mutex> lk(ctx.scene->mtx);
            env["skyMode"] = ctx.scene->env.sky.skyMode;
            env["sunElevation"] = double(ctx.scene->env.sky.sunElevationDeg);
            env["sunAzimuth"] = double(ctx.scene->env.sky.sunAzimuthDeg);
            env["sunIntensity"] = double(ctx.scene->env.sunIntensity);
            env["fogDensity"] = double(ctx.scene->env.fogDensity);
            env["tonemapper"] = double(ctx.scene->env.tonemapper);
            env["exposure"] = double(ctx.scene->env.exposure);
            env["autoExposure"] = ctx.scene->env.autoExposure;
            env["debugMode"] = double(ctx.scene->env.debugMode);
            env["spp"] = double(ctx.renderer ? ctx.renderer->ptSpp : 1);
            env["bounces"] = double(ctx.renderer ? ctx.renderer->ptBounces : 2);
        }
        resp["env"] = env;
        return resp.dump();
    }

    if (method == "get_telemetry") {
        resp["fps"] = double(ctx.smoothFps ? *ctx.smoothFps : 60.0f);
        resp["frameMs"] = double(ctx.smoothMs ? *ctx.smoothMs : 16.6f);
        if (ctx.renderer) {
            resp["gpu"] = ctx.renderer->gpuName;
            resp["renderW"] = double(ctx.renderer->renderW);
            resp["renderH"] = double(ctx.renderer->renderH);
            resp["displayW"] = double(ctx.renderer->displayW);
            resp["displayH"] = double(ctx.renderer->displayH);
            resp["rtBackend"] = ctx.renderer->hwRtSupported ? std::string("HARDWARE RT") : std::string("SW-BVH");
            resp["reconstruct"] = std::string(aether::reconstructModeName(ctx.renderer->reconstructMode));
        }
        return resp.dump();
    }

    if (method == "get_logs") {
        Json arr = Json::array();
        for (const auto& le : Logger::instance().getEntries(120)) {
            Json row = Json::object();
            row["level"] = double(int(le.level));
            row["time"] = le.timestamp;
            row["cat"] = le.category;
            row["msg"] = le.message;
            arr.push(row);
        }
        resp["logs"] = arr;
        return resp.dump();
    }

    if (method == "list_assets") {
        Json arr = Json::array();
        std::error_code ec;
        std::filesystem::path engAssets = ctx.proj ? (std::filesystem::path(ctx.proj->engineRootDir) / "assets") : std::filesystem::path("assets");

        // 1. Engine .vmat materials (recursive folder scan with full PBR + transmission metadata)
        auto matDir = engAssets / "dev_materials";
        if (std::filesystem::exists(matDir, ec)) {
            for (const auto& it : std::filesystem::recursive_directory_iterator(matDir, ec)) {
                if (!it.is_regular_file() || it.path().extension() != ".vmat") continue;
                Json item = Json::object();
                std::string relStr = std::filesystem::relative(it.path(), matDir, ec).generic_string();
                std::string folder = "Grid";
                auto slashPos = relStr.find('/');
                if (slashPos != std::string::npos) {
                    std::string sub = relStr.substr(0, slashPos);
                    if (sub == "metals") folder = "Metals";
                    else if (sub == "glass_liquids") folder = "Glass & Liquids";
                    else if (sub == "architecture") folder = "Architecture";
                    else if (sub == "emissive_fx") folder = "Emissive & FX";
                    else folder = sub;
                }
                item["type"] = "vmat";
                item["name"] = it.path().stem().string();
                item["uri"] = "engine://dev_materials/" + relStr;
                item["folder"] = folder;
                item["role"] = "Material";
                item["albedo"] = studioVec3Json({0.72f, 0.72f, 0.72f});
                item["roughness"] = 0.45;
                item["metallic"] = 0.0;
                item["transmission"] = 0.0;
                item["emissive"] = studioVec3Json({0.0f, 0.0f, 0.0f});
                item["emissiveStrength"] = 0.0;

                Json mj;
                std::string merr;
                if (aether::parseJson(studioReadTextFile(it.path()), mj, merr)) {
                    if (auto* nm = mj.get("name")) item["name"] = nm->asStr(item["name"].asStr());
                    if (auto* fl = mj.get("folder")) item["folder"] = fl->asStr(folder);
                    if (auto* rl = mj.get("role")) item["role"] = rl->asStr("Material");
                    if (auto* al = mj.get("albedo")) item["albedo"] = *al;
                    if (auto* rg = mj.get("roughness")) item["roughness"] = rg->asNum(0.45);
                    if (auto* mt = mj.get("metallic")) item["metallic"] = mt->asNum(0.0);
                    if (auto* tr = mj.get("transmission")) item["transmission"] = tr->asNum(0.0);
                    if (auto* em = mj.get("emissive")) item["emissive"] = *em;
                    if (auto* es = mj.get("emissiveStrength")) item["emissiveStrength"] = es->asNum(0.0);
                    if (auto* at = mj.get("albedoTexture")) {
                        std::string purl = studioEngineUriToAssetUrl(at->asStr(""));
                        if (!purl.empty()) item["previewUrl"] = purl;
                    }
                }
                arr.push(item);
            }
        }

        // 2. Engine .vprefab prefabs (with part metadata for crisp visual model previews)
        auto prefDir = engAssets / "prefabs";
        if (std::filesystem::exists(prefDir, ec)) {
            for (const auto& it : std::filesystem::directory_iterator(prefDir, ec)) {
                if (!it.is_regular_file() || it.path().extension() != ".vprefab") continue;
                Json item = Json::object();
                std::string fname = it.path().filename().string();
                item["type"] = "vprefab";
                item["name"] = it.path().stem().string();
                item["uri"] = "engine://prefabs/" + fname;
                int childCount = 1;
                Json parts = Json::array();
                Json pj;
                std::string perr;
                if (aether::parseJson(studioReadTextFile(it.path()), pj, perr)) {
                    if (auto* nm = pj.get("name")) item["name"] = nm->asStr(item["name"].asStr());
                    if (auto* ents = pj.get("entities"); ents && ents->type == Json::Array) {
                        childCount = std::max(1, int(ents->aval.size()));
                        for (const auto& pe : ents->aval) {
                            Json part = Json::object();
                            std::string prim = "box";
                            std::string matp;
                            Json sc = studioVec3Json({1.0f, 1.0f, 1.0f});
                            if (auto* comp = pe.get("components")) {
                                if (auto* tr = comp->get("Transform")) {
                                    if (auto* s = tr->get("scale")) sc = *s;
                                }
                                if (auto* mr = comp->get("MeshRenderer")) {
                                    if (auto* pr = mr->get("primitive")) prim = pr->asStr("box");
                                }
                                if (auto* csg = comp->get("CSG")) {
                                    if (auto* sh = csg->get("shape")) prim = sh->asStr("box");
                                    if (auto* mt = csg->get("material")) matp = mt->asStr("");
                                }
                                if (auto* mt = comp->get("Material")) {
                                    if (auto* mp = mt->get("path")) matp = mp->asStr("");
                                }
                            }
                            part["prim"] = prim;
                            part["scale"] = sc;
                            part["mat"] = matp;
                            parts.push(part);
                        }
                    }
                }
                item["childCount"] = double(childCount);
                item["parts"] = parts;
                arr.push(item);
            }
        }

        // 3. Project scenes & scripts
        if (ctx.proj && !ctx.proj->project.rootDir.empty()) {
            auto scDir = std::filesystem::path(ctx.proj->project.rootDir) / "scenes";
            if (std::filesystem::exists(scDir, ec)) {
                for (const auto& it : std::filesystem::directory_iterator(scDir, ec)) {
                    if (!it.is_regular_file() || it.path().extension() != ".vscene") continue;
                    Json item = Json::object();
                    item["type"] = "vscene";
                    item["name"] = it.path().filename().string();
                    item["uri"] = "scenes/" + it.path().filename().string();
                    arr.push(item);
                }
            }
            auto jsDir = std::filesystem::path(ctx.proj->project.rootDir) / "scripts";
            if (std::filesystem::exists(jsDir, ec)) {
                for (const auto& it : std::filesystem::directory_iterator(jsDir, ec)) {
                    if (!it.is_regular_file()) continue;
                    auto ext = it.path().extension().string();
                    if (ext != ".js" && ext != ".cpp") continue;
                    Json item = Json::object();
                    item["type"] = "script";
                    item["name"] = it.path().filename().string();
                    item["uri"] = "scripts/" + it.path().filename().string();
                    arr.push(item);
                }
            }
        }

        resp["assets"] = arr;
        return resp.dump();
    }

    if (method == "select_entity") {
        uint32_t id = params.get("id") ? uint32_t(params.get("id")->asNum(0)) : 0u;
        if (ctx.selectedEntityId) *ctx.selectedEntityId = id;
        if (ctx.ecs && id != 0) {
            if (auto* e = ctx.ecs->findById(id)) VERO_LOG_INFO("STUDIO", "Selected #%u (%s)", id, e->name.c_str());
        }
        return resp.dump();
    }

    if (method == "focus_entity") {
        uint32_t id = params.get("id") ? uint32_t(params.get("id")->asNum(0)) : (ctx.selectedEntityId ? *ctx.selectedEntityId : 0u);
        if (ctx.ecs && ctx.player && ctx.scene) {
            if (auto* ent = ctx.ecs->findById(id)) {
                aether::Vec3 r, u, fwd;
                ctx.scene->camera.getBasis(r, u, fwd);
                float dist = std::max(3.5f, std::max({ent->transform.scale.x, ent->transform.scale.y, ent->transform.scale.z}) * 2.5f);
                ctx.player->feetPos = ent->transform.position - fwd * dist - aether::Vec3{0.0f, 1.65f, 0.0f};
                std::lock_guard<std::mutex> lk(ctx.scene->mtx);
                ctx.scene->camera.position = ctx.player->feetPos + aether::Vec3{0.0f, 1.65f, 0.0f};
                VERO_LOG_INFO("STUDIO", "Focused camera on #%u (%s)", id, ent->name.c_str());
            }
        }
        return resp.dump();
    }

    if (method == "create_entity") {
        if (!ctx.ecs || !ctx.proj) { resp["ok"] = false; return resp.dump(); }
        std::string kind = params.get("kind") ? params.get("kind")->asStr("box") : "box";
        if (ctx.undoStack) ctx.undoStack->pushUndo("Create " + kind, ctx.proj->serializeVSceneString(*ctx.ecs));
        auto& ne = ctx.ecs->createEntity("New_" + kind);
        if (ctx.scene) {
            aether::Vec3 r, u, f;
            ctx.scene->camera.getBasis(r, u, f);
            ne.transform.position = ctx.scene->camera.position + f * 4.5f;
            if (ctx.snapEnabled && *ctx.snapEnabled && ctx.snapPos && *ctx.snapPos > 0.01f) {
                float s = *ctx.snapPos;
                ne.transform.position.x = std::round(ne.transform.position.x / s) * s;
                ne.transform.position.y = std::round(ne.transform.position.y / s) * s;
                ne.transform.position.z = std::round(ne.transform.position.z / s) * s;
            }
        }
        auto setupMesh = [&](const char* nm, const char* prim, aether::Vec3 sc, const char* mat, bool dyn = false, float mass = 10.0f) {
            ne.name = nm;
            ne.transform.scale = sc;
            ne.meshRenderer.enabled = true;
            ne.meshRenderer.primitive = prim;
            ne.material.enabled = true;
            ne.material.materialPath = mat;
            ne.material.albedo = {1.0f, 1.0f, 1.0f};
            ne.material.roughness = 0.35f;
            ne.material.worldUV = true;
            ne.collider.enabled = true;
            ne.collider.shape = (std::string(prim) == "sphere") ? "sphere" : "box";
            ne.collider.halfExtents = sc * 0.5f;
            if (dyn) {
                ne.rigidBody.enabled = true;
                ne.rigidBody.motionType = BodyMotionType::Dynamic;
                ne.rigidBody.mass = mass;
            }
        };
        if (kind == "light") {
            ne.name = "PointLight";
            ne.light.enabled = true; ne.light.lightType = "point";
            ne.light.color = {1.0f, 0.95f, 0.85f}; ne.light.intensity = 14.0f;
        } else if (kind == "area_light") {
            setupMesh("AreaLightPanel", "box", {2.4f, 0.12f, 1.2f}, "engine://dev_materials/vero_grid_emissive.vmat");
            ne.material.emissive = {1.0f, 0.97f, 0.92f}; ne.material.emissiveStrength = 8.0f;
            ne.light.enabled = true; ne.light.lightType = "point";
            ne.light.color = {1.0f, 0.97f, 0.92f}; ne.light.intensity = 18.0f;
        } else if (kind == "spot_light") {
            ne.name = "SpotLight";
            ne.light.enabled = true; ne.light.lightType = "spot";
            ne.light.color = {0.92f, 0.96f, 1.0f}; ne.light.intensity = 22.0f;
        } else if (kind == "emissive_strip") {
            setupMesh("EmissiveStrip", "box", {4.0f, 0.10f, 0.25f}, "engine://dev_materials/vero_grid_emissive.vmat");
            ne.material.emissive = {0.85f, 0.93f, 1.0f}; ne.material.emissiveStrength = 10.0f;
        } else if (kind == "trigger_zone") {
            setupMesh("TriggerZone", "box", {3.0f, 2.5f, 3.0f}, "engine://dev_materials/vero_grid_green.vmat");
            ne.collider.isTrigger = true;
        } else if (kind == "player_start") {
            ne.name = "PlayerStart";
            ne.playerStart.enabled = true; ne.playerStart.isPrimary = false;
        } else if (kind == "empty") {
            ne.name = "EmptyNode";
        } else if (kind == "sphere") {
            setupMesh("Sphere", "sphere", {1.0f, 1.0f, 1.0f}, "engine://dev_materials/vero_grid_blue.vmat");
        } else if (kind == "cylinder") {
            setupMesh("Cylinder", "cylinder", {1.0f, 2.0f, 1.0f}, "engine://dev_materials/vero_grid_slate.vmat");
        } else if (kind == "plane") {
            setupMesh("Plane", "box", {6.0f, 0.10f, 6.0f}, "engine://dev_materials/vero_grid_dark.vmat");
        } else if (kind == "pillar") {
            setupMesh("Pillar", "cylinder", {0.7f, 4.0f, 0.7f}, "engine://dev_materials/vero_grid_light.vmat");
        } else if (kind == "ramp") {
            setupMesh("Ramp", "box", {3.0f, 0.35f, 5.0f}, "engine://dev_materials/vero_grid_orange.vmat");
            ne.transform.rotationEulerDeg = {-18.0f, 0.0f, 0.0f};
            ne.transform.syncQuatFromEuler();
        } else if (kind == "stairs") {
            setupMesh("StairsBlock", "box", {2.5f, 1.2f, 3.2f}, "engine://dev_materials/vero_grid_slate.vmat");
        } else if (kind == "arch") {
            setupMesh("ArchBeam", "box", {4.0f, 0.65f, 0.7f}, "engine://dev_materials/vero_grid_light.vmat");
        } else if (kind == "csg_box") {
            setupMesh("CSG_Box", "box", {2.0f, 2.0f, 2.0f}, "engine://dev_materials/vero_grid_orange.vmat");
        } else if (kind == "csg_wall") {
            setupMesh("CSG_Wall", "box", {5.0f, 3.2f, 0.35f}, "engine://dev_materials/vero_grid_light.vmat");
        } else if (kind == "csg_floor") {
            setupMesh("CSG_Floor", "box", {8.0f, 0.3f, 8.0f}, "engine://dev_materials/vero_grid_dark.vmat");
        } else if (kind == "csg_doorway") {
            setupMesh("CSG_DoorFrame", "box", {1.6f, 2.6f, 0.35f}, "engine://dev_materials/vero_grid_slate.vmat");
        } else if (kind == "csg_window") {
            setupMesh("CSG_Window", "box", {2.4f, 1.6f, 0.12f}, "engine://dev_materials/vero_grid_glass.vmat");
            ne.material.roughness = 0.04f; ne.material.transmission = 0.92f;
        } else if (kind == "glass_panel") {
            setupMesh("GlassPanel", "box", {3.0f, 2.4f, 0.08f}, "engine://dev_materials/vero_grid_glass.vmat");
            ne.material.roughness = 0.03f; ne.material.transmission = 0.94f;
        } else if (kind == "steel_beam") {
            setupMesh("SteelBeam", "box", {6.0f, 0.35f, 0.35f}, "engine://dev_materials/vero_grid_dark.vmat");
            ne.material.metallic = 0.85f; ne.material.roughness = 0.25f;
        } else if (kind == "pedestal") {
            setupMesh("Pedestal", "box", {1.4f, 0.9f, 1.4f}, "engine://dev_materials/vero_grid_slate.vmat");
        } else if (kind == "phys_crate") {
            setupMesh("PhysicsCrate", "box", {0.9f, 0.9f, 0.9f}, "engine://dev_materials/vero_grid_orange.vmat", true, 12.0f);
        } else if (kind == "phys_sphere") {
            setupMesh("PhysicsSphere", "sphere", {0.8f, 0.8f, 0.8f}, "engine://dev_materials/vero_grid_blue.vmat", true, 8.0f);
        } else {
            setupMesh("Cube", "box", {1.0f, 1.0f, 1.0f}, "engine://dev_materials/vero_grid_orange.vmat");
        }
        if (ctx.selectedEntityId) *ctx.selectedEntityId = ne.id;
        ctx.ecs->dirty = true;
        ctx.ecs->dirtyFlags.setAll();
        VERO_LOG_INFO("STUDIO", "Created %s (#%u)", ne.name.c_str(), ne.id);
        resp["id"] = double(ne.id);
        return resp.dump();
    }

    if (method == "duplicate_entity") {
        uint32_t id = params.get("id") ? uint32_t(params.get("id")->asNum(0)) : 0u;
        if (!ctx.ecs || !ctx.proj || id == 0) { resp["ok"] = false; return resp.dump(); }
        if (ctx.undoStack) ctx.undoStack->pushUndo("Duplicate Entity", ctx.proj->serializeVSceneString(*ctx.ecs));
        if (auto* dup = ctx.ecs->duplicateEntity(id)) {
            dup->transform.position.x += 1.0f;
            if (ctx.selectedEntityId) *ctx.selectedEntityId = dup->id;
            ctx.ecs->dirty = true;
            ctx.ecs->dirtyFlags.setAll();
            resp["id"] = double(dup->id);
        } else {
            resp["ok"] = false;
        }
        return resp.dump();
    }

    if (method == "delete_entity") {
        uint32_t id = params.get("id") ? uint32_t(params.get("id")->asNum(0)) : 0u;
        if (!ctx.ecs || !ctx.proj || id == 0) { resp["ok"] = false; return resp.dump(); }
        if (ctx.undoStack) ctx.undoStack->pushUndo("Delete Entity", ctx.proj->serializeVSceneString(*ctx.ecs));
        bool ok = ctx.ecs->destroyById(id);
        if (ok && ctx.selectedEntityId && *ctx.selectedEntityId == id) *ctx.selectedEntityId = 0;
        ctx.ecs->dirty = true;
        ctx.ecs->dirtyFlags.setAll();
        resp["ok"] = ok;
        return resp.dump();
    }

    if (method == "update_entity") {
        uint32_t id = params.get("id") ? uint32_t(params.get("id")->asNum(0)) : 0u;
        auto* ent = ctx.ecs ? ctx.ecs->findById(id) : nullptr;
        if (!ent) { resp["ok"] = false; return resp.dump(); }

        if (auto* v = params.get("name")) ent->name = v->asStr(ent->name);
        if (auto* v = params.get("active")) ent->active = v->asBool(ent->active);
        if (auto* v = params.get("position")) ent->transform.position = studioParseVec3(v, ent->transform.position);
        if (auto* v = params.get("rotation")) ent->transform.rotationEulerDeg = studioParseVec3(v, ent->transform.rotationEulerDeg);
        if (auto* v = params.get("scale")) {
            auto sc = studioParseVec3(v, ent->transform.scale);
            ent->transform.scale = {std::max(0.01f, sc.x), std::max(0.01f, sc.y), std::max(0.01f, sc.z)};
        }
        if (auto* v = params.get("primitive")) { ent->meshRenderer.enabled = true; ent->meshRenderer.primitive = v->asStr(ent->meshRenderer.primitive); }
        if (auto* v = params.get("albedo")) { ent->material.enabled = true; ent->material.materialPath.clear(); ent->material.albedo = studioParseVec3(v, ent->material.albedo); }
        if (auto* v = params.get("roughness")) { ent->material.enabled = true; ent->material.materialPath.clear(); ent->material.roughness = float(v->asNum(ent->material.roughness)); }
        if (auto* v = params.get("metallic")) { ent->material.enabled = true; ent->material.materialPath.clear(); ent->material.metallic = float(v->asNum(ent->material.metallic)); }
        if (auto* v = params.get("emissive")) { ent->material.enabled = true; ent->material.materialPath.clear(); ent->material.emissive = studioParseVec3(v, ent->material.emissive); }
        if (auto* v = params.get("emissiveStrength")) { ent->material.enabled = true; ent->material.materialPath.clear(); ent->material.emissiveStrength = float(v->asNum(ent->material.emissiveStrength)); }
        if (auto* v = params.get("worldUV")) { ent->material.enabled = true; ent->material.worldUV = v->asBool(ent->material.worldUV); }
        if (auto* v = params.get("lightColor")) { ent->light.enabled = true; ent->light.color = studioParseVec3(v, ent->light.color); }
        if (auto* v = params.get("lightIntensity")) { ent->light.enabled = true; ent->light.intensity = float(v->asNum(ent->light.intensity)); }
        if (auto* v = params.get("motionType")) {
            std::string mt = v->asStr("static");
            ent->rigidBody.enabled = true;
            if (mt == "dynamic") ent->rigidBody.motionType = BodyMotionType::Dynamic;
            else if (mt == "kinematic") ent->rigidBody.motionType = BodyMotionType::Kinematic;
            else ent->rigidBody.motionType = BodyMotionType::Static;
        }
        if (auto* v = params.get("mass")) { ent->rigidBody.enabled = true; ent->rigidBody.mass = std::max(0.01f, float(v->asNum(1.0))); }

        ctx.ecs->dirty = true;
        ctx.ecs->dirtyFlags.setAll();
        return resp.dump();
    }

    if (method == "add_component") {
        uint32_t id = params.get("id") ? uint32_t(params.get("id")->asNum(0)) : 0u;
        std::string comp = params.get("component") ? params.get("component")->asStr("") : "";
        auto* ent = ctx.ecs ? ctx.ecs->findById(id) : nullptr;
        if (!ent) { resp["ok"] = false; return resp.dump(); }
        if (comp == "mesh") {
            ent->meshRenderer.enabled = true;
            if (ent->meshRenderer.primitive.empty()) ent->meshRenderer.primitive = "box";
            ent->material.enabled = true;
        } else if (comp == "light") {
            ent->light.enabled = true;
            ent->light.intensity = 8.0f;
        } else if (comp == "physics") {
            ent->rigidBody.enabled = true;
            ent->rigidBody.motionType = BodyMotionType::Dynamic;
            ent->collider.enabled = true;
        }
        ctx.ecs->dirty = true;
        ctx.ecs->dirtyFlags.setAll();
        return resp.dump();
    }

    if (method == "apply_material") {
        uint32_t id = params.get("id") ? uint32_t(params.get("id")->asNum(0)) : 0u;
        std::string path = params.get("path") ? params.get("path")->asStr("") : "";
        auto* ent = ctx.ecs ? ctx.ecs->findById(id) : nullptr;
        if (!ent) { resp["ok"] = false; resp["error"] = "No entity selected"; return resp.dump(); }
        if (ctx.undoStack && ctx.proj) ctx.undoStack->pushUndo("Apply Material", ctx.proj->serializeVSceneString(*ctx.ecs));
        if (ctx.proj && !path.empty()) {
            if (!ctx.proj->applyVMatToMaterial(path, ent->material)) {
                ent->material.enabled = true;
                ent->material.materialPath = path;
            }
        } else {
            ent->material.enabled = true;
            ent->material.materialPath = path;
        }
        ctx.ecs->dirty = true;
        ctx.ecs->dirtyFlags.setAll();
        return resp.dump();
    }

    if (method == "spawn_prefab") {
        std::string path = params.get("path") ? params.get("path")->asStr("") : "";
        if (!ctx.ecs || !ctx.proj || path.empty()) { resp["ok"] = false; return resp.dump(); }
        if (ctx.undoStack) ctx.undoStack->pushUndo("Spawn Prefab", ctx.proj->serializeVSceneString(*ctx.ecs));
        std::string stem = std::filesystem::path(path).stem().string();
        auto* rootEnt = ctx.proj->instantiatePrefab(path, *ctx.ecs, "", stem, nullptr);
        if (rootEnt) {
            if (ctx.scene) {
                aether::Vec3 r, u, f;
                ctx.scene->camera.getBasis(r, u, f);
                rootEnt->transform.position = ctx.scene->camera.position + f * 4.5f;
                rootEnt->transform.position.y = std::max(0.5f, rootEnt->transform.position.y);
            }
            if (ctx.selectedEntityId) *ctx.selectedEntityId = rootEnt->id;
            ctx.ecs->dirty = true;
            ctx.ecs->dirtyFlags.setAll();
            resp["id"] = double(rootEnt->id);
        } else {
            resp["ok"] = false;
            resp["error"] = "Failed to instantiate prefab";
        }
        return resp.dump();
    }

    if (method == "spawn_system") {
        std::string sysId = params.get("id") ? params.get("id")->asStr("") : "";
        if (!ctx.ecs || !ctx.proj || sysId.empty()) { resp["ok"] = false; return resp.dump(); }
        if (ctx.undoStack) ctx.undoStack->pushUndo("Spawn System", ctx.proj->serializeVSceneString(*ctx.ecs));
        aether::Vec3 dropPos{0.0f, 0.0f, 0.0f};
        if (ctx.scene) {
            aether::Vec3 r, u, f;
            ctx.scene->camera.getBasis(r, u, f);
            dropPos = ctx.scene->camera.position + f * 6.0f;
            dropPos.y = std::max(0.0f, dropPos.y - 1.2f);
        }
        if (auto* rootEnt = studioSpawnSystem(sysId, *ctx.ecs, *ctx.proj, dropPos)) {
            if (ctx.selectedEntityId) *ctx.selectedEntityId = rootEnt->id;
            ctx.ecs->dirty = true;
            ctx.ecs->dirtyFlags.setAll();
            resp["id"] = double(rootEnt->id);
            VERO_LOG_INFO("STUDIO", "Spawned System '%s' (id=%u)", sysId.c_str(), rootEnt->id);
        } else {
            resp["ok"] = false;
            resp["error"] = "Failed to spawn system";
        }
        return resp.dump();
    }

    if (method == "play_here") {
        if (ctx.onPlayHere) ctx.onPlayHere();
        else if (ctx.onPlay) ctx.onPlay();
        return resp.dump();
    }

    if (method == "list_addons") {
        Json arr = Json::array();
        if (ctx.proj) {
            for (const auto& a : ctx.proj->listProjectAddons()) {
                Json item = Json::object();
                item["id"] = a.id;
                item["name"] = a.name;
                item["version"] = a.version;
                item["description"] = a.description;
                item["category"] = a.category;
                item["entryScript"] = a.entryScript;
                item["builtIn"] = a.builtIn;
                item["enabled"] = a.enabled;
                item["embedded"] = a.embedded;
                arr.push(item);
            }
        }
        resp["addons"] = arr;
        return resp.dump();
    }

    if (method == "toggle_addon") {
        std::string id = params.get("id") ? params.get("id")->asStr("") : "";
        bool en = params.get("enabled") ? params.get("enabled")->asBool(true) : true;
        if (!ctx.proj || id.empty()) { resp["ok"] = false; return resp.dump(); }
        auto list = ctx.proj->listProjectAddons();
        bool found = false;
        for (auto& a : list) {
            if (a.id == id) { a.enabled = en; found = true; break; }
        }
        if (found) {
            ctx.proj->saveAddonsManifest(list);
            VERO_LOG_INFO("ADDONS", "Addon '%s' -> %s", id.c_str(), en ? "ENABLED" : "DISABLED");
        } else {
            resp["ok"] = false;
            resp["error"] = "Addon not found";
        }
        return resp.dump();
    }

    if (method == "embed_addon") {
        std::string id = params.get("id") ? params.get("id")->asStr("") : "";
        std::string name = params.get("name") ? params.get("name")->asStr(id) : id;
        std::string desc = params.get("description") ? params.get("description")->asStr("Portable project addon") : "Portable project addon";
        std::string cat = params.get("category") ? params.get("category")->asStr("Custom") : "Custom";
        if (!ctx.proj || id.empty()) { resp["ok"] = false; resp["error"] = "Invalid addon ID"; return resp.dump(); }
        if (ctx.proj->embedOrCreateAddon(id, name, desc, cat)) {
            VERO_LOG_INFO("ADDONS", "Embedded portable addon '%s' into <project>/addons/%s/", name.c_str(), id.c_str());
        } else {
            resp["ok"] = false;
            resp["error"] = "Failed to embed addon in project folder";
        }
        return resp.dump();
    }

    if (method == "open_scene") {
        std::string path = params.get("path") ? params.get("path")->asStr("") : "";
        if (!path.empty() && ctx.onOpenScene) ctx.onOpenScene(path);
        return resp.dump();
    }

    if (method == "update_env") {
        if (!ctx.scene) { resp["ok"] = false; return resp.dump(); }
        {
            std::lock_guard<std::mutex> lk(ctx.scene->mtx);
            if (auto* v = params.get("skyMode")) ctx.scene->env.sky.skyMode = v->asStr("procedural");
            if (auto* v = params.get("sunElevation")) {
                ctx.scene->env.sky.sunElevationDeg = float(v->asNum(42.0));
                ctx.scene->env.sunDir = ctx.scene->env.sky.computeSunDirection();
            }
            if (auto* v = params.get("sunAzimuth")) {
                ctx.scene->env.sky.sunAzimuthDeg = float(v->asNum(135.0));
                ctx.scene->env.sunDir = ctx.scene->env.sky.computeSunDirection();
            }
            if (auto* v = params.get("sunIntensity")) {
                ctx.scene->env.sunIntensity = float(v->asNum(3.4));
                ctx.scene->env.sky.sunIntensity = ctx.scene->env.sunIntensity;
            }
            if (auto* v = params.get("fogDensity")) ctx.scene->env.fogDensity = float(v->asNum(0.0));
            if (auto* v = params.get("tonemapper")) ctx.scene->env.tonemapper = int(v->asNum(0));
            if (auto* v = params.get("exposure")) ctx.scene->env.exposure = float(v->asNum(0.92));
            if (auto* v = params.get("autoExposure")) ctx.scene->env.autoExposure = v->asBool(true);
            ctx.scene->dirty = true;
        }
        if (ctx.renderer) {
            if (auto* v = params.get("spp")) ctx.renderer->setPtSpp(int(v->asNum(1)));
            if (auto* v = params.get("bounces")) ctx.renderer->setPtBounces(int(v->asNum(2)));
        }
        return resp.dump();
    }

    if (method == "set_aov") {
        if (ctx.scene) {
            int mode = params.get("mode") ? std::clamp(int(params.get("mode")->asNum(0)), 0, 6) : 0;
            std::lock_guard<std::mutex> lk(ctx.scene->mtx);
            ctx.scene->env.debugMode = mode;
            ctx.scene->dirty = true;
            ctx.scene->resetHistory = true;
            static const char* kAovNames[7] = {"Final PT", "GI", "Reflections", "AO", "Normals", "Albedo", "Direct"};
            VERO_LOG_INFO("STUDIO", "Render Pass -> %s (mode=%d)", kAovNames[mode], mode);
        }
        return resp.dump();
    }

    if (method == "set_dlss") {
        if (ctx.renderer) {
            int m = params.get("mode") ? int(params.get("mode")->asNum(0)) : 0;
            ctx.renderer->setDlssMode(static_cast<aether::DlssMode>(std::clamp(m, 0, 4)));
            VERO_LOG_INFO("STUDIO", "DLSS-RR mode -> %d", m);
        }
        return resp.dump();
    }

    if (method == "set_fly_speed") {
        if (ctx.flySpeed) *ctx.flySpeed = std::clamp(float(params.get("speed") ? params.get("speed")->asNum(7.0) : 7.0), 1.0f, 30.0f);
        return resp.dump();
    }

    if (method == "reset_camera") {
        if (ctx.player && ctx.scene) {
            ctx.player->feetPos = {0.0f, 1.0f, 10.0f};
            ctx.player->yaw = 3.14159265f;
            ctx.player->pitch = -0.10f;
            std::lock_guard<std::mutex> lk(ctx.scene->mtx);
            ctx.scene->camera.position = ctx.player->feetPos + aether::Vec3{0.0f, 1.65f, 0.0f};
            ctx.scene->camera.yaw = ctx.player->yaw;
            ctx.scene->camera.pitch = ctx.player->pitch;
        }
        return resp.dump();
    }

    if (method == "begin_material_drag") {
        std::string uri = params.get("uri") ? params.get("uri")->asStr("") : "";
        if (!uri.empty() && ctx.onBeginMaterialDrag) ctx.onBeginMaterialDrag(uri);
        return resp.dump();
    }

    if (method == "begin_prefab_drag") {
        std::string uri = params.get("uri") ? params.get("uri")->asStr("") : "";
        if (!uri.empty() && ctx.onBeginPrefabDrag) ctx.onBeginPrefabDrag(uri);
        return resp.dump();
    }

    if (method == "set_viewport_visible") {
        bool vis = params.get("visible") ? params.get("visible")->asBool(true) : true;
        if (ctx.onSetViewportVisible) ctx.onSetViewportVisible(vis);
        return resp.dump();
    }

    if (method == "set_snap") {
        bool en = params.get("enabled") ? params.get("enabled")->asBool(ctx.snapEnabled ? *ctx.snapEnabled : false) : (ctx.snapEnabled ? *ctx.snapEnabled : false);
        float ps = params.get("pos") ? float(params.get("pos")->asNum(ctx.snapPos ? *ctx.snapPos : 0.5f)) : (ctx.snapPos ? *ctx.snapPos : 0.5f);
        float as = params.get("angle") ? float(params.get("angle")->asNum(ctx.snapAngle ? *ctx.snapAngle : 15.0f)) : (ctx.snapAngle ? *ctx.snapAngle : 15.0f);
        bool loc = params.get("local") ? params.get("local")->asBool(ctx.gizmoLocal ? *ctx.gizmoLocal : false) : (ctx.gizmoLocal ? *ctx.gizmoLocal : false);
        if (ctx.onSetSnap) ctx.onSetSnap(en, std::clamp(ps, 0.05f, 10.0f), std::clamp(as, 1.0f, 90.0f), loc);
        VERO_LOG_INFO("STUDIO", "Snap %s (grid=%.2fm, rot=%.0fdeg, %s)", en ? "ON" : "OFF", ps, as, loc ? "Local" : "World");
        return resp.dump();
    }

    if (method == "set_gizmo_op") {
        int op = params.get("op") ? int(params.get("op")->asNum(0)) : 0;
        if (ctx.onSetGizmoOp) ctx.onSetGizmoOp(op);
        return resp.dump();
    }

    if (method == "create_scene") {
        if (!ctx.proj || ctx.proj->project.rootDir.empty()) { resp["ok"] = false; resp["error"] = "No project"; return resp.dump(); }
        std::string name = params.get("name") ? params.get("name")->asStr("new_scene") : "new_scene";
        if (name.size() < 7 || name.substr(name.size() - 7) != ".vscene") name += ".vscene";
        std::filesystem::path p = std::filesystem::path(ctx.proj->project.rootDir) / "scenes" / name;
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << "{\n"
          << "  \"format\": \"vscene\",\n"
          << "  \"version\": 1,\n"
          << "  \"environment\": \"scenes/default.venv\",\n"
          << "  \"entities\": [\n"
          << "    {\"uid\":\"env_main\",\"name\":\"WorldEnvironment\",\"active\":true,\"components\":{\"Transform\":{\"position\":[0,0,0],\"rotation\":[0,0,0],\"scale\":[1,1,1]}}},\n"
          << "    {\"uid\":\"player_start\",\"name\":\"PlayerStart\",\"active\":true,\"components\":{\"Transform\":{\"position\":[0,1.0,6.0],\"rotation\":[0,180,0],\"scale\":[1,1,1]},\"PlayerStart\":{\"isPrimary\":true}}},\n"
          << "    {\"uid\":\"floor_base\",\"name\":\"Floor_Base\",\"active\":true,\"components\":{\"Transform\":{\"position\":[0,-0.25,0],\"rotation\":[0,0,0],\"scale\":[24,0.5,24]},\"MeshRenderer\":{\"primitive\":\"box\"},\"Material\":{\"path\":\"engine://dev_materials/vero_grid_dark.vmat\",\"albedo\":[1,1,1],\"roughness\":0.38,\"worldUV\":true},\"Collider\":{\"shape\":\"box\",\"halfExtents\":[12,0.25,12]}}},\n"
          << "    {\"uid\":\"hero_cube\",\"name\":\"HeroCube\",\"active\":true,\"components\":{\"Transform\":{\"position\":[0,1.0,0],\"rotation\":[0,25,0],\"scale\":[1.4,1.4,1.4]},\"MeshRenderer\":{\"primitive\":\"box\"},\"Material\":{\"path\":\"engine://dev_materials/vero_grid_orange.vmat\",\"albedo\":[1,1,1],\"roughness\":0.32,\"worldUV\":true},\"Collider\":{\"shape\":\"box\",\"halfExtents\":[0.7,0.7,0.7]}}},\n"
          << "    {\"uid\":\"key_light\",\"name\":\"KeyLight\",\"active\":true,\"components\":{\"Transform\":{\"position\":[3,5,3],\"rotation\":[0,0,0],\"scale\":[1,1,1]},\"Light\":{\"type\":\"point\",\"color\":[1,0.96,0.9],\"intensity\":18}}}\n"
          << "  ]\n"
          << "}\n";
        f.close();
        std::string uri = "scenes/" + name;
        VERO_LOG_INFO("STUDIO", "Created new scene: %s", uri.c_str());
        if (params.get("open") && params.get("open")->asBool(true) && ctx.onOpenScene) ctx.onOpenScene(uri);
        resp["uri"] = uri;
        return resp.dump();
    }

    if (method == "create_material") {
        if (!ctx.proj || ctx.proj->project.rootDir.empty()) { resp["ok"] = false; return resp.dump(); }
        std::string name = params.get("name") ? params.get("name")->asStr("new_material") : "new_material";
        if (name.size() < 5 || name.substr(name.size() - 5) != ".vmat") name += ".vmat";
        std::filesystem::path p = std::filesystem::path(ctx.proj->project.rootDir) / "materials" / name;
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << "{\n  \"name\": \"" << name << "\",\n  \"albedo\": [0.82, 0.84, 0.88],\n  \"roughness\": 0.35,\n  \"metallic\": 0.0,\n  \"worldUV\": true\n}\n";
        VERO_LOG_INFO("STUDIO", "Created material: materials/%s", name.c_str());
        resp["uri"] = "materials/" + name;
        return resp.dump();
    }

    if (method == "create_script") {
        if (!ctx.proj || ctx.proj->project.rootDir.empty()) { resp["ok"] = false; return resp.dump(); }
        std::string name = params.get("name") ? params.get("name")->asStr("new_script") : "new_script";
        if (name.size() < 3 || name.substr(name.size() - 3) != ".js") name += ".js";
        std::filesystem::path p = std::filesystem::path(ctx.proj->project.rootDir) / "scripts" / name;
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << "// VERO Engine QuickJS-ng Component Script\nfunction onStart(entity) {\n  // Called once when Play starts\n}\nfunction onUpdate(entity, dt) {\n  // Called every frame\n}\n";
        VERO_LOG_INFO("STUDIO", "Created script: scripts/%s", name.c_str());
        resp["uri"] = "scripts/" + name;
        return resp.dump();
    }

    if (method == "delete_asset") {
        if (!ctx.proj || ctx.proj->project.rootDir.empty()) { resp["ok"] = false; return resp.dump(); }
        std::string uri = params.get("uri") ? params.get("uri")->asStr("") : "";
        if (uri.empty() || uri.rfind("engine://", 0) == 0 || uri.find("..") != std::string::npos) {
            resp["ok"] = false; resp["error"] = "Cannot delete engine asset"; return resp.dump();
        }
        std::filesystem::path p = std::filesystem::path(ctx.proj->project.rootDir) / uri;
        std::error_code ec;
        bool removed = std::filesystem::remove(p, ec);
        if (removed) VERO_LOG_INFO("STUDIO", "Deleted asset: %s", uri.c_str());
        resp["ok"] = removed;
        return resp.dump();
    }

    if (method == "get_project_settings") {
        Json s = Json::object();
        s["projectName"] = ctx.proj ? ctx.proj->project.name : std::string("VERO Project");
        s["defaultScene"] = ctx.proj ? ctx.proj->activeScenePath : std::string("scenes/main.vscene");
        s["bounces"] = double(ctx.renderer ? ctx.renderer->ptBounces : 2);
        s["spp"] = double(ctx.renderer ? ctx.renderer->ptSpp : 1);
        s["dlssMode"] = double(ctx.renderer ? int(ctx.renderer->sl.dlssMode) : 2);
        s["reconstructMode"] = double(ctx.renderer ? int(ctx.renderer->reconstructMode) : 0);
        if (ctx.scene) {
            std::lock_guard<std::mutex> lk(ctx.scene->mtx);
            s["exposure"] = double(ctx.scene->env.exposure);
            s["hdriExposure"] = double(ctx.scene->env.hdriExposure);
            s["autoExposure"] = ctx.scene->env.autoExposure;
            s["tonemapper"] = double(ctx.scene->env.tonemapper);
            s["sunIntensity"] = double(ctx.scene->env.sunIntensity);
            s["fovDeg"] = double(ctx.scene->camera.fovDeg);
            s["debugMode"] = double(ctx.scene->env.debugMode);
        }
        s["flySpeed"] = double(ctx.flySpeed ? *ctx.flySpeed : 7.0f);
        s["snapEnabled"] = ctx.snapEnabled ? *ctx.snapEnabled : false;
        s["snapPos"] = double(ctx.snapPos ? *ctx.snapPos : 0.5f);
        s["snapAngle"] = double(ctx.snapAngle ? *ctx.snapAngle : 15.0f);
        s["gizmoLocal"] = ctx.gizmoLocal ? *ctx.gizmoLocal : false;
        resp["settings"] = s;
        return resp.dump();
    }

    if (method == "update_project_settings") {
        if (ctx.renderer) {
            if (auto* b = params.get("bounces")) ctx.renderer->ptBounces = std::clamp(int(b->asNum(2)), 1, 8);
            if (auto* sp = params.get("spp")) ctx.renderer->ptSpp = std::clamp(int(sp->asNum(1)), 1, 16);
            if (auto* dm = params.get("dlssMode")) ctx.renderer->setDlssMode(static_cast<aether::DlssMode>(std::clamp(int(dm->asNum(2)), 0, 4)));
        }
        if (ctx.scene) {
            std::lock_guard<std::mutex> lk(ctx.scene->mtx);
            if (auto* ex = params.get("exposure")) ctx.scene->env.exposure = std::clamp(float(ex->asNum(0.9)), 0.1f, 5.0f);
            if (auto* hx = params.get("hdriExposure")) ctx.scene->env.hdriExposure = std::clamp(float(hx->asNum(0.9)), 0.1f, 5.0f);
            if (auto* ae = params.get("autoExposure")) ctx.scene->env.autoExposure = ae->asBool(false);
            if (auto* tm = params.get("tonemapper")) ctx.scene->env.tonemapper = std::clamp(int(tm->asNum(0)), 0, 3);
            if (auto* si = params.get("sunIntensity")) ctx.scene->env.sunIntensity = std::clamp(float(si->asNum(2.5)), 0.0f, 15.0f);
            if (auto* fv = params.get("fovDeg")) ctx.scene->camera.fovDeg = std::clamp(float(fv->asNum(74.0)), 40.0f, 120.0f);
            ctx.scene->dirty = true;
            ctx.scene->resetHistory = true;
        }
        if (ctx.flySpeed && params.get("flySpeed")) *ctx.flySpeed = std::clamp(float(params.get("flySpeed")->asNum(7.0)), 1.0f, 30.0f);
        if (ctx.onSetSnap && (params.get("snapEnabled") || params.get("snapPos") || params.get("snapAngle") || params.get("gizmoLocal"))) {
            bool en = params.get("snapEnabled") ? params.get("snapEnabled")->asBool(ctx.snapEnabled ? *ctx.snapEnabled : false) : (ctx.snapEnabled ? *ctx.snapEnabled : false);
            float ps = params.get("snapPos") ? float(params.get("snapPos")->asNum(ctx.snapPos ? *ctx.snapPos : 0.5f)) : (ctx.snapPos ? *ctx.snapPos : 0.5f);
            float as = params.get("snapAngle") ? float(params.get("snapAngle")->asNum(ctx.snapAngle ? *ctx.snapAngle : 15.0f)) : (ctx.snapAngle ? *ctx.snapAngle : 15.0f);
            bool loc = params.get("gizmoLocal") ? params.get("gizmoLocal")->asBool(ctx.gizmoLocal ? *ctx.gizmoLocal : false) : (ctx.gizmoLocal ? *ctx.gizmoLocal : false);
            ctx.onSetSnap(en, ps, as, loc);
        }
        VERO_LOG_INFO("STUDIO", "Updated Project Settings (bounces=%d, spp=%d)", ctx.renderer ? ctx.renderer->ptBounces : 2, ctx.renderer ? ctx.renderer->ptSpp : 1);
        return resp.dump();
    }

    if (method == "save_scene") { if (ctx.onSave) ctx.onSave(); return resp.dump(); }
    if (method == "undo")       { if (ctx.onUndo) ctx.onUndo(); return resp.dump(); }
    if (method == "redo")       { if (ctx.onRedo) ctx.onRedo(); return resp.dump(); }
    if (method == "play")       { if (ctx.onPlay) ctx.onPlay(); return resp.dump(); }
    if (method == "pause")      { if (ctx.onPause) ctx.onPause(); return resp.dump(); }
    if (method == "step")       { if (ctx.onStep) ctx.onStep(); return resp.dump(); }
    if (method == "stop")       { if (ctx.onStop) ctx.onStop(); return resp.dump(); }

    resp["ok"] = false;
    resp["error"] = "Unknown method: " + method;
    return resp.dump();
}

} // namespace vero
#endif
