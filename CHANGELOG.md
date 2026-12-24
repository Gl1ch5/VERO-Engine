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
