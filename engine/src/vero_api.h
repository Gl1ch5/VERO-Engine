#ifndef VERO_API_H
#define VERO_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
  #define VERO_GAME_EXPORT __declspec(dllexport)
#else
  #define VERO_GAME_EXPORT __attribute__((visibility("default")))
#endif

#define VERO_API_VERSION 0x000500

typedef struct VeroVec3 {
    float x, y, z;
} VeroVec3;

typedef struct VeroRaycastHit {
    int32_t hit;
    float distance;
    VeroVec3 point;
    VeroVec3 normal;
    uint32_t entityId;
} VeroRaycastHit;

typedef struct VeroEngineAPI {
    uint32_t apiVersion;
    void* engineCtx;

    // Logging
    void (*logInfo)(const char* msg);
    void (*logWarn)(const char* msg);

    // ECS Entities
    uint32_t (*findEntity)(void* ctx, const char* nameOrUid);
    uint32_t (*spawnEntity)(void* ctx, const char* name, VeroVec3 pos);
    int32_t  (*destroyEntity)(void* ctx, uint32_t entityId);

    // Transform
    VeroVec3 (*getPosition)(void* ctx, uint32_t entityId);
    void     (*setPosition)(void* ctx, uint32_t entityId, VeroVec3 pos);
    VeroVec3 (*getRotation)(void* ctx, uint32_t entityId);
    void     (*setRotation)(void* ctx, uint32_t entityId, VeroVec3 eulerDeg);

    // Input
    int32_t  (*isKeyDown)(void* ctx, int32_t vkCode);
    void     (*getMouseDelta)(void* ctx, float* dx, float* dy);

    // Physics
    VeroRaycastHit (*raycast)(void* ctx, VeroVec3 origin, VeroVec3 dir, float maxDist);
    void     (*addForce)(void* ctx, uint32_t entityId, VeroVec3 force);
    void     (*setVelocity)(void* ctx, uint32_t entityId, VeroVec3 vel);
} VeroEngineAPI;

// Functions exported by user's bin/game.dll (supports hot-reload state preservation!)
typedef void* (*VeroGameInitFn)(const VeroEngineAPI* api, void* prevState);
typedef void  (*VeroGameUpdateFn)(const VeroEngineAPI* api, void* state, float dt);
typedef void* (*VeroGameUnloadFn)(const VeroEngineAPI* api, void* state);

#ifdef __cplusplus
}
#endif

#endif // VERO_API_H
