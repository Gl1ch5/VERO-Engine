#pragma once
#include "ecs.hpp"
#include "physics/physics_world.hpp"
#include "vero_api.h"
#include <filesystem>
#include <functional>
#include <iostream>
#include <string>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#else
  #include <dlfcn.h>
#endif

namespace vero {

struct CppEngineContext {
    ECSWorld* ecs = nullptr;
    PhysicsWorld* physics = nullptr;
    std::function<bool(int)> keyQueryFn;
};

class CppHotReloadHost {
public:
    CppEngineContext ctxData{};
    VeroEngineAPI api{};
    std::string sourceDllPath;
    std::string activeCopyPath;
    std::filesystem::file_time_type lastWrite{};
    uint32_t generation = 0;
    float watchAccum = 0.0f;

    void* libHandle = nullptr;
    void* gameState = nullptr;
    VeroGameInitFn fnInit = nullptr;
    VeroGameUpdateFn fnUpdate = nullptr;
    VeroGameUnloadFn fnUnload = nullptr;

    static void api_logInfo(const char* m) { std::cout << "[VERO C++ Game] " << (m ? m : "") << "\n"; }
    static void api_logWarn(const char* m) { std::cerr << "[VERO C++ Game WARN] " << (m ? m : "") << "\n"; }

    static uint32_t api_findEntity(void* c, const char* name) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (!ctx || !ctx->ecs || !name) return 0;
        if (auto* e = ctx->ecs->findByName(name)) return e->id;
        if (auto* e2 = ctx->ecs->findByUid(name)) return e2->id;
        return 0;
    }
    static uint32_t api_spawnEntity(void* c, const char* name, VeroVec3 pos) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (!ctx || !ctx->ecs) return 0;
        Entity& e = ctx->ecs->createEntity(name ? name : "CppEntity");
        e.transform.position = Vec3(pos.x, pos.y, pos.z);
        e.meshRenderer.enabled = true;
        return e.id;
    }
    static int32_t api_destroyEntity(void* c, uint32_t id) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        return (ctx && ctx->ecs && ctx->ecs->destroyById(id)) ? 1 : 0;
    }
    static VeroVec3 api_getPos(void* c, uint32_t id) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (ctx && ctx->ecs) {
            if (auto* e = ctx->ecs->findById(id))
                return {e->transform.position.x, e->transform.position.y, e->transform.position.z};
        }
        return {0, 0, 0};
    }
    static void api_setPos(void* c, uint32_t id, VeroVec3 pos) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (ctx && ctx->ecs) {
            if (auto* e = ctx->ecs->findById(id)) {
                e->transform.position = Vec3(pos.x, pos.y, pos.z);
                                ctx->ecs->dirty = true;
                ctx->ecs->dirty = true;
            }
        }
    }
    static VeroVec3 api_getRot(void* c, uint32_t id) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (ctx && ctx->ecs) {
            if (auto* e = ctx->ecs->findById(id))
                return {e->transform.rotationEulerDeg.x, e->transform.rotationEulerDeg.y, e->transform.rotationEulerDeg.z};
        }
        return {0, 0, 0};
    }
    static void api_setRot(void* c, uint32_t id, VeroVec3 rot) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (ctx && ctx->ecs) {
            if (auto* e = ctx->ecs->findById(id)) {
                e->transform.rotationEulerDeg = Vec3(rot.x, rot.y, rot.z);
                                ctx->ecs->dirty = true;
                e->transform.syncQuatFromEuler();
                ctx->ecs->dirty = true;
            }
        }
    }
    static int32_t api_isKeyDown(void* c, int32_t vk) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        return (ctx && ctx->keyQueryFn && ctx->keyQueryFn(vk)) ? 1 : 0;
    }
    static void api_getMouseDelta(void*, float* dx, float* dy) {
        if (dx) *dx = 0.0f;
        if (dy) *dy = 0.0f;
    }
    static VeroRaycastHit api_raycast(void* c, VeroVec3 o, VeroVec3 d, float maxD) {
        VeroRaycastHit out{};
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (ctx && ctx->physics) {
            RayHit h = ctx->physics->raycast(Vec3(o.x, o.y, o.z), Vec3(d.x, d.y, d.z), maxD);
            out.hit = h.hit ? 1 : 0;
            out.distance = h.distance;
            out.point = {h.point.x, h.point.y, h.point.z};
            out.normal = {h.normal.x, h.normal.y, h.normal.z};
            out.entityId = h.entityId;
        }
        return out;
    }
    static void api_addForce(void* c, uint32_t id, VeroVec3 f) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (ctx && ctx->physics) ctx->physics->addForce(id, Vec3(f.x, f.y, f.z));
    }
    static void api_setVelocity(void* c, uint32_t id, VeroVec3 v) {
        auto* ctx = static_cast<CppEngineContext*>(c);
        if (ctx && ctx->physics) ctx->physics->setVelocity(id, Vec3(v.x, v.y, v.z));
    }

    void init(ECSWorld* ecs, PhysicsWorld* physics, const std::string& dllPath) {
        ctxData.ecs = ecs;
        ctxData.physics = physics;
        sourceDllPath = dllPath;

        api.apiVersion = VERO_API_VERSION;
        api.engineCtx = &ctxData;
        api.logInfo = api_logInfo;
        api.logWarn = api_logWarn;
        api.findEntity = api_findEntity;
        api.spawnEntity = api_spawnEntity;
        api.destroyEntity = api_destroyEntity;
        api.getPosition = api_getPos;
        api.setPosition = api_setPos;
        api.getRotation = api_getRot;
        api.setRotation = api_setRot;
        api.isKeyDown = api_isKeyDown;
        api.getMouseDelta = api_getMouseDelta;
        api.raycast = api_raycast;
        api.addForce = api_addForce;
        api.setVelocity = api_setVelocity;

        if (!sourceDllPath.empty() && std::filesystem::exists(sourceDllPath)) {
            reload();
        }
    }

    bool reload() {
        if (sourceDllPath.empty() || !std::filesystem::exists(sourceDllPath)) return false;

        // 1. Preserve state from old module & unload
        if (libHandle) {
            if (fnUnload) gameState = fnUnload(&api, gameState);
#ifdef _WIN32
            FreeLibrary(static_cast<HMODULE>(libHandle));
#else
            dlclose(libHandle);
#endif
            libHandle = nullptr;
            fnInit = nullptr; fnUpdate = nullptr; fnUnload = nullptr;
        }

        // 2. Copy to temporary game_hot_<gen>.dll/.so so the compiler can overwrite bin/game.dll
        generation++;
        std::filesystem::path srcP(sourceDllPath);
        std::string ext = srcP.extension().string();
        std::filesystem::path hotP = srcP.parent_path() / ("game_hot_" + std::to_string(generation) + ext);
        std::error_code ec;
        std::filesystem::copy_file(srcP, hotP, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            std::cerr << "[VERO C++ HotReload] Failed to copy " << sourceDllPath << ": " << ec.message() << "\n";
            return false;
        }
        activeCopyPath = hotP.string();
        lastWrite = std::filesystem::last_write_time(srcP, ec);

        // 3. Load new hot copy
#ifdef _WIN32
        libHandle = LoadLibraryA(activeCopyPath.c_str());
        if (libHandle) {
            fnInit   = reinterpret_cast<VeroGameInitFn>(GetProcAddress(static_cast<HMODULE>(libHandle), "vero_game_init"));
            fnUpdate = reinterpret_cast<VeroGameUpdateFn>(GetProcAddress(static_cast<HMODULE>(libHandle), "vero_game_update"));
            fnUnload = reinterpret_cast<VeroGameUnloadFn>(GetProcAddress(static_cast<HMODULE>(libHandle), "vero_game_unload"));
        }
#else
        libHandle = dlopen(activeCopyPath.c_str(), RTLD_NOW);
        if (libHandle) {
            fnInit   = reinterpret_cast<VeroGameInitFn>(dlsym(libHandle, "vero_game_init"));
            fnUpdate = reinterpret_cast<VeroGameUpdateFn>(dlsym(libHandle, "vero_game_update"));
            fnUnload = reinterpret_cast<VeroGameUnloadFn>(dlsym(libHandle, "vero_game_unload"));
        }
#endif
        if (!libHandle || !fnInit || !fnUpdate) {
            std::cerr << "[VERO C++ HotReload] Missing vero_game_init/update in " << activeCopyPath << "\n";
            return false;
        }
        gameState = fnInit(&api, gameState);
        std::cout << "[VERO C++ HotReload] Loaded " << activeCopyPath << " (gen=" << generation << ")\n";
        return true;
    }

    void step(float dt) {
        if (!sourceDllPath.empty()) {
            watchAccum += dt;
            if (watchAccum >= 0.5f) {
                watchAccum = 0.0f;
                std::error_code ec;
                if (std::filesystem::exists(sourceDllPath, ec)) {
                    auto mt = std::filesystem::last_write_time(sourceDllPath, ec);
                    if (!ec && (!libHandle || mt != lastWrite)) {
                        reload();
                    }
                }
            }
        }
        if (fnUpdate) {
            fnUpdate(&api, gameState, dt);
        }
    }

    void shutdown() {
        if (libHandle) {
            if (fnUnload) gameState = fnUnload(&api, gameState);
#ifdef _WIN32
            FreeLibrary(static_cast<HMODULE>(libHandle));
#else
            dlclose(libHandle);
#endif
            libHandle = nullptr;
        }
    }
};

} // namespace vero
