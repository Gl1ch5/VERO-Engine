// VERO Engine v0.6.2 — Welcome Gym Interactive World Button ([E] to press)
var __veroButtonState = __veroButtonState || {};

function onStart(entityId) {
    __veroButtonState[entityId] = { toggled: false };
}

function onInteract(entityId, actionName) {
    var st = __veroButtonState[entityId] || { toggled: false };
    st.toggled = !st.toggled;
    __veroButtonState[entityId] = st;
    if (actionName === "rain" && typeof Weather !== "undefined") {
        Weather.setRain(st.toggled ? 0.8 : 0.0);
    }
}

function onUpdate(entityId, dt) {
    if (typeof Input !== "undefined" && Input.isKeyJustPressed && Input.isKeyJustPressed("E")) {
        onInteract(entityId, "rain");
    }
}
