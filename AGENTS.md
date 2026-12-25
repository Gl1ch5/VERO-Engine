# AGENTS.md — VERO Engine v0.6.2.6 AI Agent Development Guide

VERO Engine is a **Pure Hardware Path Tracing** C++20 game engine (`Vulkan 1.2+`, `VK_KHR_ray_query`, `NVIDIA Streamline SDK v2.14.16` DLSS Ray Reconstruction, `Jolt Physics`, `XPBD Ropes`, `QuickJS-ng`, `miniaudio`).

## Architectural Invariants (Never Violate)
1. **Pure Path Tracing Only:** Never add hybrid rasterization passes, baked lightmaps, or legacy Radiance Cascades.
2. **Struct Alignment:** Keep `GpuObject` (80B), `GpuMaterial` (80B), `GpuLight` (64B), and `SceneUBO` (432B) strictly synchronized between `engine/src/math_types.hpp` and `engine/shaders/common.glsl`.
3. **Zero Static Jitter:** Compute `MotionVectors` from unjittered `currViewProj`, `prevViewProj`, and `GpuObject::prevPos_pad`.
4. **Target Hardware:** RTX 3070 Laptop 8 GB — 1920×1080, DLSS Quality, 1 SPP, 2 Bounces, 60 FPS.

## Mandatory Prototyping Rule (VERO Grid)
When building test scenes, arenas, or prototypes, **always** assign the built-in `engine://dev_materials/vero_grid_*.vmat` materials (which use `worldUV: true` for distortion-free `1.0M` world-space tiling) instead of flat untextured colors:
- `engine://dev_materials/vero_grid_dark.vmat` — Floors, roads, ground surfaces.
- `engine://dev_materials/vero_grid_light.vmat` — Walls, ceilings, architectural shells.
- `engine://dev_materials/vero_grid_orange.vmat` — Ramps, stairs, triggers, hazards, interactive platforms.
- `engine://dev_materials/vero_grid_blue.vmat` — Dynamic physics cubes, interactive props, accents.
- `engine://dev_materials/vero_grid_slate.vmat` — Pillars, structural beams, machinery, vehicles.
- `engine://dev_materials/vero_grid_green.vmat` — Safe zones, goal areas, nature placeholders.

## Repository Map
- `engine/src/` — Core engine headers (`math_types.hpp`, `ecs.hpp`, `project_system.hpp`, `scene.hpp`, `vk_renderer.hpp`, `streamline_bridge.hpp`, `scripting_js.hpp`, `agent_server.hpp`, `audio.hpp`, `input_system.hpp`, `debug_draw.hpp`, `module.hpp`, `logger.hpp`, `crash_reporter.hpp`, `undo_redo.hpp`, `main_win32.cpp`).
- `engine/modules/<name>/` — Pluggable feature modules (`module.json` + header implementing `vero::IVeroModule`). Reference: `engine/modules/vehicle_arcade/`.
- `engine/shaders/` — GLSL 4.60 compute & VFX shaders (`common.glsl`, `gbuffer.comp`, `pathtrace.comp`, `pt_denoise.comp`, `postprocess.comp`, `auto_exposure.comp`, `volumetric_fog.comp`, `particle.{vert,frag}`).
- `engine/assets/dev_textures/` & `dev_materials/` — Generated 1024×1024 VERO Grid PBR sets (regenerate via `python3 tools/gen_dev_textures.py`).
- `templates/` — Starter project templates (`first_person`, `basic_sky`, `default`).
- `launcher/` — Native C++20 Win32 + WebView2 Hub (`vero_launcher.cpp`, `vero_updater.cpp`, `ui/`, `installer/`).
- `docs/schemas/` — JSON Schemas for `project.vero`, `.vscene`, `.vmat`, `.venv`.
- `docs/API_LLM.md` — HTTP/JSON-RPC AI-First control API on `http://127.0.0.1:7777`.
- `tests/` — Headless integration test suite (`tests/test_vero_v060.cpp`) and 8 canonical validation scenes (`tests/scenes/`).

## Adding a New Module
1. Create `engine/modules/<my_module>/module.json` with `name`, `version`, `header`, and `components`.
2. Implement `class MyModule : public vero::IVeroModule` in `engine/modules/<my_module>/<my_module>.hpp`.
3. Register custom component data inside `Entity::customComponents` (auto-serialized to `.vscene`).
4. Register the module in `g_modules.registerModule(...)` in `main_win32.cpp` and bind JS helpers in `scripting_js.hpp` if needed.
5. Run `python3 scripts/build.py` — the build script auto-discovers `engine/modules/*/module.json`.

## Build & Verification Commands
```bash
# 1. Regenerate VERO Grid PBR textures (if modified)
python3 tools/gen_dev_textures.py

# 2. Full reproducible Windows x64 build (shaders + VeroEngine.exe + VeroLauncher.exe + VeroUpdater.exe + game.dll)
python3 scripts/build.py

# 3. Smoke-test on Windows (GPU) or headless
VeroEngine.exe --project templates/first_person/project.vero --smoke-test
VeroEngine.exe --project templates/first_person/project.vero --smoke-test-headless

# 4. Package release archives
python3 package_release.py
```


## v0.6.1 Modules & Studio Systems
- **VERO Studio Editor (`engine/src/vero_studio_ui.hpp`)**: Full Dear ImGui Docking workspace styled in Obsidian Mono v2.3 (`#090909`..`#252525`, zero emojis, vector icons), opens by default without `--play` (`0.0 ms` overhead with `--play`).
- **`engine/modules/fluid_sim/`**: 2D/2.5D GPU Navier-Stokes / Shallow Water compute shaders (`fluid_advect.comp`, `fluid_divergence.comp`, `fluid_pressure.comp`, `fluid_gradient.comp`), DLSS RR `ReactiveMask`, and multi-point `BuoyancyComponent`.
- **`engine/modules/steam_audio/`**: Dynamic `phonon.dll` C API bridge with HRTF, occlusion/transmission (CPU-only `.vmat` `acoustic` & `surfaceType`), path-traced reverb, `ImpactAudio`, and clean `miniaudio.h` fallback.
- **`engine/modules/weather/`**: Dynamic rain, auto-wetness with roof-occlusion raycheck, wind, `weather_rain.comp`, and `FluidVolume` raindrop ripples.
- **`engine/modules/physics_grabber/`**: Half-Life 2 style spring-damped carry/rotate/throw (`Grabber.tryGrab`, `Grabber.release`, `Grabber.throw`).
- **XPBD Cloth (`xpbd_cloth.hpp`) & Tearable Ropes**: 2D cloth grids + `breakTension` tearing.
- **glTF Skeletal Animation (`skinning.comp`)**: `JOINTS_0`/`WEIGHTS_0`, skins, animation clips, GPU compute skinning + BLAS refit + previous-frame Object Motion Vectors + `Animator.play/stop`.
- **Camera Sequencer (`.vseq`), Save/Load (`Save.*`), Export Build (`export_build.hpp`)**.


## VERO Studio v0.6.1 Additions (WorldEnvironment, GameMode, CSG, Prefabs & Welcome Gym)
- **Live Path Tracing Viewport & Real Profiler:** `ImGui::Image` binds `postprocess.comp` output (`imgFinal`, `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`) with debounced 150 ms resize (`slDLSSDGetOptimalSettings`), docked `Environment` (right) & `GPU Profiler` (bottom) tabs, compact no-tab-bar `Toolbar`, and real `vkCmdWriteTimestamp` pass timings + smoothed `dt` FPS/CPU ms.
- **`WorldEnvironment` & `EnvironmentVolume`:** Godot-style scene entity managing Sky & HDRI (`engine://hdri/kloofendal_48d_partly_cloudy_puresky_2k.hdr`), Sun, Tonemapping (`AgX / ACES / PBR Neutral / Reinhard`), Bloom/Fog, Weather, GI/Reflections, with smooth `WorldEnvironmentBlender` interpolation (`blendTime`, `blendDistance`) and soft triplanar `worldUV` blending in `common.glsl`.
- **`GameMode` & `PlayerStart`:** Toolbar & `.vscene` selector (`FirstPerson`, `Vehicle`, `FreeCam`, `Custom`) spawning at primary `PlayerStart` on `Play` / `--play` and restoring the pre-Play scene snapshot on `Stop`.
- **CSG Module (`engine/modules/csg/`):** BSP-CSG solver supporting `CSGCombiner`, `CSGBox`, `CSGCylinder`, `CSGSphere`, `CSGTorus`, `CSGPolygon` with `Union`, `Subtraction`, `Intersection`, `useCollision` (Jolt `MeshShape`), and `Bake to Static Mesh` (`.glb`).
- **Blockout Primitives & Built-in Prefabs (`engine://prefabs/`):** 11 blockout shapes (`Cube`, `Plane`, `Sphere`, `Cylinder`, `Cone`, `Torus`, `Ramp`, `Stairs`, `Arch`, `Pipe`, `Corner`), 8 `engine://dev_materials/` (`blue`, `dark`, `light`, `orange`, `slate`, `green`, `glass`, `emissive`), 7 prefabs (`door_hinged`, `window_glass`, `wall_doorway`, `wall_window`, `pillar`, `crate_physics`, `lamp_panel`), and `Alt + Drag` gizmo duplication.
- **Starter Template `Welcome Gym` (`templates/welcome_gym/`):** 6-zone interactive showcase gym + updated 40×40 m `Basic Sky`.


## v0.6.2.6 Portable Addons, Native C ABI SDK & Modular Agent Docs
- **Modular Agent Docs (`docs/agent/`)**: Start with `docs/agent/00_INDEX.md` and read only the targeted file (`01_ENGINE_INVARIANTS.md` .. `05_AGENT_PLAYBOOK.md`) to save context tokens.
- **Update-Safe Project Addons (`<project>/addons/<id>/`)**: `AddonManager` (`engine/src/addon_manager.hpp`) loads both QuickJS script addons (`index.js`) and multiple Native C++ DLL addons (`<id>.dll`) with hot-reload.
- **Native C ABI v2 (`sdk/include/vero_addon_api.h`)**: Versioned `VeroHostAPI` supporting ECS, custom `.vscene` components, primary physics backend replacement (`registerPhysicsBackend` — e.g. NVIDIA PhysX), custom physics solvers (`registerCustomSolver`), Vulkan Render/Compute Bridge (`getVulkanContext` + `registerRenderHook` for Niagara-like GPU VFX), and custom `AgentServer` HTTP commands (`registerAgentCommand`).
- **One-Command Native Build**: `sdk/build_addon.bat <src.cpp> <out.dll>` auto-detects VERO Launcher's managed Zig C++ toolchain (`%LOCALAPPDATA%\VERO\toolchain\zig\zig.exe`), `zig`, `clang++`, or MSVC `cl.exe`.
