// VERO Engine v0.6.1 — First Person Controller + Physics Grabber (E = Grab/Release, LMB = Throw)
let holdingObject = false;
let eWasDown = false;
let lmbWasDown = false;

function onStart(entityId) {
    Log.info("FPS Controller v0.6.1 initialized on entity " + entityId);
}

function onUpdate(entityId, dt) {
    const eDown = Input.isKeyDown("E");
    if (eDown && !eWasDown) {
        if (!holdingObject) {
            holdingObject = Grabber.tryGrab();
            if (holdingObject) Log.info("Grabbed dynamic RigidBody");
        } else {
            Grabber.release();
            holdingObject = false;
        }
    }
    eWasDown = eDown;

    const lmbDown = Input.isKeyDown("LMB");
    if (lmbDown && !lmbWasDown && holdingObject) {
        Grabber.throw(15.0);
        holdingObject = false;
        Log.info("Threw object with impulse");
    }
    lmbWasDown = lmbDown;
}

function onTriggerEnter(selfId, otherId) {
    Log.info("Trigger entered by entity " + otherId);
}

function onTriggerExit(selfId, otherId) {
    Log.info("Trigger exited by entity " + otherId);
}
