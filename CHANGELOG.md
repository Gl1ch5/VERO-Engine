# Changelog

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
