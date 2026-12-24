#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#endif

namespace aether {

enum class SurfaceMaterial {
    Concrete = 0,
    Wood     = 1,
    Metal    = 2,
    Marble   = 3
};

// Zero-dependency procedural footstep & movement audio synthesizer (16-bit PCM WAV in memory)
class AudioSynth {
public:
    void init() {
#ifdef _WIN32
        winmm = LoadLibraryA("winmm.dll");
        if (winmm) {
            pPlaySoundA = reinterpret_cast<PlaySoundAFn>(GetProcAddress(winmm, "PlaySoundA"));
        }
#endif
        // Pre-synthesize 2 subtle variations per surface for natural-sounding footsteps
        for (int v = 0; v < 2; ++v) {
            wavConcrete[v] = buildFootstep(SurfaceMaterial::Concrete, 100 + v * 37, 1.0f);
            wavWood[v]     = buildFootstep(SurfaceMaterial::Wood,     200 + v * 41, 1.0f);
            wavMetal[v]    = buildFootstep(SurfaceMaterial::Metal,    300 + v * 53, 1.0f);
            wavMarble[v]   = buildFootstep(SurfaceMaterial::Marble,   400 + v * 61, 1.0f);
        }
        wavLandConcrete = buildFootstep(SurfaceMaterial::Concrete, 501, 1.45f);
        wavLandWood     = buildFootstep(SurfaceMaterial::Wood,     502, 1.45f);
        wavLandMetal    = buildFootstep(SurfaceMaterial::Metal,    503, 1.45f);
        wavLandMarble   = buildFootstep(SurfaceMaterial::Marble,   504, 1.45f);
        wavJump         = buildJumpSound();
        wavCrouch       = buildCrouchSound();
    }

    void playFootstep(SurfaceMaterial mat) {
        stepToggle = 1 - stepToggle;
        switch (mat) {
            case SurfaceMaterial::Wood:   playWav(wavWood[stepToggle]); break;
            case SurfaceMaterial::Metal:  playWav(wavMetal[stepToggle]); break;
            case SurfaceMaterial::Marble: playWav(wavMarble[stepToggle]); break;
            default:                      playWav(wavConcrete[stepToggle]); break;
        }
    }

    void playLand(SurfaceMaterial mat) {
        switch (mat) {
            case SurfaceMaterial::Wood:   playWav(wavLandWood); break;
            case SurfaceMaterial::Metal:  playWav(wavLandMetal); break;
            case SurfaceMaterial::Marble: playWav(wavLandMarble); break;
            default:                      playWav(wavLandConcrete); break;
        }
    }

    void playJump()   { playWav(wavJump); }
    void playCrouch() { playWav(wavCrouch); }

private:
#ifdef _WIN32
    using PlaySoundAFn = BOOL(WINAPI*)(LPCSTR, HMODULE, DWORD);
    HMODULE winmm = nullptr;
    PlaySoundAFn pPlaySoundA = nullptr;
#endif
    int stepToggle = 0;
    std::vector<uint8_t> wavConcrete[2], wavWood[2], wavMetal[2], wavMarble[2];
    std::vector<uint8_t> wavLandConcrete, wavLandWood, wavLandMetal, wavLandMarble;
    std::vector<uint8_t> wavJump, wavCrouch;

    void playWav(const std::vector<uint8_t>& wav) {
#ifdef _WIN32
        if (pPlaySoundA && !wav.empty()) {
            // SND_MEMORY = 0x0004, SND_ASYNC = 0x0001, SND_NODEFAULT = 0x0002
            pPlaySoundA(reinterpret_cast<LPCSTR>(wav.data()), nullptr, 0x0004 | 0x0001 | 0x0002);
        }
#else
        (void)wav;
#endif
    }

    static float nextRand(uint32_t& state) {
        state = state * 1664525u + 1013904223u;
        return float(int32_t(state)) / 2147483648.0f;
    }

    static std::vector<uint8_t> encodeWav16(const std::vector<float>& samples, uint32_t sr) {
        uint32_t dataSize = uint32_t(samples.size()) * 2;
        uint32_t fileSize = 36 + dataSize;
        std::vector<uint8_t> out(44 + dataSize, 0);
        auto putStr = [&](size_t off, const char* s) { std::memcpy(out.data() + off, s, 4); };
        auto put32 = [&](size_t off, uint32_t v) {
            out[off] = v & 0xFF; out[off+1] = (v >> 8) & 0xFF;
            out[off+2] = (v >> 16) & 0xFF; out[off+3] = (v >> 24) & 0xFF;
        };
        auto put16 = [&](size_t off, uint16_t v) {
            out[off] = v & 0xFF; out[off+1] = (v >> 8) & 0xFF;
        };
        putStr(0, "RIFF"); put32(4, fileSize); putStr(8, "WAVE");
        putStr(12, "fmt "); put32(16, 16); put16(20, 1); put16(22, 1);
        put32(24, sr); put32(28, sr * 2); put16(32, 2); put16(34, 16);
        putStr(36, "data"); put32(40, dataSize);

        for (size_t i = 0; i < samples.size(); ++i) {
            float s = samples[i];
            if (s > 1.0f) s = 1.0f;
            if (s < -1.0f) s = -1.0f;
            int16_t v = int16_t(s * 32000.0f);
            out[44 + i * 2 + 0] = uint8_t(v & 0xFF);
            out[44 + i * 2 + 1] = uint8_t((v >> 8) & 0xFF);
        }
        return out;
    }

    static std::vector<uint8_t> buildFootstep(SurfaceMaterial mat, uint32_t seed, float gain) {
        const uint32_t sr = 22050;
        const float dur = (mat == SurfaceMaterial::Metal) ? 0.16f : 0.11f;
        const size_t N = size_t(sr * dur);
        std::vector<float> buf(N, 0.0f);
        uint32_t rng = seed;
        float lp = 0.0f;

        for (size_t i = 0; i < N; ++i) {
            float t = float(i) / float(sr);
            float env = std::exp(-t * ((mat == SurfaceMaterial::Metal) ? 26.0f : 42.0f));
            float attack = std::min(1.0f, t / 0.004f);
            float n = nextRand(rng);
            float s = 0.0f;

            if (mat == SurfaceMaterial::Concrete) {
                // Solid low thump + dry gritty transient
                lp = lp * 0.72f + n * 0.28f;
                float thump = std::sin(2.0f * 3.14159f * (95.0f - 30.0f * t) * t) * std::exp(-t * 55.0f);
                s = (thump * 0.45f + lp * 0.35f + n * 0.12f * std::exp(-t * 95.0f)) * env;
            } else if (mat == SurfaceMaterial::Wood) {
                // Warm hollow wooden knock (170Hz + 310Hz resonance)
                lp = lp * 0.80f + n * 0.20f;
                float res1 = std::sin(2.0f * 3.14159f * 168.0f * t) * std::exp(-t * 34.0f);
                float res2 = std::sin(2.0f * 3.14159f * 315.0f * t) * std::exp(-t * 48.0f);
                s = (res1 * 0.52f + res2 * 0.26f + lp * 0.20f) * env;
            } else if (mat == SurfaceMaterial::Metal) {
                // Metallic clank (inharmonic ring + crisp impact)
                float r1 = std::sin(2.0f * 3.14159f * 640.0f * t) * std::exp(-t * 22.0f);
                float r2 = std::sin(2.0f * 3.14159f * 1120.0f * t) * std::exp(-t * 32.0f);
                float r3 = std::sin(2.0f * 3.14159f * 2180.0f * t) * std::exp(-t * 46.0f);
                s = (r1 * 0.32f + r2 * 0.24f + r3 * 0.16f + n * 0.30f * std::exp(-t * 110.0f)) * env;
            } else {
                // Marble: crisp bright heel tap + subtle stone click
                float click = std::sin(2.0f * 3.14159f * 1450.0f * t) * std::exp(-t * 78.0f);
                float stone = std::sin(2.0f * 3.14159f * 420.0f * t) * std::exp(-t * 52.0f);
                s = (click * 0.35f + stone * 0.28f + n * 0.24f * std::exp(-t * 120.0f)) * env;
            }
            buf[i] = s * attack * 0.38f * gain;
        }
        return encodeWav16(buf, sr);
    }

    static std::vector<uint8_t> buildJumpSound() {
        const uint32_t sr = 22050;
        const size_t N = size_t(sr * 0.08f);
        std::vector<float> buf(N, 0.0f);
        uint32_t rng = 777;
        float lp = 0.0f;
        for (size_t i = 0; i < N; ++i) {
            float t = float(i) / float(sr);
            float env = std::sin(3.14159f * (t / 0.08f)) * std::exp(-t * 18.0f);
            lp = lp * 0.85f + nextRand(rng) * 0.15f;
            float push = std::sin(2.0f * 3.14159f * (110.0f + 900.0f * t) * t) * 0.22f;
            buf[i] = (lp * 0.40f + push) * env * 0.35f;
        }
        return encodeWav16(buf, sr);
    }

    static std::vector<uint8_t> buildCrouchSound() {
        const uint32_t sr = 22050;
        const size_t N = size_t(sr * 0.065f);
        std::vector<float> buf(N, 0.0f);
        uint32_t rng = 999;
        float lp = 0.0f;
        for (size_t i = 0; i < N; ++i) {
            float t = float(i) / float(sr);
            float env = std::sin(3.14159f * (t / 0.065f));
            lp = lp * 0.88f + nextRand(rng) * 0.12f;
            buf[i] = lp * env * 0.20f;
        }
        return encodeWav16(buf, sr);
    }
};

} // namespace aether
