#pragma once
// VERO Engine v0.6.2.6 — Unified Portable Addon Manager (JS + Native C ABI v2 DLLs)
// Loads project-local addons from <project>/addons/<id>/ so engine updates never wipe game extensions.

#include "../../sdk/include/vero_addon_api.h"
#include "ecs.hpp"
#include "logger.hpp"
#include "physics/physics_world.hpp"
#include "project_system.hpp"
#include "scene.hpp"
#include "scripting_js.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#else
  #include <dlfcn.h>
#endif

namespace vero {

// ---- C ABI Adapters for PhysicsWorld (PhysX / Custom Physics / Custom Solvers) ----

class CPhysicsBackendAdapter final : public IPhysicsBackend {
public:
    VeroPhysicsBackendVTable vt{};
    explicit CPhysicsBackendAdapter(const VeroPhysicsBackendVTable& v) : vt(v) {}

    bool init() override {
        return vt.init ? (vt.init(vt.userData) != 0) : true;
    }
    void shutdown() override {
        if (vt.shutdown) vt.shutdown(vt.userData);
    }
    void syncEntities(ECSWorld& /*ecs*/) override {
        if (vt.syncEntities) vt.syncEntities(vt.userData);
    }
    void resetAllBodies() override {
        if (vt.resetAllBodies) vt.resetAllBodies(vt.userData);
    }
    void step(float dt, ECSWorld& /*ecs*/) override {
        if (vt.step) vt.step(vt.userData, dt);
    }
    RayHit raycast(const Vec3& origin, const Vec3& dir, float maxDist) const override {
        RayHit out{};
        if (!vt.raycast) return out;
        VeroAddonRaycastHit h = vt.raycast(vt.userData, {origin.x, origin.y, origin.z}, {dir.x, dir.y, dir.z}, maxDist);
        out.hit = (h.hit != 0);
        out.distance = h.distance;
        out.point = Vec3(h.point.x, h.point.y, h.point.z);
        out.normal = Vec3(h.normal.x, h.normal.y, h.normal.z);
        out.entityId = h.entityId;
        return out;
    }
    RayHit sphereCast(const Vec3& origin, const Vec3& dir, float radius, float maxDist) const override {
        RayHit out{};
        if (!vt.sphereCast) return out;
        VeroAddonRaycastHit h = vt.sphereCast(vt.userData, {origin.x, origin.y, origin.z}, {dir.x, dir.y, dir.z}, radius, maxDist);
        out.hit = (h.hit != 0);
        out.distance = h.distance;
        out.point = Vec3(h.point.x, h.point.y, h.point.z);
        out.normal = Vec3(h.normal.x, h.normal.y, h.normal.z);
        out.entityId = h.entityId;
        return out;
    }
    void addForce(uint32_t entityId, const Vec3& force) override {
        if (vt.addForce) vt.addForce(vt.userData, entityId, {force.x, force.y, force.z});
    }
    void setVelocity(uint32_t entityId, const Vec3& vel) override {
        if (vt.setVelocity) vt.setVelocity(vt.userData, entityId, {vel.x, vel.y, vel.z});
    }
};

class CCustomSolverAdapter final : public ICustomSolver {
public:
    VeroCustomSolverVTable vt{};
    std::string cachedName;
    explicit CCustomSolverAdapter(const VeroCustomSolverVTable& v)
        : vt(v), cachedName(v.name ? v.name : "CustomAddonSolver") {}

    const char* name() const override { return cachedName.c_str(); }
    void step(float dt, ECSWorld& /*ecs*/, IPhysicsBackend& /*collisionWorld*/) override {
        if (vt.step) vt.step(vt.userData, dt);
    }
};

// ---- Vulkan Render Hook Registry (called directly from VkRenderer::renderFrame) ----

struct AddonRenderHookRegistry {
    std::mutex mtx;
    std::vector<VeroRenderHookVTable> hooks;

    void add(const VeroRenderHookVTable& h) {
        std::lock_guard<std::mutex> lk(mtx);
        // Replace existing hook with same name if hot-reloaded
        if (h.name) {
            for (auto& existing : hooks) {
                if (existing.name && std::strcmp(existing.name, h.name) == 0) {
                    existing = h;
                    return;
                }
            }
        }
        hooks.push_back(h);
    }

    void clear() {
        std::lock_guard<std::mutex> lk(mtx);
        hooks.clear();
    }

    bool empty() {
        std::lock_guard<std::mutex> lk(mtx);
        return hooks.empty();
    }

    bool invokeComputePrePass(const VeroRenderFrameInfo& info) {
        std::lock_guard<std::mutex> lk(mtx);
        bool any = false;
        for (const auto& h : hooks) {
            if (h.onComputePrePass) {
                h.onComputePrePass(h.userData, &info);
                any = true;
            }
        }
        return any;
    }

    bool invokeVfxPass(const VeroRenderFrameInfo& info) {
        std::lock_guard<std::mutex> lk(mtx);
        bool any = false;
        for (const auto& h : hooks) {
            if (h.onVfxPass) {
                h.onVfxPass(h.userData, &info);
                any = true;
            }
        }
        return any;
    }

    bool invokePostPass(const VeroRenderFrameInfo& info) {
        std::lock_guard<std::mutex> lk(mtx);
        bool any = false;
        for (const auto& h : hooks) {
            if (h.onPostPass) {
                h.onPostPass(h.userData, &info);
                any = true;
            }
        }
        return any;
    }
};

// ---- Host Context & AddonManager ----

struct AddonHostContext {
    ECSWorld* ecs = nullptr;
    PhysicsWorld* physics = nullptr;
    ProjectSystem* proj = nullptr;
    aether::Scene* scene = nullptr;
    JsScriptingEngine* js = nullptr;
    AddonRenderHookRegistry* renderHooks = nullptr;
    std::function<bool(int)> keyQueryFn;
    std::function<bool(VeroVulkanContext*)> vkContextQueryFn;
    std::function<void(const std::string&, VeroAgentCmdFn, void*)> agentCmdRegisterFn;
    double elapsedTime = 0.0;
    uint64_t frameIndex = 0;
};

struct LoadedNativeAddon {
    std::string id;
    std::string name;
    std::string sourceDllPath;
    std::string activeCopyPath;
    std::filesystem::file_time_type lastWrite{};
    uint32_t generation = 0;
    void* libHandle = nullptr;
    void* state = nullptr;
    VeroAddonInitFn fnInit = nullptr;
    VeroAddonUpdateFn fnUpdate = nullptr;
    VeroAddonUnloadFn fnUnload = nullptr;
};

struct LoadedJsAddon {
    std::string id;
    std::string scriptPath;
    std::filesystem::file_time_type lastWrite{};
    bool loaded = false;
};

class AddonManager {
public:
    AddonHostContext ctx{};
    VeroHostAPI api{};
    std::vector<LoadedNativeAddon> nativeAddons;
    std::vector<LoadedJsAddon> jsAddons;
    float watchAccum = 0.0f;

    // ---- Static C ABI Trampolines ----
    static void c_logInfo(const char* tag, const char* msg) {
        VERO_LOG_INFO(tag ? tag : "ADDON", "%s", msg ? msg : "");
    }
    static void c_logWarn(const char* tag, const char* msg) {
        VERO_LOG_WARN(tag ? tag : "ADDON", "%s", msg ? msg : "");
    }
    static void c_logError(const char* tag, const char* msg) {
        VERO_LOG_ERROR(tag ? tag : "ADDON", "%s", msg ? msg : "");
    }
    static double c_getElapsedTime(void* c) {
        auto* h = static_cast<AddonHostContext*>(c);
        return h ? h->elapsedTime : 0.0;
    }
    static uint64_t c_getFrameIndex(void* c) {
        auto* h = static_cast<AddonHostContext*>(c);
        return h ? h->frameIndex : 0;
    }
    static int32_t c_copyStr(const std::string& s, char* outBuf, int32_t bufSize) {
        if (!outBuf || bufSize <= 0) return int32_t(s.size());
        int32_t n = std::min(int32_t(s.size()), bufSize - 1);
        std::memcpy(outBuf, s.data(), size_t(n));
        outBuf[n] = '\0';
        return n;
    }
    static int32_t c_getProjectRoot(void* c, char* outBuf, int32_t bufSize) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->proj) return 0;
        return c_copyStr(h->proj->project.rootDir, outBuf, bufSize);
    }
    static int32_t c_getEngineRoot(void* c, char* outBuf, int32_t bufSize) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->proj) return 0;
        return c_copyStr(h->proj->engineRootDir, outBuf, bufSize);
    }
    static uint32_t c_findEntity(void* c, const char* nameOrUid) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->ecs || !nameOrUid) return 0;
        if (auto* e = h->ecs->findByName(nameOrUid)) return e->id;
        if (auto* e2 = h->ecs->findByUid(nameOrUid)) return e2->id;
        return 0;
    }
    static uint32_t c_spawnEntity(void* c, const char* name, VeroAddonVec3 pos) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->ecs) return 0;
        Entity& e = h->ecs->createEntity(name ? name : "AddonEntity");
        e.transform.position = Vec3(pos.x, pos.y, pos.z);
        e.meshRenderer.enabled = true;
        h->ecs->dirty = true;
        return e.id;
    }
    static int32_t c_destroyEntity(void* c, uint32_t entityId) {
        auto* h = static_cast<AddonHostContext*>(c);
        return (h && h->ecs && h->ecs->destroyById(entityId)) ? 1 : 0;
    }
    static uint32_t c_getEntityCount(void* c) {
        auto* h = static_cast<AddonHostContext*>(c);
        return (h && h->ecs) ? uint32_t(h->ecs->entities.size()) : 0;
    }
    static uint32_t c_getEntityIdAt(void* c, uint32_t index) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->ecs || index >= h->ecs->entities.size()) return 0;
        return h->ecs->entities[index].id;
    }
    static int32_t c_getEntityName(void* c, uint32_t entityId, char* outBuf, int32_t bufSize) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->ecs) return 0;
        auto* e = h->ecs->findById(entityId);
        return e ? c_copyStr(e->name, outBuf, bufSize) : 0;
    }
    static VeroAddonVec3 c_getPosition(void* c, uint32_t id) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->ecs) {
            if (auto* e = h->ecs->findById(id))
                return {e->transform.position.x, e->transform.position.y, e->transform.position.z};
        }
        return {0, 0, 0};
    }
    static void c_setPosition(void* c, uint32_t id, VeroAddonVec3 pos) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->ecs) {
            if (auto* e = h->ecs->findById(id)) {
                e->transform.position = Vec3(pos.x, pos.y, pos.z);
                h->ecs->dirty = true;
            }
        }
    }
    static VeroAddonVec3 c_getRotation(void* c, uint32_t id) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->ecs) {
            if (auto* e = h->ecs->findById(id))
                return {e->transform.rotationEulerDeg.x, e->transform.rotationEulerDeg.y, e->transform.rotationEulerDeg.z};
        }
        return {0, 0, 0};
    }
    static void c_setRotation(void* c, uint32_t id, VeroAddonVec3 eulerDeg) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->ecs) {
            if (auto* e = h->ecs->findById(id)) {
                e->transform.rotationEulerDeg = Vec3(eulerDeg.x, eulerDeg.y, eulerDeg.z);
                e->transform.syncQuatFromEuler();
                h->ecs->dirty = true;
            }
        }
    }
    static VeroAddonVec3 c_getScale(void* c, uint32_t id) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->ecs) {
            if (auto* e = h->ecs->findById(id))
                return {e->transform.scale.x, e->transform.scale.y, e->transform.scale.z};
        }
        return {1, 1, 1};
    }
    static void c_setScale(void* c, uint32_t id, VeroAddonVec3 s) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->ecs) {
            if (auto* e = h->ecs->findById(id)) {
                e->transform.scale = Vec3(s.x, s.y, s.z);
                h->ecs->dirty = true;
            }
        }
    }
    static void c_updateHierarchy(void* c) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->ecs) h->ecs->updateHierarchyTransforms();
    }
    static int32_t c_setMaterialParams(void* c, uint32_t id, const VeroAddonMaterialParams* m) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->ecs || !m) return 0;
        auto* e = h->ecs->findById(id);
        if (!e) return 0;
        e->material.albedo = Vec3(m->albedo.x, m->albedo.y, m->albedo.z);
        e->material.roughness = m->roughness;
        e->material.metallic = m->metallic;
        e->material.transmission = m->transmission;
        e->material.ior = m->ior;
        e->material.emissiveStrength = m->emissiveStrength;
        e->material.emissive = Vec3(m->emissiveColor.x, m->emissiveColor.y, m->emissiveColor.z);
        h->ecs->dirty = true;
        return 1;
    }
    static int32_t c_getCustomComponentJson(void* c, uint32_t id, const char* compType, char* outBuf, int32_t bufSize) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->ecs || !compType) return 0;
        auto* e = h->ecs->findById(id);
        if (!e) return 0;
        auto it = e->customComponents.find(compType);
        if (it == e->customComponents.end()) return 0;
        return c_copyStr(it->second.dump(), outBuf, bufSize);
    }
    static int32_t c_setCustomComponentJson(void* c, uint32_t id, const char* compType, const char* jsonStr) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->ecs || !compType || !jsonStr) return 0;
        auto* e = h->ecs->findById(id);
        if (!e) return 0;
        try {
            e->customComponents[compType] = aether::Json::parse(jsonStr);
            h->ecs->dirty = true;
            return 1;
        } catch (...) {
            return 0;
        }
    }
    static int32_t c_isKeyDown(void* c, int32_t vk) {
        auto* h = static_cast<AddonHostContext*>(c);
        return (h && h->keyQueryFn && h->keyQueryFn(vk)) ? 1 : 0;
    }
    static void c_getMouseDelta(void*, float* dx, float* dy) {
        if (dx) *dx = 0.0f;
        if (dy) *dy = 0.0f;
    }
    static void c_getCameraState(void* c, VeroAddonCameraState* out) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->scene || !out) return;
        const auto& cam = h->scene->camera;
        Vec3 r, u, f;
        cam.getBasis(r, u, f);
        out->position = {cam.position.x, cam.position.y, cam.position.z};
        out->yaw = cam.yaw;
        out->pitch = cam.pitch;
        out->fovDeg = cam.fovDeg;
        out->forward = {f.x, f.y, f.z};
        out->right = {r.x, r.y, r.z};
        out->up = {u.x, u.y, u.z};
    }
    static VeroAddonRaycastHit c_raycast(void* c, VeroAddonVec3 o, VeroAddonVec3 d, float maxD) {
        VeroAddonRaycastHit out{};
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->physics) {
            RayHit r = h->physics->raycast(Vec3(o.x, o.y, o.z), Vec3(d.x, d.y, d.z), maxD);
            out.hit = r.hit ? 1 : 0;
            out.distance = r.distance;
            out.point = {r.point.x, r.point.y, r.point.z};
            out.normal = {r.normal.x, r.normal.y, r.normal.z};
            out.entityId = r.entityId;
        }
        return out;
    }
    static VeroAddonRaycastHit c_sphereCast(void* c, VeroAddonVec3 o, VeroAddonVec3 d, float rad, float maxD) {
        VeroAddonRaycastHit out{};
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->physics) {
            RayHit r = h->physics->sphereCast(Vec3(o.x, o.y, o.z), Vec3(d.x, d.y, d.z), rad, maxD);
            out.hit = r.hit ? 1 : 0;
            out.distance = r.distance;
            out.point = {r.point.x, r.point.y, r.point.z};
            out.normal = {r.normal.x, r.normal.y, r.normal.z};
            out.entityId = r.entityId;
        }
        return out;
    }
    static void c_addForce(void* c, uint32_t id, VeroAddonVec3 f) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->physics) h->physics->addForce(id, Vec3(f.x, f.y, f.z));
    }
    static void c_setVelocity(void* c, uint32_t id, VeroAddonVec3 v) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (h && h->physics) h->physics->setVelocity(id, Vec3(v.x, v.y, v.z));
    }
    static int32_t c_registerPhysicsBackend(void* c, const VeroPhysicsBackendVTable* vt) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->physics || !vt || vt->structSize < sizeof(VeroPhysicsBackendVTable)) return 0;
        VERO_LOG_INFO("ADDON", "Replacing primary PhysicsBackend with native addon provider '%s'",
                      vt->name ? vt->name : "CustomBackend");
        auto adapter = std::make_unique<CPhysicsBackendAdapter>(*vt);
        if (h->physics->backend) h->physics->backend->shutdown();
        return h->physics->init(std::move(adapter)) ? 1 : 0;
    }
    static int32_t c_registerCustomSolver(void* c, const VeroCustomSolverVTable* vt) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->physics || !vt || vt->structSize < sizeof(VeroCustomSolverVTable)) return 0;
        VERO_LOG_INFO("ADDON", "Registered native custom physics solver '%s'",
                      vt->name ? vt->name : "CustomSolver");
        h->physics->registerSolver(std::make_unique<CCustomSolverAdapter>(*vt));
        return 1;
    }
    static int32_t c_getVulkanContext(void* c, VeroVulkanContext* outVk) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->vkContextQueryFn || !outVk) return 0;
        return h->vkContextQueryFn(outVk) ? 1 : 0;
    }
    static int32_t c_registerRenderHook(void* c, const VeroRenderHookVTable* hook) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->renderHooks || !hook || hook->structSize < sizeof(VeroRenderHookVTable)) return 0;
        h->renderHooks->add(*hook);
        VERO_LOG_INFO("ADDON", "Registered native Vulkan render hook '%s'",
                      hook->name ? hook->name : "UnnamedHook");
        return 1;
    }
    static int32_t c_registerAgentCommand(void* c, const char* actionName, VeroAgentCmdFn fn, void* userData) {
        auto* h = static_cast<AddonHostContext*>(c);
        if (!h || !h->agentCmdRegisterFn || !actionName || !fn) return 0;
        h->agentCmdRegisterFn(actionName, fn, userData);
        VERO_LOG_INFO("ADDON", "Registered AgentServer command '%s'", actionName);
        return 1;
    }

    void bindHostApi() {
        std::memset(&api, 0, sizeof(api));
        api.apiVersion = VERO_ADDON_API_VERSION;
        api.structSize = sizeof(VeroHostAPI);
        api.engineCtx = &ctx;

        api.logInfo = c_logInfo;
        api.logWarn = c_logWarn;
        api.logError = c_logError;
        api.getElapsedTime = c_getElapsedTime;
        api.getFrameIndex = c_getFrameIndex;
        api.getProjectRoot = c_getProjectRoot;
        api.getEngineRoot = c_getEngineRoot;
        api.findEntity = c_findEntity;
        api.spawnEntity = c_spawnEntity;
        api.destroyEntity = c_destroyEntity;
        api.getEntityCount = c_getEntityCount;
        api.getEntityIdAt = c_getEntityIdAt;
        api.getEntityName = c_getEntityName;
        api.getPosition = c_getPosition;
        api.setPosition = c_setPosition;
        api.getRotation = c_getRotation;
        api.setRotation = c_setRotation;
        api.getScale = c_getScale;
        api.setScale = c_setScale;
        api.updateHierarchy = c_updateHierarchy;
        api.setMaterialParams = c_setMaterialParams;
        api.getCustomComponentJson = c_getCustomComponentJson;
        api.setCustomComponentJson = c_setCustomComponentJson;
        api.isKeyDown = c_isKeyDown;
        api.getMouseDelta = c_getMouseDelta;
        api.getCameraState = c_getCameraState;
        api.raycast = c_raycast;
        api.sphereCast = c_sphereCast;
        api.addForce = c_addForce;
        api.setVelocity = c_setVelocity;
        api.registerPhysicsBackend = c_registerPhysicsBackend;
        api.registerCustomSolver = c_registerCustomSolver;
        api.getVulkanContext = c_getVulkanContext;
        api.registerRenderHook = c_registerRenderHook;
        api.registerAgentCommand = c_registerAgentCommand;
    }

    bool loadNativeAddon(LoadedNativeAddon& a, bool isHotReload) {
        if (a.sourceDllPath.empty() || !std::filesystem::exists(a.sourceDllPath)) return false;

        if (a.libHandle) {
            if (a.fnUnload) a.state = a.fnUnload(&api, a.state, isHotReload ? 1 : 0);
#ifdef _WIN32
            FreeLibrary(static_cast<HMODULE>(a.libHandle));
#else
            dlclose(a.libHandle);
#endif
            a.libHandle = nullptr;
            a.fnInit = nullptr; a.fnUpdate = nullptr; a.fnUnload = nullptr;
        }

        a.generation++;
        std::filesystem::path srcP(a.sourceDllPath);
        std::filesystem::path hotP = srcP.parent_path() / (".vero_hot_" + a.id + "_" + std::to_string(a.generation) + srcP.extension().string());
        std::error_code ec;
        std::filesystem::copy_file(srcP, hotP, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            VERO_LOG_ERROR("ADDON", "Failed to stage native addon '%s': %s", a.id.c_str(), ec.message().c_str());
            return false;
        }
        a.activeCopyPath = hotP.string();
        a.lastWrite = std::filesystem::last_write_time(srcP, ec);

#ifdef _WIN32
        a.libHandle = LoadLibraryA(a.activeCopyPath.c_str());
        if (a.libHandle) {
            auto hm = static_cast<HMODULE>(a.libHandle);
            auto fnInfo = reinterpret_cast<VeroAddonGetInfoFn>(GetProcAddress(hm, "vero_addon_get_info"));
            if (fnInfo) {
                VeroAddonInfo info{};
                info.structSize = sizeof(info);
                fnInfo(&info);
                if (info.minApiVersion > VERO_ADDON_API_VERSION) {
                    VERO_LOG_ERROR("ADDON", "Native addon '%s' requires newer API 0x%x (host 0x%x) — skipped",
                                   a.id.c_str(), info.minApiVersion, VERO_ADDON_API_VERSION);
                    FreeLibrary(hm);
                    a.libHandle = nullptr;
                    return false;
                }
            }
            a.fnInit   = reinterpret_cast<VeroAddonInitFn>(GetProcAddress(hm, "vero_addon_init"));
            a.fnUpdate = reinterpret_cast<VeroAddonUpdateFn>(GetProcAddress(hm, "vero_addon_update"));
            a.fnUnload = reinterpret_cast<VeroAddonUnloadFn>(GetProcAddress(hm, "vero_addon_unload"));
        }
#else
        a.libHandle = dlopen(a.activeCopyPath.c_str(), RTLD_NOW);
        if (a.libHandle) {
            a.fnInit   = reinterpret_cast<VeroAddonInitFn>(dlsym(a.libHandle, "vero_addon_init"));
            a.fnUpdate = reinterpret_cast<VeroAddonUpdateFn>(dlsym(a.libHandle, "vero_addon_update"));
            a.fnUnload = reinterpret_cast<VeroAddonUnloadFn>(dlsym(a.libHandle, "vero_addon_unload"));
        }
#endif
        if (!a.libHandle || !a.fnInit) {
            VERO_LOG_ERROR("ADDON", "Native addon '%s' missing vero_addon_init or failed to load DLL", a.id.c_str());
            if (a.libHandle) {
#ifdef _WIN32
                FreeLibrary(static_cast<HMODULE>(a.libHandle));
#else
                dlclose(a.libHandle);
#endif
                a.libHandle = nullptr;
            }
            return false;
        }
        a.state = a.fnInit(&api, a.state);
        VERO_LOG_INFO("ADDON", "Loaded native addon '%s' (gen=%u) from %s", a.id.c_str(), a.generation, a.sourceDllPath.c_str());
        return true;
    }

    void discoverAndLoad() {
        bindHostApi();
        if (!ctx.proj || ctx.proj->project.rootDir.empty()) return;

        auto addons = ctx.proj->listProjectAddons();
        std::filesystem::path projRoot(ctx.proj->project.rootDir);

        for (const auto& info : addons) {
            if (!info.enabled) continue;
            if (!info.embedded && info.builtIn) continue; // Built-in C++ IVeroModule already runs in g_modules

            std::filesystem::path addonDir = projRoot / "addons" / info.id;
            std::error_code ec;
            if (!std::filesystem::exists(addonDir, ec)) continue;

            // 1. Check Native DLL entry
            std::filesystem::path dllCandidate;
            if (!info.entryScript.empty() && info.entryScript.size() > 4 &&
                info.entryScript.substr(info.entryScript.size() - 4) == ".dll") {
                dllCandidate = projRoot / info.entryScript;
            } else if (std::filesystem::exists(addonDir / (info.id + ".dll"), ec)) {
                dllCandidate = addonDir / (info.id + ".dll");
            }
            if (!dllCandidate.empty() && std::filesystem::exists(dllCandidate, ec)) {
                LoadedNativeAddon na{};
                na.id = info.id;
                na.name = info.name;
                na.sourceDllPath = dllCandidate.string();
                if (loadNativeAddon(na, false)) {
                    nativeAddons.push_back(std::move(na));
                }
            }

            // 2. Check JS Script entry (addons/<id>/index.js or entry ending with .js)
            std::filesystem::path jsCandidate;
            if (!info.entryScript.empty() && info.entryScript.size() > 3 &&
                info.entryScript.substr(info.entryScript.size() - 3) == ".js") {
                jsCandidate = projRoot / info.entryScript;
            } else if (std::filesystem::exists(addonDir / "index.js", ec)) {
                jsCandidate = addonDir / "index.js";
            }
            if (!jsCandidate.empty() && std::filesystem::exists(jsCandidate, ec) && ctx.js) {
                LoadedJsAddon ja{};
                ja.id = info.id;
                ja.scriptPath = jsCandidate.string();
                ja.lastWrite = std::filesystem::last_write_time(jsCandidate, ec);
                if (ctx.js->evalFile(ja.scriptPath)) {
                    ja.loaded = true;
                    ctx.js->callGlobal("onAddonInit", 0, nullptr);
                    VERO_LOG_INFO("ADDON", "Loaded JS addon '%s' (%s)", ja.id.c_str(), ja.scriptPath.c_str());
                    jsAddons.push_back(std::move(ja));
                }
            }
        }
    }

    void step(float dt, double elapsed, uint64_t frameIdx) {
        ctx.elapsedTime = elapsed;
        ctx.frameIndex = frameIdx;

        // Hot-reload watcher (every 0.5s)
        watchAccum += dt;
        if (watchAccum >= 0.5f) {
            watchAccum = 0.0f;
            std::error_code ec;
            for (auto& na : nativeAddons) {
                if (std::filesystem::exists(na.sourceDllPath, ec)) {
                    auto mt = std::filesystem::last_write_time(na.sourceDllPath, ec);
                    if (!ec && mt != na.lastWrite) {
                        loadNativeAddon(na, true);
                    }
                }
            }
            for (auto& ja : jsAddons) {
                if (ctx.js && std::filesystem::exists(ja.scriptPath, ec)) {
                    auto mt = std::filesystem::last_write_time(ja.scriptPath, ec);
                    if (!ec && mt != ja.lastWrite) {
                        ja.lastWrite = mt;
                        if (ctx.js->evalFile(ja.scriptPath)) {
                            ctx.js->callGlobal("onAddonInit", 0, nullptr);
                            VERO_LOG_INFO("ADDON", "Hot-reloaded JS addon '%s'", ja.id.c_str());
                        }
                    }
                }
            }
        }

        // Tick native addons
        for (auto& na : nativeAddons) {
            if (na.fnUpdate) na.fnUpdate(&api, na.state, dt);
        }

        // Tick JS addons
        if (!jsAddons.empty() && ctx.js && ctx.js->ctx) {
            JSValue arg = JS_NewFloat64(ctx.js->ctx, double(dt));
            ctx.js->callGlobal("onAddonUpdate", 1, &arg);
            JS_FreeValue(ctx.js->ctx, arg);
        }
    }

    void shutdown() {
        for (auto& na : nativeAddons) {
            if (na.libHandle) {
                if (na.fnUnload) na.fnUnload(&api, na.state, 0);
#ifdef _WIN32
                FreeLibrary(static_cast<HMODULE>(na.libHandle));
#else
                dlclose(na.libHandle);
#endif
                na.libHandle = nullptr;
            }
        }
        nativeAddons.clear();
        jsAddons.clear();
        if (ctx.renderHooks) ctx.renderHooks->clear();
    }
};

} // namespace vero
