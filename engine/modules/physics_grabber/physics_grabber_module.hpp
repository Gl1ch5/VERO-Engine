#pragma once
// VERO Engine v0.6.1 — Physics Grabber Module (Half-Life 2 style spring-damped carry & throw)

#include "../../src/module.hpp"
#include "../../src/math_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

namespace vero {

struct GrabberConfig {
    float maxReach = 4.5f;
    float holdDistance = 2.2f;
    float springStiffness = 18.0f;
    float damping = 6.5f;
    float throwImpulse = 14.0f;
    float maxMass = 120.0f;
};

struct GrabberRaycastHit {
    bool hit = false;
    uint32_t entityId = 0;
    Vec3 point{0.0f, 0.0f, 0.0f};
    float distance = 0.0f;
    float mass = 1.0f;
    bool isDynamic = false;
};

class PhysicsGrabberModule final : public IVeroModule {
public:
    GrabberConfig cfg;
    uint32_t grabbedEntityId = 0;
    Vec3 targetHoldPos{0.0f, 0.0f, 0.0f};
    float yawOffset = 0.0f;
    float pitchOffset = 0.0f;

    // Callbacks wired to Jolt / ECS by runtime or test harness
    std::function<GrabberRaycastHit(Vec3 origin, Vec3 dir, float maxDist)> raycastFn;
    std::function<bool(uint32_t entityId, Vec3& outPos, Vec3& outVel)> getBodyStateFn;
    std::function<void(uint32_t entityId, Vec3 linearVel)> setBodyVelFn;
    std::function<void(uint32_t entityId, Vec3 impulse)> applyImpulseFn;

    std::string getName() const override { return "physics_grabber"; }
    std::string getVersion() const override { return "0.6.1"; }

    bool isHolding() const { return grabbedEntityId != 0; }

    bool tryGrab(Vec3 camPos, Vec3 camForward) {
        if (grabbedEntityId != 0) return true;
        if (!raycastFn) return false;
        GrabberRaycastHit h = raycastFn(camPos, camForward, cfg.maxReach);
        if (!h.hit || !h.isDynamic || h.entityId == 0 || h.mass > cfg.maxMass) return false;
        grabbedEntityId = h.entityId;
        yawOffset = 0.0f;
        pitchOffset = 0.0f;
        targetHoldPos = camPos + camForward * cfg.holdDistance;
        return true;
    }

    void release() {
        grabbedEntityId = 0;
    }

    bool throwObject(Vec3 camForward, float customImpulse = -1.0f) {
        if (grabbedEntityId == 0) return false;
        uint32_t id = grabbedEntityId;
        grabbedEntityId = 0;
        float imp = (customImpulse > 0.0f) ? customImpulse : cfg.throwImpulse;
        if (applyImpulseFn) {
            applyImpulseFn(id, camForward * imp);
        } else if (setBodyVelFn) {
            setBodyVelFn(id, camForward * imp);
        }
        return true;
    }

    void rotateHeld(float dYaw, float dPitch) {
        if (grabbedEntityId == 0) return;
        yawOffset += dYaw;
        pitchOffset = std::clamp(pitchOffset + dPitch, -1.5f, 1.5f);
    }

    void updateHold(Vec3 camPos, Vec3 camForward, float dt) {
        (void)dt;
        if (grabbedEntityId == 0 || !getBodyStateFn || !setBodyVelFn) return;
        targetHoldPos = camPos + camForward * cfg.holdDistance;
        Vec3 pos{}, vel{};
        if (!getBodyStateFn(grabbedEntityId, pos, vel)) {
            grabbedEntityId = 0;
            return;
        }
        Vec3 diff = targetHoldPos - pos;
        float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
        if (dist > cfg.maxReach * 1.6f) {
            grabbedEntityId = 0;
            return;
        }
        // Spring-damped target velocity
        Vec3 desiredVel = diff * cfg.springStiffness - vel * (cfg.damping * 0.15f);
        float maxSpeed = 16.0f;
        float spd = std::sqrt(desiredVel.x * desiredVel.x + desiredVel.y * desiredVel.y + desiredVel.z * desiredVel.z);
        if (spd > maxSpeed) desiredVel = desiredVel * (maxSpeed / spd);
        setBodyVelFn(grabbedEntityId, desiredVel);
    }
};

} // namespace vero
