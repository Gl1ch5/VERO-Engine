#pragma once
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
    std::string engineVersion = "0.5.0";
    std::string mainScene = "scenes/main.vscene";
    std::string rootDir;
    std::string manifestPath;

    // Default render settings
    int ptSpp = 1;
    int ptBounces = 2;
    std::string reconstructMode = "DLSS_RR";
    std::string dlssMode = "Quality";
    bool fogEnabled = false;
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
};

class ProjectSystem {
public:
    ProjectManifest project;
    std::string engineRootDir = ".";
    std::string activeScenePath;
    std::string activeEnvPath;
    std::string activeScatterPath;

    std::string resolveProjectPath(const std::string& relOrAbs) const {
        if (relOrAbs.empty()) return "";
        std::filesystem::path p(relOrAbs);
        if (p.is_absolute()) return p.string();
        if (!project.rootDir.empty()) {
            auto candidate = std::filesystem::path(project.rootDir) / p;
            if (std::filesystem::exists(candidate)) return candidate.string();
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
        if (auto* v = root.get("engine_version")) project.engineVersion = v->asStr("0.5.0");
        if (auto* v = root.get("main_scene")) project.mainScene = v->asStr("scenes/main.vscene");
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
        return true;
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
        if (auto* v = j.get("sunIntensity")) scene.env.sunIntensity = float(v->asNum(scene.env.sunIntensity));
        scene.env.sunColor = ECSWorld::parseVec3(j.get("sunColor"), scene.env.sunColor);
        if (auto* v = j.get("fogDensity")) scene.env.fogDensity = float(v->asNum(scene.env.fogDensity));
        if (auto* v = j.get("exposure")) scene.env.exposure = float(v->asNum(scene.env.exposure));
        if (auto* v = j.get("giStrength")) scene.env.giStrength = float(v->asNum(scene.env.giStrength));
        if (auto* v = j.get("reflectionStrength")) scene.env.reflStrength = float(v->asNum(scene.env.reflStrength));
        return true;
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
        if (auto* base = root.get("baseScene")) {
            std::string bp = base->asStr("");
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
        if (auto* envRef = root.get("env")) {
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

        ecs.clear();
        if (auto* ents = root.get("entities")) {
            if (ents->isArr()) {
                for (const auto& ej : ents->aval) {
                    std::string uid = ej.get("id") ? ej.get("id")->asStr("") : "";
                    std::string name = ej.get("name") ? ej.get("name")->asStr("Entity") : "Entity";
                    Entity& e = ecs.createEntity(name, uid);

                    // 1. Apply .vprefab base first if specified
                    if (auto* pf = ej.get("prefab")) {
                        std::string pfPath = pf->asStr("");
                        if (!pfPath.empty()) {
                            aether::JsonValue pfJson;
                            std::string pfErr;
                            if (readJsonFile(resolveProjectPath(pfPath), pfJson, pfErr)) {
                                ECSWorld::applyJsonToEntity(e, pfJson);
                                e.prefabPath = pfPath;
                            }
                        }
                    }
                    // 2. Apply entity-level overrides on top of prefab
                    ECSWorld::applyJsonToEntity(e, ej);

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
                        }
                    }
                }
            }
        }
        syncEcsToRenderScene(ecs, scene);
        std::cout << "[VERO Scene] Loaded " << fullPath << " (" << ecs.entities.size() << " ECS entities)\n";
        return true;
    }

    // Push ECS entities into aether::Scene for real-time Vulkan Path Tracing
    void syncEcsToRenderScene(const ECSWorld& ecs, aether::Scene& scene) const {
        for (const auto& e : ecs.entities) {
            if (!e.active) continue;
            if (e.camera.enabled && e.camera.isPrimary) {
                scene.camera.position = e.transform.position;
                scene.camera.fovDeg = e.camera.fovDeg;
            }
            if (e.meshRenderer.enabled) {
                // Ensure material exists in scene
                int matIdx = 0;
                if (e.material.enabled) {
                    std::string mName = e.material.materialName.empty() ? ("ecs_mat_" + e.uid) : e.material.materialName;
                    bool found = false;
                    for (size_t i = 0; i < scene.materials.size(); ++i) {
                        if (scene.materials[i].name == mName) { matIdx = int(i); found = true; break; }
                    }
                    if (!found) {
                        aether::MaterialDef md{};
                        md.name = mName;
                        md.albedo = e.material.albedo;
                        md.roughness = e.material.roughness;
                        md.metallic = e.material.metallic;
                        md.emissive = e.material.emissive;
                        md.emissiveIntensity = e.material.emissiveStrength;
                        md.alphaCutoff = e.material.alphaTest ? 0.5f : 0.0f;
                        matIdx = int(scene.materials.size());
                        scene.materials.push_back(md);
                    }
                }
                // Update existing scene object by name or append new one
                aether::ObjectDef* existing = nullptr;
                for (auto& obj : scene.objects) {
                    if (obj.name == e.uid) { existing = &obj; break; }
                }
                if (!existing) {
                    aether::ObjectDef obj{};
                    obj.name = e.uid;
                    obj.type = (e.meshRenderer.primitive == "sphere") ? "sphere" : (e.meshRenderer.primitive == "mesh" ? "mesh" : "box");
                    obj.position = e.transform.position;
                    obj.size = e.transform.scale;
                                        obj.material = scene.materials[matIdx].name;
                    obj.meshPath = resolveProjectPath(e.meshRenderer.meshPath);
                    scene.objects.push_back(obj);
                } else {
                    existing->position = e.transform.position;
                    existing->size = e.transform.scale;
                                        existing->material = scene.materials[matIdx].name;
                }
            }
            if (e.light.enabled) {
                bool found = false;
                for (auto& lt : scene.lights) {
                    if (lt.name == e.uid) {
                        lt.position = e.transform.position;
                        lt.color = e.light.color;
                        lt.intensity = e.light.intensity;
                        lt.radius = e.light.radius;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    aether::LightDef ld{};
                    ld.name = e.uid;
                    ld.position = e.transform.position;
                    ld.color = e.light.color;
                    ld.intensity = e.light.intensity;
                    ld.radius = e.light.radius;
                    scene.lights.push_back(ld);
                }
            }
        }
        scene.dirty = true;
    }

    bool saveVScene(const std::string& outPath, const ECSWorld& ecs, std::string& err) const {
        std::string target = outPath.empty() ? activeScenePath : resolveProjectPath(outPath);
        if (target.empty()) { err = "No target .vscene path"; return false; }
        std::ofstream f(target);
        if (!f) { err = "Cannot write .vscene: " + target; return false; }
        f << "{\n";
        f << "  \"format\": \"vero.vscene\",\n";
        f << "  \"version\": \"0.5.0\",\n";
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
        return true;
    }
};

} // namespace vero
