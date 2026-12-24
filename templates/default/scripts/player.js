// VERO Engine v0.5.0 — QuickJS-ng Example Script (Hot-Reload with F5)
let elapsed = 0.0;
let cubeId = 0;

function onStart(entityId) {
    cubeId = Entity.find("JoltFallingCube");
    Log.info("player.js started on entity " + entityId + " (cube=" + cubeId + ")");
    UI.emit("script_ready", JSON.stringify({ entityId: entityId, cubeId: cubeId }));
}

function onUpdate(entityId, dt) {
    elapsed += dt;
    // Press 'R' (VK 0x52) to toss the Jolt physics cube upward
    if (cubeId > 0 && Input.isKeyDown(0x52)) {
        Physics.setVelocity(cubeId, 0.0, 5.5, 0.0);
    }
}

function onCollision(entityId, otherId) {
    Log.info("Collision between " + entityId + " and " + otherId);
}
