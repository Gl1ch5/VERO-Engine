// VERO Engine v0.6.1 — Welcome Gym Interactive World Button ([E] to press)
let toggled = false;
function onStart() { toggled = false; }
function onInteract(actionName) {
    toggled = !toggled;
    if (actionName === "rain" && typeof Weather !== "undefined") {
        Weather.setRain(toggled ? 0.8 : 0.0);
    }
}
function onUpdate(dt) {
    if (typeof Input !== "undefined" && Input.isKeyJustPressed && Input.isKeyJustPressed("E")) {
        onInteract("rain");
    }
}
