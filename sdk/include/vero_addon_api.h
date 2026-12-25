#ifndef VERO_ADDON_API_H
#define VERO_ADDON_API_H

/*
 * VERO Engine v0.6.2.6 — Native Addon C ABI SDK
 *
 * Versioned flat C function-pointer ABI guaranteeing binary compatibility
 * across VERO Engine updates without recompiling project addons.
 *
 * Place compiled DLLs inside:
 *   <project>/addons/<addon_id>/<addon_id>.dll
 * alongside <project>/addons/<addon_id>/addon.json ("type": "native" or "hybrid").
 */

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
  #define VERO_ADDON_EXPORT __declspec(dllexport)
#else
  #define VERO_ADDON_EXPORT __attribute__((visibility("default")))
#endif

#define VERO_ADDON_API_VERSION 0x00060206u

/* ---- Math & Primitive Types ---- */

typedef struct VeroAddonVec3 {
    float x, y, z;
} VeroAddonVec3;

typedef struct VeroAddonQuat {
    float x, y, z, w;
} VeroAddonQuat;

typedef struct VeroAddonMat4 {
    float m[16]; /* Column-major 4x4 matrix */
} VeroAddonMat4;

typedef struct VeroAddonRaycastHit {
    int32_t hit;
    float distance;
    VeroAddonVec3 point;
    VeroAddonVec3 normal;
    uint32_t entityId;
} VeroAddonRaycastHit;

typedef struct VeroAddonCameraState {
    VeroAddonVec3 position;
    float yaw;
    float pitch;
    float fovDeg;
    VeroAddonVec3 forward;
    VeroAddonVec3 right;
    VeroAddonVec3 up;
} VeroAddonCameraState;

typedef struct VeroAddonMaterialParams {
    VeroAddonVec3 albedo;
    float roughness;
    float metallic;
    float transmission; /* [0.5..1.5] glass, >1.5 path-traced dielectric water */
    float ior;          /* 1.5 glass, 1.333 water */
    float emissiveStrength;
    VeroAddonVec3 emissiveColor;
} VeroAddonMaterialParams;

/* ---- Subsystem Override: Physics Backend (e.g. NVIDIA PhysX) ---- */

typedef struct VeroPhysicsBackendVTable {
    uint32_t structSize;
    const char* name; /* e.g. "NVIDIA PhysX 5" */
    void* userData;

    int32_t (*init)(void* userData);
    void    (*shutdown)(void* userData);
    void    (*syncEntities)(void* userData);
    void    (*resetAllBodies)(void* userData);
    void    (*step)(void* userData, float dt);
    VeroAddonRaycastHit (*raycast)(void* userData, VeroAddonVec3 origin, VeroAddonVec3 dir, float maxDist);
    VeroAddonRaycastHit (*sphereCast)(void* userData, VeroAddonVec3 origin, VeroAddonVec3 dir, float radius, float maxDist);
    void    (*addForce)(void* userData, uint32_t entityId, VeroAddonVec3 force);
    void    (*setVelocity)(void* userData, uint32_t entityId, VeroAddonVec3 vel);
} VeroPhysicsBackendVTable;

/* ---- Custom Physics Solver Slot (runs alongside active PhysicsBackend) ---- */

typedef struct VeroCustomSolverVTable {
    uint32_t structSize;
    const char* name; /* e.g. "CustomClothSolver" or "DestructionSolver" */
    void* userData;

    void (*step)(void* userData, float dt);
} VeroCustomSolverVTable;

/* ---- Vulkan Render & Compute Bridge (e.g. Niagara-like GPU VFX) ---- */

typedef struct VeroVulkanContext {
    uint32_t structSize;
    void* vkInstance;          /* VkInstance */
    void* vkPhysicalDevice;    /* VkPhysicalDevice */
    void* vkDevice;            /* VkDevice */
    void* vkGraphicsQueue;     /* VkQueue */
    uint32_t graphicsQueueFamily;
    void* vkGetDeviceProcAddr; /* PFN_vkGetDeviceProcAddr */

    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;

    void* imgHdrOutput;        /* VkImage (HDR output before postprocess) */
    void* imgHdrOutputView;    /* VkImageView */
    void* imgDepth;            /* VkImage */
    void* imgDepthView;        /* VkImageView */
    void* imgGBufferAlbedo;    /* VkImage */
    void* imgGBufferAlbedoView;/* VkImageView */
    void* imgGBufferNormal;    /* VkImage */
    void* imgGBufferNormalView;/* VkImageView */
    void* uboSceneBuffer;      /* VkBuffer (SceneUBO, 432 bytes) */
    void* tlasHandle;          /* VkAccelerationStructureKHR (or NULL if SW-RT) */
} VeroVulkanContext;

typedef struct VeroRenderFrameInfo {
    uint32_t structSize;
    void* vkCommandBuffer;     /* VkCommandBuffer (active frame recording buffer) */
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    uint64_t frameIndex;
    float elapsedTime;
    float deltaTime;
    VeroAddonMat4 currViewProj;
    VeroAddonMat4 prevViewProj;
    VeroAddonCameraState camera;
} VeroRenderFrameInfo;

typedef struct VeroRenderHookVTable {
    uint32_t structSize;
    const char* name; /* e.g. "NiagaraVfxAddon" */
    void* userData;

    /* Called before G-Buffer pass: ideal for GPU compute particle/fluid simulation */
    void (*onComputePrePass)(void* userData, const VeroRenderFrameInfo* frame);
    /* Called after Path Tracing + Denoise, alongside built-in VfxPass, before PostProcess */
    void (*onVfxPass)(void* userData, const VeroRenderFrameInfo* frame);
    /* Called after PostProcess */
    void (*onPostPass)(void* userData, const VeroRenderFrameInfo* frame);
} VeroRenderHookVTable;

/* ---- Custom AgentServer HTTP Command Callback ---- */
/* Return number of bytes written into outJsonBuf (NUL-terminated JSON object). */
typedef int32_t (*VeroAgentCmdFn)(
    void* userData,
    const char* paramsJson,
    char* outJsonBuf,
    int32_t outJsonBufSize
);

/* ---- Host API Table provided to every Native Addon ---- */

typedef struct VeroHostAPI {
    uint32_t apiVersion;
    uint32_t structSize;
    void* engineCtx;

    /* Logging */
    void (*logInfo)(const char* tag, const char* msg);
    void (*logWarn)(const char* tag, const char* msg);
    void (*logError)(const char* tag, const char* msg);

    /* Timing & Paths */
    double   (*getElapsedTime)(void* ctx);
    uint64_t (*getFrameIndex)(void* ctx);
    int32_t  (*getProjectRoot)(void* ctx, char* outBuf, int32_t bufSize);
    int32_t  (*getEngineRoot)(void* ctx, char* outBuf, int32_t bufSize);

    /* ECS Entities (NOTE: scale == half-extents for box, x=radius for sphere/cylinder) */
    uint32_t (*findEntity)(void* ctx, const char* nameOrUid);
    uint32_t (*spawnEntity)(void* ctx, const char* name, VeroAddonVec3 pos);
    int32_t  (*destroyEntity)(void* ctx, uint32_t entityId);
    uint32_t (*getEntityCount)(void* ctx);
    uint32_t (*getEntityIdAt)(void* ctx, uint32_t index);
    int32_t  (*getEntityName)(void* ctx, uint32_t entityId, char* outBuf, int32_t bufSize);

    /* Transform */
    VeroAddonVec3 (*getPosition)(void* ctx, uint32_t entityId);
    void          (*setPosition)(void* ctx, uint32_t entityId, VeroAddonVec3 pos);
    VeroAddonVec3 (*getRotation)(void* ctx, uint32_t entityId);
    void          (*setRotation)(void* ctx, uint32_t entityId, VeroAddonVec3 eulerDeg);
    VeroAddonVec3 (*getScale)(void* ctx, uint32_t entityId);
    void          (*setScale)(void* ctx, uint32_t entityId, VeroAddonVec3 halfExtents);
    void          (*updateHierarchy)(void* ctx);

    /* Materials & Custom Components (auto-serialized to .vscene) */
    int32_t (*setMaterialParams)(void* ctx, uint32_t entityId, const VeroAddonMaterialParams* mat);
    int32_t (*getCustomComponentJson)(void* ctx, uint32_t entityId, const char* compType, char* outBuf, int32_t bufSize);
    int32_t (*setCustomComponentJson)(void* ctx, uint32_t entityId, const char* compType, const char* jsonStr);

    /* Input & Camera */
    int32_t (*isKeyDown)(void* ctx, int32_t vkCode);
    void    (*getMouseDelta)(void* ctx, float* dx, float* dy);
    void    (*getCameraState)(void* ctx, VeroAddonCameraState* outCam);

    /* Physics */
    VeroAddonRaycastHit (*raycast)(void* ctx, VeroAddonVec3 origin, VeroAddonVec3 dir, float maxDist);
    VeroAddonRaycastHit (*sphereCast)(void* ctx, VeroAddonVec3 origin, VeroAddonVec3 dir, float radius, float maxDist);
    void                (*addForce)(void* ctx, uint32_t entityId, VeroAddonVec3 force);
    void                (*setVelocity)(void* ctx, uint32_t entityId, VeroAddonVec3 vel);

    /* Subsystem Overrides & Extension Hooks */
    int32_t (*registerPhysicsBackend)(void* ctx, const VeroPhysicsBackendVTable* backend);
    int32_t (*registerCustomSolver)(void* ctx, const VeroCustomSolverVTable* solver);
    int32_t (*getVulkanContext)(void* ctx, VeroVulkanContext* outVk);
    int32_t (*registerRenderHook)(void* ctx, const VeroRenderHookVTable* hook);
    int32_t (*registerAgentCommand)(void* ctx, const char* actionName, VeroAgentCmdFn fn, void* userData);
} VeroHostAPI;

/* ---- Required / Optional DLL Entry Points ---- */

typedef struct VeroAddonInfo {
    uint32_t structSize;
    uint32_t minApiVersion;
    const char* id;
    const char* name;
    const char* version;
    const char* author;
} VeroAddonInfo;

typedef void  (*VeroAddonGetInfoFn)(VeroAddonInfo* outInfo);
typedef void* (*VeroAddonInitFn)(const VeroHostAPI* api, void* prevState);
typedef void  (*VeroAddonUpdateFn)(const VeroHostAPI* api, void* state, float dt);
typedef void* (*VeroAddonUnloadFn)(const VeroHostAPI* api, void* state, int32_t isHotReload);

#ifdef __cplusplus
}
#endif

#endif /* VERO_ADDON_API_H */
