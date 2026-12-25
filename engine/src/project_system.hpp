#pragma once
#include <cctype>
#include "ecs.hpp"
#include "json_lite.hpp"
#include "scene.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace vero {

struct ProjectManifest {
    std::string name = "VERO Project";
    std::string description;
    std::string icon = "icon.png";
    std::string engineVersion = "0.6.0";
    std::string mainScene = "scenes/main.vscene";
    std::string gameMode = "FirstPerson";
    std::string customGameModeScript;
    std::string rootDir;
    std::string manifestPath;

    // Default render settings
    int ptSpp = 1;
    int ptBounces = 2;
    std::string reconstructMode = "DLSS_RR";
    std::string dlssMode = "Quality";
    bool fogEnabled = false;
    aether::Json inputActions;
};

struct VMatAsset {
    std::string name;
    std::string albedoTex;
    std::string normalTex;
    std::string roughnessTex;
    Vec3 albedo{0.8f, 0.8f, 0.8f};
    float roughness = 0.45f;
    float metallic = 0.0f;
    float ior = 1.45f;
    Vec3 emissive{0.0f, 0.0f, 0.0f};
    float emissiveStrength = 0.0f;
    bool doubleSided = false;
    bool alphaTest = false;
    float alphaCutoff = 0.5f;
    int detailType = 0;
    float transmission = 0.0f;
    bool worldUV = false;
    float uvScaleX = 1.0f;
    float uvScaleY = 1.0f;
    // CPU-only acoustic & physics surface metadata (NEVER packed into 80B GpuMaterial)
    float acousticAbsorption[3] = {0.10f, 0.20f, 0.40f};
    float acousticTransmission = 0.05f;
    std::string surfaceType = "concrete";
};

class ProjectSystem {
public:
    ProjectManifest project;
    std::string engineRootDir = ".";
    std::string activeScenePath;
    std::string activeSceneName;
    std::string activeGameModeStr;
    std::string activeEnvPath;
    std::string activeScatterPath;
    std::string activeBaseScenePath;

    static std::string normalizePrimitiveName(const std::string& raw) {
        std::string low;
        low.reserve(raw.size());
        for (unsigned char c : raw) low.push_back(char(std::tolower(c)));
        if (low.empty() || low == "cube" || low == "box") return "box";
        if (low == "sphere" || low == "cylinder" || low == "mesh" ||
            low == "plane" || low == "cone" || low == "torus" ||
            low == "ramp" || low == "stairs" || low == "arch" ||
            low == "pipe" || low == "corner") return low;
        return "box";
    }

    static aether::GameMode parseGameModeStr(const std::string& s) {
        std::string low;
        for (unsigned char c : s) low.push_back(char(std::tolower(c)));
        if (low == "freecam" || low == "free_cam") return aether::GameMode::FreeCam;
        if (low == "vehicle") return aether::GameMode::Vehicle;
        if (low == "custom") return aether::GameMode::Custom;
        return aether::GameMode::FirstPerson;
    }

    // Unified prefab instantiator (BUG-006): expands multi-entity .vprefab arrays with remapped UIDs & parent links
    Entity* instantiatePrefab(const std::string& prefabUri, ECSWorld& ecs,
                              const std::string& rootUid, const std::string& rootName,
                              const aether::JsonValue* overrides = nullptr) const {
        aether::JsonValue pfJson;
        std::string pfErr;
        std::string resolved = resolveProjectPath(prefabUri);
        if (!readJsonFile(resolved, pfJson, pfErr)) {
            Entity& fallback = ecs.createEntity(rootName.empty() ? "Prefab" : rootName, rootUid);
            fallback.prefabPath = prefabUri;
            if (overrides) ECSWorld::applyJsonToEntity(fallback, *overrides);
            return &fallback;
        }
        if (auto* pfEnts = pfJson.get("entities"); pfEnts && pfEnts->isArr() && !pfEnts->aval.empty()) {
            Entity& rootEnt = ecs.createEntity(rootName.empty() ? "PrefabRoot" : rootName, rootUid);
            rootEnt.prefabPath = prefabUri;
            if (overrides) ECSWorld::applyJsonToEntity(rootEnt, *overrides);
            std::string rootUidFinal = rootEnt.uid;
            std::unordered_map<std::string, std::string> uidMap;
            std::vector<std::pair<uint32_t, std::string>> pendingParents;
            for (size_t i = 0; i < pfEnts->aval.size(); ++i) {
                const auto& pe = pfEnts->aval[i];
                std::string origId = pe.get("id") ? pe.get("id")->asStr("") : ("child_" + std::to_string(i));
                std::string childName = pe.get("name") ? pe.get("name")->asStr(origId) : origId;
                std::string newUid = rootUidFinal + "_" + origId;
                uidMap[origId] = newUid;
                Entity& child = ecs.createEntity(childName, newUid);
                ECSWorld::applyJsonToEntity(child, pe);
                if (child.material.enabled && !child.material.materialPath.empty()) {
                    applyVMatToMaterial(child.material.materialPath, child.material);
                }
                std::string origParent = pe.get("parent") ? pe.get("parent")->asStr("") : "";
                pendingParents.push_back({child.id, origParent});
            }
            for (const auto& [cid, origParent] : pendingParents) {
                if (auto* ch = ecs.findById(cid)) {
                    if (!origParent.empty() && uidMap.count(origParent)) {
                        ch->parentUid = uidMap[origParent];
                    } else {
                        ch->parentUid = rootUidFinal;
                    }
                }
            }
            ecs.updateHierarchyTransforms();
            return ecs.findByUid(rootUidFinal);
        }
        Entity& single = ecs.createEntity(rootName.empty() ? "Prefab" : rootName, rootUid);
        ECSWorld::applyJsonToEntity(single, pfJson);
        if (single.material.enabled && !single.material.materialPath.empty()) {
            applyVMatToMaterial(single.material.materialPath, single.material);
        }
        single.prefabPath = prefabUri;
        if (overrides) ECSWorld::applyJsonToEntity(single, *overrides);
        ecs.updateHierarchyTransforms();
        return &single;
    }
    mutable std::unordered_map<std::string, bool> ecsOwnedObjects;
    mutable std::unordered_map<std::string, bool> ecsOwnedLights;

    std::string resolveProjectPath(const std::string& relOrAbs) const {
        if (relOrAbs.empty()) return "";
        if (relOrAbs.rfind("engine://", 0) == 0) {
            std::string sub = relOrAbs.substr(9);
            std::vector<std::filesystem::path> bases = {
                std::filesystem::path(engineRootDir) / "assets" / sub,
                std::filesystem::path(engineRootDir) / "engine" / "assets" / sub,
                std::filesystem::path(engineRootDir) / sub,
                std::filesystem::path("assets") / sub,
                std::filesystem::path("engine/assets") / sub
            };
            for (const auto& c : bases) {
                if (std::filesystem::exists(c)) return c.string();
            }
            return bases[0].string();
        }
        std::filesystem::path p(relOrAbs);
        if (p.is_absolute()) return p.string();
        if (!project.rootDir.empty()) {
            auto candidate = std::filesystem::path(project.rootDir) / p;
            if (std::filesystem::exists(candidate)) return candidate.string();
            auto engCand = std::filesystem::path(engineRootDir) / p;
            if (std::filesystem::exists(engCand)) return engCand.string();
            return candidate.string();
        }
        return relOrAbs;
    }

    std::string resolveEnginePath(const std::string& relOrAbs) const {
        if (relOrAbs.empty()) return "";
        std::filesystem::path p(relOrAbs);
        if (p.is_absolute()) return p.string();
        return (std::filesystem::path(engineRootDir) / p).string();
    }

    static bool readJsonFile(const std::string& path, aether::JsonValue& out, std::string& err) {
        std::ifstream f(path);
        if (!f) { err = "Cannot open file: " + path; return false; }
        std::stringstream ss; ss << f.rdbuf();
        return aether::parseJson(ss.str(), out, err);
    }

    bool loadProject(const std::string& veroFilePath, std::string& err) {
        aether::JsonValue root;
        if (!readJsonFile(veroFilePath, root, err)) return false;
        std::filesystem::path fp = std::filesystem::absolute(veroFilePath);
        project.manifestPath = fp.string();
        project.rootDir = fp.parent_path().string();
        if (auto* v = root.get("name")) project.name = v->asStr(project.name);
        if (auto* v = root.get("description")) project.description = v->asStr("");
        if (auto* v = root.get("icon")) project.icon = v->asStr("icon.png");
        if (auto* v = root.get("engine_version")) project.engineVersion = v->asStr("0.6.0");
        if (auto* inp = root.get("input")) project.inputActions = *inp;
        if (auto* v = root.get("main_scene")) project.mainScene = v->asStr("scenes/main.vscene");
        if (auto* v = root.get("game_mode")) project.gameMode = v->asStr("FirstPerson");
        if (auto* v = root.get("gameMode")) project.gameMode = v->asStr(project.gameMode);
        if (auto* v = root.get("custom_game_mode_script")) project.customGameModeScript = v->asStr("");
        if (auto* r = root.get("render")) {
            if (auto* v = r->get("spp")) project.ptSpp = v->asInt(1);
            if (auto* v = r->get("bounces")) project.ptBounces = v->asInt(2);
            if (auto* v = r->get("reconstruct")) project.reconstructMode = v->asStr("DLSS_RR");
            if (auto* v = r->get("dlss_mode")) project.dlssMode = v->asStr("Quality");
            if (auto* v = r->get("fog")) project.fogEnabled = v->asBool(false);
        }
        std::cout << "[VERO Project] Loaded '" << project.name << "' (v" << project.engineVersion
                  << ") from " << project.rootDir << "\n";
        return true;
    }

    bool loadVMat(const std::string& relPath, VMatAsset& out, std::string& err) const {
        aether::JsonValue j;
        if (!readJsonFile(resolveProjectPath(relPath), j, err)) return false;
        out.name = j.get("name") ? j.get("name")->asStr(relPath) : relPath;
        if (auto* v = j.get("albedoTexture")) out.albedoTex = resolveProjectPath(v->asStr(""));
        if (auto* v = j.get("normalTexture")) out.normalTex = resolveProjectPath(v->asStr(""));
        if (auto* v = j.get("roughnessTexture")) out.roughnessTex = resolveProjectPath(v->asStr(""));
        out.albedo = ECSWorld::parseVec3(j.get("albedo"), out.albedo);
        if (auto* v = j.get("roughness")) out.roughness = float(v->asNum(0.45));
        if (auto* v = j.get("metallic")) out.metallic = float(v->asNum(0.0));
        if (auto* v = j.get("ior")) out.ior = float(v->asNum(1.45));
        out.emissive = ECSWorld::parseVec3(j.get("emissive"), out.emissive);
        if (auto* v = j.get("emissiveStrength")) out.emissiveStrength = float(v->asNum(0.0));
        if (auto* v = j.get("doubleSided")) out.doubleSided = v->asBool(false);
        if (auto* v = j.get("alphaTest")) out.alphaTest = v->asBool(false);
        if (auto* v = j.get("alphaCutoff")) out.alphaCutoff = float(v->asNum(0.5));
        if (auto* v = j.get("detailType")) out.detailType = v->asInt(0);
        if (auto* v = j.get("transmission")) out.transmission = float(v->asNum(0.0));
        if (auto* v = j.get("worldUV")) out.worldUV = v->asBool(false);
        if (auto* v = j.get("uvScale")) {
            if (v->isArr() && v->aval.size() >= 2) {
                out.uvScaleX = float(v->aval[0].asNum(1.0));
                out.uvScaleY = float(v->aval[1].asNum(1.0));
            }
        }
        return true;
    }

    bool applyVMatToMaterial(const std::string& uri, MaterialComponent& m) const {
        VMatAsset vmat{};
        std::string err;
        if (!loadVMat(uri, vmat, err)) return false;
        m.enabled = true;
        m.materialPath = uri;
        m.materialName = vmat.name;
        m.albedo = vmat.albedo;
        m.roughness = vmat.roughness;
        m.metallic = vmat.metallic;
        m.ior = vmat.ior;
        m.transmission = vmat.transmission;
        m.emissive = vmat.emissive;
        m.emissiveStrength = vmat.emissiveStrength;
        m.doubleSided = vmat.doubleSided;
        m.alphaTest = vmat.alphaTest;
        m.alphaCutoff = vmat.alphaTest ? vmat.alphaCutoff : 0.0f;
        m.worldUV = vmat.worldUV;
        m.uvScaleX = vmat.uvScaleX;
        m.uvScaleY = vmat.uvScaleY;
        m.albedoTex = vmat.albedoTex;
        m.normalTex = vmat.normalTex;
        m.roughnessTex = vmat.roughnessTex;
        return true;
    }

    struct ProjectAddonInfo {
        std::string id;
        std::string name;
        std::string version;
        std::string description;
        std::string category;
        std::string entryScript;
        bool builtIn = false;
        bool enabled = true;
        bool embedded = false;
    };

    std::vector<ProjectAddonInfo> listProjectAddons() const {
        std::vector<ProjectAddonInfo> list = {
            {"vehicle_arcade",  "Arcade Vehicle Physics", "0.6.2", "Suspension, wheel raycasts, drift & engine torque solver for drivable vehicles", "Physics", "addons/vehicle_arcade/vehicle.js", true, false, false},
            {"fluid_sim",       "Fluid & Water Simulation", "0.6.2", "Shallow-water heightfield, buoyancy & path-traced ripples/caustics", "Simulation", "addons/fluid_sim/water.js", true, true, false},
            {"physics_grabber", "Physics Grabber (HL2)",  "0.6.2", "Spring-damped carry, rotate & throw for Jolt dynamic bodies [E / LMB]", "Gameplay", "addons/physics_grabber/grabber.js", true, true, false},
            {"weather",         "Dynamic Weather & Rain", "0.6.2", "Volumetric rain, wind gusts, wetness & dynamic cloud cover", "Environment", "addons/weather/weather.js", true, true, false},
            {"steam_audio",     "Spatial 3D Audio",       "0.6.2", "HRTF binaural audio occlusion & material-based reverb", "Audio", "addons/steam_audio/audio.js", true, true, false},
            {"csg",             "CSG Level Modeler",      "0.6.2", "Boolean Union/Subtract/Intersect brushes & static mesh baking", "Editor", "addons/csg/csg.js", true, true, false},
        };
        if (project.rootDir.empty()) return list;
        std::error_code ec;
        auto addonsDir = std::filesystem::path(project.rootDir) / "addons";
        auto manifestPath = addonsDir / "manifest.json";

        // Load saved enable/embed states from <project>/addons/manifest.json
        std::unordered_map<std::string, std::pair<bool, bool>> stateMap;
        aether::JsonValue mj;
        std::string merr;
        if (std::filesystem::exists(manifestPath, ec) && readJsonFile(manifestPath.string(), mj, merr)) {
            if (auto* arr = mj.get("addons"); arr && arr->isArr()) {
                for (const auto& a : arr->aval) {
                    std::string aid = a.get("id") ? a.get("id")->asStr("") : "";
                    if (!aid.empty()) {
                        stateMap[aid] = {
                            a.get("enabled") ? a.get("enabled")->asBool(true) : true,
                            a.get("embedded") ? a.get("embedded")->asBool(false) : false
                        };
                    }
                }
            }
        }
        for (auto& item : list) {
            if (auto it = stateMap.find(item.id); it != stateMap.end()) {
                item.enabled = it->second.first;
                item.embedded = it->second.second;
            }
            if (std::filesystem::exists(addonsDir / item.id / "addon.json", ec)) {
                item.embedded = true;
            }
        }
        // Discover custom project-embedded addons under <project>/addons/*/addon.json
        if (std::filesystem::exists(addonsDir, ec)) {
            for (const auto& dirIt : std::filesystem::directory_iterator(addonsDir, ec)) {
                if (!dirIt.is_directory()) continue;
                auto ajPath = dirIt.path() / "addon.json";
                if (!std::filesystem::exists(ajPath, ec)) continue;
                aether::JsonValue aj;
                std::string aerr;
                if (!readJsonFile(ajPath.string(), aj, aerr)) continue;
                std::string aid = aj.get("id") ? aj.get("id")->asStr(dirIt.path().filename().string()) : dirIt.path().filename().string();
                bool exists = false;
                for (auto& existing : list) {
                    if (existing.id == aid) { existing.embedded = true; exists = true; break; }
                }
                if (!exists) {
                    ProjectAddonInfo custom{};
                    custom.id = aid;
                    custom.name = aj.get("name") ? aj.get("name")->asStr(aid) : aid;
                    custom.version = aj.get("version") ? aj.get("version")->asStr("1.0.0") : "1.0.0";
                    custom.description = aj.get("description") ? aj.get("description")->asStr("Custom embedded project addon") : "Custom embedded project addon";
                    custom.category = aj.get("category") ? aj.get("category")->asStr("Custom") : "Custom";
                    custom.entryScript = aj.get("entryScript") ? aj.get("entryScript")->asStr("") : "";
                    custom.builtIn = false;
                    custom.embedded = true;
                    custom.enabled = stateMap.count(aid) ? stateMap[aid].first : (aj.get("enabled") ? aj.get("enabled")->asBool(true) : true);
                    list.push_back(custom);
                }
            }
        }
        return list;
    }

    bool saveAddonsManifest(const std::vector<ProjectAddonInfo>& list) const {
        if (project.rootDir.empty()) return false;
        std::error_code ec;
        auto addonsDir = std::filesystem::path(project.rootDir) / "addons";
        std::filesystem::create_directories(addonsDir, ec);
        std::ofstream ofs(addonsDir / "manifest.json", std::ios::binary);
        if (!ofs) return false;
        ofs << "{\n  \"format\": \"vero.addons.manifest\",\n  \"version\": \"0.6.2\",\n  \"addons\": [\n";
        for (size_t i = 0; i < list.size(); ++i) {
            const auto& a = list[i];
            ofs << "    {\"id\": \"" << a.id << "\", \"enabled\": " << (a.enabled ? "true" : "false")
                << ", \"embedded\": " << (a.embedded ? "true" : "false") << "}"
                << (i + 1 < list.size() ? "," : "") << "\n";
        }
        ofs << "  ]\n}\n";
        return true;
    }

    bool embedOrCreateAddon(const std::string& id, const std::string& name, const std::string& desc,
                            const std::string& category) const {
        if (project.rootDir.empty() || id.empty()) return false;
        std::error_code ec;
        auto dir = std::filesystem::path(project.rootDir) / "addons" / id;
        std::filesystem::create_directories(dir, ec);
        std::string entryRel = "addons/" + id + "/index.js";
        auto ajPath = dir / "addon.json";
        {
            std::ofstream ofs(ajPath, std::ios::binary);
            if (!ofs) return false;
            ofs << "{\n"
                << "  \"format\": \"vero.addon\",\n"
                << "  \"id\": \"" << id << "\",\n"
                << "  \"name\": \"" << (name.empty() ? id : name) << "\",\n"
                << "  \"version\": \"1.0.0\",\n"
                << "  \"category\": \"" << (category.empty() ? "Custom" : category) << "\",\n"
                << "  \"description\": \"" << desc << "\",\n"
                << "  \"entryScript\": \"" << entryRel << "\",\n"
                << "  \"portable\": true,\n"
                << "  \"enabled\": true\n"
                << "}\n";
        }
        auto jsPath = dir / "index.js";
        if (!std::filesystem::exists(jsPath, ec)) {
            std::ofstream jfs(jsPath, std::ios::binary);
            jfs << "// VERO Portable Project Addon: " << (name.empty() ? id : name) << "\n"
                << "// Self-contained inside <project>/addons/" << id << "/ for zero-config project migration.\n"
                << "function onAddonInit() {\n"
                << "  VERO.log('[Addon:" << id << "] Initialized inside project');\n"
                << "}\n"
                << "function onAddonUpdate(dt) {\n"
                << "  // Add custom physics, vehicle, AI or gameplay logic here\n"
                << "}\n";
        }
        auto list = listProjectAddons();
        for (auto& a : list) {
            if (a.id == id) { a.enabled = true; a.embedded = true; }
        }
        return saveAddonsManifest(list);
    }

    bool loadVEnv(const std::string& relPath, aether::Scene& scene, std::string& err) const {
        aether::JsonValue j;
        if (!readJsonFile(resolveProjectPath(relPath), j, err)) return false;
        if (auto* v = j.get("hdri")) {
            std::string hp = v->asStr("");
            if (!hp.empty()) {
                std::string p1 = resolveProjectPath(hp);
                scene.env.hdriPath = std::filesystem::exists(p1) ? p1 : resolveEnginePath(hp);
            }
        }
        scene.env.sunDir = aether::normalize(ECSWorld::parseVec3(j.get("sunDir"), scene.env.sunDir));
        if (auto* v = j.get("sunIntensity")) {
            scene.env.sunIntensity = float(v->asNum(scene.env.sunIntensity));
            scene.env.sky.sunIntensity = scene.env.sunIntensity;
        }
        if (auto* v = j.get("skyMode")) scene.env.sky.skyMode = v->asStr("procedural");
        if (auto* v = j.get("sunElevation")) scene.env.sky.sunElevationDeg = float(v->asNum(38.0));
        if (auto* v = j.get("sunAzimuth")) scene.env.sky.sunAzimuthDeg = float(v->asNum(135.0));
        if (auto* v = j.get("turbidity")) scene.env.sky.turbidity = float(v->asNum(2.6));
        if (auto* v = j.get("groundAlbedo")) scene.env.sky.groundAlbedo = ECSWorld::parseVec3(v, scene.env.sky.groundAlbedo);
        if (auto* v = j.get("sunColor")) {
            scene.env.sunColor = ECSWorld::parseVec3(v, scene.env.sunColor);
            scene.env.sky.sunColor = scene.env.sunColor;
        }
        if (auto* v = j.get("sunDirection")) {
            scene.env.sunDir = aether::normalize(ECSWorld::parseVec3(v, scene.env.sunDir));
        } else if (scene.env.sky.skyMode == "procedural") {
            scene.env.sunDir = scene.env.sky.computeSunDirection();
        }
        scene.env.sunColor = ECSWorld::parseVec3(j.get("sunColor"), scene.env.sunColor);
        if (auto* v = j.get("fogDensity")) scene.env.fogDensity = float(v->asNum(scene.env.fogDensity));
        if (auto* v = j.get("exposure")) scene.env.exposure = float(v->asNum(scene.env.exposure));
        if (auto* v = j.get("giStrength")) scene.env.giStrength = float(v->asNum(scene.env.giStrength));
        if (auto* v = j.get("reflectionStrength")) scene.env.reflStrength = float(v->asNum(scene.env.reflStrength));
        if (auto* v = j.get("skyRotation")) scene.env.hdriYaw = float(v->asNum(scene.env.hdriYaw));
        if (auto* v = j.get("skyIntensity")) scene.env.hdriExposure = float(v->asNum(scene.env.hdriExposure));
        if (auto* v = j.get("backgroundBlur")) scene.env.backgroundBlur = float(v->asNum(0.0));
        if (auto* v = j.get("sunAngularSize")) scene.env.sunAngularSize = float(v->asNum(0.54));
        if (auto* v = j.get("tonemapper")) scene.env.tonemapper = v->asInt(0);
        if (auto* v = j.get("autoExposure")) scene.env.autoExposure = v->asBool(true);
        if (auto* v = j.get("contrast")) scene.env.contrast = float(v->asNum(1.0));
        if (auto* v = j.get("saturation")) scene.env.saturation = float(v->asNum(1.0));
        if (auto* v = j.get("lutPath")) scene.env.lutPath = resolveProjectPath(v->asStr(""));
        if (auto* v = j.get("bloomThreshold")) scene.env.bloomThreshold = float(v->asNum(1.0));
        if (auto* v = j.get("bloomIntensity")) scene.env.bloomStrength = float(v->asNum(scene.env.bloomStrength));
        if (auto* v = j.get("bloomRadius")) scene.env.bloomRadius = float(v->asNum(0.65));
        if (auto* v = j.get("fogColor")) scene.env.fogColor = ECSWorld::parseVec3(v, scene.env.fogColor);
        if (auto* v = j.get("fogHeight")) scene.env.fogHeight = float(v->asNum(scene.env.fogHeight));
        if (auto* v = j.get("rainIntensity")) scene.env.rainIntensity = float(v->asNum(0.0));
        if (auto* v = j.get("wetness")) scene.env.wetness = float(v->asNum(0.0));
        if (auto* v = j.get("autoWetness")) scene.env.autoWetness = v->asBool(true);
        if (auto* v = j.get("windDirection")) scene.env.windDirection = ECSWorld::parseVec3(v, scene.env.windDirection);
        if (auto* v = j.get("windStrength")) scene.env.windStrength = float(v->asNum(1.5));
        if (auto* v = j.get("ptBounces")) scene.env.ptBounces = v->asInt(3);
        scene.hdriDirty = true;
        scene.environmentDirty = true;
        return true;
    }

    bool saveVEnv(const std::string& relPath, const aether::EnvironmentDef& env) const {
        std::string full = resolveProjectPath(relPath);
        std::filesystem::create_directories(std::filesystem::path(full).parent_path());
        std::ofstream f(full);
        if (!f.is_open()) return false;
        f << "{\n"
          << "  \"format\": \"vero-venv\",\n"
          << "  \"version\": \"0.6.1\",\n"
          << "  \"skyMode\": \"" << env.sky.skyMode << "\",\n"
          << "  \"hdri\": \"" << env.hdriPath << "\",\n"
          << "  \"skyRotation\": " << env.hdriYaw << ",\n"
          << "  \"skyIntensity\": " << env.hdriExposure << ",\n"
          << "  \"backgroundBlur\": " << env.backgroundBlur << ",\n"
          << "  \"sunElevation\": " << env.sky.sunElevationDeg << ",\n"
          << "  \"sunAzimuth\": " << env.sky.sunAzimuthDeg << ",\n"
          << "  \"sunIntensity\": " << env.sunIntensity << ",\n"
          << "  \"sunColor\": [" << env.sunColor.x << ", " << env.sunColor.y << ", " << env.sunColor.z << "],\n"
          << "  \"sunAngularSize\": " << env.sunAngularSize << ",\n"
          << "  \"turbidity\": " << env.sky.turbidity << ",\n"
          << "  \"tonemapper\": " << env.tonemapper << ",\n"
          << "  \"exposure\": " << env.exposure << ",\n"
          << "  \"autoExposure\": " << (env.autoExposure ? "true" : "false") << ",\n"
          << "  \"contrast\": " << env.contrast << ",\n"
          << "  \"saturation\": " << env.saturation << ",\n"
          << "  \"bloomThreshold\": " << env.bloomThreshold << ",\n"
          << "  \"bloomIntensity\": " << env.bloomStrength << ",\n"
          << "  \"bloomRadius\": " << env.bloomRadius << ",\n"
          << "  \"fogDensity\": " << env.fogDensity << ",\n"
          << "  \"fogColor\": [" << env.fogColor.x << ", " << env.fogColor.y << ", " << env.fogColor.z << "],\n"
          << "  \"fogHeight\": " << env.fogHeight << ",\n"
          << "  \"rainIntensity\": " << env.rainIntensity << ",\n"
          << "  \"wetness\": " << env.wetness << ",\n"
          << "  \"autoWetness\": " << (env.autoWetness ? "true" : "false") << ",\n"
          << "  \"windDirection\": [" << env.windDirection.x << ", " << env.windDirection.y << ", " << env.windDirection.z << "],\n"
          << "  \"windStrength\": " << env.windStrength << ",\n"
          << "  \"giStrength\": " << env.giStrength << ",\n"
          << "  \"ptBounces\": " << env.ptBounces << ",\n"
          << "  \"reflectionStrength\": " << env.reflStrength << "\n"
          << "}\n";
        return f.good();
    }

    // Applies the active WorldEnvironment entity in ECS to Scene::env
    void syncWorldEnvironmentToScene(const ECSWorld& ecs, aether::Scene& scene) const {
        for (const auto& e : ecs.entities) {
            if (!e.active || !e.worldEnv.enabled || !e.worldEnv.isActive) continue;
            const auto& w = e.worldEnv;
            scene.env.sky.skyMode = w.skyMode;
            if (!w.hdriPath.empty()) {
                std::string resolved = resolveProjectPath(w.hdriPath);
                if (scene.env.hdriPath != resolved) {
                    scene.env.hdriPath = resolved;
                    scene.hdriDirty = true;
                }
            }
            scene.env.hdriYaw = w.skyRotation;
            scene.env.hdriExposure = w.skyIntensity;
            scene.env.backgroundBlur = w.backgroundBlur;
            scene.env.sky.sunElevationDeg = w.sunElevation;
            scene.env.sky.sunAzimuthDeg = w.sunAzimuth;
            scene.env.sunIntensity = w.sunIntensity;
            scene.env.sky.sunIntensity = w.sunIntensity;
            scene.env.sunColor = w.sunColor;
            scene.env.sky.sunColor = w.sunColor;
            scene.env.sunDir = scene.env.sky.computeSunDirection();
            scene.env.sunAngularSize = w.sunAngularSize;
            scene.env.tonemapper = w.tonemapper;
            scene.env.exposure = w.ev100;
            scene.env.autoExposure = w.autoExposure;
            scene.env.contrast = w.contrast;
            scene.env.saturation = w.saturation;
            scene.env.lutPath = w.lutPath;
            scene.env.bloomThreshold = w.bloomThreshold;
            scene.env.bloomStrength = w.bloomIntensity;
            scene.env.bloomRadius = w.bloomRadius;
            scene.env.fogDensity = w.fogDensity;
            scene.env.fogColor = w.fogColor;
            scene.env.fogHeight = w.fogHeight;
            scene.env.rainIntensity = w.rainIntensity;
            scene.env.wetness = w.wetness;
            scene.env.autoWetness = w.autoWetness;
            scene.env.windDirection = w.windDirection;
            scene.env.windStrength = w.windStrength;
            scene.env.giStrength = w.giStrength;
            scene.env.ptBounces = w.ptBounces;
            scene.env.reflStrength = w.reflStrength;
            break;
        }
    }

    // Smoothly blends EnvironmentVolume triggers when camera/player enters them
    void updateEnvironmentVolumes(const ECSWorld& ecs, const aether::Vec3& camPos, aether::Scene& scene, float dt) const {
        const Entity* bestVol = nullptr;
        int bestPrio = -999999;
        for (const auto& e : ecs.entities) {
            if (!e.active || !e.envVolume.enabled || e.envVolume.venvPath.empty()) continue;
            aether::Vec3 d = camPos - e.transform.position;
            float bd = std::max(0.0f, e.envVolume.blendDistance);
            if (std::abs(d.x) <= e.envVolume.halfExtents.x + bd &&
                std::abs(d.y) <= e.envVolume.halfExtents.y + bd &&
                std::abs(d.z) <= e.envVolume.halfExtents.z + bd) {
                if (e.envVolume.priority >= bestPrio) {
                    bestPrio = e.envVolume.priority;
                    bestVol = &e;
                }
            }
        }
        if (bestVol) {
            aether::Scene tmp;
            tmp.env = scene.env;
            std::string err;
            if (loadVEnv(bestVol->envVolume.venvPath, tmp, err)) {
                scene.envBlender.blendTo(tmp.env, bestVol->envVolume.blendTime);
            }
        }
        scene.envBlender.step(scene.env, dt);
    }

    bool loadVScatter(const std::string& relPath, aether::Scene& scene, std::string& err) const {
        aether::JsonValue j;
        if (!readJsonFile(resolveProjectPath(relPath), j, err)) return false;
        const aether::JsonValue* arr = j.get("scatter");
        if (!arr || !arr->isArr()) arr = j.isArr() ? &j : nullptr;
        if (!arr) return true;
        for (const auto& item : arr->aval) {
            aether::ScatterBlockDef sb{};
            if (auto* v = item.get("id")) sb.id = v->asStr("scatter_block");
            if (auto* v = item.get("mesh")) sb.mesh = v->asStr("grass_cluster");
            if (auto* ar = item.get("area")) {
                sb.areaMin = ECSWorld::parseVec3(ar->get("min"), Vec3(-4, 0, -4));
                sb.areaMax = ECSWorld::parseVec3(ar->get("max"), Vec3(4, 0, 4));
            }
            if (auto* v = item.get("density")) sb.density = float(v->asNum(1.2));
            if (auto* sr = item.get("scaleRange")) {
                if (sr->isArr() && sr->aval.size() >= 2) {
                    sb.scaleMin = float(sr->aval[0].asNum(0.8));
                    sb.scaleMax = float(sr->aval[1].asNum(1.3));
                }
            }
            if (auto* v = item.get("seed")) sb.seed = uint32_t(v->asInt(1337));
            if (auto* v = item.get("maxDist")) sb.maxDist = float(v->asNum(22.0));
            scene.scatterBlocks.push_back(sb);
        }
        return true;
    }

    // Load .vscene into ECSWorld + synchronize visual primitives/materials/lights into aether::Scene
    bool loadVScene(const std::string& relOrAbsPath, ECSWorld& ecs, aether::Scene& scene, std::string& err) {
        std::string fullPath = resolveProjectPath(relOrAbsPath);
        aether::JsonValue root;
        if (!readJsonFile(fullPath, root, err)) return false;
        activeScenePath = fullPath;

        // Optional base geometry scene (e.g. demo hall + pool)
        activeBaseScenePath.clear();
        if (auto* base = root.get("baseScene")) {
            std::string bp = base->asStr("");
            activeBaseScenePath = bp;
            if (!bp.empty()) {
                std::string p1 = resolveProjectPath(bp);
                std::string p2 = resolveEnginePath(bp);
                std::string loadP = std::filesystem::exists(p1) ? p1 : p2;
                std::string bErr;
                if (std::filesystem::exists(loadP)) {
                    scene.loadFromFile(loadP, bErr);
                }
            }
        }
        activeEnvPath.clear();
        if (auto* envRef = root.get("env") ? root.get("env") : root.get("environment")) {
            activeEnvPath = envRef->asStr("");
            if (!activeEnvPath.empty()) {
                std::string eErr;
                loadVEnv(activeEnvPath, scene, eErr);
            }
        }
        if (auto* scRef = root.get("scatter")) {
            activeScatterPath = scRef->asStr("");
            if (!activeScatterPath.empty()) {
                std::string sErr;
                loadVScatter(activeScatterPath, scene, sErr);
            }
        }

        // BUG-009 + roundtrip: preserve scene name & gameMode (priority: scene -> project -> FirstPerson)
        activeSceneName = root.get("name") ? root.get("name")->asStr("") : "";
        activeGameModeStr = root.get("gameMode") ? root.get("gameMode")->asStr("")
                          : (root.get("game_mode") ? root.get("game_mode")->asStr("") : "");
        std::string effectiveMode = !activeGameModeStr.empty() ? activeGameModeStr
                                  : (!project.gameMode.empty() ? project.gameMode : "FirstPerson");
        scene.gameMode = parseGameModeStr(effectiveMode);

        ecs.clear();
        if (auto* ents = root.get("entities")) {
            if (ents->isArr()) {
                for (const auto& ej : ents->aval) {
                    std::string uid = ej.get("id") ? ej.get("id")->asStr("") : "";
                    std::string name = ej.get("name") ? ej.get("name")->asStr("Entity") : "Entity";
                    Entity* ePtr = nullptr;
                    if (auto* pf = ej.get("prefab"); pf && !pf->asStr("").empty()) {
                        ePtr = instantiatePrefab(pf->asStr(""), ecs, uid, name, &ej);
                    } else {
                        Entity& created = ecs.createEntity(name, uid);
                        ECSWorld::applyJsonToEntity(created, ej);
                        ePtr = &created;
                    }
                    if (!ePtr) continue;
                    Entity& e = *ePtr;

                    // 3. Resolve .vmat asset if specified
                    if (e.material.enabled && !e.material.materialPath.empty()) {
                        VMatAsset vmat{};
                        std::string mErr;
                        if (loadVMat(e.material.materialPath, vmat, mErr)) {
                            e.material.materialName = vmat.name;
                            e.material.albedo = vmat.albedo;
                            e.material.roughness = vmat.roughness;
                            e.material.metallic = vmat.metallic;
                            e.material.ior = vmat.ior;
                            e.material.emissive = vmat.emissive;
                            e.material.emissiveStrength = vmat.emissiveStrength;
                            e.material.doubleSided = vmat.doubleSided;
                            e.material.alphaTest = vmat.alphaTest;
                            e.material.alphaCutoff = vmat.alphaTest ? vmat.alphaCutoff : 0.0f;
                            e.material.transmission = vmat.transmission;
                            e.material.worldUV = vmat.worldUV;
                            e.material.uvScaleX = vmat.uvScaleX;
                            e.material.uvScaleY = vmat.uvScaleY;
                            e.material.albedoTex = vmat.albedoTex;
                            e.material.normalTex = vmat.normalTex;
                            e.material.roughnessTex = vmat.roughnessTex;
                        }
                    }
                }
            }
        }
        syncEcsToRenderScene(ecs, scene, true);
        std::cout << "[VERO Scene] Loaded " << fullPath << " (" << ecs.entities.size() << " ECS entities)\n";
        return true;
    }

    // Raycast against visible ECS MeshRenderer entities (OBB in entity local space)
    static uint32_t raycastEntity(const ECSWorld& ecs, const Vec3& rayOrig, const Vec3& rayDir) {
        uint32_t bestId = 0;
        float bestT = 1e9f;
        for (const auto& e : ecs.entities) {
            if (!e.active || !e.meshRenderer.enabled) continue;
            // Transform ray into entity local space via inverse worldRotation & worldPosition
            Vec3 rel = rayOrig - e.transform.worldPosition;
            auto qRot = [](const Quat& q, const Vec3& v) -> Vec3 {
                Vec3 u{q.x, q.y, q.z};
                Vec3 t = cross(u, v) * 2.0f;
                return v + t * q.w + cross(u, t);
            };
            Quat invQ{-e.transform.worldRotation.x, -e.transform.worldRotation.y,
                      -e.transform.worldRotation.z,  e.transform.worldRotation.w};
            Vec3 lo = qRot(invQ, rel);
            Vec3 ld = qRot(invQ, rayDir);
            Vec3 hs(std::max(0.05f, std::abs(e.transform.worldScale.x)),
                    std::max(0.05f, std::abs(e.transform.worldScale.y)),
                    std::max(0.05f, std::abs(e.transform.worldScale.z)));
            // Slab intersection with [-hs, +hs]
            float tmin = 0.05f, tmax = bestT;
            bool hit = true;
            const float oArr[3] = {lo.x, lo.y, lo.z};
            const float dArr[3] = {ld.x, ld.y, ld.z};
            const float hArr[3] = {hs.x, hs.y, hs.z};
            for (int ax = 0; ax < 3; ++ax) {
                if (std::abs(dArr[ax]) < 1e-6f) {
                    if (oArr[ax] < -hArr[ax] || oArr[ax] > hArr[ax]) { hit = false; break; }
                } else {
                    float invD = 1.0f / dArr[ax];
                    float t1 = (-hArr[ax] - oArr[ax]) * invD;
                    float t2 = ( hArr[ax] - oArr[ax]) * invD;
                    if (t1 > t2) std::swap(t1, t2);
                    tmin = std::max(tmin, t1);
                    tmax = std::min(tmax, t2);
                    if (tmin > tmax) { hit = false; break; }
                }
            }
            if (hit && tmin > 0.05f && tmin < bestT) {
                bestT = tmin;
                bestId = e.id;
            }
        }
        return bestId;
    }

    // Push ECS entities into aether::Scene for real-time Vulkan Path Tracing
    void syncEcsToRenderScene(ECSWorld& ecs, aether::Scene& scene, bool syncCamera = false) const {
        ecs.updateHierarchyTransforms();

        std::unordered_map<std::string, bool> activeMeshUids;
        std::unordered_map<std::string, bool> activeLightUids;
        constexpr float D2R = 3.14159265358979323846f / 180.0f;

        for (auto& e : ecs.entities) {
            if (!e.active) continue;
            if (syncCamera && e.camera.enabled && e.camera.isPrimary) {
                scene.camera.position = e.transform.worldPosition;
                scene.camera.fovDeg = e.camera.fovDeg;
            }
            if (e.meshRenderer.enabled) {
                activeMeshUids[e.uid] = true;
                ecsOwnedObjects[e.uid] = true;

                int matIdx = 0;
                if (e.material.enabled) {
                    std::string mName = e.material.materialName.empty() ? ("ecs_mat_" + e.uid) : e.material.materialName;
                    bool found = false;
                    for (size_t i = 0; i < scene.materials.size(); ++i) {
                        if (scene.materials[i].name == mName) { matIdx = int(i); found = true; break; }
                    }
                    auto applyMat = [&](aether::MaterialDef& md) {
                        auto diff3 = [](const Vec3& a, const Vec3& b) {
                            return std::abs(a.x - b.x) > 1e-4f || std::abs(a.y - b.y) > 1e-4f || std::abs(a.z - b.z) > 1e-4f;
                        };
                        if (diff3(md.albedo, e.material.albedo) ||
                            std::abs(md.roughness - e.material.roughness) > 1e-4f ||
                            std::abs(md.metallic - e.material.metallic) > 1e-4f ||
                            diff3(md.emissive, e.material.emissive) ||
                            std::abs(md.emissiveIntensity - e.material.emissiveStrength) > 1e-4f ||
                            std::abs(md.transmission - e.material.transmission) > 1e-4f ||
                            std::abs(md.ior - e.material.ior) > 1e-4f ||
                            md.worldUV != e.material.worldUV ||
                            std::abs(md.uvScaleX - e.material.uvScaleX) > 1e-4f ||
                            std::abs(md.uvScaleY - e.material.uvScaleY) > 1e-4f) {
                            scene.dirty = true;
                        }
                        md.albedo            = e.material.albedo;
                        md.roughness         = e.material.roughness;
                        md.metallic          = e.material.metallic;
                        md.ior               = e.material.ior;
                        md.transmission      = e.material.transmission;
                        md.emissive          = e.material.emissive;
                        md.emissiveIntensity = e.material.emissiveStrength;
                        md.alphaCutoff       = e.material.alphaTest ? (e.material.alphaCutoff > 0.0f ? e.material.alphaCutoff : 0.5f) : e.material.alphaCutoff;
                        md.worldUV           = e.material.worldUV;
                        md.uvScaleX          = e.material.uvScaleX;
                        md.uvScaleY          = e.material.uvScaleY;
                        if (md.albedoTex != e.material.albedoTex) {
                            md.albedoTex = e.material.albedoTex;
                            md.albedoTexIdx = -1;
                            scene.dirty = true;
                        }
                        if (md.normalTex != e.material.normalTex) {
                            md.normalTex = e.material.normalTex;
                            md.normalTexIdx = -1;
                            scene.dirty = true;
                        }
                        if (md.roughTex != e.material.roughnessTex) {
                            md.roughTex = e.material.roughnessTex;
                            md.roughTexIdx = -1;
                            scene.dirty = true;
                        }
                    };
                    if (!found) {
                        aether::MaterialDef md{};
                        md.name = mName;
                        applyMat(md);
                        matIdx = int(scene.materials.size());
                        scene.materials.push_back(md);
                        scene.dirty = true;
                    } else {
                        applyMat(scene.materials[matIdx]);
                    }
                }

                Vec3 worldEulerRad = e.transform.worldRotation.toEulerDeg() * D2R;
                aether::ObjectDef* existing = nullptr;
                for (auto& obj : scene.objects) {
                    if (obj.name == e.uid) { existing = &obj; break; }
                }
                std::string normType = normalizePrimitiveName(e.meshRenderer.primitive);
                std::string resolvedMesh = e.meshRenderer.meshPath.empty() ? "" : resolveProjectPath(e.meshRenderer.meshPath);
                if (!existing) {
                    aether::ObjectDef obj{};
                    obj.name = e.uid;
                    obj.type = normType;
                    obj.position = e.transform.worldPosition;
                    obj.prevPosition = e.transform.worldPosition;
                    obj.hasPrevPos = true;
                    obj.rotation = worldEulerRad;
                    obj.size = e.transform.worldScale;
                    obj.material = scene.materials.empty() ? "default" : scene.materials[matIdx].name;
                    obj.meshPath = resolvedMesh;
                    scene.objects.push_back(obj);
                    scene.geometryDirty = true;
                    scene.tlasDirty = true;
                } else {
                    // BUG-006: Preserve previous frame position for Object Motion Vectors
                    existing->prevPosition = existing->position;
                    existing->hasPrevPos   = true;
                    existing->position     = e.transform.worldPosition;
                    existing->rotation     = worldEulerRad;
                    existing->size         = e.transform.worldScale;
                    // BUG-008: Propagate type and meshPath changes on existing objects
                    if (existing->type != normType || existing->meshPath != resolvedMesh) {
                        existing->type = normType;
                        existing->meshPath = resolvedMesh;
                        scene.geometryDirty = true;
                        scene.tlasDirty = true;
                    }
                    if (!scene.materials.empty()) existing->material = scene.materials[matIdx].name;
                }
                e.transform.prevPosition = e.transform.worldPosition;
                e.transform.hasPrevPos = true;
            } else if (e.csg.enabled) {
                // BUG-007: Root CSG entities (not child Subtract/Intersect operands) produce render geometry
                bool isChildOperand = false;
                if (!e.parentUid.empty()) {
                    if (const Entity* par = ecs.findByUid(e.parentUid); par && par->csg.enabled) {
                        isChildOperand = true;
                    }
                }
                if (!isChildOperand && e.csg.operation != "Subtract") {
                    activeMeshUids[e.uid] = true;
                    ecsOwnedObjects[e.uid] = true;
                    Vec3 worldEulerRad = e.transform.worldRotation.toEulerDeg() * D2R;
                    aether::ObjectDef* existing = nullptr;
                    for (auto& obj : scene.objects) {
                        if (obj.name == e.uid) { existing = &obj; break; }
                    }
                    std::string csgType = !e.csg.bakedMeshPath.empty() ? "mesh" : "box";
                    std::string csgMesh = !e.csg.bakedMeshPath.empty() ? resolveProjectPath(e.csg.bakedMeshPath) : "";
                    Vec3 csgSize = { e.csg.size.x * e.transform.worldScale.x,
                                     e.csg.size.y * e.transform.worldScale.y,
                                     e.csg.size.z * e.transform.worldScale.z };
                    if (!existing) {
                        aether::ObjectDef obj{};
                        obj.name = e.uid;
                        obj.type = csgType;
                        obj.position = e.transform.worldPosition;
                        obj.prevPosition = e.transform.worldPosition;
                        obj.hasPrevPos = true;
                        obj.rotation = worldEulerRad;
                        obj.size = csgSize;
                        obj.material = scene.materials.empty() ? "default" : scene.materials[0].name;
                        obj.meshPath = csgMesh;
                        scene.objects.push_back(obj);
                        scene.geometryDirty = true;
                        scene.tlasDirty = true;
                    } else {
                        existing->prevPosition = existing->position;
                        existing->hasPrevPos = true;
                        existing->position = e.transform.worldPosition;
                        existing->rotation = worldEulerRad;
                        existing->size = csgSize;
                        if (existing->type != csgType || existing->meshPath != csgMesh) {
                            existing->type = csgType;
                            existing->meshPath = csgMesh;
                            scene.geometryDirty = true;
                            scene.tlasDirty = true;
                        }
                    }
                }
            }
            if (e.light.enabled) {
                activeLightUids[e.uid] = true;
                ecsOwnedLights[e.uid] = true;
                bool found = false;
                for (auto& lt : scene.lights) {
                    if (lt.name == e.uid) {
                        lt.position  = e.transform.worldPosition;
                        lt.color     = e.light.color;
                        lt.intensity = e.light.intensity;
                        lt.radius    = e.light.radius;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    aether::LightDef ld{};
                    ld.name      = e.uid;
                    ld.position  = e.transform.worldPosition;
                    ld.color     = e.light.color;
                    ld.intensity = e.light.intensity;
                    ld.radius    = e.light.radius;
                    scene.lights.push_back(ld);
                    scene.lightingDirty = true;
                }
            }
        }

        // BUG-004: Remove deactivated or deleted ECS entities from render scene
        size_t beforeObjs = scene.objects.size();
        scene.objects.erase(
            std::remove_if(scene.objects.begin(), scene.objects.end(), [&](const aether::ObjectDef& o) {
                return ecsOwnedObjects.count(o.name) && !activeMeshUids.count(o.name);
            }),
            scene.objects.end()
        );
        if (scene.objects.size() != beforeObjs) {
            scene.geometryDirty = true;
            scene.tlasDirty = true;
        }
        size_t beforeLights = scene.lights.size();
        scene.lights.erase(
            std::remove_if(scene.lights.begin(), scene.lights.end(), [&](const aether::LightDef& l) {
                return ecsOwnedLights.count(l.name) && !activeLightUids.count(l.name);
            }),
            scene.lights.end()
        );
        if (scene.lights.size() != beforeLights) scene.lightingDirty = true;

        // BUG-013: Only mark scene.dirty when ECS actually changed or objects/lights were added/removed
        bool ecsChanged = ecs.dirty || ecs.dirtyFlags.any() ||
                          (scene.objects.size() != beforeObjs) || (scene.lights.size() != beforeLights);
        if (ecs.dirtyFlags.transformDirty)   { scene.transformDirty = true; scene.tlasDirty = true; }
        if (ecs.dirtyFlags.materialDirty)    { scene.materialDirty = true; }
        if (ecs.dirtyFlags.geometryDirty)    { scene.geometryDirty = true; scene.tlasDirty = true; }
        if (ecs.dirtyFlags.lightingDirty)    { scene.lightingDirty = true; }
        if (ecs.dirtyFlags.environmentDirty) { scene.environmentDirty = true; }
        if (ecsChanged) {
            scene.dirty = true;
        } else {
            scene.geometryDirty = false;
            scene.materialDirty = false;
            scene.transformDirty = false;
            scene.lightingDirty = false;
        }
        ecs.dirty = false;
        ecs.dirtyFlags.clearAll();
    }

    // Const overload for compatibility
    void syncEcsToRenderScene(const ECSWorld& ecs, aether::Scene& scene) const {
        ECSWorld copy = ecs;
        syncEcsToRenderScene(copy, scene);
    }

    std::string serializeVSceneString(const ECSWorld& ecs) const {
        std::ostringstream f;
        f << "{\n";
        f << "  \"format\": \"vero-vscene\",\n";
        f << "  \"version\": \"0.6.2\",\n";
        if (!activeSceneName.empty())
            f << "  \"name\": \"" << ECSWorld::esc(activeSceneName) << "\",\n";
        if (!activeGameModeStr.empty())
            f << "  \"gameMode\": \"" << ECSWorld::esc(activeGameModeStr) << "\",\n";
        if (!activeBaseScenePath.empty())
            f << "  \"baseScene\": \"" << ECSWorld::esc(activeBaseScenePath) << "\",\n";
        if (!activeEnvPath.empty())
            f << "  \"env\": \"" << ECSWorld::esc(activeEnvPath) << "\",\n";
        if (!activeScatterPath.empty())
            f << "  \"scatter\": \"" << ECSWorld::esc(activeScatterPath) << "\",\n";
        f << "  \"entities\": [\n";
        for (size_t i = 0; i < ecs.entities.size(); ++i) {
            f << ecs.serializeEntityJson(ecs.entities[i], "    ");
            if (i + 1 < ecs.entities.size()) f << ",";
            f << "\n";
        }
        f << "  ]\n";
        f << "}\n";
        return f.str();
    }

    bool loadVSceneFromString(const std::string& jsonStr, ECSWorld& ecs, aether::Scene& scene, std::string& err) {
        aether::JsonValue root;
        if (!aether::parseJson(jsonStr, root, err)) return false;
        if (auto* nm = root.get("name")) activeSceneName = nm->asStr("");
        if (auto* gm = root.get("gameMode") ? root.get("gameMode") : root.get("game_mode")) {
            activeGameModeStr = gm->asStr("");
            if (!activeGameModeStr.empty()) scene.gameMode = parseGameModeStr(activeGameModeStr);
        }
        activeBaseScenePath.clear();
        if (auto* base = root.get("baseScene")) activeBaseScenePath = base->asStr("");
        activeEnvPath.clear();
        if (auto* envRef = root.get("env") ? root.get("env") : root.get("environment")) activeEnvPath = envRef->asStr("");
        activeScatterPath.clear();
        if (auto* scRef = root.get("scatter")) activeScatterPath = scRef->asStr("");

        ecs.clear();
        if (auto* ents = root.get("entities")) {
            if (ents->isArr()) {
                for (const auto& ej : ents->aval) {
                    std::string uid  = ej.get("id") ? ej.get("id")->asStr("") : "";
                    std::string name = ej.get("name") ? ej.get("name")->asStr("Entity") : "Entity";
                    Entity& e = ecs.createEntity(name, uid);
                    ECSWorld::applyJsonToEntity(e, ej);
                    if (e.material.enabled && !e.material.materialPath.empty()) {
                        VMatAsset vmat{};
                        std::string mErr;
                        if (loadVMat(e.material.materialPath, vmat, mErr)) {
                            e.material.materialName = vmat.name;
                            e.material.albedo = vmat.albedo;
                            e.material.roughness = vmat.roughness;
                            e.material.metallic = vmat.metallic;
                            e.material.ior = vmat.ior;
                            e.material.transmission = vmat.transmission;
                            e.material.emissive = vmat.emissive;
                            e.material.emissiveStrength = vmat.emissiveStrength;
                            e.material.doubleSided = vmat.doubleSided;
                            e.material.alphaTest = vmat.alphaTest;
                            e.material.alphaCutoff = vmat.alphaTest ? vmat.alphaCutoff : 0.0f;
                            e.material.worldUV = vmat.worldUV;
                            e.material.uvScaleX = vmat.uvScaleX;
                            e.material.uvScaleY = vmat.uvScaleY;
                            e.material.albedoTex = vmat.albedoTex;
                            e.material.normalTex = vmat.normalTex;
                            e.material.roughnessTex = vmat.roughnessTex;
                        }
                    }
                }
            }
        }
        ecs.dirtyFlags.setAll();
        syncEcsToRenderScene(ecs, scene);
        return true;
    }

    // BUG-002: Atomic .vscene save (.tmp -> rename) preserving baseScene, env, scatter
    bool saveVScene(const std::string& outPath, const ECSWorld& ecs, std::string& err) const {
        std::string target = outPath.empty() ? activeScenePath : resolveProjectPath(outPath);
        if (target.empty()) { err = "No target .vscene path"; return false; }
        std::string tmpPath = target + ".tmp";
        {
            std::ofstream f(tmpPath, std::ios::out | std::ios::trunc);
            if (!f) { err = "Cannot write temporary .vscene: " + tmpPath; return false; }
            f << serializeVSceneString(ecs);
            f.flush();
            if (!f.good()) { err = "Write error on temporary .vscene: " + tmpPath; return false; }
        }
        std::error_code ec;
        std::filesystem::rename(tmpPath, target, ec);
        if (ec) {
            std::string bakPath = target + ".bak";
            std::error_code ecBak, ecSwap, ecRestore;
            std::filesystem::remove(bakPath, ecBak);
            ecBak.clear();
            bool hasOrig = std::filesystem::exists(target, ecBak);
            if (hasOrig) {
                std::filesystem::rename(target, bakPath, ecBak);
                if (ecBak) {
                    err = "Atomic rename failed (" + ec.message() + "); backup failed: " + ecBak.message() + " (temp kept at " + tmpPath + ")";
                    return false;
                }
            }
            std::filesystem::rename(tmpPath, target, ecSwap);
            if (ecSwap) {
                if (hasOrig) std::filesystem::rename(bakPath, target, ecRestore);
                err = "Atomic rename failed (" + ecSwap.message() + "); original restored, temp kept at " + tmpPath;
                return false;
            }
            if (hasOrig) std::filesystem::remove(bakPath, ecBak);
        }
        return true;
    }
};

} // namespace vero
