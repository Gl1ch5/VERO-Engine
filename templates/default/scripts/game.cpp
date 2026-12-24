// VERO Engine v0.5.0 — C++ Hot-Reload Game Module Example
#include "vero_api.h"
#include <cstdlib>

struct DemoGameState {
    uint32_t ticks;
    float elapsed;
    uint32_t reloadCount;
};

extern "C" VERO_GAME_EXPORT void* vero_game_init(const VeroEngineAPI* api, void* prevState) {
    DemoGameState* st = static_cast<DemoGameState*>(prevState);
    if (!st) {
        st = static_cast<DemoGameState*>(std::malloc(sizeof(DemoGameState)));
        st->ticks = 0;
        st->elapsed = 0.0f;
        st->reloadCount = 0;
        if (api && api->logInfo) api->logInfo("game.dll initialized (fresh state)");
    } else {
        st->reloadCount++;
        if (api && api->logInfo) api->logInfo("game.dll hot-reloaded (state preserved)");
    }
    return st;
}

extern "C" VERO_GAME_EXPORT void vero_game_update(const VeroEngineAPI* api, void* state, float dt) {
    auto* st = static_cast<DemoGameState*>(state);
    if (!st || !api) return;
    st->ticks++;
    st->elapsed += dt;
}

extern "C" VERO_GAME_EXPORT void* vero_game_unload(const VeroEngineAPI* api, void* state) {
    if (api && api->logInfo) api->logInfo("game.dll unloading (preserving state)...");
    return state;
}
