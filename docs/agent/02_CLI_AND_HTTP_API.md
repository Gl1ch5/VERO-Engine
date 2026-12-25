# 02 — CLI Launch, Testing & Local HTTP API

## CLI Flags (`VeroEngine.exe`)
```bat
:: Open project in VERO Studio (Editor)
VeroEngine.exe --project "<PROJECT_DIR>\project.vero"

:: Launch directly into Play Mode (0 ms editor overhead)
VeroEngine.exe --project "<PROJECT_DIR>\project.vero" --play

:: Fast automated verification (exits automatically after test frames)
VeroEngine.exe --project "<PROJECT_DIR>\project.vero" --smoke-test
VeroEngine.exe --project "<PROJECT_DIR>\project.vero" --smoke-test-headless

:: Optional render flags
--sw-rt              :: Force Software BVH fallback (no RTX GPU required)
--spp 1|2|4          :: Path tracing samples per pixel
--bounces 1..6       :: Max GI bounces
--dlss 0..4          :: 0=Perf, 1=Bal, 2=Quality, 3=DLAA, 4=Native
--res 1280x720       :: Window resolution
--sl-verbose         :: Verbose NVIDIA Streamline diagnostics
```

## Local HTTP Control Server (`http://127.0.0.1:7777`)
Active whenever `VeroEngine.exe` is running:
- `GET /api/state` — engine state, FPS, active scene, camera, GPU info.
- `GET /api/objects` — list scene objects (supports query filters).
- `GET /api/object?id=<name>` — inspect a single object + material.
- `GET /api/screenshot?pass=final` — capture live BMP framebuffer (alias: `GET /screenshot`).
- `POST /api/command` (alias: `POST /cmd`) — JSON command object:
  - Simulation: `{"action":"play"}`, `{"action":"pause"}`, `{"action":"stop"}`, `{"action":"step","frames":10,"dt":0.016667,"seed":42}`
  - Scene: `{"action":"saveScene"}`, `{"action":"loadScene","path":"scenes/main.vscene"}`, `{"action":"undo"}`, `{"action":"redo"}`
  - Entities: `createEntity`, `destroyEntity`, `duplicateEntity`, `getEntity`, `setComponent`, `updateMaterial`
  - Camera/Input: `setCameraTransform`, `simulateInput`
  - Diagnostics: `getGpuTimings`, `getPhysicsState`, `getConsoleLogs`, `runBenchmark`
  - Batching: `{"action":"batch","commands":[...]}`
  - **Custom Addon Commands**: any command registered by a native addon via `api->registerAgentCommand(...)` is immediately callable here!

## Example PowerShell Verification
```powershell
Invoke-RestMethod -Uri "http://127.0.0.1:7777/api/command" -Method Post -ContentType "application/json" -Body '{"action":"getConsoleLogs"}'
Invoke-WebRequest -Uri "http://127.0.0.1:7777/api/screenshot" -OutFile "frame.bmp"
```
