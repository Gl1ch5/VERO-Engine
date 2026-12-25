# VERO Engine v0.6.2.6 — Agent Documentation Index

Read ONLY the file(s) needed for your current task to keep context lean:

| File | Read when... |
|---|---|
| `01_ENGINE_INVARIANTS.md` | Creating scenes, prefabs, materials, water/glass, or editing transforms/geometry. |
| `02_CLI_AND_HTTP_API.md` | Launching `VeroEngine.exe`, running smoke tests, taking screenshots, or controlling the running engine via `http://127.0.0.1:7777`. |
| `03_JS_ADDONS.md` | Writing gameplay scripts, triggers, cameras, or portable QuickJS addons in `<project>/addons/<id>/`. |
| `04_NATIVE_SDK_HOOKS.md` | Building native C++ `.dll` addons via `sdk/include/vero_addon_api.h`: custom physics (NVIDIA PhysX), custom solvers, or Vulkan compute/VFX hooks (Niagara-like particles). |
| `05_AGENT_PLAYBOOK.md` | Best practices, update-safe architecture rules, debugging checklist, and common pitfalls. |

Core rule: **Never modify engine binaries or engine install files for game-specific features.** Put all game extensions inside `<project>/addons/<addon_id>/` so VERO Engine updates never overwrite your work.
