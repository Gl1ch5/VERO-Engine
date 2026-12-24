# VERO Engine v0.6.0 — AI-First Control API (`AgentServer` / MCP Bridge)

VERO Engine exposes a local HTTP/JSON-RPC control server at `http://127.0.0.1:7777` (`POST /cmd` with JSON body containing `"action"`). All file formats have formal JSON Schemas in `docs/schemas/`.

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
