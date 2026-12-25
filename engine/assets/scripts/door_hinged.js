// VERO Engine v0.6.1 — Built-in Hinged Door Controller ([E] toggle + Steam Audio occlusion update)
let isOpen = false;
let currentAngle = 0.0;
const targetOpenAngle = 92.0;

function onStart() {
    isOpen = false;
    currentAngle = 0.0;
}

function toggleDoor() {
    isOpen = !isOpen;
    if (typeof Audio !== "undefined" && Audio.play) {
        Audio.play(isOpen ? "door_open" : "door_close");
    }
}

function onUpdate(dt) {
    if (typeof Input !== "undefined" && Input.isKeyJustPressed && Input.isKeyJustPressed("E")) {
        toggleDoor();
    }
    const target = isOpen ? targetOpenAngle : 0.0;
    currentAngle += (target - currentAngle) * Math.min(1.0, dt * 7.5);
}
