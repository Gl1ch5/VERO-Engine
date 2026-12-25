#pragma once
// VERO Engine v0.6.0 — Reference Module: Arcade Vehicle Physics

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include "../../src/module.hpp"
#include "../../src/ecs.hpp"
#include "../../src/input_system.hpp"

namespace vero {

struct VehicleState {
    float speed = 0.0f;
    float steerAngle = 0.0f;
    float maxSpeed = 28.0f;
    float acceleration = 18.0f;
    float brakeForce = 30.0f;
    float turnRate = 95.0f; // degrees per second
    float drag = 0.96f;
    bool handbrake = false;
};

class VehicleArcadeModule : public IVeroModule {
public:
    std::string getName() const override { return "vehicle_arcade"; }
    std::string getVersion() const override { return "0.6.0"; }

    std::vector<CustomComponentDef> getCustomComponents() const override {
        CustomComponentDef def;
        def.typeName = "VehicleController";
        def.description = "Arcade car throttle/steering/drift controller";
        return {def};
    }

    bool onInit(ModuleContext& ctx) override {
        (void)ctx;
        states_.clear();
        return true;
    }

    void setControls(const std::string& uid, float throttle, float steer, bool handbrake) {
        controls_[uid] = {throttle, steer, handbrake};
    }

    void onTick(ModuleContext& ctx) override {
        if (!ctx.world || ctx.dt <= 0.0f) return;
        for (auto& e : ctx.world->entities) {
            if (!e.active || !e.vehicle.enabled) continue;
            auto& st = states_[e.uid];
            float throttle = 0.0f, steer = 0.0f;
            bool hb = false;
            auto cit = controls_.find(e.uid);
            if (cit != controls_.end()) {
                throttle = cit->second.throttle;
                steer = cit->second.steer;
                hb = cit->second.handbrake;
            } else if (ctx.input) {
                throttle = ctx.input->getAxis("Vertical");
                steer = ctx.input->getAxis("Horizontal");
                hb = ctx.input->isActionDown("Jump");
            }

            if (throttle > 0.01f) st.speed += throttle * st.acceleration * ctx.dt;
            else if (throttle < -0.01f) st.speed += throttle * st.brakeForce * ctx.dt;
            else st.speed *= std::pow(st.drag, ctx.dt * 60.0f);

            if (hb) st.speed *= std::pow(0.88f, ctx.dt * 60.0f);
            st.speed = std::clamp(st.speed, -st.maxSpeed * 0.4f, st.maxSpeed);

            float turnFactor = std::clamp(std::fabs(st.speed) / 4.0f, 0.0f, 1.0f);
            float dirSign = st.speed >= 0.0f ? 1.0f : -1.0f;
            e.transform.rotationEulerDeg.y += steer * st.turnRate * turnFactor * dirSign * ctx.dt;

            float yaw = e.transform.rotationEulerDeg.y * 3.14159265f / 180.0f;
            e.transform.position.x += std::sin(yaw) * st.speed * ctx.dt;
            e.transform.position.z += std::cos(yaw) * st.speed * ctx.dt;
            ctx.world->dirtyFlags.transformDirty = true; e.transform.syncQuatFromEuler();
        }
    }

    VehicleState getState(const std::string& uid) const {
        auto it = states_.find(uid);
        return it != states_.end() ? it->second : VehicleState{};
    }

private:
    struct ControlInput { float throttle = 0.0f; float steer = 0.0f; bool handbrake = false; };
    std::unordered_map<std::string, VehicleState> states_;
    std::unordered_map<std::string, ControlInput> controls_;
};

} // namespace vero
