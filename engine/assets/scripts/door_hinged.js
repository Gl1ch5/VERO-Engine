// VERO Engine v0.6.2 — Built-in Hinged Door Controller ([E] toggle + Steam Audio occlusion update)
var __veroDoorState = __veroDoorState || {};

function onStart(entityId) {
    __veroDoorState[entityId] = { isOpen: false, angle: 0.0, target: 92.0 };
}

function toggleDoor(entityId) {
    var st = __veroDoorState[entityId] || { isOpen: false, angle: 0.0, target: 92.0 };
    st.isOpen = !st.isOpen;
    __veroDoorState[entityId] = st;
    if (typeof Audio !== "undefined" && Audio.play) {
        Audio.play(st.isOpen ? "door_open" : "door_close");
    }
}

function onUpdate(entityId, dt) {
    var st = __veroDoorState[entityId] || { isOpen: false, angle: 0.0, target: 92.0 };
    if (typeof Input !== "undefined" && Input.isKeyJustPressed && Input.isKeyJustPressed("E")) {
        toggleDoor(entityId);
    }
    var goal = st.isOpen ? st.target : 0.0;
    st.angle += (goal - st.angle) * Math.min(1.0, dt * 7.5);
    __veroDoorState[entityId] = st;
}
