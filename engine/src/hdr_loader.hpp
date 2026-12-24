#pragma once
#include "math_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace aether {

struct HdriImage {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<float> rgba; // RGBA32F
    Vec3 peakSunDir{0.42f, 0.72f, -0.55f};
    Vec3 peakSunColor{1.0f, 0.96f, 0.90f};
    bool valid = false;

    static void rgbeToRgb(uint8_t r, uint8_t g, uint8_t b, uint8_t e, float& outR, float& outG, float& outB) {
        if (e == 0) {
            outR = outG = outB = 0.0f;
            return;
        }
        float f = std::ldexp(1.0f, int(e) - (128 + 8));
        // Clamp extreme solar spikes so GI/reflections stay firefly-free
        outR = std::min(r * f, 45.0f);
        outG = std::min(g * f, 45.0f);
        outB = std::min(b * f, 45.0f);
    }

    // Loads Radiance .hdr (both new-style RLE RGBE and uncompressed RGBE)
    bool loadRadianceHdr(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f.is_open()) {
            std::cerr << "[Aether] HDRI not found: " << path << "\n";
            return false;
        }

        std::string line;
        bool foundFormat = false;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) break; // End of header
            if (line.find("FORMAT=32-bit_rle_rgbe") != std::string::npos) foundFormat = true;
        }
        (void)foundFormat;

        // Read resolution line: "-Y <H> +X <W>"
        if (!std::getline(f, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();

        int h = 0, w = 0;
        if (sscanf(line.c_str(), "-Y %d +X %d", &h, &w) != 2) {
            if (sscanf(line.c_str(), "+Y %d +X %d", &h, &w) != 2) {
                std::cerr << "[Aether] Unsupported HDRI resolution header: " << line << "\n";
                return false;
            }
        }
        if (w <= 0 || h <= 0 || w > 16384 || h > 8192) return false;

        width = uint32_t(w);
        height = uint32_t(h);
        rgba.assign(size_t(width) * height * 4, 0.0f);

        std::vector<uint8_t> scanline(size_t(width) * 4);
        for (uint32_t y = 0; y < height; ++y) {
            uint8_t hdr[4];
            if (!f.read(reinterpret_cast<char*>(hdr), 4)) return false;

            if (hdr[0] == 2 && hdr[1] == 2 && (hdr[2] & 0x80) == 0) {
                uint32_t scanW = (uint32_t(hdr[2]) << 8) | uint32_t(hdr[3]);
                if (scanW != width) return false;

                // New-style RLE: 4 separate channel runs
                for (int c = 0; c < 4; ++c) {
                    uint32_t x = 0;
                    while (x < width) {
                        uint8_t code = 0;
                        if (!f.read(reinterpret_cast<char*>(&code), 1)) return false;
                        if (code > 128) {
                            uint32_t count = uint32_t(code) - 128;
                            uint8_t val = 0;
                            if (!f.read(reinterpret_cast<char*>(&val), 1)) return false;
                            if (x + count > width) return false;
                            for (uint32_t k = 0; k < count; ++k) {
                                scanline[(x + k) * 4 + c] = val;
                            }
                            x += count;
                        } else {
                            uint32_t count = uint32_t(code);
                            if (count == 0 || x + count > width) return false;
                            for (uint32_t k = 0; k < count; ++k) {
                                uint8_t val = 0;
                                if (!f.read(reinterpret_cast<char*>(&val), 1)) return false;
                                scanline[(x + k) * 4 + c] = val;
                            }
                            x += count;
                        }
                    }
                }
            } else {
                // Uncompressed RGBE
                scanline[0] = hdr[0]; scanline[1] = hdr[1]; scanline[2] = hdr[2]; scanline[3] = hdr[3];
                if (width > 1) {
                    if (!f.read(reinterpret_cast<char*>(scanline.data() + 4), std::streamsize(width - 1) * 4)) {
                        return false;
                    }
                }
            }

            float* dst = rgba.data() + size_t(y) * width * 4;
            for (uint32_t x = 0; x < width; ++x) {
                float r, g, b;
                rgbeToRgb(scanline[x * 4 + 0], scanline[x * 4 + 1], scanline[x * 4 + 2], scanline[x * 4 + 3], r, g, b);
                dst[x * 4 + 0] = r;
                dst[x * 4 + 1] = g;
                dst[x * 4 + 2] = b;
                dst[x * 4 + 3] = 1.0f;
            }
        }

        // Locate brightest upper-hemisphere pixel to align sun shafts with HDRI sky
        float maxLum = 0.0f;
        uint32_t bestX = width / 2, bestY = height / 4;
        for (uint32_t y = 2; y < height / 2; y += 2) {
            for (uint32_t x = 0; x < width; x += 2) {
                const float* p = rgba.data() + (size_t(y) * width + x) * 4;
                float lum = p[0] * 0.2126f + p[1] * 0.7152f + p[2] * 0.0722f;
                if (lum > maxLum) {
                    maxLum = lum;
                    bestX = x;
                    bestY = y;
                }
            }
        }
        float u = (float(bestX) + 0.5f) / float(width);
        float v = (float(bestY) + 0.5f) / float(height);
        float theta = (u - 0.5f) * 2.0f * 3.14159265f;
        float phi = v * 3.14159265f;
        peakSunDir = normalize(Vec3(std::sin(phi) * std::sin(theta), std::cos(phi), -std::sin(phi) * std::cos(theta)));
        // Ensure a pleasant architectural sun elevation through ceiling holes
        if (peakSunDir.y < 0.35f) {
            peakSunDir = normalize(Vec3(peakSunDir.x, 0.65f, peakSunDir.z));
        }

        valid = true;
        std::cout << "[Aether] Loaded Poly Haven HDRI: " << path << " (" << width << "x" << height << ")\n";
        return true;
    }

    // Fallback procedural physical sky if HDRI file is missing
    void createFallbackSky(uint32_t w = 256, uint32_t h = 128) {
        width = w;
        height = h;
        rgba.resize(size_t(w) * h * 4);
        Vec3 sunD = normalize(Vec3(0.42f, 0.72f, -0.55f));
        for (uint32_t y = 0; y < h; ++y) {
            float v = (float(y) + 0.5f) / float(h);
            float phi = v * 3.14159265f;
            for (uint32_t x = 0; x < w; ++x) {
                float u = (float(x) + 0.5f) / float(w);
                float theta = (u - 0.5f) * 2.0f * 3.14159265f;
                Vec3 d(std::sin(phi) * std::sin(theta), std::cos(phi), -std::sin(phi) * std::cos(theta));
                float up = std::max(d.y, 0.0f);
                Vec3 sky = Vec3(0.75f, 0.86f, 0.98f) * (1.0f - std::pow(up, 0.55f)) +
                           Vec3(0.24f, 0.48f, 0.88f) * std::pow(up, 0.55f);
                float sunDot = std::max(dot(d, sunD), 0.0f);
                sky += Vec3(1.0f, 0.94f, 0.82f) * (std::pow(sunDot, 24.0f) * 1.5f + std::pow(sunDot, 256.0f) * 18.0f);
                if (d.y < 0.0f) sky = Vec3(0.28f, 0.29f, 0.30f);
                float* p = rgba.data() + (size_t(y) * w + x) * 4;
                p[0] = sky.x; p[1] = sky.y; p[2] = sky.z; p[3] = 1.0f;
            }
        }
        peakSunDir = sunD;
        valid = true;
    }
};

} // namespace aether
