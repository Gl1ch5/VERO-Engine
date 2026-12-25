#pragma once
// VERO Engine v0.6.0 — 3D Spatial Audio System (miniaudio + headless fallback)

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include "math_types.hpp"

#if !defined(VERO_HEADLESS_AUDIO) && __has_include("../third_party/miniaudio/miniaudio.h")
#define VERO_HAS_MINIAUDIO 1
#ifdef VERO_AUDIO_IMPLEMENTATION
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#endif
#include "../third_party/miniaudio/miniaudio.h"
#else
#define VERO_HAS_MINIAUDIO 0
#endif

namespace vero {

using aether::Vec3;

class AudioSystem {
public:
    bool initialized = false;
    bool headless = false;
    float masterVolume = 0.85f;
    Vec3 listenerPos = {0.0f, 1.7f, 0.0f};
    Vec3 listenerForward = {0.0f, 0.0f, -1.0f};

    bool init(bool headlessMode = false) {
        headless = headlessMode;
        if (headless) {
            initialized = true;
            return true;
        }
#if VERO_HAS_MINIAUDIO
        ma_engine_config cfg = ma_engine_config_init();
        if (ma_engine_init(&cfg, &engine_) == MA_SUCCESS) {
            ma_engine_set_volume(&engine_, masterVolume);
            initialized = true;
            return true;
        }
#endif
        // Safe fallback to silent headless mode if no audio device exists
        headless = true;
        initialized = true;
        return true;
    }

    ~AudioSystem() { shutdown(); }

    void shutdown() {
        stopAll();
#if VERO_HAS_MINIAUDIO
        if (initialized && !headless) {
            ma_engine_uninit(&engine_);
        }
#endif
        initialized = false;
    }

    void setMasterVolume(float v) {
        masterVolume = v < 0.0f ? 0.0f : (v > 2.0f ? 2.0f : v);
#if VERO_HAS_MINIAUDIO
        if (initialized && !headless) ma_engine_set_volume(&engine_, masterVolume);
#endif
    }

    void setListener(const Vec3& pos, const Vec3& forward, const Vec3& up = {0.0f, 1.0f, 0.0f}) {
        listenerPos = pos;
        listenerForward = forward;
#if VERO_HAS_MINIAUDIO
        if (initialized && !headless) {
            ma_engine_listener_set_position(&engine_, 0, pos.x, pos.y, pos.z);
            ma_engine_listener_set_direction(&engine_, 0, forward.x, forward.y, forward.z);
            ma_engine_listener_set_world_up(&engine_, 0, up.x, up.y, up.z);
        }
#else
        (void)up;
#endif
    }

    bool playSound(const std::string& path, float volume = 1.0f, bool loop = false) {
        if (!initialized || path.empty()) return false;
        if (headless) {
            activeVoices_[path] = true;
            return true;
        }
#if VERO_HAS_MINIAUDIO
        auto snd = std::make_unique<ma_sound>();
        ma_uint32 flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION;
        if (ma_sound_init_from_file(&engine_, path.c_str(), flags, nullptr, nullptr, snd.get()) != MA_SUCCESS) {
            return false;
        }
        ma_sound_set_volume(snd.get(), volume);
        ma_sound_set_looping(snd.get(), loop ? MA_TRUE : MA_FALSE);
        stopSound(path);
        ma_sound_start(snd.get());
        sounds_[path] = std::move(snd);
        return true;
#else
        (void)volume; (void)loop;
        return false;
#endif
    }

    bool playSound3D(const std::string& path, const Vec3& pos, float volume = 1.0f, float maxDist = 25.0f, bool loop = false) {
        if (!initialized || path.empty()) return false;
        if (headless) {
            activeVoices_[path] = true;
            return true;
        }
#if VERO_HAS_MINIAUDIO
        auto snd = std::make_unique<ma_sound>();
        if (ma_sound_init_from_file(&engine_, path.c_str(), MA_SOUND_FLAG_DECODE, nullptr, nullptr, snd.get()) != MA_SUCCESS) {
            return false;
        }
        ma_sound_set_spatialization_enabled(snd.get(), MA_TRUE);
        ma_sound_set_position(snd.get(), pos.x, pos.y, pos.z);
        ma_sound_set_max_distance(snd.get(), maxDist);
        ma_sound_set_volume(snd.get(), volume);
        ma_sound_set_looping(snd.get(), loop ? MA_TRUE : MA_FALSE);
        stopSound(path);
        ma_sound_start(snd.get());
        sounds_[path] = std::move(snd);
        return true;
#else
        (void)pos; (void)volume; (void)maxDist; (void)loop;
        return false;
#endif
    }

    void stopSound(const std::string& path) {
        activeVoices_.erase(path);
#if VERO_HAS_MINIAUDIO
        auto it = sounds_.find(path);
        if (it != sounds_.end()) {
            ma_sound_stop(it->second.get());
            ma_sound_uninit(it->second.get());
            sounds_.erase(it);
        }
#endif
    }

    void stopAll() {
        activeVoices_.clear();
#if VERO_HAS_MINIAUDIO
        for (auto& kv : sounds_) {
            ma_sound_stop(kv.second.get());
            ma_sound_uninit(kv.second.get());
        }
        sounds_.clear();
#endif
    }

private:
#if VERO_HAS_MINIAUDIO
    ma_engine engine_{};
    std::unordered_map<std::string, std::unique_ptr<ma_sound>> sounds_;
#endif
    std::unordered_map<std::string, bool> activeVoices_;
};

} // namespace vero
