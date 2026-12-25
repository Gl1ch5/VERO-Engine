# VERO Engine v0.6.2

**Pure Hardware Path Tracing Engine in C++20 & Vulkan 1.2+ — zero rasterization hacks, zero baked lightmaps, real-time DLSS Ray Reconstruction.**

> [Русская версия ниже / Russian documentation below](#vero-engine-v050--русская-версия)

---


### What's New in v0.6.2
- **Stabilization & Audit Release**: Fixes across VERO Studio Play/Pause/Stop/Step lifecycle, Vulkan fence/resize safety, GPU profiler timestamps, HW-RT bindless textures, path tracer energy conservation & NaN guards, glTF skins/animations, all 11 Blockout primitives, multi-entity `.vprefab` expansion, CSG root sync, Jolt vehicle/body reset, QuickJS sandbox & Welcome Gym bindings, `agent_server.hpp` security, `VeroLauncher` UI tabs/RPC, and strict `export_build` / `package_release` validation.

### What's New in v0.6.1
- **VERO Studio Docking Editor & Live Path Tracing Viewport** — Full Dear ImGui `docking` workspace (Obsidian Mono v2.3 dark monochrome, compact tabless `Toolbar`, docked `Environment` & `GPU Profiler` tabs with zero overlap), live `postprocess.comp` Path Tracing render directly inside the Viewport with 150ms debounced resize (`slDLSSDGetOptimalSettings`), overlays (`Grid`, `Colliders`, `ImGuizmo`) drawn on top, and real `vkCmdWriteTimestamp` + `dt` FPS/CPU/GPU telemetry.
- **Godot-Style `WorldEnvironment`, Demo HDRI & Smooth Blending** — Dedicated `WorldEnvironment` entity (6 sections: Sky & `kloofendal_48d_partly_cloudy_puresky_2k.hdr`, Sun, Tonemapping & Camera, Glow/Bloom & Fog, Weather, Ambient/Reflections + `.venv` save), `EnvironmentVolume` + smooth `lerp`, and soft triplanar / 2-layer blending in `common.glsl`.
- **`GameMode`, `PlayerStart`, CSG Modeling & Blockout Kit** — `GameMode` selector (`FirstPerson`/`Vehicle`/`FreeCam`/`Custom`), isolated `engine/modules/csg/` BSP-CSG solver (`Union`/`Subtraction`/`Intersection` + `.glb` bake), 11 parametric blockout primitives, 8 `vero_grid_*.vmat` materials (incl. Glass & Emissive), 7 built-in prefabs (`engine://prefabs/`), and `Alt + Drag` gizmo duplication with Undo/Redo.
- **Next-Gen Modules (`engine/modules/`)** — `fluid_sim` (2D SWE + Foam + Buoyancy + DLSS RR `ReactiveMask`), `steam_audio` (`phonon.dll` + `miniaudio` fallback + `ImpactAudio`), `weather` (rain, auto-wetness, wind), XPBD Cloth with tearing, `physics_grabber`, GPU Skinning (`skinning.comp`), Camera Sequencer (`.vseq`), Save/Load, and Export Build.
- **`Welcome Gym` Interactive Template (`templates/welcome_gym/`)** — 6-zone interactive showcase listed #1 (Recommended) in `VeroLauncher.exe`, alongside updated `Basic Sky`, `First-Person Arena`, and `Empty` templates.

## Philosophy

VERO Engine is built around a single principle: **honest, physically based hardware path tracing without fake fallbacks or rasterized lighting shortcuts**. Every diffuse bounce, mirror reflection, dielectric refraction, caustic, and soft shadow is traced directly on GPU RT cores via `VK_KHR_ray_query` and reconstructed in real time with **NVIDIA Streamline DLSS Ray Reconstruction**.

---

## Showcase

### Pool Atrium — Overview (Hardware RT + DLSS Ray Reconstruction)
![Pool Atrium Overview](docs/screenshots/poolrooms_overview.png)
*Pure dielectric water (IOR 1.333, zero diffuse albedo), Beer–Lambert depth absorption, Fresnel sky reflections, submerged tiled stairs, and soft multi-bounce global illumination through the ceiling oculus. Running at **141.9 FPS (7.0 ms)** in 720p (`853x480 -> 1280x720`, DLSS RR Quality, 1 spp / 2 bounces) on RTX 3070 Laptop GPU.*

### Pool Water — Close-Up (Refraction, Beer–Lambert & Caustics)
![Pool Water Close-Up](docs/screenshots/poolrooms_water_closeup.png)
*Close-up of animated layered water waves, physically refracted submerged floor tiles, Fresnel grazing reflections, and procedural caustics without shadow-ray occlusion on the pool floor. Running at **134.5 FPS (7.4 ms)** in 720p (DLSS RR Quality, 1 spp / 2 bounces).*

### Direct Sunlight & Caustic Ripples
![Direct Sunlight and Water Ripples](docs/screenshots/poolrooms_caustics_sunlight.png)
*Crisp direct sun light shaft entering the atrium alongside dynamic wave refraction and soft indirect bounce lighting across architectural concrete walls. Running at **149.5 FPS (6.7 ms)** in 720p (DLSS RR Quality, 1 spp / 2 bounces).*

---

## Key Features

- **Hardware Path Tracing (`Vulkan 1.2 + VK_KHR_ray_query`)** — Multi-bounce path tracing with Next-Event Estimation, Russian Roulette termination, 3D Radiance Cascades tail, full textured PBR on secondary bounces, and TLAS masks (`0x01` opaque, `0x02` water/glass, `0x04` grass/foliage).
- **NVIDIA Streamline SDK v2.14.16** — Native DLSS Ray Reconstruction (default on RTX GPUs), NVIDIA Reflex + PCL, and automatic SVGF fallback on non-RTX GPUs.
- **Bindless Textures & Modern Assets** — `cgltf.h` `.glb`/`.gltf` loader with alpha-test cutout in `rayQueryProceedEXT`, `VK_EXT_descriptor_indexing` bindless texture array, DDS/KTX2 (`BC7`/`BC5`/`BC4`) mipmapped loader, OBB projected decals, half-res volumetric fog, and billboard VFX particles writing to `ReactiveMask`.
- **Modular ECS & AI-Friendly Text Formats** — Unity/Godot-style Entity-Component system (`Transform`, `MeshRenderer`, `Material`, `RigidBody`, `Collider`, `Vehicle`, `RopeXPBD`, `Light`, `Camera`, `Script`, `Decal`, `ParticleEmitter`, `AudioSource`) serialized to readable JSON formats: `project.vero`, `.vscene`, `.vmat`, `.vprefab`, `.venv`, `.vscatter`.
- **Composable Physics (`Jolt Physics v5.2.0` + Custom Solvers)** — Full Jolt rigid bodies, shapes, raycasts, sphere-casts, and `VehicleConstraint` combined with a custom **XPBD Rope/Cable Solver** (8–16 substeps/frame with per-substep Jolt `sphereCast` collision).
- **Dual Hot-Reload Scripting** — Embedded **QuickJS-ng v0.8.0** JavaScript (`F5` + disk watcher hot-reload) and **C++ Hot-Reload** (`vero_api.h` + `bin/game.dll` with preserved state across reloads).
- **Studio ImGui (`F11`) & Mini-ReShade** — Live ECS hierarchy/inspector, `VkQueryPool` per-pass GPU profiler, Borderless Fullscreen (`Alt+Enter`), AgX/ACES/PBR Neutral/Reinhard tonemapping, auto-exposure, 3D `.cube` LUTs, and HTTP/JSON API on `127.0.0.1:7777`.
- **VERO Launcher (`Python + pywebview`)** — Minimalist monochrome Obsidian Mono v2.3 launcher with project manager, GitHub Releases engine downloader, launcher self-updater, and Changelogs tab.

---

## Repository Structure

```text
VERO-Engine/
├── engine/
│   ├── src/                # C++20 engine modules (ECS, Vulkan PT, Streamline, GPU Profiler, Scripting, UI Bridge)
│   │   └── physics/        # IPhysicsBackend, JoltPhysicsBackend, XpbdRopeSolver
│   ├── shaders/            # GLSL 460 compute & graphics shaders
│   ├── third_party/        # cgltf, Dear ImGui, JoltPhysics (MIT), QuickJS-ng (MIT), Streamline headers
│   └── assets/fonts/       # System HUD font
├── launcher/               # Python + pywebview launcher + Obsidian Mono UI (launcher/ui/)
├── templates/default/      # Starter project (.vero, .vscene, .vmat, .vprefab, .venv, .vscatter, JS/C++ scripts)
├── docs/screenshots/       # Showcase renders
├── package_release.py      # Release packager (Engine, Demo, Launcher)
├── CHANGELOG.md
└── LICENSE
```

---

## Requirements & Running

- **OS:** Windows 10/11 x64
- **GPU:** Vulkan 1.2+ with `VK_KHR_ray_query` (NVIDIA RTX 20/30/40/50 series recommended for DLSS Ray Reconstruction)
- **Launch with a project:**
  ```bat
  VeroEngine.exe --project "path\to\project.vero"
  ```
- **Build `VeroEngine.exe` (cross-compile via Zig C++):**
  ```bash
  zig c++ -target x86_64-windows-gnu -std=c++20 -O2 \
    -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DVK_USE_PLATFORM_WIN32_KHR \
    -DIMGUI_IMPL_VULKAN_NO_PROTOTYPES -DJPH_OBJECT_STREAM -DNDEBUG \
    -Iengine/src -Iengine/third_party/cgltf -Iengine/third_party/imgui \
    -Iengine/third_party/imgui/backends -Iengine/third_party/streamline/include \
    -Iengine/third_party/jolt -Iengine/third_party/quickjs \
    engine/src/main_win32.cpp libimgui.a libjolt.a libquickjs.a \
    -luser32 -lgdi32 -lshell32 -lole32 -lwinmm -ldwmapi -lshlwapi -lws2_32 \
    -o VeroEngine.exe
  ```

---

## License

- **VERO Engine source code:** [MIT License](LICENSE).
- **NVIDIA Streamline / DLSS SDK:** Proprietary runtime DLLs (`sl.interposer.dll`, `sl.dlss_d.dll`, `sl.common.dll`, `sl.reflex.dll`, `sl.pcl.dll`, `sl.dlss.dll`) are governed by the NVIDIA Streamline SDK License. They are **not** committed to this Git repository and are distributed in the GitHub Release archive or downloaded separately from the official NVIDIA Streamline SDK.

---

# VERO Engine v0.6.1 — Русская версия

**Игровой движок на честном аппаратном Path Tracing (C++20 + Vulkan 1.2+) — без растеризационных костылей, без запечённых лайтмапов, с нативным NVIDIA DLSS Ray Reconstruction.**

## Философия

VERO Engine создаётся вокруг идеи **честного физически корректного Path Tracing без фейков и упрощений**. Каждый диффузный отскок, зеркальное отражение, преломление в воде, каустика и мягкая тень трассируются напрямую на аппаратных RT-ядрах (`VK_KHR_ray_query`) и восстанавливаются в реальном времени через **NVIDIA Streamline DLSS Ray Reconstruction**.

## Основные возможности

- **Аппаратный Path Tracing (`Vulkan 1.2 + VK_KHR_ray_query`):** многоотскоковая трассировка, NEE, Russian Roulette, 3D Radiance Cascades, полноценный текстурный PBR на вторичных отражениях, маски TLAS (`0x01` геометрия, `0x02` вода/стекло без теней, `0x04` трава/листва).
- **NVIDIA DLSS Ray Reconstruction и Reflex:** работает по умолчанию на RTX-видеокартах (135–149 FPS в 720p на RTX 3070M в режиме Quality, 1 spp / 2 bounces), с автоматическим fallback на SVGF.
- **Проектная система и текстовые форматы:** запуск через `--project "path/to/project.vero"`, читаемые JSON-форматы `.vero`, `.vscene`, `.vmat`, `.vprefab` (с overrides), `.venv`, `.vscatter` и HTTP/JSON API на `127.0.0.1:7777`.
- **Модульная ECS (`engine/src/ecs.hpp`):** сущности и 12 компонентов (`Transform`, `MeshRenderer`, `Material`, `RigidBody`, `Collider`, `Vehicle`, `RopeXPBD`, `Light`, `Camera`, `Script`, `Decal`, `ParticleEmitter`, `AudioSource`) с инспектором в ImGui (`F11`).
- **Комбинируемая физика:** **Jolt Physics v5.2.0** (твёрдые тела, коллайдеры, рейкасты, sphere-cast, `VehicleConstraint`) + собственный **XPBD-солвер верёвок и кабелей** (8–16 подшагов за кадр, проверка коллизий через Jolt `sphereCast`).
- **Двойной скриптинг с Hot-Reload:** встроенный **QuickJS-ng v0.8.0** (JS, перезагрузка по `F5` или при сохранении) и **C++ Hot-Reload** (`vero_api.h` + `bin/game.dll` с сохранением `void* state`).
- **Ассеты и эффекты:** `cgltf.h` (`.glb`/`.gltf`, alpha-cutout), Bindless-текстуры (`VK_EXT_descriptor_indexing`), сжатые DDS/KTX2 (`BC7`/`BC5`/`BC4`), проекционные OBB-декали, объёмный туман, billboard-частицы с записью в `ReactiveMask`, загрузка кастомных `.ttf`/`.otf` шрифтов, Borderless Fullscreen (`Alt+Enter`), мини-ReShade и GPU-профайлер (`VkQueryPool`).
- **VERO Launcher:** лаунчер на Python + `pywebview` в строгом монохромном стиле Obsidian Mono v2.3 с менеджером проектов, скачиванием сборок из GitHub Releases, самообновлением и вкладкой **Changelogs**.

## Лицензия

Код движка распространяется под лицензией **MIT**. Библиотеки NVIDIA Streamline / DLSS SDK распространяются по лицензии NVIDIA и не хранятся в Git-истории (включены в релизный архив `VeroEngine-0.6.1-win64.zip`).


## v0.6.1 Modules & Studio Systems
- **VERO Studio Editor (`engine/src/vero_studio_ui.hpp`)**: Full Dear ImGui Docking workspace styled in Obsidian Mono v2.3 (`#090909`..`#252525`, zero emojis, vector icons), opens by default without `--play` (`0.0 ms` overhead with `--play`).
- **`engine/modules/fluid_sim/`**: 2D/2.5D GPU Navier-Stokes / Shallow Water compute shaders (`fluid_advect.comp`, `fluid_divergence.comp`, `fluid_pressure.comp`, `fluid_gradient.comp`), DLSS RR `ReactiveMask`, and multi-point `BuoyancyComponent`.
- **`engine/modules/steam_audio/`**: Dynamic `phonon.dll` C API bridge with HRTF, occlusion/transmission (CPU-only `.vmat` `acoustic` & `surfaceType`), path-traced reverb, `ImpactAudio`, and clean `miniaudio.h` fallback.
- **`engine/modules/weather/`**: Dynamic rain, auto-wetness with roof-occlusion raycheck, wind, `weather_rain.comp`, and `FluidVolume` raindrop ripples.
- **`engine/modules/physics_grabber/`**: Half-Life 2 style spring-damped carry/rotate/throw (`Grabber.tryGrab`, `Grabber.release`, `Grabber.throw`).
- **XPBD Cloth (`xpbd_cloth.hpp`) & Tearable Ropes**: 2D cloth grids + `breakTension` tearing.
- **glTF Skeletal Animation (`skinning.comp`)**: `JOINTS_0`/`WEIGHTS_0`, skins, animation clips, GPU compute skinning + BLAS refit + previous-frame Object Motion Vectors + `Animator.play/stop`.
- **Camera Sequencer (`.vseq`), Save/Load (`Save.*`), Export Build (`export_build.hpp`)**.
