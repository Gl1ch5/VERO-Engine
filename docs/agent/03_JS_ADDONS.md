# 03 — Portable JavaScript Addons (QuickJS-ng)

Use JS addons for gameplay logic, state machines, triggers, UI bridges, and rapid iteration. They require zero compilation and hot-reload automatically when saved (~0.5s watcher).

## Folder Layout (Update-Safe & Portable)
```text
<project>/
  addons/
    manifest.json
    my_gameplay/
      addon.json
      index.js
```

## `addon.json`
```json
{
  "format": "vero.addon",
  "id": "my_gameplay",
  "name": "My Gameplay System",
  "version": "1.0.0",
  "type": "script",
  "category": "Gameplay",
  "description": "Custom gameplay rules",
  "entry": "addons/my_gameplay/index.js",
  "enabled": true
}
```

## Registering in `addons/manifest.json`
Add an entry (or enable via **VERO Studio → Settings → Addons & Modules**):
```json
{
  "format": "vero.addons.manifest",
  "version": "0.6.2",
  "addons": [
    { "id": "my_gameplay", "enabled": true, "embedded": true }
  ]
}
```

## Lifecycle & Global `VERO` API (`index.js`)
```js
function onAddonInit() {
  VERO.log("[my_gameplay] Initialized");
}

function onAddonUpdate(dt) {
  // Called on every fixed simulation tick (1/60s) in Play Mode
}
```

Available globals in QuickJS:
- `VERO.log(msg)`, `VERO.findEntity(name)`, `VERO.spawnEntity(name, x, y, z)`, `VERO.destroyEntity(id)`
- `VERO.getPosition(id)`, `VERO.setPosition(id, x, y, z)`, `VERO.setRotation(id, rx, ry, rz)`
- `VERO.raycast(ox, oy, oz, dx, dy, dz, maxDist)`, `VERO.addForce(id, fx, fy, fz)`, `VERO.setVelocity(id, vx, vy, vz)`
- `VERO.isKeyDown(vkCode)`, `Grabber.tryGrab/release/throw`, `Animator.play/stop`, `Save.*`
