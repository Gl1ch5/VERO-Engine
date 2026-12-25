#pragma once
// VERO Engine v0.6.1 — Camera Sequencer (.vseq JSON, Catmull-Rom Spline + Quaternion Slerp)
#include "math_types.hpp"
#include "json_lite.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace vero {

struct SequencerKeyframe {
    float time = 0.0f;
    Vec3 position{0.0f, 2.0f, 5.0f};
    Vec4 rotationQuat{0.0f, 0.0f, 0.0f, 1.0f}; // xyzw
    float fov = 60.0f;
    float sunElevation = 38.0f;
    float rainIntensity = 0.0f;
};

struct SequencerSample {
    Vec3 position{0.0f, 2.0f, 5.0f};
    Vec4 rotationQuat{0.0f, 0.0f, 0.0f, 1.0f};
    float fov = 60.0f;
    float sunElevation = 38.0f;
    float rainIntensity = 0.0f;
    bool valid = false;
};

class CameraSequencer {
public:
    std::string trackName = "IntroCutscene";
    std::vector<SequencerKeyframe> keyframes;
    bool playing = false;
    bool loop = false;
    float currentTime = 0.0f;

    float duration() const {
        return keyframes.empty() ? 0.0f : keyframes.back().time;
    }

    void addKeyframe(const SequencerKeyframe& kf) {
        keyframes.push_back(kf);
        std::sort(keyframes.begin(), keyframes.end(),
                  [](const SequencerKeyframe& a, const SequencerKeyframe& b) { return a.time < b.time; });
    }

    void removeKeyframe(size_t index) {
        if (index < keyframes.size()) keyframes.erase(keyframes.begin() + ptrdiff_t(index));
    }

    static Vec3 catmullRom(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t) {
        float t2 = t * t;
        float t3 = t2 * t;
        auto eval = [&](float a, float b, float c, float d) {
            return 0.5f * ((2.0f * b) +
                           (-a + c) * t +
                           (2.0f * a - 5.0f * b + 4.0f * c - d) * t2 +
                           (-a + 3.0f * b - 3.0f * c + d) * t3);
        };
        return {eval(p0.x, p1.x, p2.x, p3.x), eval(p0.y, p1.y, p2.y, p3.y), eval(p0.z, p1.z, p2.z, p3.z)};
    }

    static Vec4 slerpQuat(Vec4 a, Vec4 b, float t) {
        float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        if (dot < 0.0f) { b = {-b.x, -b.y, -b.z, -b.w}; dot = -dot; }
        dot = std::clamp(dot, -1.0f, 1.0f);
        Vec4 res;
        if (dot > 0.9995f) {
            res = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                   a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
        } else {
            float theta0 = std::acos(dot);
            float theta = theta0 * t;
            float s0 = std::cos(theta) - dot * std::sin(theta) / std::sin(theta0);
            float s1 = std::sin(theta) / std::sin(theta0);
            res = {s0 * a.x + s1 * b.x, s0 * a.y + s1 * b.y,
                   s0 * a.z + s1 * b.z, s0 * a.w + s1 * b.w};
        }
        float len = std::sqrt(res.x * res.x + res.y * res.y + res.z * res.z + res.w * res.w);
        if (len > 1e-6f) res = {res.x / len, res.y / len, res.z / len, res.w / len};
        return res;
    }

    SequencerSample evaluate(float t) const {
        SequencerSample out{};
        if (keyframes.empty()) return out;
        out.valid = true;
        if (keyframes.size() == 1 || t <= keyframes.front().time) {
            const auto& k = keyframes.front();
            out.position = k.position; out.rotationQuat = k.rotationQuat;
            out.fov = k.fov; out.sunElevation = k.sunElevation; out.rainIntensity = k.rainIntensity;
            return out;
        }
        if (t >= keyframes.back().time) {
            const auto& k = keyframes.back();
            out.position = k.position; out.rotationQuat = k.rotationQuat;
            out.fov = k.fov; out.sunElevation = k.sunElevation; out.rainIntensity = k.rainIntensity;
            return out;
        }

        size_t i1 = 0;
        for (size_t i = 0; i + 1 < keyframes.size(); ++i) {
            if (t >= keyframes[i].time && t <= keyframes[i + 1].time) { i1 = i; break; }
        }
        size_t i2 = i1 + 1;
        size_t i0 = (i1 > 0) ? (i1 - 1) : i1;
        size_t i3 = (i2 + 1 < keyframes.size()) ? (i2 + 1) : i2;

        float span = std::max(keyframes[i2].time - keyframes[i1].time, 1e-5f);
        float u = std::clamp((t - keyframes[i1].time) / span, 0.0f, 1.0f);

        out.position = catmullRom(keyframes[i0].position, keyframes[i1].position,
                                  keyframes[i2].position, keyframes[i3].position, u);
        out.rotationQuat = slerpQuat(keyframes[i1].rotationQuat, keyframes[i2].rotationQuat, u);
        out.fov = keyframes[i1].fov + (keyframes[i2].fov - keyframes[i1].fov) * u;
        out.sunElevation = keyframes[i1].sunElevation + (keyframes[i2].sunElevation - keyframes[i1].sunElevation) * u;
        out.rainIntensity = keyframes[i1].rainIntensity + (keyframes[i2].rainIntensity - keyframes[i1].rainIntensity) * u;
        return out;
    }

    SequencerSample tick(float dt) {
        if (playing && !keyframes.empty()) {
            currentTime += dt;
            float dur = duration();
            if (dur > 0.0f && currentTime >= dur) {
                if (loop) currentTime = std::fmod(currentTime, dur);
                else { currentTime = dur; playing = false; }
            }
        }
        return evaluate(currentTime);
    }

    bool saveToFile(const std::string& path) const {
        std::ostringstream ss;
        ss << "{\n  \"format\": \"vero-vseq\",\n  \"version\": \"0.6.1\",\n"
           << "  \"name\": \"" << trackName << "\",\n"
           << "  \"loop\": " << (loop ? "true" : "false") << ",\n"
           << "  \"keyframes\": [\n";
        for (size_t i = 0; i < keyframes.size(); ++i) {
            const auto& k = keyframes[i];
            ss << "    {\"time\": " << k.time
               << ", \"position\": [" << k.position.x << ", " << k.position.y << ", " << k.position.z << "]"
               << ", \"rotation\": [" << k.rotationQuat.x << ", " << k.rotationQuat.y << ", " << k.rotationQuat.z << ", " << k.rotationQuat.w << "]"
               << ", \"fov\": " << k.fov
               << ", \"sunElevation\": " << k.sunElevation
               << ", \"rainIntensity\": " << k.rainIntensity << "}"
               << (i + 1 < keyframes.size() ? "," : "") << "\n";
        }
        ss << "  ]\n}\n";
        std::ofstream f(path, std::ios::binary);
        if (!f) return false;
        f << ss.str();
        return f.good();
    }

    bool loadFromFile(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        std::ostringstream ss;
        ss << f.rdbuf();
        try {
            aether::Json j = aether::Json::parse(ss.str());
            if (j.has("name")) trackName = j["name"].asStr(trackName);
            if (j.has("loop")) loop = j["loop"].asBool(false);
            keyframes.clear();
            if (j.has("keyframes") && j["keyframes"].isArray()) {
                for (const auto& item : j["keyframes"].aval) {
                    SequencerKeyframe k{};
                    k.time = float(item["time"].asNum(0.0));
                    if (item.has("position") && item["position"].aval.size() >= 3) {
                        k.position = {float(item["position"].aval[0].asNum(0)),
                                      float(item["position"].aval[1].asNum(0)),
                                      float(item["position"].aval[2].asNum(0))};
                    }
                    if (item.has("rotation") && item["rotation"].aval.size() >= 4) {
                        k.rotationQuat = {float(item["rotation"].aval[0].asNum(0)),
                                          float(item["rotation"].aval[1].asNum(0)),
                                          float(item["rotation"].aval[2].asNum(0)),
                                          float(item["rotation"].aval[3].asNum(1))};
                    }
                    k.fov = float(item["fov"].asNum(60.0));
                    k.sunElevation = float(item["sunElevation"].asNum(38.0));
                    k.rainIntensity = float(item["rainIntensity"].asNum(0.0));
                    keyframes.push_back(k);
                }
            }
            return true;
        } catch (...) {
            return false;
        }
    }
};

} // namespace vero
