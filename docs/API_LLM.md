# VERO Engine v0.6.2.6 — AI-First Control API (`AgentServer` / MCP Bridge)

VERO Engine exposes a local HTTP/JSON-RPC control server at `http://127.0.0.1:7777` (`POST /api/command` or alias `POST /cmd` with JSON body containing `"action"`, plus `GET /api/state`, `GET /api/objects`, `GET /api/object?id=<name>`, `GET /api/screenshot` / `GET /screenshot`, and custom addon actions via `registerAgentCommand`). All file formats have formal JSON Schemas in `docs/schemas/`.

## Simulation & Editor Control
| Action | Parameters | Description |
|---|---|---|
| `play` | — | Enter Play Mode (captures in-memory scene snapshot). |
| `pause` | — | Pause physics & script ticking. |
| `stop` | — | Stop Play Mode and restore pre-play scene snapshot. |
| `step` | `frames` (1..240), `dt` (float), `seed` (uint32) | Deterministic simulation step using exact `dt` and RNG `seed`. |
| `undo` / `redo` | — | Undo or redo the latest scene mutation via `UndoRedoStack`. |
| `saveScene` | — | Atomically save active `.vscene` (`.tmp` -> rename). |
| `loadScene` | `path` (string) | Load a `.vscene` relative to the active project. |
| `runBenchmark` | — | Capture 120 frames and export `benchmark_result.json`. |
| `batch` | `commands` (array of command objects) | Execute multiple commands sequentially in one atomic HTTP call. |

## ECS & Material Manipulation
- `createEntity`: `{ "action": "createEntity", "name": "Crate", "id": "ent_crate", "components": { ... } }`
- `destroyEntity`: `{ "action": "destroyEntity", "uid": "ent_crate" }` (or `"id": 5`)
- `duplicateEntity`: `{ "action": "duplicateEntity", "uid": "ent_crate" }`
- `getEntity`: `{ "action": "getEntity", "uid": "ent_crate" }`
- `setComponent` / `updateMaterial`: `{ "action": "setComponent", "uid": "ent_crate", "components": { "Material": { "roughness": 0.2 } } }`

## Input, Camera & Telemetry
- `simulateInput`: `{ "action": "simulateInput", "action": "Jump", "frames": 3 }`
- `setCameraTransform`: `{ "action": "setCameraTransform", "position": [0, 2, 5], "yaw": 0, "pitch": -0.1, "fov": 74 }`
- `getGpuTimings`: returns `gbufferMs`, `pathtraceMs`, `reconMs`, `postMs`.
- `getPhysicsState`: returns `entityCount`, `playState`.
- `getConsoleLogs`: returns the latest 64 ring-buffer entries from `vero::Logger`.
- `GET /screenshot`: captures live framebuffer BMP (supports pass overrides for AOV inspection).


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
