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
    std::function<void()> onPause;
    std::function<void()> onStep;
    std::function<void()> onStop;
    std::function<void()> onSave;
    std::function<void()> onUndo;
    std::function<void()> onRedo;
    std::function<void(const std::string&)> onOpenScene;
    std::function<void(const std::string&)> onBeginMaterialDrag;
    std::function<void(int)> onSetGizmoOp; // 0=Translate, 1=Rotate, 2=Scale
    int* gizmoOp = nullptr;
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

        // 1. Engine .vmat materials (with real PBR properties + preview texture URL)
        auto matDir = engAssets / "dev_materials";
        if (std::filesystem::exists(matDir, ec)) {
            for (const auto& it : std::filesystem::directory_iterator(matDir, ec)) {
                if (!it.is_regular_file() || it.path().extension() != ".vmat") continue;
                Json item = Json::object();
                std::string fname = it.path().filename().string();
                item["type"] = "vmat";
                item["name"] = it.path().stem().string();
                item["uri"] = "engine://dev_materials/" + fname;
                item["role"] = "Material";
                item["albedo"] = studioVec3Json({0.72f, 0.72f, 0.72f});
                item["roughness"] = 0.45;
                item["metallic"] = 0.0;
                item["emissive"] = studioVec3Json({0.0f, 0.0f, 0.0f});
                item["emissiveStrength"] = 0.0;

                Json mj;
                std::string merr;
                if (aether::parseJson(studioReadTextFile(it.path()), mj, merr)) {
                    if (auto* nm = mj.get("name")) item["name"] = nm->asStr(item["name"].asStr());
                    if (auto* rl = mj.get("role")) item["role"] = rl->asStr("Material");
                    if (auto* al = mj.get("albedo")) item["albedo"] = *al;
                    if (auto* rg = mj.get("roughness")) item["roughness"] = rg->asNum(0.45);
                    if (auto* mt = mj.get("metallic")) item["metallic"] = mt->asNum(0.0);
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
            }
        }
        return resp.dump();
    }

    if (method == "create_entity") {
        if (!ctx.ecs || !ctx.proj) { resp["ok"] = false; return resp.dump(); }
        std::string kind = params.get("kind") ? params.get("kind")->asStr("box") : "box";
        if (ctx.undoStack) ctx.undoStack->pushUndo("Create " + kind, ctx.proj->serializeVSceneString(*ctx.ecs));
        auto& ne = ctx.ecs->createEntity(kind == "light" ? "PointLight" : (kind == "empty" ? "Empty" : "New_" + kind));
        if (ctx.scene) {
            aether::Vec3 r, u, f;
            ctx.scene->camera.getBasis(r, u, f);
            ne.transform.position = ctx.scene->camera.position + f * 4.0f;
        }
        if (kind == "light") {
            ne.light.enabled = true;
            ne.light.lightType = "point";
            ne.light.color = {1.0f, 0.95f, 0.85f};
            ne.light.intensity = 10.0f;
        } else if (kind != "empty") {
            ne.meshRenderer.enabled = true;
            ne.meshRenderer.primitive = kind;
            ne.material.enabled = true;
            ne.material.materialPath = "engine://dev_materials/vero_grid_orange.vmat";
            ne.material.albedo = {1.0f, 1.0f, 1.0f};
            ne.material.roughness = 0.35f;
            ne.material.worldUV = true;
            ne.collider.enabled = true;
            ne.collider.shape = (kind == "sphere") ? "sphere" : "box";
            ne.collider.halfExtents = {0.5f, 0.5f, 0.5f};
        }
        if (ctx.selectedEntityId) *ctx.selectedEntityId = ne.id;
        ctx.ecs->dirty = true;
        ctx.ecs->dirtyFlags.setAll();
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
        ent->material.enabled = true;
        ent->material.materialPath = path;
        if (ctx.proj && !path.empty()) {
            std::string absPath = ctx.proj->resolveProjectPath(path);
            Json mj;
            std::string merr;
            if (aether::parseJson(studioReadTextFile(absPath), mj, merr)) {
                if (auto* al = mj.get("albedo")) ent->material.albedo = studioParseVec3(al, ent->material.albedo);
                if (auto* rg = mj.get("roughness")) ent->material.roughness = float(rg->asNum(ent->material.roughness));
                if (auto* mt = mj.get("metallic")) ent->material.metallic = float(mt->asNum(ent->material.metallic));
                if (auto* em = mj.get("emissive")) ent->material.emissive = studioParseVec3(em, ent->material.emissive);
                if (auto* es = mj.get("emissiveStrength")) ent->material.emissiveStrength = float(es->asNum(ent->material.emissiveStrength));
                if (auto* wv = mj.get("worldUV")) ent->material.worldUV = wv->asBool(ent->material.worldUV);
            }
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
            std::lock_guard<std::mutex> lk(ctx.scene->mtx);
            ctx.scene->env.debugMode = params.get("mode") ? int(params.get("mode")->asNum(0)) : 0;
        }
        return resp.dump();
    }

    if (method == "set_dlss") {
        if (ctx.renderer) {
            int m = params.get("mode") ? int(params.get("mode")->asNum(0)) : 0;
            ctx.renderer->setDlssMode(static_cast<aether::DlssMode>(std::clamp(m, 0, 4)));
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

    if (method == "set_gizmo_op") {
        int op = params.get("op") ? int(params.get("op")->asNum(0)) : 0;
        if (ctx.onSetGizmoOp) ctx.onSetGizmoOp(op);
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
