// VERO Engine v0.6.0 — First-Person Controller (QuickJS-ng)
let playerSpeed = 5.6;
let sprintMult = 1.65;
let jumpVelocity = 5.8;
let gravity = -16.0;
let velY = 0.0;
let grounded = true;
let crouchOffset = 0.0;

function onStart(entityId) {
    Log.info("[FPS] Controller initialized for entity " + entityId);
}

function onUpdate(entityId, dt) {
    let moveX = Input.getAxis("MoveLeft", "MoveRight");
    let moveZ = Input.getAxis("MoveForward", "MoveBackward");
    let sprinting = Input.isActionPressed("Sprint");
    let crouching = Input.isActionPressed("Crouch");
    let speed = playerSpeed * (sprinting ? sprintMult : (crouching ? 0.55 : 1.0));

    let pos = Transform.getPosition(entityId);
    if (!pos) return;

    let nx = pos.x + moveX * speed * dt;
    let nz = pos.z + moveZ * speed * dt;

    if (grounded && Input.isActionJustPressed("Jump")) {
        velY = jumpVelocity;
        grounded = false;
    }
    velY += gravity * dt;
    let targetEyeY = crouching ? 1.15 : 1.75;
    let ny = pos.y + velY * dt;
    if (ny <= targetEyeY) {
        ny = targetEyeY;
        velY = 0.0;
        grounded = true;
    }

    Transform.setPosition(entityId, nx, ny, nz);
}

function onTriggerEnter(triggerId, otherId) {
    Log.info("[FPS] Entered trigger zone " + triggerId + " (other=" + otherId + ")");
}

function onTriggerExit(triggerId, otherId) {
    Log.info("[FPS] Exited trigger zone " + triggerId + " (other=" + otherId + ")");
}
