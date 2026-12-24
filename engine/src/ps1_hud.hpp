#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace aether {

struct HudState {
    float fps = 0.0f;
    float frameMs = 0.0f;
    bool noclip = false;
    std::string surface = "CONCRETE";
    int fov = 74;
    std::string reconstructStatus = "SVGF";
    std::string rrPresetStatus = "DEFAULT";
    std::string dlssStatus = "QUALITY";
    std::string reflexStatus = "OFF";
    std::string rtBackendStatus = "SW-BVH";
    int ptSpp = 1;
    int ptBounces = 2;
    uint32_t renderW = 1280, renderH = 720;
    uint32_t displayW = 1280, displayH = 720;
    int debugMode = 0;
    float exposure = 0.94f;
    bool hudVisible = true;
    bool menuOpen = false;
    int menuIndex = 0;
    bool mouseCaptured = false;
};

// Minimalist PlayStation 1 Era HUD Rasterizer using bundled TTF fonts from fonts/
// Palette: High-contrast muted obsidian (#0B0D10), bone-white (#E8E6DF), steel (#7A828C), ochre (#C8A862)
// Zero emojis, crisp 1px vector geometry & custom vector icons.
class Ps1Hud {
public:
    static constexpr int MENU_ITEMS = 10;
    static constexpr int MENU_W = 432;
    static constexpr int MENU_H = 374;
    static constexpr int MENU_ROW_Y0 = 56;
    static constexpr int MENU_ROW_H = 28;

    uint32_t width = 1280;
    uint32_t height = 720;
    std::vector<uint8_t> rgba;
    bool dirty = true;

    bool fontLoaded = false;
    std::vector<uint8_t> fontData;
    stbtt_fontinfo font{};

    // Hit-test mouse click (client coords) against the centered PS1 TAB menu.
    // Returns row index 0..MENU_ITEMS-1, or -1 if outside menu.
    // outDir = -1 if clicked left side of value column, +1 if clicked right side / row body.
    static int menuRowHitTest(int mouseX, int mouseY, int winW, int winH, int& outDir) {
        int mx = (winW - MENU_W) / 2;
        int my = (winH - MENU_H) / 2;
        if (mouseX < mx + 12 || mouseX > mx + MENU_W - 12) return -1;
        for (int i = 0; i < MENU_ITEMS; ++i) {
            int ry0 = my + MENU_ROW_Y0 + i * MENU_ROW_H - 4;
            int ry1 = ry0 + 24;
            if (mouseY >= ry0 && mouseY <= ry1) {
                // Value column starts at mx + 230; left half of value column decrements, right half increments
                outDir = (mouseX >= mx + 220 && mouseX < mx + 315) ? -1 : 1;
                return i;
            }
        }
        return -1;
    }

    bool init(uint32_t w, uint32_t h, const std::string& fontDir = "fonts") {
        width = w;
        height = h;
        rgba.assign(size_t(w) * h * 4, 0);

        const char* candidates[] = {
            "/AetherPS1.ttf",
            "/AetherMonoBold.ttf",
            "/AetherMono.ttf"
        };
        for (const char* c : candidates) {
            std::string path = fontDir + c;
            std::ifstream f(path, std::ios::binary | std::ios::ate);
            if (!f.is_open()) continue;
            size_t sz = size_t(f.tellg());
            f.seekg(0);
            fontData.resize(sz);
            f.read(reinterpret_cast<char*>(fontData.data()), std::streamsize(sz));
            if (stbtt_InitFont(&font, fontData.data(), stbtt_GetFontOffsetForIndex(fontData.data(), 0))) {
                fontLoaded = true;
                std::cout << "[VERO HUD] Loaded PS1 font: " << path << "\n";
                break;
            }
        }
        return true;
    }

    void render(const HudState& st) {
        std::memset(rgba.data(), 0, rgba.size());
        if (!st.hudVisible && !st.menuOpen) {
            dirty = true;
            return;
        }

        // Authentic PS1 muted high-contrast palette (no garish/neon colors!)
        const uint8_t bg[4]      = {11, 13, 16, 212};   // #0B0D10 deep obsidian
        const uint8_t border[4]  = {118, 126, 136, 224}; // #767E88 muted steel
        const uint8_t bone[4]    = {232, 230, 223, 255}; // #E8E6DF bone white
        const uint8_t muted[4]   = {142, 148, 156, 240}; // #8E949C cool grey
        const uint8_t ochre[4]   = {200, 168, 98, 255};  // #C8A862 restrained PS1 ochre
        const uint8_t selBg[4]   = {200, 168, 98, 42};

        // 1. Minimalist Center Crosshair (only when menu closed)
        if (!st.menuOpen) {
            int cx = int(width) / 2;
            int cy = int(height) / 2;
            fillRect(cx - 1, cy - 1, 3, 3, bg);
            putPixel(cx, cy, bone);
        }

        // 2. Top-Left Compact PS1 Telemetry Strip
        {
            int x = 18, y = 16, w = 338, h = 70;
            fillRect(x, y, w, h, bg);
            drawBoxFrame(x, y, w, h, border, ochre);

            // Custom vector diamond icon (no emojis)
            drawDiamondIcon(x + 14, y + 17, 4, ochre);
            drawText(x + 26, y + 21, 13.0f, "VERO // 0.5.0", bone);

            std::ostringstream fpsStr;
            fpsStr << std::fixed << std::setprecision(0) << st.fps << " FPS";
            drawText(x + 244, y + 21, 13.0f, fpsStr.str(), ochre);

            // 1px PS1 divider
            fillRect(x + 10, y + 29, w - 20, 1, border);

            std::ostringstream line2;
            line2 << "PT " << st.ptSpp << "SPP " << st.ptBounces << "B [" << st.rtBackendStatus << "] | " << st.reconstructStatus;
            drawText(x + 12, y + 46, 11.0f, line2.str(), bone);

            std::ostringstream line3;
            line3 << st.renderW << "x" << st.renderH << " -> " << st.displayW << "x" << st.displayH
                  << "  " << std::fixed << std::setprecision(1) << st.frameMs << "MS";
            drawText(x + 12, y + 61, 10.0f, line3.str(), muted);
        }

        // 3. Bottom-Left Mode & Surface Material Readout
        {
            int x = 18, y = int(height) - 46, w = 264, h = 30;
            fillRect(x, y, w, h, bg);
            drawBoxFrame(x, y, w, h, border, ochre);
            drawStepIcon(x + 12, y + 10, ochre);

            std::ostringstream loc;
            loc << (st.noclip ? "NOCLIP" : "FPS") << "  //  " << st.surface << "  //  FOV " << st.fov;
            drawText(x + 28, y + 19, 11.0f, loc.str(), bone);
        }

        // 4. Bottom-Right Subtle Key Hint
        {
            int w = 184, h = 24;
            int x = int(width) - w - 18;
            int y = int(height) - h - 16;
            fillRect(x, y, w, h, bg);
            drawBoxFrame(x, y, w, h, border, ochre);
            drawText(x + 10, y + 16, 10.0f, "[TAB] MENU   [H] HUD", muted);
        }

        // 5. Working Interactive PS1 System Menu (on TAB)
        if (st.menuOpen) {
            int mw = MENU_W, mh = MENU_H;
            int mx = (int(width) - mw) / 2;
            int my = (int(height) - mh) / 2;
            fillRect(mx, my, mw, mh, bg);
            drawBoxFrame(mx, my, mw, mh, border, ochre);
            drawBoxFrame(mx + 4, my + 4, mw - 8, mh - 8, border, border);

            drawDiamondIcon(mx + 22, my + 26, 4, ochre);
            drawText(mx + 34, my + 30, 14.2f, "PATH TRACING CONFIG", bone);
            drawText(mx + mw - 86, my + 30, 10.0f, "VER 4.2", muted);
            fillRect(mx + 14, my + 42, mw - 28, 1, border);

            const char* dbgNames[] = {"FINAL", "PT RAW", "SPEC HIT", "NORMALS", "ALBEDO", "ROUGH", "DIRECT"};
            std::string dbg = (st.debugMode >= 0 && st.debugMode <= 6) ? dbgNames[st.debugMode] : "FINAL";
            std::ostringstream expS;
            expS << std::fixed << std::setprecision(2) << st.exposure;

            const char* labels[MENU_ITEMS] = {
                "RECONSTRUCT",
                "RR PRESET",
                "DLSS SCALE",
                "PT RAYS (SPP)",
                "PT BOUNCES",
                "NVIDIA REFLEX",
                "AOV VIEW",
                "EXPOSURE",
                "RESUME",
                "EXIT"
            };
            std::string values[MENU_ITEMS] = {
                "< " + st.reconstructStatus + " >",
                "< " + st.rrPresetStatus + " >",
                "< " + st.dlssStatus + " >",
                "< " + std::to_string(st.ptSpp) + " SPP >",
                "< " + std::to_string(st.ptBounces) + " >",
                "< " + st.reflexStatus + " >",
                "< " + dbg + " >",
                "< " + expS.str() + " >",
                "",
                ""
            };

            for (int i = 0; i < MENU_ITEMS; ++i) {
                int ry = my + MENU_ROW_Y0 + i * MENU_ROW_H;
                bool sel = (i == st.menuIndex);
                if (sel) {
                    fillRect(mx + 14, ry - 4, mw - 28, 24, selBg);
                    fillRect(mx + 14, ry - 4, 3, 24, ochre);
                    drawArrowIcon(mx + 24, ry + 8, ochre);
                }
                drawText(mx + 38, ry + 13, 12.0f, labels[i], sel ? ochre : bone);
                if (!values[i].empty()) {
                    drawText(mx + 236, ry + 13, 12.0f, values[i], sel ? bone : muted);
                }
            }

            fillRect(mx + 14, my + mh - 32, mw - 28, 1, border);
            drawText(mx + 18, my + mh - 14, 10.0f, "W/S OR ARROWS  |  A/D OR CLICK  |  ENTER", muted);
        }

        dirty = true;
    }

private:
    void putPixel(int x, int y, const uint8_t c[4]) {
        if (x < 0 || y < 0 || x >= int(width) || y >= int(height)) return;
        uint8_t* p = rgba.data() + (size_t(y) * width + x) * 4;
        float a = c[3] / 255.0f;
        float invA = 1.0f - a;
        p[0] = uint8_t(c[0] * a + p[0] * invA);
        p[1] = uint8_t(c[1] * a + p[1] * invA);
        p[2] = uint8_t(c[2] * a + p[2] * invA);
        p[3] = uint8_t(std::min(255.0f, c[3] + p[3] * invA));
    }

    void fillRect(int x, int y, int w, int h, const uint8_t c[4]) {
        int x0 = std::max(0, x), y0 = std::max(0, y);
        int x1 = std::min(int(width), x + w), y1 = std::min(int(height), y + h);
        for (int yy = y0; yy < y1; ++yy) {
            for (int xx = x0; xx < x1; ++xx) putPixel(xx, yy, c);
        }
    }

    // Crisp 1px PS1 geometric border with corner accent ticks
    void drawBoxFrame(int x, int y, int w, int h, const uint8_t frame[4], const uint8_t tick[4]) {
        fillRect(x, y, w, 1, frame);
        fillRect(x, y + h - 1, w, 1, frame);
        fillRect(x, y, 1, h, frame);
        fillRect(x + w - 1, y, 1, h, frame);
        // Corner ticks
        fillRect(x, y, 6, 1, tick); fillRect(x, y, 1, 6, tick);
        fillRect(x + w - 6, y, 6, 1, tick); fillRect(x + w - 1, y, 1, 6, tick);
        fillRect(x, y + h - 1, 6, 1, tick); fillRect(x, y + h - 6, 1, 6, tick);
        fillRect(x + w - 6, y + h - 1, 6, 1, tick); fillRect(x + w - 1, y + h - 6, 1, 6, tick);
    }

    // Custom vector icons (zero emojis)
    void drawDiamondIcon(int cx, int cy, int r, const uint8_t c[4]) {
        for (int dy = -r; dy <= r; ++dy) {
            int span = r - std::abs(dy);
            for (int dx = -span; dx <= span; ++dx) putPixel(cx + dx, cy + dy, c);
        }
    }

    void drawArrowIcon(int x, int cy, const uint8_t c[4]) {
        for (int i = 0; i < 5; ++i) {
            fillRect(x + i, cy - (4 - i), 1, (4 - i) * 2 + 1, c);
        }
    }

    void drawStepIcon(int x, int y, const uint8_t c[4]) {
        fillRect(x, y + 6, 4, 4, c);
        fillRect(x + 4, y + 3, 4, 7, c);
        fillRect(x + 8, y, 4, 10, c);
    }

    void drawText(int x, int baselineY, float pxHeight, const std::string& text, const uint8_t color[4]) {
        if (!fontLoaded) return;
        float scale = stbtt_ScaleForPixelHeight(&font, pxHeight);
        float penX = float(x);

        for (char ch : text) {
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&font, ch, &adv, &lsb);
            int x0, y0, x1, y1;
            stbtt_GetCodepointBitmapBox(&font, ch, scale, scale, &x0, &y0, &x1, &y1);
            int bw = x1 - x0;
            int bh = y1 - y0;
            if (bw > 0 && bh > 0) {
                std::vector<uint8_t> bmp(size_t(bw) * bh, 0);
                stbtt_MakeCodepointBitmap(&font, bmp.data(), bw, bh, bw, scale, scale, ch);
                for (int by = 0; by < bh; ++by) {
                    for (int bx = 0; bx < bw; ++bx) {
                        uint8_t cov = bmp[size_t(by) * bw + bx];
                        if (cov < 24) continue;
                        uint8_t pc[4] = {color[0], color[1], color[2], uint8_t((uint32_t(cov) * color[3]) / 255u)};
                        putPixel(int(penX) + x0 + bx, baselineY + y0 + by, pc);
                    }
                }
            }
            penX += adv * scale;
        }
    }
};

} // namespace aether
