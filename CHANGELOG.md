## [0.6.2] - 2026-12-25
### Fixed — Stabilization & Expert Audit Pass
- **VERO Studio & Play Mode Lifecycle**:
  - Bound `g_ecsPtr` / `g_projPtr` before the main loop so VERO Studio opens immediately without `--play`.
  - Studio now starts in `PlayState::Stopped` (`--play` starts in `Playing`), syncs editor edits continuously while `Stopped`/`Paused`, wires `onStepFrame` / `onExportBuild` / `onSpawnPrefab`, preserves player position on `Pause` → `Resume`, and calls `physicsWorld.resetAllBodies()` on `Stop` to eliminate stale Jolt bodies/velocities.
- **Vulkan Renderer, GPU Profiler & RT Acceleration**:
  - Eliminated Vulkan fence deadlock by moving `vkResetFences` from before `vkAcquireNextImageKHR` to immediately before `vkQueueSubmit`.
  - Fixed ImGui viewport descriptor UAF by deferring viewport resize (`requestViewportResize` / `applyPendingViewportResize`) to frame start before `getViewportTextureId()`.
  - Fixed GPU timestamp query count (`16` → `9`), added `timestampComputeAndGraphics` check and destructor cleanup, removed duplicate synchronous `buildTlas()` in `syncSceneToGpu()`, and freed one-shot `VkCommandBuffer` in `rt_accel.hpp`.
- **Path Tracing & Compute Shaders**:
  - Fixed `#ifdef USE_HW_RT` → `#ifdef AETHER_USE_HW_RT` in `common.glsl` (restoring 256 bindless textures in HW-RT mode).
  - Fixed water/glass Total Internal Reflection `NaN` in `gbuffer.comp` and non-linear `ndcDepth` for glass-to-sky.
  - Fixed `pathtrace.comp` energy conservation (`(1.0 - F)` on secondary NEE, Smith G + GGX specular weight, Russian Roulette before throughput clamp) and removed untraced `sampleSkyHemisphere` indoor sky-leak tail.
  - Added `isnan`/`isinf` sanitization in `pt_denoise.comp` and `auto_exposure.comp`, `jointCount > 0` + inverse-transpose normal transform in `skinning.comp`, and depth `softFade` in `particle.frag`.
- **Scene, Prefabs, Blockout, CSG & glTF**:
  - Restored `data->skins` and `data->animations` parsing on the success path of `gltf_loader.hpp`.
  - Mapped all 11 Blockout primitives (`box`, `sphere`, `cylinder`, `plane`, `ramp`, `wedge`, `stairs`, `arch`, `doorframe`, `pillar`, `capsule`), propagated runtime primitive/mesh type changes, synced root CSG entities to `scene.objects`, expanded multi-entity `.vprefab` hierarchies with remapped UIDs/parents, stopped re-dirtying unchanged scenes, and preserved `FreeCam` `gameMode`, `AudioSource.loop`, and `WorldEnvironment.autoExposure` across JSON round-trips.
  - Replaced destructive `remove` with `.bak` backup/restore in `saveVScene` and `save_system.hpp`.
- **Modules, Scripting, Security, Launcher & Packaging**:
  - Registered `FluidSimModule`, `SteamAudioModule`, `WeatherModule`, and `PhysicsGrabberModule` in `main_win32.cpp`; wired `Save`, `Sequencer`, `Fluid`, `Weather`, `Grabber`, `Player.setPosition`, and `Input.isKeyJustPressed` in QuickJS with 64 MB memory / 1 MB stack limits and one-time global binding.
  - Fixed `JoltPhysicsBackend` `VehicleConstraint` & `bodyRawToEntity` cleanup on entity deletion, `VehicleArcadeModule` `turnRate` (`95.0 deg/s`), honest `SteamAudioModule::usedSteamAudio`, smooth vertex normals in `XpbdClothSolver`, `dt <= 0` guard in `XpbdRopeSolver`, and `AudioSystem` voice cleanup.
  - Hardened `agent_server.hpp` (localhost CORS, `/fonts/` traversal check for `\` and `:`, honest `batch` `ok`), `export_build.hpp` & `package_release.py` (strict pre/post artifact validation), smoke-test exit codes (`g_exitCode`, `projectLoadFailed`), raw benchmark frametimes, and `VeroLauncher` UI (`callNative`, `tab-templates`/`tab-learn`, XSS escaping).

## [0.6.1] - 2026-12-25
### Added
- **VERO Studio Docking Editor (`engine/src/vero_studio_ui.hpp`)**: Full Dear ImGui `docking` workspace (Hierarchy, Viewport, Inspector, Content Browser, Console, Sequencer, Toolbar) styled with Obsidian Mono v2.3 (0% saturation, custom vector icons, zero emojis), debounced 150ms viewport resize, LMB picking, Local/World + Ctrl-snapping ImGuizmo, default editor launch without `--play` (`0.0 ms` overhead with `--play`).
- **Fluid Simulation & Buoyancy (`engine/modules/fluid_sim/`)**: 4 Vulkan compute shaders (`fluid_advect.comp`, `fluid_divergence.comp`, `fluid_pressure.comp`, `fluid_gradient.comp`) with vorticity confinement, obstacle flow, Beer-Lambert absorption, DLSS RR `ReactiveMask`, and multi-point `BuoyancyComponent`.
- **Steam Audio & ImpactAudio (`engine/modules/steam_audio/`)**: Dynamic `phonon.dll` C API loader with `miniaudio.h` fallback, HRTF, occlusion/transmission using CPU-only `.vmat` `acoustic` & `surfaceType` (keeping `GpuMaterial` at 80 B), and Jolt contact impact audio + water splash/turbulence.
- **Dynamic Weather (`engine/modules/weather/`), XPBD Cloth (`xpbd_cloth.hpp`) & Physics Grabber (`engine/modules/physics_grabber/`)**: `weather_rain.comp`, roof-checked surface wetness, 2D XPBD cloth with wind & `breakTension` tearing for ropes/cloth, and Half-Life 2 style `Grabber` JS API wired into `templates/first_person`.
- **Skeletal Animation (`skinning.comp` + `gltf_loader.hpp`)**: `JOINTS_0`/`WEIGHTS_0`, skins, animation clips, GPU compute skinning + previous-frame Object Motion Vectors + BLAS refit + `Animator` component & JS API.
- **Camera Sequencer (`.vseq`), Save/Load (`save_system.hpp`) & Export Build (`export_build.hpp`)**: Catmull-Rom + quaternion `slerp` cutscene tracks, `%APPDATA%\VeroEngine\saves\<project>\` JSON slots, and standalone `--play` build exporter.
- **VERO Studio Live Path Tracing Viewport & UI Fixes**: Docked `Environment` (right, alongside `Inspector`) and `GPU Profiler` (bottom, alongside `Console`/`Sequencer`) with zero overlap, compact tabless `Toolbar`, opaque floating windows, live `ImGui::Image` viewport bound to `postprocess.comp` output with safe `SHADER_READ_ONLY_OPTIMAL` barriers + 150ms debounced resize (`slDLSSDGetOptimalSettings`), real `vkCmdWriteTimestamp` + `dt` FPS/CPU/GPU telemetry, and default `40×0.5×40 m` dark grid floor.
- **Godot-Style `WorldEnvironment` & Smooth Blending**: Dedicated `WorldEnvironment` entity with 6 collapsible sections (Sky & Demo HDRI `kloofendal_48d_partly_cloudy_puresky_2k.hdr`, Sun, Tonemapping & Camera, Glow/Bloom & Fog, Weather, Ambient/Reflections + `.venv` save), `EnvironmentVolume` + `WorldEnvironmentBlender` smooth `lerp`, and soft triplanar / 2-layer material blending in `common.glsl`.
- **`GameMode` & `PlayerStart`**: `PlayerStart` spawner entity (`tag`, `isPrimary`), Toolbar `GameMode` selector (`FirstPerson`, `Vehicle`, `FreeCam`, `Custom`), automatic spawn & cursor capture on `Play`/`--play`, and full scene restore on `Stop`.
- **CSG Modeling Module (`engine/modules/csg/`)**: Self-contained BSP-CSG solver (`CSGBox`, `CSGCylinder`, `CSGSphere`, `CSGTorus`, `CSGPolygon`, `CSGCombiner`; `Union`/`Subtraction`/`Intersection`), Jolt `MeshShape` collision option, and `Bake to Static Mesh` glTF `.glb` exporter.
- **11 Blockout Primitives, Dev Materials, 7 Built-in Prefabs & `Alt + Drag` Duplication**: Parametric blockout shapes (`Cube`, `Plane`, `Sphere`, `Cylinder`, `Cone`, `Torus`, `Ramp`, `Stairs`, `Arch`, `Pipe`, `Corner`), `vero_grid_glass.vmat` (`IOR 1.5`, mask `0x02`) + `vero_grid_emissive.vmat`, 7 prefabs in `engine://prefabs/` (`door_hinged`, `window_glass`, `wall_doorway`, `wall_window`, `pillar`, `crate_physics`, `lamp_panel`), and `Alt + Drag` gizmo duplication with Undo/Redo.
- **`Welcome Gym` Interactive Template (`templates/welcome_gym/`)**: 6-zone interactive showcase (Atrium, Physics & XPBD, Water `FluidVolume`, Weather Courtyard + Vehicle, Steam Audio Room, Light/Materials/CSG) with `world_button.js`, `gym_manager.js`, `showcase.vseq`, and #1 (Recommended) placement in `VeroLauncher`.

# Changelog

## [0.6.0] - 2026-12-25

### Added
- **Physical Procedural Skybox (`Nishita` / `Rayleigh + Mie`)**: built directly into `common.glsl` & `pathtrace.comp` with `.venv` controls (`skyMode`, `sunElevation`, `sunAzimuth`, `sunIntensity`, `sunColor`, `turbidity`, `groundAlbedo`), live ImGui sliders, and HDRI fallback.
- **Triplanar / World-Space UV (`worldUV`) & VERO Grid PBR Pack**: `tools/gen_dev_textures.py` generates 6× `1024x1024` tileable PBR sets (`blue`, `dark`, `light`, `orange`, `slate`, `green`) + 6 `.vmat` files (`engine://dev_materials/vero_grid_*.vmat`).
- **Project Templates & VERO Hub Launcher v0.6.0**: added `templates/first_person/` (Unreal-style arena with Jolt cubes, XPBD rope, trigger zone, QuickJS FPS controller & `game.cpp`) and `templates/basic_sky/`. Upgraded native C++20 WebView2 `VeroLauncher.exe` with downloadable online templates, template selector on project creation, project cloning, `--play` & `--smoke-test` launch options, and Learn/Docs tab.
- **3D Spatial Audio (`miniaudio.h`)**: `engine/src/audio.hpp`, `AudioSourceComponent`, and QuickJS `Audio.play/stop/playOneShot` with headless fallback.
- **Editor Workflow**: `Play / Pause / Stop` toolbar with in-memory JSON snapshot/restore, `Ctrl+S` atomic save, `Ctrl+Z` / `Ctrl+Y` `UndoRedoStack`, `ImGuizmo` (`W`/`E`/`R`), `DebugDraw` + Show Colliders, ImGui `Console` tab, and CLI flags `--play`, `--smoke-test`, `--smoke-test-headless`, `--benchmark`.
- **Action Input & XInput**: `Input Actions` in `project.vero`, Windows `XInput` gamepad support, `simulateInput`, and QuickJS `Input.*` / `Time.*` / `Scene.*` / `Debug.*` / `Vehicle.*` + Jolt sensor trigger callbacks (`onTriggerEnter` / `onTriggerExit`) with JS exception isolation.
- **Modular Architecture & AI-First API**: `IVeroModule` / `ModuleRegistry` (`engine/src/module.hpp`), reference module `engine/modules/vehicle_arcade/`, root `AGENTS.md`, extended `AgentServer` HTTP/JSON-RPC API (`docs/API_LLM.md`), 4 JSON Schemas (`docs/schemas/`), and 8 canonical validation scenes (`tests/scenes/`).
- **Physical Camera, Independent Post-Processing & Diagnostics**: ISO/Aperture/Shutter -> EV100, bitmask toggles (`Bloom`, `Vignette`, `Chromatic Aberration`, `Film Grain`, `Lens Distortion`), `logger.hpp`, `crash_reporter.hpp`, `CMakeLists.txt`, and `scripts/build.py`.

### Fixed (Technical Audit `BUG-001`..`BUG-011`)
- `BUG-001`: Moved Fixed Timestep (`1/60s`, max 4 substeps) accumulator into the main loop.
- `BUG-002`: Preserved `baseScene`, `env`, `scatter` across `.vscene` save/load with atomic `.tmp` -> rename writes.
- `BUG-003`: Full PBR material synchronization from ECS to existing GPU materials.
- `BUG-004`: Clean removal of deactivated/deleted entities from visual scene, TLAS, and Jolt Physics.
- `BUG-005`: Full Quaternion & Parent-Child Hierarchy transform synchronization.
- `BUG-006`: Per-object `prevPosition` (`GpuObject`, 80B) for dynamic Object Motion Vectors in `gbuffer.comp`.
- `BUG-007`: Deterministic `sdt` and explicit RNG `seed` in `AgentServer::step`.
- `BUG-008`: Granular ECS `DirtyFlags` instead of unconditional full-scene reloads.
- `BUG-009`: Completely removed legacy Radiance Cascades (`radiance_cascade.comp`, `pipeRadiance`, `GpuProbe`).
- `BUG-010`: Reproducible build via `CMakeLists.txt` + `scripts/build.py`.
- `BUG-011`: Removed missing `white_hall_skylights.aether.json` fallback and added `engine://` URI resolver.


## v0.5.0 (2026-12-24)

### Engine & Renderer
- Rebranded project, executable (`VeroEngine.exe`), window titles, HUD, and logs to **VERO Engine v0.5.0**.
- Fixed NVIDIA Streamline DLL discovery (`sl.interposer.dll` loaded from executable directory or `sl_bins/`) so **DLSS Ray Reconstruction** activates by default on RTX GPUs without falling back to SVGF.
- Fixed `int(-1.0 + 0.5) == 0` bindless texture index truncation in `common.glsl` that previously overwrote material roughness and normals when no bindless texture was assigned.
- Set Streamline `pref.logLevel = sl::LogLevel::eOff` by default (`--sl-verbose` enables verbose diagnostics) and verified explicit `nativeFormat` on all 10 `sl::Resource` tags.
- Enabled full textured PBR evaluation on secondary reflection bounces (`bounce >= 1`) plus Russian Roulette path termination.
- Added dedicated `VkQueryPool` GPU timestamp profiler (`engine/src/gpu_profiler.hpp`) displayed in Dear ImGui (`F11`).

### Architecture, Projects & ECS
- Split engine and user projects (`VeroEngine.exe --project "path/to/project.vero"`).
- Added AI-friendly JSON text asset formats: `.vero`, `.vscene`, `.vmat`, `.vprefab` (with field overrides), `.venv`, and `.vscatter`.
- Added Unity/Godot-style modular ECS (`engine/src/ecs.hpp`) with 12 components (`MeshRenderer`, `Material`, `RigidBody`, `Collider`, `Vehicle`, `RopeXPBD`, `Light`, `Camera`, `Script`, `Decal`, `ParticleEmitter`, `AudioSource`) and live ImGui inspector.
- Extended HTTP/JSON API (`127.0.0.1:7777`) with ECS CRUD, `.vmat` assignment, `.vscene` saving, and HTML/CSS/JS UI event bridge.

### Physics & Dual Scripting
- Integrated **Jolt Physics v5.2.0** (`engine/src/physics/jolt_backend.hpp`) with rigid bodies, box/sphere/capsule colliders, raycasts, sphere-casts, and `VehicleConstraint`.
- Added modular `IPhysicsBackend` + `ICustomSolver` registry (`physics_world.hpp`) and custom **XPBD Rope/Cable Solver** (`xpbd_rope.hpp`, 8–16 substeps/frame, Jolt `sphereCast` floor/world collision, procedural cylinder mesh).
- Integrated **QuickJS-ng v0.8.0** (`scripting_js.hpp`) with `onStart`/`onUpdate`/`onCollision`, ECS/Transform/Input/Physics/Log/UI bindings, and `F5` / file-watcher hot-reload.
- Added **C++ Hot-Reload** (`vero_api.h`, `scripting_cpp.hpp`) loading `bin/game.dll` via temporary hot copies with `void* state` preservation.

### Launcher & Packaging
- Added Python + `pywebview` **VERO Launcher** styled strictly with **Obsidian Mono v2.3** (Projects, Engine builds, Changelogs, Settings) connected to GitHub Releases (`Gl1ch5/VERO-Engine`).
- Added `package_release.py` to package `VeroEngine-0.5.0-win64.zip`, `VeroDemo-0.5.0.zip`, and launcher release artifacts.
