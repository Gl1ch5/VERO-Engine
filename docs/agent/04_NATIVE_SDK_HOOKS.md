# 04 — Native C++ Addons SDK (`vero_addon_api.h`)

When VERO Engine lacks a heavy native subsystem (e.g., **NVIDIA PhysX**, custom vehicle/destruction physics, **Niagara-like GPU particle VFX**, AI navigation, or custom audio), build it as a **Native DLL Addon** inside `<project>/addons/<id>/`.
Native addons use a versioned C ABI (`VERO_ADDON_API_VERSION = 0x00060206`), survive engine updates untouched, and support **hot-reload with state preservation**.

## 1. Directory & `addon.json`
```text
<project>/addons/my_vfx/
  addon.json
  main.cpp
  my_vfx.dll
  shaders/          (optional compiled .spv shaders)
```
```json
{
  "format": "vero.addon",
  "id": "my_vfx",
  "name": "My GPU VFX",
  "version": "1.0.0",
  "type": "native",
  "category": "Rendering",
  "description": "Custom Vulkan compute particle system",
  "entry": "addons/my_vfx/my_vfx.dll",
  "source": "addons/my_vfx/main.cpp"
}
```
Enable `"id": "my_vfx", "enabled": true, "embedded": true` in `<project>/addons/manifest.json`.

## 2. One-Command Build
```bat
"<ENGINE_DIR>\sdk\build_addon.bat" "<PROJECT_DIR>\addons\my_vfx\main.cpp" "<PROJECT_DIR>\addons\my_vfx\my_vfx.dll"
```
`build_addon.bat` automatically uses:
1. VERO Launcher's managed Zig C++ (`%LOCALAPPDATA%\VERO\toolchain\zig\zig.exe`)
2. `zig` in `PATH`
3. `clang++` in `PATH`
4. MSVC `cl.exe` in `PATH`

Pass extra include/lib flags after the output path (e.g., `-I<PHYSX_INC> -L<PHYSX_LIB> -lPhysX_64`).

## 3. Core Capabilities in `VeroHostAPI` (`sdk/include/vero_addon_api.h`)
- **ECS & Custom Components**: `findEntity`, `spawnEntity`, `destroyEntity`, `getEntityCount/IdAt/Name`, `get/setPosition/Rotation/Scale`, `updateHierarchy`, `setMaterialParams`, `get/setCustomComponentJson` (auto-saved to `.vscene`!).
- **Replace Primary Physics Engine (e.g. NVIDIA PhysX)**:
  - Call `api->registerPhysicsBackend(api->engineCtx, &vtable)` with `VeroPhysicsBackendVTable` (`init`, `shutdown`, `syncEntities`, `resetAllBodies`, `step`, `raycast`, `sphereCast`, `addForce`, `setVelocity`). Replaces built-in Jolt cleanly.
  - Template: `sdk/templates/native_physx_provider/main.cpp`.
- **Add Custom Physics Solver (runs alongside Jolt)**:
  - Call `api->registerCustomSolver(api->engineCtx, &solverVTable)` (`VeroCustomSolverVTable`).
- **Vulkan Render & Compute Bridge (Niagara-like GPU VFX)**:
  - Call `api->getVulkanContext(api->engineCtx, &vkCtx)` to retrieve `VkInstance`, `VkPhysicalDevice`, `VkDevice`, `VkQueue`, `vkGetDeviceProcAddr`, `imgHdrOutputView`, `imgDepthView`, `imgGBufferAlbedoView`, `imgGBufferNormalView`, `uboSceneBuffer`, and `tlasHandle`.
  - Register `VeroRenderHookVTable` via `api->registerRenderHook(...)`:
    - `onComputePrePass(ud, frame)` — GPU compute simulation before G-Buffer.
    - `onVfxPass(ud, frame)` — draw VFX/particles into HDR buffer before tonemapping.
    - `onPostPass(ud, frame)` — post-processing after tonemapping.
  - Template: `sdk/templates/native_vfx_hook/main.cpp`.
- **Custom HTTP Agent Commands**:
  - Call `api->registerAgentCommand(api->engineCtx, "myAction", callback, userData)` to expose live debugging/testing hooks on `POST http://127.0.0.1:7777/api/command`.
