// VERO Engine v0.6.1 — Welcome Gym Manager (T: Slow-Mo 0.25x, 1-6: Zone Teleports, F: Flashlight, HUD Hints)
let slowMo = false;
let flashlightOn = false;
const zoneSpawns = [
    [0.0, 1.7, 4.5],     // 1: Atrium
    [-11.0, 1.7, -3.0],  // 2: Physics & XPBD
    [11.0, 1.7, -4.0],   // 3: FluidVolume Pool
    [0.0, 1.7, -10.5],   // 4: Weather Courtyard
    [10.0, 1.7, 6.0],    // 5: Steam Audio Room
    [-11.0, 1.7, 11.0]   // 6: Light, Materials & CSG
];

function onStart() {
    slowMo = false;
    flashlightOn = false;
}

function onUpdate(dt) {
    if (typeof Input === "undefined" || !Input.isKeyJustPressed) return;
    if (Input.isKeyJustPressed("T")) {
        slowMo = !slowMo;
    }
    if (Input.isKeyJustPressed("F")) {
        flashlightOn = !flashlightOn;
    }
    for (let i = 0; i < 6; ++i) {
        if (Input.isKeyJustPressed(String(i + 1))) {
            const p = zoneSpawns[i];
            if (typeof Player !== "undefined" && Player.setPosition) {
                Player.setPosition(p[0], p[1], p[2]);
            }
        }
    }
}
