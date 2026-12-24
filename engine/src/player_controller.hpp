#pragma once
#include "audio_synth.hpp"
#include "math_types.hpp"
#include "scene.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace aether {

struct PlayerInput {
    bool forward  = false; // W
    bool backward = false; // S
    bool left     = false; // A
    bool right    = false; // D
    bool sprint   = false; // Shift
    bool jump     = false; // Space (held)
    bool jumpJustPressed = false;
    bool crouch   = false; // Ctrl (held)
    bool noclipUp = false; // E or Space in noclip
    bool noclipDown = false; // Q or Ctrl in noclip
};

// VOTV-style First-Person Controller (no arms/legs model) + Noclip (V)
class PlayerController {
public:
    // Spatial state (feet position in world space)
    Vec3 feetPos{0.0f, 0.0f, 11.0f};
    Vec3 velocity{0.0f, 0.0f, 0.0f};
    float yaw   = 0.0f;
    float pitch = 0.0f;

    bool noclip = false;
    bool grounded = false;
    bool wasGrounded = false;
    bool wasCrouching = false;

    // Physical dimensions
    float radius         = 0.34f;
    float standHeight    = 1.78f;
    float crouchHeight   = 1.15f;
    float standEyeHeight = 1.66f;
    float crouchEyeHeight= 1.04f;
    float stepUpHeight   = 0.42f; // Smooth stair climbing

    // Movement tuning: fast ramp-up, crisp stop (no ice, not 100-ton)
    float walkSpeed      = 4.3f;
    float sprintSpeed    = 7.4f;
    float crouchSpeed    = 2.25f;
    float noclipSpeed    = 8.5f;
    float noclipFastSpeed= 18.0f;
    float groundAccel    = 36.0f;
    float groundFriction = 14.0f;
    float airAccel       = 8.5f;
    float gravity        = 19.5f;
    float jumpVelocity   = 6.9f;

    // Camera feel: VOTV roll, smooth FOV, headbob, idle breathing, jump/crouch jolt
    float baseFov        = 74.0f;
    float sprintFov      = 84.0f;
    float currentFov     = 74.0f;

    float currentEyeH    = 1.66f;
    float stepSmoothY    = 0.0f; // visual smoothing when stepping up stairs

    // Strafe roll (VOTV): A -> tilt left (+roll), D -> tilt right (-roll)
    float rollAngle      = 0.0f;
    float rollVel        = 0.0f;

    // Spring-damped camera jolt for jump, land, and crouch
    float joltY          = 0.0f;
    float joltYVel       = 0.0f;
    float joltPitch      = 0.0f;
    float joltPitchVel   = 0.0f;
    float joltRoll       = 0.0f;
    float joltRollVel    = 0.0f;

    // Procedural headbob & idle breathing (sin amp 0.003)
    float bobPhase       = 0.0f;
    float bobWeight      = 0.0f;
    float lastBobSin     = 0.0f;
    float idleTime       = 0.0f;
    float idleWeight     = 0.0f;
    bool idleBreathing   = false; // Disabled by default so static camera has strictly (0,0) motion vectors

    SurfaceMaterial currentSurface = SurfaceMaterial::Concrete;
    AudioSynth audio;

    void initFromCamera(const CameraDef& cam) {
        audio.init();
        feetPos = Vec3(cam.position.x, std::max(0.0f, cam.position.y - standEyeHeight), cam.position.z);
        yaw = cam.yaw;
        pitch = cam.pitch;
        baseFov = (cam.fovDeg > 40.0f && cam.fovDeg < 110.0f) ? cam.fovDeg : 74.0f;
        sprintFov = baseFov + 10.0f;
        currentFov = baseFov;
        currentEyeH = standEyeHeight;
        velocity = {0, 0, 0};
        grounded = false;
        wasGrounded = false;
        stepSmoothY = 0.0f;
        rollAngle = rollVel = 0.0f;
        joltY = joltYVel = joltPitch = joltPitchVel = joltRoll = joltRollVel = 0.0f;
    }

    void toggleNoclip() {
        noclip = !noclip;
        velocity = {0, 0, 0};
        stepSmoothY = 0.0f;
    }

    void addMouseDelta(float dx, float dy, float sens = 0.0022f) {
        yaw += dx * sens;
        pitch = std::clamp(pitch - dy * sens, -1.50f, 1.50f);
    }

    const char* surfaceName() const {
        switch (currentSurface) {
            case SurfaceMaterial::Wood:   return "wood";
            case SurfaceMaterial::Metal:  return "metal";
            case SurfaceMaterial::Marble: return "marble";
            default:                      return "concrete";
        }
    }

    void update(float dt, const PlayerInput& in, Scene& scene) {
        dt = std::clamp(dt, 0.0005f, 0.05f);
        idleTime += dt;

        // Horizontal forward & right on XZ plane
        Vec3 flatFwd(std::sin(yaw), 0.0f, -std::cos(yaw));
        Vec3 flatRight(std::cos(yaw), 0.0f, std::sin(yaw));

        float moveFwd = (in.forward ? 1.0f : 0.0f) - (in.backward ? 1.0f : 0.0f);
        float moveStrafe = (in.right ? 1.0f : 0.0f) - (in.left ? 1.0f : 0.0f);

        Vec3 wishDir = flatFwd * moveFwd + flatRight * moveStrafe;
        float wishLen = length(wishDir);
        if (wishLen > 1e-4f) wishDir = wishDir / wishLen;

        // ---------------- NOCLIP MODE ----------------
        if (noclip) {
            float cp = std::cos(pitch);
            Vec3 camFwd = normalize(Vec3(std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp));
            Vec3 camRight = normalize(cross(camFwd, Vec3(0, 1, 0)));
            Vec3 flyWish = camFwd * moveFwd + camRight * moveStrafe;
            if (in.noclipUp) flyWish.y += 1.0f;
            if (in.noclipDown) flyWish.y -= 1.0f;
            float fl = length(flyWish);
            if (fl > 1e-4f) flyWish = flyWish / fl;

            float spd = in.sprint ? noclipFastSpeed : noclipSpeed;
            Vec3 targetVel = flyWish * spd;
            float blend = 1.0f - std::exp(-12.0f * dt);
            velocity = velocity + (targetVel - velocity) * blend;
            feetPos += velocity * dt;

            // Subtle VOTV roll even in noclip
            float targetRoll = -moveStrafe * 0.035f;
            stepSpring(rollAngle, rollVel, targetRoll, 110.0f, 18.0f, dt);

            float targetFov = (in.sprint && fl > 0.1f) ? (baseFov + 8.0f) : baseFov;
            currentFov += (targetFov - currentFov) * (1.0f - std::exp(-6.5f * dt));

            std::lock_guard<std::mutex> lk(scene.mtx);
            scene.camera.position = feetPos + Vec3(0.0f, standEyeHeight, 0.0f);
            scene.camera.yaw = yaw;
            scene.camera.pitch = pitch;
            scene.camera.roll = rollAngle;
            scene.camera.fovDeg = currentFov;
            return;
        }

        // ---------------- FPS GROUNDED MODE ----------------
        // Snapshot solid boxes from scene for collision & step-up
        struct SolidBox {
            Vec3 minB, maxB;
            SurfaceMaterial surface;
        };
        std::vector<SolidBox> boxes;
        {
            std::lock_guard<std::mutex> lk(scene.mtx);
            boxes.reserve(scene.objects.size());
            for (const auto& o : scene.objects) {
                if (!o.solid) continue;
                if (o.type == "box") {
                    const MaterialDef* mat = scene.findMaterial(o.material);
                    SurfaceMaterial sm = SurfaceMaterial::Concrete;
                    if (mat) {
                        if (mat->surface == "wood") sm = SurfaceMaterial::Wood;
                        else if (mat->surface == "metal") sm = SurfaceMaterial::Metal;
                        else if (mat->surface == "marble") sm = SurfaceMaterial::Marble;
                    }
                    boxes.push_back({o.position - o.size, o.position + o.size, sm});
                } else if (o.type == "sphere" || o.type == "cylinder") {
                    float r = o.size.x;
                    float hy = (o.type == "cylinder") ? o.size.y : r;
                    boxes.push_back({o.position - Vec3(r, hy, r), o.position + Vec3(r, hy, r), SurfaceMaterial::Concrete});
                }
            }
        }

        // Check crouch state (prevent uncrouching if ceiling blocks headroom)
        bool wantCrouch = in.crouch;
        if (!wantCrouch && wasCrouching) {
            if (overlapsAny(feetPos, radius, standHeight, boxes)) {
                wantCrouch = true; // headroom blocked
            }
        }
        float curBodyHeight = wantCrouch ? crouchHeight : standHeight;

        // Crouch toggle camera jolt (subtle dip/pitch nudge, NEVER resets FOV!)
        if (wantCrouch != wasCrouching) {
            if (wantCrouch) {
                joltYVel -= 1.35f;
                joltPitchVel -= 0.42f;
                joltRollVel += 0.16f;
            } else {
                joltYVel += 1.05f;
                joltPitchVel += 0.30f;
                joltRollVel -= 0.12f;
            }
            audio.playCrouch();
            wasCrouching = wantCrouch;
        }

        bool isSprinting = in.sprint && !wantCrouch && (moveFwd > 0.1f || wishLen > 0.1f);
        float maxSpeed = wantCrouch ? crouchSpeed : (isSprinting ? sprintSpeed : walkSpeed);

        // Horizontal velocity with responsive ramp-up & crisp friction (no ice, no 100-ton feel)
        Vec3 hVel(velocity.x, 0.0f, velocity.z);
        if (grounded) {
            // Apply friction first when releasing or changing direction
            float speed = length(hVel);
            if (speed > 0.001f) {
                float drop = speed * groundFriction * dt;
                float newSpeed = std::max(0.0f, speed - drop);
                hVel = hVel * (newSpeed / speed);
            } else {
                hVel = {0.0f, 0.0f, 0.0f};
            }
            // Fast acceleration toward wishDir
            if (wishLen > 0.01f) {
                Vec3 targetVel = wishDir * maxSpeed;
                Vec3 diff = targetVel - hVel;
                float diffLen = length(diff);
                float maxAdd = groundAccel * dt;
                if (diffLen <= maxAdd) hVel = targetVel;
                else hVel += (diff / diffLen) * maxAdd;
            }
        } else {
            // Subtle air control
            if (wishLen > 0.01f) {
                float currentSpeedInWish = dot(hVel, wishDir);
                float addSpeed = std::max(0.0f, maxSpeed - currentSpeedInWish);
                float accelSpeed = std::min(addSpeed, airAccel * maxSpeed * dt);
                hVel += wishDir * accelSpeed;
            }
        }
        velocity.x = hVel.x;
        velocity.z = hVel.z;

        // Jump on Space (with crisp takeoff camera jolt, zero abrupt FOV change)
        if (in.jumpJustPressed && grounded) {
            velocity.y = jumpVelocity;
            grounded = false;
            joltYVel += 1.55f;
            joltPitchVel += 0.45f;
            audio.playJump();
        }

        // Gravity
        velocity.y -= gravity * dt;
        if (velocity.y < -35.0f) velocity.y = -35.0f;

        // Horizontal move + automatic stair Step-Up!
        float prevY = feetPos.y;
        moveHorizontalWithStepUp(velocity.x * dt, 0.0f, curBodyHeight, boxes);
        moveHorizontalWithStepUp(0.0f, velocity.z * dt, curBodyHeight, boxes);

        // Vertical move & ground detection
        float preLandVelY = velocity.y;
        feetPos.y += velocity.y * dt;
        wasGrounded = grounded;
        grounded = false;

        for (const auto& b : boxes) {
            if (!overlapsXZ(feetPos, radius - 0.01f, b.minB, b.maxB)) continue;
            // Landing on top of box
            if (velocity.y <= 0.0f && feetPos.y <= b.maxB.y && prevY >= b.maxB.y - 0.15f) {
                feetPos.y = b.maxB.y;
                velocity.y = 0.0f;
                grounded = true;
                currentSurface = b.surface;
            }
            // Hitting head on ceiling
            else if (velocity.y > 0.0f && feetPos.y + curBodyHeight > b.minB.y && prevY + curBodyHeight <= b.minB.y + 0.12f) {
                feetPos.y = b.minB.y - curBodyHeight;
                velocity.y = 0.0f;
            }
        }

        // Snap gently to floor when walking down stairs (prevent floating down steps)
        if (!grounded && wasGrounded && velocity.y <= 0.0f && !in.jumpJustPressed) {
            float bestTop = -1e9f;
            SurfaceMaterial bestSurf = currentSurface;
            for (const auto& b : boxes) {
                if (!overlapsXZ(feetPos, radius - 0.01f, b.minB, b.maxB)) continue;
                if (b.maxB.y <= feetPos.y + 0.02f && b.maxB.y >= feetPos.y - stepUpHeight) {
                    if (b.maxB.y > bestTop) {
                        bestTop = b.maxB.y;
                        bestSurf = b.surface;
                    }
                }
            }
            if (bestTop > -1e8f) {
                float drop = feetPos.y - bestTop;
                feetPos.y = bestTop;
                stepSmoothY += drop; // smooth visual descent
                grounded = true;
                currentSurface = bestSurf;
            }
        }

        // Safety floor clamp
        if (feetPos.y < -10.0f) {
            feetPos = Vec3(0.0f, 0.05f, 11.0f);
            velocity = {0, 0, 0};
            grounded = true;
        }

        // Landing impact camera dip & footstep audio
        if (grounded && !wasGrounded && preLandVelY < -2.2f) {
            float impact = std::clamp((-preLandVelY - 2.0f) / 10.0f, 0.15f, 1.0f);
            joltYVel -= impact * 2.8f;
            joltPitchVel -= impact * 0.72f;
            audio.playLand(currentSurface);
        }

        // Smooth eye height & step-up smoothing (snap tiny residuals to 0 for rock-solid static camera)
        float targetEyeH = wantCrouch ? crouchEyeHeight : standEyeHeight;
        currentEyeH += (targetEyeH - currentEyeH) * (1.0f - std::exp(-13.0f * dt));
        if (std::abs(targetEyeH - currentEyeH) < 1e-5f) currentEyeH = targetEyeH;
        stepSmoothY *= std::exp(-18.0f * dt);
        if (std::abs(stepSmoothY) < 1e-5f) stepSmoothY = 0.0f;

        // VOTV-style strafe camera tilt: A = left (+roll), D = right (-roll)
        float maxRoll = isSprinting ? 0.052f : (wantCrouch ? 0.025f : 0.038f);
        float targetRoll = -moveStrafe * maxRoll;
        stepSpring(rollAngle, rollVel, targetRoll, 130.0f, 19.0f, dt);

        // Update jump/crouch/land camera jolt springs
        stepSpring(joltY, joltYVel, 0.0f, 160.0f, 18.0f, dt);
        stepSpring(joltPitch, joltPitchVel, 0.0f, 145.0f, 17.0f, dt);
        stepSpring(joltRoll, joltRollVel, 0.0f, 140.0f, 18.0f, dt);

        // Smooth FOV: increases smoothly while sprinting; single Ctrl/Space press NEVER abruptly resets FOV
        float horizSpeed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
        bool activeSprintFov = isSprinting && horizSpeed > (walkSpeed * 0.85f);
        float targetFov = activeSprintFov ? sprintFov : baseFov;
        // Slower, silky damping so brief taps or jumps never cause an abrupt FOV snap
        float fovRate = activeSprintFov ? 6.5f : 4.8f;
        currentFov += (targetFov - currentFov) * (1.0f - std::exp(-fovRate * dt));
        if (std::abs(targetFov - currentFov) < 1e-4f) currentFov = targetFov;

        // Procedural Headbob modulated by surface material + footsteps
        float surfaceBobScale = 1.0f;
        switch (currentSurface) {
            case SurfaceMaterial::Wood:   surfaceBobScale = 1.12f; break;
            case SurfaceMaterial::Metal:  surfaceBobScale = 1.18f; break;
            case SurfaceMaterial::Marble: surfaceBobScale = 0.92f; break;
            default:                      surfaceBobScale = 1.00f; break;
        }

        bool movingOnGround = grounded && horizSpeed > 0.35f;
        float targetBobW = movingOnGround ? std::clamp(horizSpeed / walkSpeed, 0.0f, 1.55f) : 0.0f;
        bobWeight += (targetBobW - bobWeight) * (1.0f - std::exp(-11.0f * dt));
        if (std::abs(targetBobW - bobWeight) < 1e-4f) bobWeight = targetBobW;

        float bobY = 0.0f;
        float bobX = 0.0f;
        if (bobWeight > 0.005f) {
            float strideFreq = isSprinting ? 12.2f : (wantCrouch ? 6.8f : 9.4f);
            bobPhase += dt * strideFreq * std::clamp(horizSpeed / std::max(0.5f, maxSpeed), 0.45f, 1.15f);
            float curSin = std::sin(bobPhase);
            // Trigger footstep at the bottom trough of each step cycle
            if (movingOnGround && lastBobSin >= -0.82f && curSin < -0.82f) {
                audio.playFootstep(currentSurface);
            }
            lastBobSin = curSin;

            float baseAmpY = isSprinting ? 0.048f : (wantCrouch ? 0.018f : 0.032f);
            float baseAmpX = isSprinting ? 0.026f : (wantCrouch ? 0.010f : 0.016f);
            bobY = curSin * baseAmpY * surfaceBobScale * std::min(bobWeight, 1.25f);
            bobX = std::cos(bobPhase * 0.5f) * baseAmpX * surfaceBobScale * std::min(bobWeight, 1.25f);
        }

        // Idle breathing disabled by default so static camera produces bit-exact (0,0) motion vectors
        float breathY = 0.0f;
        float breathPitch = 0.0f;
        if (idleBreathing) {
            float targetIdleW = (grounded && horizSpeed < 0.25f) ? 1.0f : 0.0f;
            idleWeight += (targetIdleW - idleWeight) * (1.0f - std::exp(-4.5f * dt));
            breathY = std::sin(idleTime * 1.85f) * 0.003f * idleWeight;
            breathPitch = std::cos(idleTime * 1.85f) * 0.0012f * idleWeight;
        }

        // Commit final camera transform to Scene
        Vec3 camPos = feetPos + Vec3(0.0f, currentEyeH + stepSmoothY + joltY + bobY + breathY, 0.0f) + flatRight * bobX;
        float finalPitch = std::clamp(pitch + joltPitch + breathPitch, -1.52f, 1.52f);
        float finalRoll = rollAngle + joltRoll;

        std::lock_guard<std::mutex> lk(scene.mtx);
        scene.camera.position = camPos;
        scene.camera.yaw = yaw;
        scene.camera.pitch = finalPitch;
        scene.camera.roll = finalRoll;
        scene.camera.fovDeg = currentFov;
    }

private:
    static void stepSpring(float& val, float& vel, float target, float stiffness, float damping, float dt) {
        if (std::abs(target - val) < 1e-5f && std::abs(vel) < 1e-5f) {
            val = target;
            vel = 0.0f;
            return;
        }
        float force = (target - val) * stiffness - vel * damping;
        vel += force * dt;
        val += vel * dt;
        if (std::abs(target - val) < 1e-5f && std::abs(vel) < 1e-5f) {
            val = target;
            vel = 0.0f;
        }
    }

    static bool overlapsXZ(const Vec3& feet, float r, const Vec3& bMin, const Vec3& bMax) {
        return (feet.x + r > bMin.x && feet.x - r < bMax.x &&
                feet.z + r > bMin.z && feet.z - r < bMax.z);
    }

    template <typename BoxT>
    static bool overlapsAny(const Vec3& feet, float r, float h, const std::vector<BoxT>& boxes) {
        for (const auto& b : boxes) {
            if (feet.x + r > b.minB.x && feet.x - r < b.maxB.x &&
                feet.z + r > b.minB.z && feet.z - r < b.maxB.z &&
                feet.y + h > b.minB.y + 0.002f && feet.y < b.maxB.y - 0.002f) {
                return true;
            }
        }
        return false;
    }

    template <typename BoxT>
    void moveHorizontalWithStepUp(float dx, float dz, float bodyH, const std::vector<BoxT>& boxes) {
        if (std::abs(dx) < 1e-6f && std::abs(dz) < 1e-6f) return;
        Vec3 tryPos = feetPos + Vec3(dx, 0.0f, dz);
        if (!overlapsAny(tryPos, radius, bodyH, boxes)) {
            feetPos = tryPos;
            return;
        }

        // Try stepping up onto a stair or low ledge (up to stepUpHeight = 0.42m)
        float maxStepTop = -1e9f;
        for (const auto& b : boxes) {
            if (tryPos.x + radius > b.minB.x && tryPos.x - radius < b.maxB.x &&
                tryPos.z + radius > b.minB.z && tryPos.z - radius < b.maxB.z &&
                tryPos.y + bodyH > b.minB.y + 0.002f && tryPos.y < b.maxB.y - 0.002f) {
                float rise = b.maxB.y - feetPos.y;
                if (rise > 0.0f && rise <= stepUpHeight) {
                    if (b.maxB.y > maxStepTop) maxStepTop = b.maxB.y;
                } else {
                    // Blocked by a tall wall -> cannot step up
                    maxStepTop = -1e9f;
                    break;
                }
            }
        }

        if (maxStepTop > -1e8f) {
            Vec3 steppedPos(tryPos.x, maxStepTop + 0.002f, tryPos.z);
            if (!overlapsAny(steppedPos, radius, bodyH, boxes)) {
                float rise = steppedPos.y - feetPos.y;
                feetPos = steppedPos;
                stepSmoothY -= rise; // visually smooth upward stair transition!
                return;
            }
        }

        // Blocked by wall -> zero velocity along blocked axis
        if (std::abs(dx) > 1e-6f) velocity.x = 0.0f;
        if (std::abs(dz) > 1e-6f) velocity.z = 0.0f;
    }
};

} // namespace aether
