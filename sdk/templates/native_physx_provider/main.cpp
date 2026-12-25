// VERO Engine Native Addon Template — Custom Physics Backend (e.g. NVIDIA PhysX 5)
// Replaces built-in Jolt Physics via VeroHostAPI::registerPhysicsBackend().
// Build: <engine_dir>\sdk\build_addon.bat main.cpp physx_provider.dll -I<PHYSX_INC> -L<PHYSX_LIB> -lPhysX_64
#include "vero_addon_api.h"

struct PhysBackendState {
    const VeroHostAPI* api = nullptr;
    bool initialized = false;
};

static int32_t pbInit(void* ud) {
    auto* st = static_cast<PhysBackendState*>(ud);
    // Initialize PxFoundation / PxPhysics / PxScene here
    st->initialized = true;
    st->api->logInfo("physx_provider", "Custom physics backend initialized");
    return 1;
}

static void pbShutdown(void* ud) {
    auto* st = static_cast<PhysBackendState*>(ud);
    st->initialized = false;
}

static void pbSyncEntities(void* /*ud*/) {
    // Sync ECS entities via st->api->getEntityCount / getPosition / getScale / getCustomComponentJson
}

static void pbResetAllBodies(void* /*ud*/) {}

static void pbStep(void* /*ud*/, float /*dt*/) {
    // Step PxScene->simulate(dt) + fetchResults(true), then write transforms back via setPosition/setRotation
}

static VeroAddonRaycastHit pbRaycast(void* /*ud*/, VeroAddonVec3 /*o*/, VeroAddonVec3 /*d*/, float /*maxD*/) {
    VeroAddonRaycastHit hit{};
    return hit;
}

static VeroAddonRaycastHit pbSphereCast(void* /*ud*/, VeroAddonVec3 /*o*/, VeroAddonVec3 /*d*/, float /*r*/, float /*maxD*/) {
    VeroAddonRaycastHit hit{};
    return hit;
}

static void pbAddForce(void* /*ud*/, uint32_t /*entityId*/, VeroAddonVec3 /*force*/) {}
static void pbSetVelocity(void* /*ud*/, uint32_t /*entityId*/, VeroAddonVec3 /*vel*/) {}

extern "C" {

VERO_ADDON_EXPORT void* vero_addon_init(const VeroHostAPI* api, void* prevState) {
    auto* st = prevState ? static_cast<PhysBackendState*>(prevState) : new PhysBackendState{};
    st->api = api;

    VeroPhysicsBackendVTable vt{};
    vt.structSize = sizeof(VeroPhysicsBackendVTable);
    vt.name = "CustomPhysXBackend";
    vt.userData = st;
    vt.init = pbInit;
    vt.shutdown = pbShutdown;
    vt.syncEntities = pbSyncEntities;
    vt.resetAllBodies = pbResetAllBodies;
    vt.step = pbStep;
    vt.raycast = pbRaycast;
    vt.sphereCast = pbSphereCast;
    vt.addForce = pbAddForce;
    vt.setVelocity = pbSetVelocity;

    if (api->registerPhysicsBackend) {
        api->registerPhysicsBackend(api->engineCtx, &vt);
    }
    return st;
}

VERO_ADDON_EXPORT void vero_addon_update(const VeroHostAPI* /*api*/, void* /*state*/, float /*dt*/) {}

VERO_ADDON_EXPORT void* vero_addon_unload(const VeroHostAPI* /*api*/, void* state, int32_t isHotReload) {
    if (isHotReload) return state;
    delete static_cast<PhysBackendState*>(state);
    return nullptr;
}

} // extern "C"
