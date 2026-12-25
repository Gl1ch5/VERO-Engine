#pragma once
// VERO Engine v0.6.1 — Dynamic Weather Module (Rain, Auto-Wetness, Wind, FluidVolume Ripples)

#include "../../src/module.hpp"
#include "../../src/math_types.hpp"
#include "../fluid_sim/fluid_sim_module.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vero {

struct WeatherSettings {
    float rainIntensity = 0.0f;            // 0.0 .. 1.0
    float wetness = 0.0f;                  // 0.0 .. 1.0
    bool autoWetness = true;               // ramps wetness up in rain, dries slowly when clear
    Vec3 windDirection{0.7f, 0.0f, 0.7f};
    float windStrength = 1.5f;             // m/s
};

struct RainDropBillboard {
    Vec3 pos{0.0f, 0.0f, 0.0f};
    Vec3 vel{0.0f, -18.0f, 0.0f};
    float length = 0.3f;
};

class WeatherModule final : public IVeroModule {
public:
    WeatherSettings settings;
    FluidSimModule* fluidModule = nullptr;
    Vec3 cameraPos{0.0f, 2.0f, 0.0f};
    std::vector<RainDropBillboard> rainParticles;

    std::string getName() const override { return "weather"; }
    std::string getVersion() const override { return "0.6.1"; }

    bool onInit(ModuleContext& ctx) override {
        (void)ctx;
        rainParticles.resize(256);
        rngState_ = 0x9E3779B9u;
        return true;
    }

    void onTick(ModuleContext& ctx) override {
        float dt = (ctx.dt > 0.0f) ? ctx.dt : (1.0f / 60.0f);
        settings.rainIntensity = std::clamp(settings.rainIntensity, 0.0f, 1.0f);

        // Auto-wetness integration
        if (settings.autoWetness) {
            if (settings.rainIntensity > 0.01f) {
                settings.wetness = std::min(1.0f, settings.wetness + settings.rainIntensity * dt * 0.12f);
            } else {
                settings.wetness = std::max(0.0f, settings.wetness - dt * 0.03f);
            }
        } else {
            settings.wetness = std::clamp(settings.wetness, 0.0f, 1.0f);
        }

        // Emit subtle raindrop ripples into active FluidVolumes
        if (fluidModule && settings.rainIntensity > 0.05f) {
            rippleAccum_ += dt * (4.0f + 22.0f * settings.rainIntensity);
            int drops = std::min(int(rippleAccum_), 8);
            rippleAccum_ -= float(drops);
            for (auto& [id, vol] : fluidModule->volumes) {
                for (int d = 0; d < drops; ++d) {
                    float rx = (nextRand01() * 2.0f - 1.0f) * vol.cfg.extents.x;
                    float rz = (nextRand01() * 2.0f - 1.0f) * vol.cfg.extents.z;
                    FluidImpulseEvent imp{};
                    imp.worldPos = {vol.cfg.center.x + rx, vol.cfg.center.y + vol.cfg.extents.y, vol.cfg.center.z + rz};
                    imp.radius = 0.25f;
                    imp.strength = 0.14f * settings.rainIntensity;
                    imp.velImpulse = {settings.windDirection.x * 0.15f, settings.windDirection.z * 0.15f};
                    imp.foamBoost = 0.08f * settings.rainIntensity;
                    vol.addImpulse(imp);
                }
            }
        }
    }

    Vec3 getWindVector() const {
        float len = std::sqrt(settings.windDirection.x * settings.windDirection.x +
                              settings.windDirection.y * settings.windDirection.y +
                              settings.windDirection.z * settings.windDirection.z);
        if (len < 1e-4f) return {0.0f, 0.0f, 0.0f};
        return {
            (settings.windDirection.x / len) * settings.windStrength,
            (settings.windDirection.y / len) * settings.windStrength,
            (settings.windDirection.z / len) * settings.windStrength
        };
    }

private:
    uint32_t rngState_ = 0x9E3779B9u;
    float rippleAccum_ = 0.0f;

    float nextRand01() {
        rngState_ ^= rngState_ << 13;
        rngState_ ^= rngState_ >> 17;
        rngState_ ^= rngState_ << 5;
        return float(rngState_ & 0x00FFFFFFu) / float(0x01000000u);
    }
};

} // namespace vero
