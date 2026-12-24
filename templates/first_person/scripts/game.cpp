// VERO Engine v0.6.0 — Native C++ Hot-Reload Game Module (First-Person Arena)
#include <cstdint>
extern "C" {
#ifdef _WIN32
__declspec(dllexport)
#endif
void vero_game_on_init(void*) {}
#ifdef _WIN32
__declspec(dllexport)
#endif
void vero_game_on_update(void*, float) {}
}
