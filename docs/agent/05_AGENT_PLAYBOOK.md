# 05 — Practical Agent Playbook & Tips

## Golden Rules
1. **Never edit engine install files** (`VeroEngine.exe`, `assets/`, `shaders/` inside `<ENGINE_DIR>`). Every engine update replaces them. Put 100% of game code, DLLs, shaders, and assets inside `<PROJECT_DIR>/` and `<PROJECT_DIR>/addons/<id>/`.
2. **Choose the right tier**:
   - Logic, triggers, HUD, simple AI → **JS Addon** (`index.js`, instant hot-reload).
   - Heavy physics (PhysX), >10k GPU particles (Niagara-like VFX), custom audio/AI, third-party C++ SDKs → **Native DLL Addon** (`vero_addon_api.h` + `build_addon.bat`).
3. **Always verify with a closed loop**:
   - Build native DLL (`build_addon.bat`) → check exit code `0`.
   - Run `VeroEngine.exe --project "<PROJECT_DIR>\project.vero" --smoke-test` (or connect to running engine at `http://127.0.0.1:7777`).
   - Query `getConsoleLogs` via `POST /api/command` to verify `[ADDON] Loaded ...` and zero errors.
   - Capture `GET /api/screenshot` when debugging visual/VFX changes.

## Common Pitfalls & Quick Fixes
- **Box/collider looks 2x too big**: `scale` is **half-extents** (`size = 2 * scale`). Divide full meter dimensions by 2.
- **Native DLL fails to overwrite while engine is running**: Don't worry — `AddonManager` loads a staged copy (`.vero_hot_<id>_<gen>.dll`), so rebuilding `<id>.dll` works live and auto hot-reloads within `0.5s`.
- **Addon didn't load**: Check that `<project>/addons/manifest.json` has `{"id": "<id>", "enabled": true, "embedded": true}` and `addon.json` `entry` path is relative to `<project>/`.
- **Vulkan hook crashes or renders black**: Always load device functions via `vkCtx.vkGetDeviceProcAddr(vkCtx.vkDevice, "vk...")` (never statically link `vulkan-1.dll`, because Streamline interposer routes Vulkan calls). Restore pipeline/layout barriers cleanly.
- **Keep context small**: Don't dump entire `.vscene` files or headers into chat; inspect targeted entities via `GET /api/object?id=...` and read only the needed `docs/agent/0X_*.md` file.
