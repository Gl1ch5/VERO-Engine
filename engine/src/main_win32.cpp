#define VERO_AUDIO_IMPLEMENTATION
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>

#define AETHER_ENABLE_IMGUI

#include "agent_server.hpp"
#include "player_controller.hpp"
#include "ps1_hud.hpp"
#include "scene.hpp"
#include "vk_renderer.hpp"
#include "gpu_profiler.hpp"
#include "ecs.hpp"
#include "project_system.hpp"
#include "physics/physics_world.hpp"
#include "physics/jolt_backend.hpp"
#include "physics/xpbd_rope.hpp"
#include "scripting_js.hpp"
#include "scripting_cpp.hpp"
#include "ui_bridge.hpp"
#include "font_loader.hpp"
#include "logger.hpp"
#include "crash_reporter.hpp"
#include "undo_redo.hpp"
#include "debug_draw.hpp"
#include "input_system.hpp"
#include "audio.hpp"
#include "module.hpp"
#include "../modules/vehicle_arcade/vehicle_arcade_module.hpp"
#include "../modules/fluid_sim/fluid_sim_module.hpp"
#include "../modules/steam_audio/steam_audio_module.hpp"
#include "../modules/weather/weather_module.hpp"
#include "../modules/physics_grabber/physics_grabber_module.hpp"
#include "physics/xpbd_cloth.hpp"
#include "sequencer.hpp"
#include "save_system.hpp"
#include "export_build.hpp"
#include "vero_studio_ui.hpp"
#include "../third_party/imguizmo/ImGuizmo.h" 
#include <filesystem>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

using namespace aether;

static bool g_keys[256] = {};
static bool g_mouseCaptured = false;
static bool g_menuOpen = false;
static bool g_imguiOpen = false;
static bool g_isFullscreen = false;
static WINDOWPLACEMENT g_windowedPlacement{sizeof(WINDOWPLACEMENT)};
static bool g_toggleFullscreen = false;
static bool g_resizePending = false;
enum class PlayState { Stopped = 0, Playing = 1, Paused = 2 };
static PlayState g_playState = PlayState::Playing;
static std::string g_playSnapshotJson;
static ImGuizmo::OPERATION g_gizmoOp = ImGuizmo::TRANSLATE;
static vero::UndoRedoStack g_undoStack(64);
static vero::DebugDraw g_debugDraw;
static vero::InputSystem g_inputSys;
static vero::AudioSystem g_audioSys;
static vero::ModuleRegistry g_modules;
static vero::VehicleArcadeModule* g_vehicleMod = nullptr;
static vero::FluidSimModule* g_fluidMod = nullptr;
static vero::SteamAudioModule* g_steamAudioMod = nullptr;
static vero::WeatherModule* g_weatherMod = nullptr;
static vero::PhysicsGrabberModule* g_grabberMod = nullptr;
static vero::XpbdClothSolver g_clothSolver;
static vero::CameraSequencer g_sequencer;
static vero::SaveSystem g_saveSys;
static vero::StudioState g_studioState;
static bool g_cliPlayMode = false;
static vero::ECSWorld* g_ecsPtr = nullptr;
static vero::ProjectSystem* g_projPtr = nullptr;
static bool g_requestSaveScene = false;
static bool g_requestUndo = false;
static bool g_requestRedo = false;
static bool g_requestPlay = false;
static bool g_requestPause = false;
static bool g_requestStop = false;
static bool g_requestBenchmark = false;
static std::string g_pendingSceneLoad;
static uint32_t g_pendingW = 1280;
static uint32_t g_pendingH = 720;

static float g_mouseDX = 0.0f;
static float g_mouseDY = 0.0f;
static bool g_running = true;
static bool g_toggleNoclip = false;
static bool g_toggleHud = false;
static bool g_toggleMenu = false;
static bool g_toggleImGui = false;
static bool g_reloadShaders = false;
static bool g_hotReloadScripts = false;
static vero::ECSWorld* g_veroEcs = nullptr;
static vero::ProjectSystem* g_veroProj = nullptr;
static int g_selectedEntityIdx = -1;
static int g_setDebugMode = -1;
static int g_setDlssMode = -1;
static bool g_cycleReflex = false;
static bool g_cycleReconstruct = false;
static bool g_cycleSpp = false;
static int g_menuDirY = 0;
static int g_menuDirX = 0;
static bool g_menuConfirm = false;
static bool g_menuClick = false;
static int g_menuClickX = 0;
static int g_menuClickY = 0;

static void setMouseCapture(HWND hwnd, bool cap) {
    if (cap == g_mouseCaptured) return;
    g_mouseCaptured = cap;
    if (cap) {
        ShowCursor(FALSE);
        RECT rc;
        GetClientRect(hwnd, &rc);
        POINT c{(rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2};
        ClientToScreen(hwnd, &c);
        SetCursorPos(c.x, c.y);
        SetCapture(hwnd);
    } else {
        ReleaseCapture();
        ShowCursor(TRUE);
    }
}

static void toggleBorderlessFullscreen(HWND hwnd) {
    DWORD style = DWORD(GetWindowLongA(hwnd, GWL_STYLE));
    if (!g_isFullscreen) {
        GetWindowPlacement(hwnd, &g_windowedPlacement);
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{sizeof(MONITORINFO)};
        if (GetMonitorInfoA(mon, &mi)) {
            SetWindowLongA(hwnd, GWL_STYLE, LONG((style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP | WS_VISIBLE));
            SetWindowPos(hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            g_isFullscreen = true;
        }
    } else {
        SetWindowLongA(hwnd, GWL_STYLE, LONG((style & ~WS_POPUP) | WS_OVERLAPPEDWINDOW | WS_VISIBLE));
        SetWindowPlacement(hwnd, &g_windowedPlacement);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        g_isFullscreen = false;
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_imguiOpen) {
        if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) {
            return 1;
        }
    }
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            g_running = false;
            PostQuitMessage(0);
            return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) {
                uint32_t nw = uint32_t(LOWORD(lp));
                uint32_t nh = uint32_t(HIWORD(lp));
                if (nw >= 64 && nh >= 64) {
                    g_pendingW = nw;
                    g_pendingH = nh;
                    g_resizePending = true;
                }
            }
            return 0;
        case WM_SYSKEYDOWN:
            if (wp == VK_RETURN && (lp & (1 << 29))) {
                g_toggleFullscreen = true;
                return 0;
            }
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_SYSCHAR:
            if (wp == VK_RETURN) return 0; // Suppress Windows beep on Alt+Enter
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_KEYDOWN:
        if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
            if (wp == 'S') { g_requestSaveScene = true; return 0; }
            if (wp == 'Z') { g_requestUndo = true; return 0; }
            if (wp == 'Y') { g_requestRedo = true; return 0; }
        }
        if (g_imguiOpen && g_playState != PlayState::Playing) {
            if (wp == 'W') g_gizmoOp = ImGuizmo::TRANSLATE;
            if (wp == 'E') g_gizmoOp = ImGuizmo::ROTATE;
            if (wp == 'R') g_gizmoOp = ImGuizmo::SCALE;
        }
            if (wp < 256) g_keys[wp] = true;
            if (wp == VK_F11) {
                g_toggleImGui = true;
                return 0;
            }
            if (g_imguiOpen) {
                if (wp == VK_ESCAPE) {
                    g_toggleImGui = true;
                    return 0;
                }
                return 0;
            }
            if (wp == VK_TAB) {
                g_toggleMenu = true;
                return 0;
            }
            if (wp == VK_ESCAPE) {
                if (g_menuOpen) {
                    g_toggleMenu = true;
                } else if (g_mouseCaptured) {
                    setMouseCapture(hwnd, false);
                } else {
                    g_toggleMenu = true;
                }
                return 0;
            }
            if (g_menuOpen) {
                if (wp == VK_UP || wp == 'W') g_menuDirY = -1;
                if (wp == VK_DOWN || wp == 'S') g_menuDirY = 1;
                if (wp == VK_LEFT || wp == 'A') g_menuDirX = -1;
                if (wp == VK_RIGHT || wp == 'D') g_menuDirX = 1;
                if (wp == VK_RETURN || wp == VK_SPACE) g_menuConfirm = true;
                return 0;
            }
            if (wp == 'H') g_toggleHud = true;
            if (wp == 'V') g_toggleNoclip = true;
            if (wp == VK_F5) { g_reloadShaders = true; g_hotReloadScripts = true; }
            if (wp == VK_F1) g_setDlssMode = 0;
            if (wp == VK_F2) g_setDlssMode = 1;
            if (wp == VK_F3) g_setDlssMode = 2;
            if (wp == VK_F4) g_setDlssMode = 3;
            if (wp == VK_F6) g_cycleReflex = true;
            if (wp == VK_F7) g_cycleReconstruct = true;
            if (wp == VK_F8) g_cycleSpp = true;
            if (wp >= '1' && wp <= '7') g_setDebugMode = int(wp - '1');
            return 0;
        case WM_KEYUP:
            if (wp < 256) g_keys[wp] = false;
            return 0;
        case WM_LBUTTONDOWN:
            if (g_imguiOpen) {
                return 0;
            }
            if (g_menuOpen) {
                g_menuClick = true;
                g_menuClickX = int(short(LOWORD(lp)));
                g_menuClickY = int(short(HIWORD(lp)));
            } else if (!g_mouseCaptured) {
                setMouseCapture(hwnd, true);
            }
            return 0;
        case WM_RBUTTONDOWN:
            if (!g_imguiOpen) setMouseCapture(hwnd, false);
            return 0;
        case WM_KILLFOCUS:
            setMouseCapture(hwnd, false);
            std::memset(g_keys, 0, sizeof(g_keys));
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

static std::string toUpperStr(std::string s) {
    for (char& c : s) c = char(std::toupper((unsigned char)c));
    return s;
}

static void drawAetherImGui(VulkanRenderer& renderer, Scene& scene, PlayerController& player,
                            HWND hwnd, float smoothFps, float smoothMs) {
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!g_cliPlayMode && g_ecsPtr && g_projPtr) {
        g_studioState.fps = smoothFps;
        g_studioState.gpuMs = smoothMs;
        vero::VeroStudioUI::renderFrame(g_studioState, *g_ecsPtr, scene, *g_projPtr, g_undoStack, g_sequencer, ImGui::GetTime());
    }

    ImGui::SetNextWindowPos(ImVec2(18, 18), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(410, 640), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("VERO Engine v0.6.1 — Studio Inspector [F11]", &g_imguiOpen)) {
        // Editor Toolbar: Play / Pause / Stop / Save / Undo / Redo / Gizmo
        if (ImGui::Button(g_playState == PlayState::Playing ? "Playing" : "Play")) g_requestPlay = true;
        ImGui::SameLine();
        if (ImGui::Button("Pause")) g_requestPause = true;
        ImGui::SameLine();
        if (ImGui::Button("Stop")) g_requestStop = true;
        ImGui::SameLine();
        if (ImGui::Button("Save (Ctrl+S)")) g_requestSaveScene = true;
        ImGui::SameLine();
        if (ImGui::Button("Undo")) g_requestUndo = true;
        ImGui::SameLine();
        if (ImGui::Button("Redo")) g_requestRedo = true;
        ImGui::SameLine();
        if (ImGui::Button("Benchmark")) g_requestBenchmark = true;
        ImGui::Checkbox("Debug Draw", &g_debugDraw.enabled);
        ImGui::SameLine();
        ImGui::Checkbox("Show Colliders", &g_debugDraw.showColliders);
        if (ImGui::RadioButton("Move [W]", g_gizmoOp == ImGuizmo::TRANSLATE)) g_gizmoOp = ImGuizmo::TRANSLATE;
        ImGui::SameLine();
        if (ImGui::RadioButton("Rotate [E]", g_gizmoOp == ImGuizmo::ROTATE)) g_gizmoOp = ImGuizmo::ROTATE;
        ImGui::SameLine();
        if (ImGui::RadioButton("Scale [R]", g_gizmoOp == ImGuizmo::SCALE)) g_gizmoOp = ImGuizmo::SCALE;
        ImGui::Separator();

        if (ImGui::CollapsingHeader("Procedural Skybox (Nishita / Rayleigh+Mie)", ImGuiTreeNodeFlags_DefaultOpen)) {
            int modeIdx = (scene.env.sky.skyMode == "hdri") ? 1 : 0;
            const char* modes[] = {"Procedural (Nishita)", "HDRI Map"};
            if (ImGui::Combo("Sky Mode", &modeIdx, modes, 2)) {
                scene.env.sky.skyMode = (modeIdx == 1) ? "hdri" : "procedural";
                scene.environmentDirty = true;
            }
            if (ImGui::SliderFloat("Sun Elevation", &scene.env.sky.sunElevationDeg, -5.0f, 89.0f)) {
                scene.env.sunDir = scene.env.sky.computeSunDirection();
            }
            if (ImGui::SliderFloat("Sun Azimuth", &scene.env.sky.sunAzimuthDeg, 0.0f, 360.0f)) {
                scene.env.sunDir = scene.env.sky.computeSunDirection();
            }
            if (ImGui::SliderFloat("Sun Intensity", &scene.env.sky.sunIntensity, 0.1f, 20.0f)) {
                scene.env.sunIntensity = scene.env.sky.sunIntensity;
            }
            ImGui::SliderFloat("Turbidity", &scene.env.sky.turbidity, 1.0f, 10.0f);
            ImGui::ColorEdit3("Sun Color", &scene.env.sky.sunColor.x);
            scene.env.sunColor = scene.env.sky.sunColor;
            ImGui::ColorEdit3("Ground Albedo", &scene.env.sky.groundAlbedo.x);
        }

        if (ImGui::CollapsingHeader("Physical Camera & Post-Processing")) {
            ImGui::Checkbox("Physical Camera (ISO/Aperture/Shutter)", &scene.env.physCam.enabled);
            if (scene.env.physCam.enabled) {
                ImGui::SliderFloat("ISO", &scene.env.physCam.iso, 50.0f, 6400.0f);
                ImGui::SliderFloat("Aperture (f/)", &scene.env.physCam.aperture, 1.4f, 22.0f);
                float invShutter = 1.0f / std::max(scene.env.physCam.shutterSpeed, 1e-4f);
                if (ImGui::SliderFloat("Shutter (1/s)", &invShutter, 15.0f, 4000.0f)) {
                    scene.env.physCam.shutterSpeed = 1.0f / invShutter;
                }
                ImGui::Text("Computed EV100: %.2f", scene.env.physCam.computeEV100());
            }
            ImGui::Checkbox("Bloom", &scene.env.postToggles.bloomEnabled);
            ImGui::SameLine();
            ImGui::Checkbox("Vignette", &scene.env.postToggles.vignetteEnabled);
            ImGui::SameLine();
            ImGui::Checkbox("Chromatic Ab.", &scene.env.postToggles.chromaticAbEnabled);
            ImGui::Checkbox("Film Grain", &scene.env.postToggles.filmGrainEnabled);
            ImGui::SameLine();
            ImGui::Checkbox("Lens Distortion", &scene.env.postToggles.lensDistortEnabled);
            if (scene.env.postToggles.vignetteEnabled) ImGui::SliderFloat("Vignette Str", &scene.env.postToggles.vignetteStrength, 0.0f, 1.0f);
            if (scene.env.postToggles.filmGrainEnabled) ImGui::SliderFloat("Film Grain Str", &scene.env.postToggles.filmGrainStrength, 0.0f, 0.15f);
        }

        if (ImGui::CollapsingHeader("Console (Engine & QuickJS Logs)")) {
            if (ImGui::Button("Clear Console")) vero::Logger::instance().clear();
            ImGui::BeginChild("VeroConsoleScroll", ImVec2(0, 140), true);
            auto logs = vero::Logger::instance().getEntries(128);
            for (const auto& le : logs) {
                ImVec4 col(0.85f, 0.87f, 0.90f, 1.0f);
                if (le.level == vero::LogLevel::Warn)  col = ImVec4(1.0f, 0.82f, 0.30f, 1.0f);
                if (le.level == vero::LogLevel::Error) col = ImVec4(1.0f, 0.35f, 0.35f, 1.0f);
                ImGui::TextColored(col, "[%s][%s] %s", le.timestamp.c_str(), le.category.c_str(), le.message.c_str());
            }
            ImGui::EndChild();
        }
        // ---- Telemetry & Display ----
        ImGui::Text("GPU: %s", renderer.gpuName.c_str());
        ImGui::Text("FPS: %.1f (%.2f ms) | RT: %s", smoothFps, smoothMs,
                    renderer.hwRtSupported ? "HARDWARE RT" : "SW-BVH");
        ImGui::Text("Resolution: %ux%u -> %ux%u",
                    renderer.renderW, renderer.renderH, renderer.displayW, renderer.displayH);

        if (ImGui::Button(g_isFullscreen ? "Exit Borderless Fullscreen (Alt+Enter)" : "Borderless Fullscreen (Alt+Enter)", ImVec2(-1, 0))) {
            g_toggleFullscreen = true;
        }
        ImGui::Separator();

        // ---- Path Tracing & DLSS RR ----
        if (ImGui::CollapsingHeader("Path Tracing & DLSS Ray Reconstruction", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* recItems[] = {"DLSS RR", "SVGF", "Off (Raw PT)"};
            int recIdx = int(renderer.reconstructMode);
            if (ImGui::Combo("Reconstruct", &recIdx, recItems, 3)) {
                renderer.setReconstructMode(static_cast<ReconstructMode>(recIdx));
            }

            const char* dlssItems[] = {"DLAA (100%)", "Quality", "Balanced", "Performance", "Ultra Perf"};
            int dlssIdx = int(renderer.sl.dlssMode);
            if (ImGui::Combo("DLSS Mode", &dlssIdx, dlssItems, 5)) {
                renderer.setDlssMode(static_cast<DlssMode>(dlssIdx));
            }

            const char* presetItems[] = {"Default", "Preset D", "Preset E", "Preset F"};
            int presetIdx = int(renderer.rrPreset);
            if (ImGui::Combo("RR Preset", &presetIdx, presetItems, 4)) {
                renderer.setRrPreset(static_cast<RrPreset>(presetIdx));
            }

            const char* reflexItems[] = {"Off", "On", "On + Boost"};
            int reflexIdx = int(renderer.sl.reflexMode);
            if (ImGui::Combo("NVIDIA Reflex", &reflexIdx, reflexItems, 3)) {
                renderer.setReflexMode(static_cast<ReflexMode>(reflexIdx));
            }

            int spp = renderer.ptSpp;
            if (ImGui::SliderInt("Samples / Pixel (SPP)", &spp, 1, 8)) {
                renderer.setPtSpp(spp);
            }
            int bnc = renderer.ptBounces;
            if (ImGui::SliderInt("Max Bounces", &bnc, 1, 4)) {
                renderer.setPtBounces(bnc);
            }

            if (ImGui::Checkbox("Enable Jitter (Halton Subpixel)", &renderer.enableJitter)) {
                renderer.frameIndex = 0;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(?)");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Diagnostic toggle: zeros both shader ray jitter and sl::Constants::jitterOffset.");
            }

            const char* aovItems[] = {"0: Beauty", "1: GI", "2: Reflections", "3: AO", "4: Normals", "5: Albedo", "6: Direct"};
            int dbg = 0;
            {
                std::lock_guard<std::mutex> lk(scene.mtx);
                dbg = scene.env.debugMode;
            }
            if (ImGui::Combo("AOV Debug View", &dbg, aovItems, 7)) {
                std::lock_guard<std::mutex> lk(scene.mtx);
                scene.env.debugMode = dbg;
            }
        }

        // ---- Mini-ReShade: Tone Mapping, Exposure, Auto-Exposure, 3D LUT ----
        if (ImGui::CollapsingHeader("Mini-ReShade (Color Grading & LUT)", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* tmItems[] = {"AgX", "ACES Filmic", "Khronos PBR Neutral", "Reinhard"};
            int tmIdx = int(renderer.colorGrading.toneMapMode);
            if (ImGui::Combo("Tone Mapping", &tmIdx, tmItems, 4)) {
                renderer.colorGrading.toneMapMode = static_cast<ToneMapMode>(tmIdx);
            }

            ImGui::SliderFloat("Manual Exposure (EV)", &renderer.colorGrading.manualEV, -4.0f, 4.0f, "%+.2f EV");
            {
                std::lock_guard<std::mutex> lk(scene.mtx);
                ImGui::SliderFloat("Base Exposure", &scene.env.exposure, 0.25f, 2.50f, "%.2f");
                ImGui::SliderFloat("Bloom Strength", &scene.env.bloomStrength, 0.0f, 1.0f, "%.2f");
            }

            ImGui::Checkbox("Auto-Exposure (Compute Histogram)", &renderer.colorGrading.autoExposure);
            if (renderer.colorGrading.autoExposure) {
                ImGui::Indent(12.0f);
                ImGui::Text("Live Adapted Exp: %.3fx | Avg Lum: %.4f",
                            renderer.getAdaptedExposure(), renderer.getAvgLuminance());
                ImGui::SliderFloat("Adapt Speed Up", &renderer.colorGrading.adaptSpeedUp, 0.1f, 8.0f, "%.2f");
                ImGui::SliderFloat("Adapt Speed Down", &renderer.colorGrading.adaptSpeedDown, 0.1f, 8.0f, "%.2f");
                ImGui::SliderFloat("Min EV", &renderer.colorGrading.minEV, -6.0f, 0.0f, "%.1f EV");
                ImGui::SliderFloat("Max EV", &renderer.colorGrading.maxEV, 0.0f, 8.0f, "%.1f EV");
                ImGui::SliderFloat("Target Grey Key", &renderer.colorGrading.targetLuminance, 0.05f, 0.45f, "%.2f");
                ImGui::Unindent(12.0f);
            }

            ImGui::Separator();
            // 3D LUT Selector
            std::string curLutName = "None (Identity)";
            if (renderer.colorGrading.selectedLutIndex > 0 &&
                renderer.colorGrading.selectedLutIndex <= int(renderer.lutFiles.size())) {
                const std::string& p = renderer.lutFiles[renderer.colorGrading.selectedLutIndex - 1];
                size_t sl = p.find_last_of("/\\");
                curLutName = (sl != std::string::npos) ? p.substr(sl + 1) : p;
            }
            if (ImGui::BeginCombo("3D LUT (.cube)", curLutName.c_str())) {
                bool sel0 = (renderer.colorGrading.selectedLutIndex == 0);
                if (ImGui::Selectable("None (Identity)", sel0)) {
                    renderer.loadLut3D(0);
                }
                for (int i = 0; i < int(renderer.lutFiles.size()); ++i) {
                    const std::string& p = renderer.lutFiles[i];
                    size_t sl = p.find_last_of("/\\");
                    std::string fn = (sl != std::string::npos) ? p.substr(sl + 1) : p;
                    bool sel = (renderer.colorGrading.selectedLutIndex == i + 1);
                    if (ImGui::Selectable(fn.c_str(), sel)) {
                        renderer.loadLut3D(i + 1);
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Rescan")) {
                renderer.scanLutDirectory();
            }
            ImGui::SliderFloat("LUT Intensity", &renderer.colorGrading.lutIntensity, 0.0f, 1.0f, "%.2f");
        }

        // ---- Pool Water Settings ----
        if (ImGui::CollapsingHeader("Pool Water (Pure Dielectric PT)")) {
            ImGui::SliderFloat("Wave Amplitude", &renderer.waterSettings.waveAmp, 0.005f, 0.080f, "%.3f");
            ImGui::SliderFloat("Wave Speed", &renderer.waterSettings.waveSpeed, 0.0f, 3.0f, "%.2f");
            ImGui::SliderFloat("Beer-Lambert Absorption", &renderer.waterSettings.absorptionScale, 0.2f, 3.0f, "%.2f");
            ImGui::SliderFloat("Caustics Strength", &renderer.waterSettings.causticStrength, 0.0f, 3.0f, "%.2f");
        }

        // ---- ECS Entity Tree & Component Inspector ----
        if (g_veroEcs && ImGui::CollapsingHeader("ECS Scene Hierarchy & Inspector", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Button("+ Add Entity")) {
                auto& ne = g_veroEcs->createEntity("NewEntity");
                ne.meshRenderer.enabled = true;
                ne.material.enabled = true;
                g_selectedEntityIdx = int(g_veroEcs->entities.size()) - 1;
            }
            ImGui::SameLine();
            if (ImGui::Button("Hot-Reload JS/C++ (F5)")) {
                g_hotReloadScripts = true;
                g_reloadShaders = true;
            }
            if (g_veroProj) {
                ImGui::SameLine();
                if (ImGui::Button("Save .vscene")) {
                    std::string sErr;
                    g_veroProj->saveVScene("", *g_veroEcs, sErr);
                }
            }
            ImGui::BeginChild("EcsList", ImVec2(0, 120), true);
            for (int i = 0; i < int(g_veroEcs->entities.size()); ++i) {
                const auto& ent = g_veroEcs->entities[i];
                std::string label = ent.name + " [" + ent.uid + "]";
                if (ImGui::Selectable(label.c_str(), g_selectedEntityIdx == i)) {
                    g_selectedEntityIdx = i;
                }
            }
            ImGui::EndChild();
            if (g_selectedEntityIdx >= 0 && g_selectedEntityIdx < int(g_veroEcs->entities.size())) {
                auto& ent = g_veroEcs->entities[g_selectedEntityIdx];
                ImGui::Text("Selected: %s (id=%u)", ent.name.c_str(), ent.id);
                if (ImGui::DragFloat3("Position", &ent.transform.position.x, 0.05f)) g_veroEcs->dirty = true;
                if (ImGui::DragFloat3("Rotation", &ent.transform.rotationEulerDeg.x, 0.5f)) { ent.transform.syncQuatFromEuler(); g_veroEcs->dirty = true; }
                if (ImGui::DragFloat3("Scale", &ent.transform.scale.x, 0.05f)) g_veroEcs->dirty = true;
                if (ent.material.enabled) {
                    if (ImGui::ColorEdit3("Albedo", &ent.material.albedo.x)) g_veroEcs->dirty = true;
                    if (ImGui::SliderFloat("Roughness", &ent.material.roughness, 0.02f, 1.0f)) g_veroEcs->dirty = true;
                    if (ImGui::SliderFloat("Metallic", &ent.material.metallic, 0.0f, 1.0f)) g_veroEcs->dirty = true;
                }
                if (ent.rigidBody.enabled) {
                    ImGui::Checkbox("Use Jolt Physics", &ent.rigidBody.useJolt);
                    ImGui::DragFloat("Mass", &ent.rigidBody.mass, 0.1f, 0.01f, 500.0f);
                }
                if (ent.rope.enabled) {
                    ImGui::Text("XPBD Rope: %d segs, %d substeps", ent.rope.segmentCount, ent.rope.substeps);
                }
                if (ent.script.enabled) {
                    ImGui::Text("Script JS: %s | C++: %s", ent.script.jsPath.c_str(), ent.script.cppClassName.c_str());
                }
            }
        }

        // ---- GPU Profiler (VkQueryPool Timestamps) ----
        if (ImGui::CollapsingHeader("GPU Profiler (ms/pass)", ImGuiTreeNodeFlags_DefaultOpen)) {
            const auto& gt = renderer.gpuTimings;
            ImGui::Text("Total GPU: %.2f ms  (FPS: %.1f)", gt.totalGpuMs, smoothFps);
            ImGui::BulletText("Grass Refit + TLAS : %.2f ms  (%u clusters)", gt.grassTlasMs, renderer.rtAccel.lastActiveGrassInstances);
            ImGui::BulletText("Pure Path Tracing  : %.2f ms", gt.pathtraceMs);
            ImGui::BulletText("G-Buffer + Decals  : %.2f ms", gt.gbufferMs);
            ImGui::BulletText("Path Tracing       : %.2f ms", gt.pathtraceMs);
            ImGui::BulletText("Volumetric Fog 1/2 : %.2f ms", gt.volFogMs);
            ImGui::BulletText("DLSS-RR / SVGF     : %.2f ms", gt.reconMs);
            ImGui::BulletText("VFX Particles      : %.2f ms", gt.vfxMs);
            ImGui::BulletText("Post + Mini-ReShade: %.2f ms", gt.postMs);
        }

        // ---- Volumetric Fog / God Rays ----
        if (ImGui::CollapsingHeader("Volumetric Fog & God Rays")) {
            ImGui::Checkbox("Enable Volumetric Fog", &renderer.vfxSettings.fogEnabled);
            ImGui::SliderFloat("Fog Density", &renderer.vfxSettings.fogDensity, 0.0f, 0.08f, "%.4f");
            ImGui::SliderFloat("Anisotropy (g)", &renderer.vfxSettings.fogAnisotropy, -0.5f, 0.92f, "%.2f");
            ImGui::SliderInt("Ray-March Steps", &renderer.vfxSettings.fogSteps, 8, 16);
            ImGui::SliderFloat("Fog Intensity", &renderer.vfxSettings.fogIntensity, 0.0f, 2.0f, "%.2f");
        }

        // ---- Grass / Wind / Scatter ----
        if (ImGui::CollapsingHeader("Grass, Wind & Scatter (BLAS Refit)")) {
            ImGui::Checkbox("Enable Grass Scatter", &renderer.scatterSystem.enabled);
            ImGui::SliderFloat("Grass Radius (m)", &renderer.scatterSystem.grassMaxDist, 10.0f, 28.0f, "%.1f m");
            ImGui::SliderFloat("Wind Strength", &renderer.scatterSystem.windStrength, 0.0f, 0.35f, "%.3f");
            ImGui::SliderFloat("Wind Speed", &renderer.scatterSystem.windSpeed, 0.0f, 5.0f, "%.2f");
            ImGui::Text("Active Clusters in TLAS (0x04): %u / %zu",
                        renderer.rtAccel.lastActiveGrassInstances, renderer.scatterSystem.instances.size());
        }

        // ---- OBB Projected Decals ----
        if (ImGui::CollapsingHeader("OBB Projected Decals")) {
            ImGui::Checkbox("Enable OBB Decals", &renderer.decalSystem.enabled);
            ImGui::SliderFloat("Decal Opacity", &renderer.decalSystem.globalOpacity, 0.0f, 1.5f, "%.2f");
            ImGui::Text("Active Decals: %u (puddles get true PT reflections)", renderer.lastDecalCount);
        }

        // ---- Rasterized Billboard VFX Particles ----
        if (ImGui::CollapsingHeader("VFX Billboard Particles")) {
            ImGui::Checkbox("Enable Particles", &renderer.vfxSettings.particlesEnabled);
            ImGui::SliderInt("Particle Count", &renderer.vfxSettings.particleCount, 0, 256);
            ImGui::SliderFloat("Particle Size", &renderer.vfxSettings.particleSize, 0.01f, 0.15f, "%.3f");
            ImGui::SliderFloat("Particle Opacity", &renderer.vfxSettings.particleOpacity, 0.0f, 1.0f, "%.2f");
        }

        // ---- Camera & Tools ----
        if (ImGui::CollapsingHeader("Camera & Diagnostics")) {
            ImGui::Checkbox("Idle Camera Breathing", &player.idleBreathing);
            ImGui::Checkbox("Noclip Mode (V)", &player.noclip);
            if (ImGui::Button("Reload Shaders (F5)")) {
                g_reloadShaders = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Reset Accumulation")) {
                renderer.frameIndex = 0;
            }
        }
    }
    ImGui::End();
    ImGui::Render();
    (void)hwnd;
}

int main(int argc, char** argv) {
    vero::CrashReporter::install("vero_crash.log");
    vero::Logger::instance().initFileSink("vero_engine.log");
    bool cliPlay = false;
    bool cliSmokeTest = false;
    bool cliSmokeTestHeadless = false;
    bool cliBenchmark = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--play") cliPlay = true;
        else if (a == "--smoke-test") cliSmokeTest = true;
        else if (a == "--smoke-test-headless") cliSmokeTestHeadless = true;
        else if (a == "--benchmark") cliBenchmark = true;
    }
    g_cliPlayMode = cliPlay;
    if (cliPlay) { g_playState = PlayState::Playing; g_imguiOpen = false; }
    else { g_imguiOpen = true; }
    char exePathBuf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exePathBuf, MAX_PATH);
    std::filesystem::path exeDir = std::filesystem::path(exePathBuf).parent_path();

    std::string projectPath;
    std::string scenePath;
    bool slVerbose = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--project" && i + 1 < argc) {
            projectPath = argv[++i];
        } else if (a == "--sl-verbose") {
            slVerbose = true;
        } else if (a[0] != '-') {
            if (a.size() >= 5 && a.substr(a.size() - 5) == ".vero") projectPath = a;
            else scenePath = a;
        }
    }

    vero::ProjectSystem projectSys;
    projectSys.engineRootDir = exeDir.string();
    vero::ECSWorld ecs;
    vero::PhysicsWorld physicsWorld;
    vero::JsScriptingEngine jsEngine;
    vero::CppHotReloadHost cppHost;
    vero::UiBridge uiBridge;
    vero::FontLoader fontLoader;
    g_veroEcs = &ecs;
    g_veroProj = &projectSys;

    HINSTANCE hInst = GetModuleHandleA(nullptr);
    WNDCLASSA wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "VeroEngineWindow";
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    RegisterClassA(&wc);

    const uint32_t initW = 1280, initH = 720;
    RECT rc{0, 0, LONG(initW), LONG(initH)};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExA(
        0, wc.lpszClassName, "VERO Engine v0.6.1 [Pure Path Tracing] — Initializing...",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        std::cerr << "[VERO] Failed to create Win32 window.\n";
        return 1;
    }

    Scene scene;
    std::string err;
    if (!projectPath.empty()) {
        if (projectSys.loadProject(projectPath, err)) {
            std::string scErr;
            projectSys.loadVScene(projectSys.project.mainScene, ecs, scene, scErr);
            if (!scErr.empty()) std::cerr << "[VERO] Scene note: " << scErr << "\n";
            fontLoader.scanDirectory(projectSys.resolveProjectPath("assets"));
        } else {
            std::cerr << "[VERO] Failed to load project " << projectPath << ": " << err << "\n";
        }
    } else if (!scenePath.empty()) {
        if (scenePath.size() >= 7 && scenePath.substr(scenePath.size() - 7) == ".vscene") {
            projectSys.loadVScene(scenePath, ecs, scene, err);
        } else if (!scene.loadFromFile(scenePath, err)) {
            std::cerr << "[VERO] Warning: Failed to load " << scenePath << ": " << err << "\n";
        }
    } else {
        // BUG-011: Clean v0.6.1 project/template fallback (no missing white_hall_skylights.aether.json)
        std::vector<std::string> candidates = {
            (exeDir / "project.vero").string(),
            (exeDir / "templates" / "first_person" / "project.vero").string(),
            (exeDir / "templates" / "basic_sky" / "project.vero").string(),
            "templates/first_person/project.vero",
            "templates/basic_sky/project.vero"
        };
        bool loadedAny = false;
        for (const auto& c : candidates) {
            if (std::filesystem::exists(c) && projectSys.loadProject(c, err)) {
                projectSys.loadVScene(projectSys.project.mainScene, ecs, scene, err);
                loadedAny = true;
                break;
            }
        }
        if (!loadedAny) {
            VERO_LOG_INFO("VERO", "No project.vero found — creating procedural default scene");
            auto& fl = ecs.createEntity("Ground", "ent_ground");
            fl.transform.position = {0.0f, -0.5f, 0.0f}; fl.transform.scale = {20.0f, 0.5f, 20.0f};
            fl.meshRenderer.enabled = true; fl.material.enabled = true; fl.material.albedo = {0.22f, 0.23f, 0.25f};
            auto& cb = ecs.createEntity("ReferenceCube", "ent_cube");
            cb.transform.position = {0.0f, 0.5f, -3.0f}; cb.transform.scale = {0.5f, 0.5f, 0.5f};
            cb.meshRenderer.enabled = true; cb.material.enabled = true; cb.material.albedo = {0.18f, 0.42f, 0.78f};
            projectSys.syncEcsToRenderScene(ecs, scene);
        }
    }

    // Initialize Jolt Physics + XPBD Rope Solver + QuickJS-ng + C++ Hot-Reload
    physicsWorld.init(std::make_unique<vero::JoltPhysicsBackend>());
    physicsWorld.registerSolver(std::make_unique<vero::XpbdRopeSolver>());
    physicsWorld.syncEntities(ecs);

    jsEngine.init(&ecs, &physicsWorld);
    jsEngine.keyQueryFn = [](int vk) -> bool { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    jsEngine.uiEmitFn = [&](const std::string& ev, const std::string& pl) { uiBridge.pushEngineEvent(ev, pl); };

    std::string gameDll = projectSys.resolveProjectPath("bin/game.dll");
    cppHost.ctxData.keyQueryFn = jsEngine.keyQueryFn;
    cppHost.init(&ecs, &physicsWorld, gameDll);
    g_inputSys.loadFromJson(projectSys.project.inputActions);
    g_audioSys.init(cliSmokeTestHeadless);
    auto vMod = std::make_unique<vero::VehicleArcadeModule>();
    g_vehicleMod = vMod.get();
    g_modules.registerModule(std::move(vMod));
    vero::ModuleContext modCtx{&ecs, &g_inputSys, 1.0f / 60.0f, 0.0};
    g_modules.initAll(modCtx);

    jsEngine.audio = &g_audioSys;
    jsEngine.input = &g_inputSys;
    jsEngine.debugDraw = &g_debugDraw;
    jsEngine.sceneLoadFn = [&](const std::string& path) -> bool { g_pendingSceneLoad = path; return true; };
    jsEngine.sceneReloadFn = [&]() -> bool { g_pendingSceneLoad = projectSys.activeScenePath; return true; };
    jsEngine.vehicleInputFn = [&](uint32_t id, float thr, float brk, float str) {
        if (auto* e = ecs.findById(id); e && g_vehicleMod) g_vehicleMod->setControls(e->uid, thr - brk, str, false);
    };
    jsEngine.vehicleSpeedFn = [&](uint32_t id) -> float {
        if (auto* e = ecs.findById(id); e && g_vehicleMod) return g_vehicleMod->getState(e->uid).speed;
        return 0.0f;
    };

    if (cliSmokeTestHeadless) {
        VERO_LOG_INFO("SMOKE", "Running headless smoke-test (5 ticks)...");
        for (int t = 0; t < 5; ++t) {
            g_inputSys.beginFrame();
            physicsWorld.step(1.0f / 60.0f, ecs);
            jsEngine.step(1.0f / 60.0f, [&](const std::string& rel) { return projectSys.resolveProjectPath(rel); });
            cppHost.step(1.0f / 60.0f);
            modCtx.dt = 1.0f / 60.0f; modCtx.elapsedTime = t / 60.0;
            g_modules.tickAll(modCtx);
            if (!ecs.entities.empty()) projectSys.syncEcsToRenderScene(ecs, scene);
        }
        bool pass = (jsEngine.errorCount == 0);
        VERO_LOG_INFO("SMOKE", "Headless smoke-test %s (entities=%zu, jsErrors=%u)",
                      pass ? "PASSED" : "FAILED", ecs.entities.size(), jsEngine.errorCount);
        g_modules.shutdownAll(modCtx);
        g_audioSys.shutdown();
        jsEngine.shutdown();
        physicsWorld.shutdown();
        return pass ? 0 : 1;
    }

    std::string shaderDir = (exeDir / "shaders").string();
    if (!std::filesystem::exists(shaderDir)) shaderDir = "shaders";
    std::string fontDir = (exeDir / "assets" / "fonts").string();
    if (!std::filesystem::exists(fontDir)) fontDir = (exeDir / "fonts").string();
    if (!std::filesystem::exists(fontDir)) fontDir = "fonts";

    VulkanRenderer renderer;
    renderer.sl.verboseLog = slVerbose;
    if (!renderer.init(initW, initH, shaderDir, hInst, hwnd)) {
        MessageBoxA(hwnd, "Failed to initialize Vulkan compute renderer.\nEnsure up-to-date GPU drivers are installed.", "VERO Engine v0.6.1", MB_ICONERROR);
        return 1;
    }

    Ps1Hud hud;
    hud.init(renderer.displayW, renderer.displayH, fontDir);
    HudState hudState{};
    hudState.displayW = renderer.displayW;
    hudState.displayH = renderer.displayH;
    hudState.renderW = renderer.renderW;
    hudState.renderH = renderer.renderH;
    hudState.rtBackendStatus = renderer.hwRtSupported ? "HARDWARE RT" : "SW-BVH";
    hudState.reconstructStatus = reconstructModeName(renderer.reconstructMode);
    hudState.rrPresetStatus = rrPresetName(renderer.rrPreset);
    hudState.dlssStatus = dlssModeName(renderer.sl.dlssMode);
    hudState.reflexStatus = renderer.sl.reflexSupported ? reflexModeName(renderer.sl.reflexMode) : "OFF";
    hudState.ptSpp = renderer.ptSpp;
    hudState.ptBounces = renderer.ptBounces;
    hudState.hudVisible = true;
    hudState.menuOpen = false;
    hudState.menuIndex = 0;

    PlayerController player;
    player.initFromCamera(scene.camera);

    AgentServer server;
    server.ecs = &ecs;
    server.projectSys = &projectSys;
    server.uiBridge = &uiBridge;
    server.start(&scene, renderer.gpuName, 7777);
    server.extendedCommandFn = [&](const std::string& act, const Json& cmd, Json& resp) -> bool {
        resp = Json::object();
        if (act == "play")  { g_requestPlay = true;  resp["ok"] = true; resp["state"] = "playing"; return true; }
        if (act == "pause") { g_requestPause = true; resp["ok"] = true; resp["state"] = "paused";  return true; }
        if (act == "stop")  { g_requestStop = true;  resp["ok"] = true; resp["state"] = "stopped"; return true; }
        if (act == "undo")  { g_requestUndo = true;  resp["ok"] = true; return true; }
        if (act == "redo")  { g_requestRedo = true;  resp["ok"] = true; return true; }
        if (act == "saveScene") { g_requestSaveScene = true; resp["ok"] = true; return true; }
        if (act == "runBenchmark") { g_requestBenchmark = true; resp["ok"] = true; return true; }
        if (act == "loadScene") {
            if (auto* p = cmd.get("path")) { g_pendingSceneLoad = p->asStr(""); resp["ok"] = true; return true; }
        }
        if (act == "simulateInput") {
            std::string key = cmd.get("action") ? cmd.get("action")->asStr("") : (cmd.get("key") ? cmd.get("key")->asStr("") : "");
            int frames = cmd.get("frames") ? cmd.get("frames")->asInt(1) : 1;
            if (!key.empty()) g_inputSys.simulateInput(key, frames);
            resp["ok"] = !key.empty();
            return true;
        }
        if (act == "createEntity") {
            g_undoStack.pushUndo("createEntity", projectSys.serializeVSceneString(ecs));
            std::string name = cmd.get("name") ? cmd.get("name")->asStr("Entity") : "Entity";
            std::string uid  = cmd.get("id") ? cmd.get("id")->asStr("") : "";
            auto& e = ecs.createEntity(name, uid);
            vero::ECSWorld::applyJsonToEntity(e, cmd);
            ecs.dirtyFlags.setAll();
            resp["ok"] = true; resp["id"] = int(e.id); resp["uid"] = e.uid;
            return true;
        }
        if (act == "destroyEntity") {
            g_undoStack.pushUndo("destroyEntity", projectSys.serializeVSceneString(ecs));
            bool ok = false;
            if (auto* u = cmd.get("uid")) ok = ecs.destroyByUid(u->asStr(""));
            else if (auto* i = cmd.get("id")) ok = ecs.destroyById(uint32_t(i->asInt(0)));
            ecs.dirtyFlags.geometryDirty = true; ecs.dirtyFlags.tlasDirty = true;
            resp["ok"] = ok;
            return true;
        }
        if (act == "duplicateEntity") {
            std::string uid = cmd.get("uid") ? cmd.get("uid")->asStr("") : "";
            if (auto* src = ecs.findByUid(uid)) {
                g_undoStack.pushUndo("duplicateEntity", projectSys.serializeVSceneString(ecs));
                auto copy = *src;
                auto& dst = ecs.createEntity(src->name + "_copy");
                uint32_t newId = dst.id; std::string newUid = dst.uid;
                dst = copy; dst.id = newId; dst.uid = newUid;
                dst.rigidBody.joltBodyId = 0xFFFFFFFFu;
                ecs.dirtyFlags.setAll();
                resp["ok"] = true; resp["uid"] = dst.uid; resp["id"] = int(dst.id);
                return true;
            }
            resp["ok"] = false; return true;
        }
        if (act == "getEntity") {
            std::string uid = cmd.get("uid") ? cmd.get("uid")->asStr("") : "";
            if (auto* e = ecs.findByUid(uid)) {
                resp["ok"] = true; resp["uid"] = e->uid; resp["name"] = e->name; resp["active"] = e->active;
                resp["position"] = vec3ToJson(e->transform.position);
                return true;
            }
            resp["ok"] = false; return true;
        }
        if (act == "setComponent" || act == "updateMaterial") {
            std::string uid = cmd.get("uid") ? cmd.get("uid")->asStr("") : "";
            if (auto* e = ecs.findByUid(uid)) {
                g_undoStack.pushUndo(act, projectSys.serializeVSceneString(ecs));
                vero::ECSWorld::applyJsonToEntity(*e, cmd);
                ecs.dirtyFlags.materialDirty = true; ecs.dirtyFlags.transformDirty = true;
                resp["ok"] = true; return true;
            }
            resp["ok"] = false; return true;
        }
        if (act == "setCameraTransform") {
            if (auto* p = cmd.get("position")) scene.camera.position = vero::ECSWorld::parseVec3(p, scene.camera.position);
            if (auto* y = cmd.get("yaw")) scene.camera.yaw = float(y->asNum(scene.camera.yaw));
            if (auto* pi = cmd.get("pitch")) scene.camera.pitch = float(pi->asNum(scene.camera.pitch));
            if (auto* fv = cmd.get("fov")) scene.camera.fovDeg = float(fv->asNum(scene.camera.fovDeg));
            resp["ok"] = true; return true;
        }
        if (act == "getGpuTimings") {
            resp["ok"] = true;
            resp["gbufferMs"] = renderer.gpuTimings.gbufferMs;
            resp["pathtraceMs"] = renderer.gpuTimings.pathtraceMs;
            resp["reconMs"] = renderer.gpuTimings.reconMs;
            resp["postMs"] = renderer.gpuTimings.postMs;
            return true;
        }
        if (act == "getPhysicsState") {
            resp["ok"] = true;
            resp["entityCount"] = int(ecs.entities.size());
            resp["playState"] = int(g_playState);
            return true;
        }
        if (act == "getConsoleLogs") {
            Json arr = Json::array();
            for (const auto& le : vero::Logger::instance().getEntries(64)) {
                arr.push("[" + le.timestamp + "][" + le.category + "] " + le.message);
            }
            resp["ok"] = true; resp["logs"] = arr;
            return true;
        }
        return false;
    };
    server.dlssRRSupported = renderer.sl.dlssRRSupported;
    server.reflexSupported = renderer.sl.reflexSupported;
    server.hwRtSupported = renderer.hwRtSupported;
    server.reconstructMode = int(renderer.reconstructMode);
    server.rrPreset = int(renderer.rrPreset);
    server.ptSpp = renderer.ptSpp;
    server.ptBounces = renderer.ptBounces;

    std::cout << "====================================================================\n";
    std::cout << "  VERO ENGINE v0.6.1 — Hardware Path Tracing + Jolt + XPBD + QuickJS-ng + DLSS RR\n";
    std::cout << "  GPU: " << renderer.gpuName << "\n";
    std::cout << "  RT Backend : " << (renderer.hwRtSupported ? "HARDWARE RT (VK_KHR_ray_query)" : "SOFTWARE LINEAR BVH") << "\n";
    std::cout << "  Reconstruct: " << reconstructModeName(renderer.reconstructMode)
              << " | DLSS-RR Ready: " << (renderer.sl.dlssRRSupported ? "YES" : "NO (SVGF fallback)")
              << " | Reflex: " << (renderer.sl.reflexSupported ? reflexModeName(renderer.sl.reflexMode) : "OFF") << "\n";
    std::cout << "  Controls:\n";
    std::cout << "    Left-Click : Lock Mouse    | WASD + Shift + Space + Ctrl : Move\n";
    std::cout << "    F11        : Native ImGui  | Alt+Enter : Borderless Fullscreen\n";
    std::cout << "    TAB        : PS1 Menu      | H : HUD | V : Noclip | F5 : Reload Shaders\n";
    std::cout << "    F1-F4      : DLSS Scale    | F6 : Reflex | F7 : Reconstruct | F8 : SPP | 1-7 : AOVs\n";
    std::cout << "    Web HUD    : http://127.0.0.1:7777/ui\n";
    std::cout << "====================================================================\n";

    auto tStart = std::chrono::steady_clock::now();
    auto tPrev = tStart;
    float fpsAccum = 0.0f;
    int fpsFrames = 0;
    float smoothFps = 60.0f;
    float smoothMs = 16.6f;
    float hudTimer = 1.0f;

    auto applyMenuRowDelta = [&](int row, int dx) {
        if (row == 0) {
            int m = (int(renderer.reconstructMode) + dx + 3) % 3;
            renderer.setReconstructMode(static_cast<ReconstructMode>(m));
        } else if (row == 1) {
            int p = (int(renderer.rrPreset) + dx + 4) % 4;
            renderer.setRrPreset(static_cast<RrPreset>(p));
        } else if (row == 2) {
            int m = (int(renderer.sl.dlssMode) + dx + 5) % 5;
            renderer.setDlssMode(static_cast<DlssMode>(m));
        } else if (row == 3) {
            static const int sppTable[4] = {1, 2, 4, 8};
            int cur = 0;
            for (int i = 0; i < 4; ++i) if (sppTable[i] == renderer.ptSpp) cur = i;
            renderer.setPtSpp(sppTable[(cur + dx + 4) % 4]);
        } else if (row == 4) {
            int b = std::clamp(renderer.ptBounces + dx, 1, 4);
            renderer.setPtBounces(b);
        } else if (row == 5) {
            int m = (int(renderer.sl.reflexMode) + dx + 3) % 3;
            renderer.setReflexMode(static_cast<ReflexMode>(m));
        } else if (row == 6) {
            std::lock_guard<std::mutex> lk(scene.mtx);
            scene.env.debugMode = (scene.env.debugMode + dx + 7) % 7;
        } else if (row == 7) {
            std::lock_guard<std::mutex> lk(scene.mtx);
            scene.env.exposure = std::clamp(scene.env.exposure + dx * 0.05f, 0.35f, 2.50f);
        }
    };

    MSG msg{};
    while (g_running) {
        renderer.sl.beginFrameReflex(renderer.frameIndex);

        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_running = false;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!g_running) break;

        if (g_toggleFullscreen) {
            g_toggleFullscreen = false;
            toggleBorderlessFullscreen(hwnd);
        }

        if (g_resizePending || renderer.swapchainNeedsRecreate) {
            RECT crect{};
            GetClientRect(hwnd, &crect);
            uint32_t cw = uint32_t(std::max(0L, crect.right - crect.left));
            uint32_t ch = uint32_t(std::max(0L, crect.bottom - crect.top));
            if (cw >= 64 && ch >= 64 && (cw != renderer.displayW || ch != renderer.displayH || renderer.swapchainNeedsRecreate)) {
                renderer.resizeDisplay(cw, ch, &hud);
                hudTimer = 1.0f;
            }
            g_resizePending = false;
        }

        auto tNow = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(tNow - tPrev).count();
        tPrev = tNow;
        dt = std::clamp(dt, 0.001f, 0.05f);
        float elapsed = std::chrono::duration<float>(tNow - tStart).count();

        if (g_toggleImGui) {
            g_toggleImGui = false;
            g_imguiOpen = !g_imguiOpen;
            if (g_imguiOpen) {
                setMouseCapture(hwnd, false);
                hudState.menuOpen = false;
                g_menuOpen = false;
            }
        }

        // Handle AgentServer requests
        if (server.reloadShadersRequested.exchange(false) || g_reloadShaders) {
            g_reloadShaders = false;
            renderer.reloadShaders();
        }
        int reqDlss = server.requestedDlssMode.exchange(-1);
        if (reqDlss >= 0) g_setDlssMode = reqDlss;
        int reqRflx = server.requestedReflexMode.exchange(-1);
        if (reqRflx >= 0) renderer.setReflexMode(static_cast<ReflexMode>(reqRflx));
        int reqRec = server.requestedReconstructMode.exchange(-1);
        if (reqRec >= 0) { renderer.setReconstructMode(static_cast<ReconstructMode>(reqRec)); hudTimer = 1.0f; }
        int reqPr = server.requestedRrPreset.exchange(-1);
        if (reqPr >= 0) { renderer.setRrPreset(static_cast<RrPreset>(reqPr)); hudTimer = 1.0f; }
        int reqSpp = server.requestedPtSpp.exchange(-1);
        if (reqSpp > 0) { renderer.setPtSpp(reqSpp); hudTimer = 1.0f; }
        int reqBnc = server.requestedPtBounces.exchange(-1);
        if (reqBnc > 0) { renderer.setPtBounces(reqBnc); hudTimer = 1.0f; }

        if (g_cycleReconstruct) {
            g_cycleReconstruct = false;
            int nextM = (int(renderer.reconstructMode) + 1) % 3;
            renderer.setReconstructMode(static_cast<ReconstructMode>(nextM));
            hudTimer = 1.0f;
        }
        if (g_cycleSpp) {
            g_cycleSpp = false;
            applyMenuRowDelta(3, 1);
            hudTimer = 1.0f;
        }
        if (g_setDlssMode >= 0) {
            renderer.setDlssMode(static_cast<DlssMode>(g_setDlssMode));
            g_setDlssMode = -1;
            hudTimer = 1.0f;
        }
        if (g_cycleReflex) {
            g_cycleReflex = false;
            int nextR = (int(renderer.sl.reflexMode) + 1) % 3;
            renderer.setReflexMode(static_cast<ReflexMode>(nextR));
            hudTimer = 1.0f;
        }
        if (g_setDebugMode >= 0) {
            std::lock_guard<std::mutex> lk(scene.mtx);
            scene.env.debugMode = g_setDebugMode;
            g_setDebugMode = -1;
            hudTimer = 1.0f;
        }
        if (g_toggleHud) {
            g_toggleHud = false;
            hudState.hudVisible = !hudState.hudVisible;
            hudTimer = 1.0f;
        }
        if (g_toggleMenu) {
            g_toggleMenu = false;
            hudState.menuOpen = !hudState.menuOpen;
            g_menuOpen = hudState.menuOpen;
            if (hudState.menuOpen) setMouseCapture(hwnd, false);
            hudTimer = 1.0f;
        }
        if (g_toggleNoclip) {
            g_toggleNoclip = false;
            player.toggleNoclip();
            hudTimer = 1.0f;
        }

        // Interactive PS1 System Menu Navigation
        if (hudState.menuOpen && !g_imguiOpen) {
            if (g_menuClick) {
                g_menuClick = false;
                RECT crect{};
                GetClientRect(hwnd, &crect);
                int cw = std::max(1, int(crect.right - crect.left));
                int ch = std::max(1, int(crect.bottom - crect.top));
                int sx = int(float(g_menuClickX) * float(renderer.displayW) / float(cw));
                int sy = int(float(g_menuClickY) * float(renderer.displayH) / float(ch));
                int dir = 1;
                int hitRow = Ps1Hud::menuRowHitTest(sx, sy, int(renderer.displayW), int(renderer.displayH), dir);
                if (hitRow >= 0) {
                    hudState.menuIndex = hitRow;
                    if (hitRow == 8) {
                        hudState.menuOpen = false;
                        g_menuOpen = false;
                        setMouseCapture(hwnd, true);
                    } else if (hitRow == 9) {
                        g_running = false;
                    } else {
                        applyMenuRowDelta(hitRow, dir);
                    }
                    hudTimer = 1.0f;
                }
            }
            if (g_menuDirY != 0) {
                hudState.menuIndex = (hudState.menuIndex + g_menuDirY + Ps1Hud::MENU_ITEMS) % Ps1Hud::MENU_ITEMS;
                g_menuDirY = 0;
                hudTimer = 1.0f;
            }
            if (g_menuConfirm) {
                g_menuConfirm = false;
                if (hudState.menuIndex == 8) {
                    hudState.menuOpen = false;
                    g_menuOpen = false;
                    setMouseCapture(hwnd, true);
                } else if (hudState.menuIndex == 9) {
                    g_running = false;
                } else {
                    g_menuDirX = 1;
                }
                hudTimer = 1.0f;
            }
            if (g_menuDirX != 0) {
                int dx = g_menuDirX;
                g_menuDirX = 0;
                applyMenuRowDelta(hudState.menuIndex, dx);
                hudTimer = 1.0f;
            }
        } else {
            g_menuDirY = 0;
            g_menuDirX = 0;
            g_menuConfirm = false;
            g_menuClick = false;
        }

        // Poll mouse delta when captured and no menu is open
        g_mouseDX = 0.0f;
        g_mouseDY = 0.0f;
        if (g_mouseCaptured && !hudState.menuOpen && !g_imguiOpen) {
            RECT crect;
            GetClientRect(hwnd, &crect);
            POINT center{(crect.right - crect.left) / 2, (crect.bottom - crect.top) / 2};
            POINT cur;
            GetCursorPos(&cur);
            ScreenToClient(hwnd, &cur);
            g_mouseDX = float(cur.x - center.x);
            g_mouseDY = float(cur.y - center.y);
            POINT scr = center;
            ClientToScreen(hwnd, &scr);
            SetCursorPos(scr.x, scr.y);
            player.addMouseDelta(g_mouseDX, g_mouseDY);
        }

        // Update VOTV Player Controller
        if (!hudState.menuOpen && !g_imguiOpen) {
            PlayerInput pin{};
            pin.forward = g_keys['W'];
            pin.backward = g_keys['S'];
            pin.left = g_keys['A'];
            pin.right = g_keys['D'];
            pin.sprint = g_keys[VK_SHIFT];
            pin.jump = g_keys[VK_SPACE];
            pin.crouch = g_keys[VK_CONTROL] || g_keys['C'];
            pin.noclipUp = g_keys['E'] || g_keys[VK_SPACE];
            pin.noclipDown = g_keys['Q'] || g_keys[VK_CONTROL];
            player.update(dt, pin, scene);
        }

        // Build ImGui draw data ONLY when menu is open (0 FPS overhead when closed!)
        bool drawImGuiThisFrame = (g_imguiOpen && renderer.imguiInitialized);
        if (drawImGuiThisFrame) {
            drawAetherImGui(renderer, scene, player, hwnd, smoothFps, smoothMs);
        }

        // Process editor toolbar / shortcut actions (Play, Pause, Stop, Save, Undo, Redo)
        g_inputSys.beginFrame();
        if (g_hotReloadScripts) {
            g_hotReloadScripts = false;
            jsEngine.hotReloadAll();
            cppHost.reload();
        }
        if (g_requestSaveScene) {
            g_requestSaveScene = false;
            std::string sErr;
            if (projectSys.saveVScene("", ecs, sErr)) VERO_LOG_INFO("EDITOR", "Saved scene atomically.");
            else VERO_LOG_ERROR("EDITOR", "Save failed: %s", sErr.c_str());
        }
        if (g_requestPlay && g_playState != PlayState::Playing) {
            g_requestPlay = false;
            if (g_playState == PlayState::Stopped) g_playSnapshotJson = projectSys.serializeVSceneString(ecs);
            g_playState = PlayState::Playing;
            VERO_LOG_INFO("EDITOR", "Entered Play Mode");
        }
        if (g_requestPause) { g_requestPause = false; g_playState = PlayState::Paused; }
        if (g_requestStop) {
            g_requestStop = false;
            g_playState = PlayState::Stopped;
            if (!g_playSnapshotJson.empty()) {
                std::string rErr;
                projectSys.loadVSceneFromString(g_playSnapshotJson, ecs, scene, rErr);
                physicsWorld.syncEntities(ecs);
            }
            VERO_LOG_INFO("EDITOR", "Stopped Play Mode — restored snapshot");
        }
        if (g_requestUndo) {
            g_requestUndo = false;
            std::string restoreJson, lbl;
            if (g_undoStack.undo(projectSys.serializeVSceneString(ecs), restoreJson, &lbl)) {
                std::string uErr;
                projectSys.loadVSceneFromString(restoreJson, ecs, scene, uErr);
                physicsWorld.syncEntities(ecs);
            }
        }
        if (g_requestRedo) {
            g_requestRedo = false;
            std::string restoreJson, lbl;
            if (g_undoStack.redo(projectSys.serializeVSceneString(ecs), restoreJson, &lbl)) {
                std::string uErr;
                projectSys.loadVSceneFromString(restoreJson, ecs, scene, uErr);
                physicsWorld.syncEntities(ecs);
            }
        }
        if (!g_pendingSceneLoad.empty()) {
            std::string nextP = g_pendingSceneLoad;
            g_pendingSceneLoad.clear();
            std::string lErr;
            if (projectSys.loadVScene(nextP, ecs, scene, lErr)) physicsWorld.syncEntities(ecs);
        }

        // BUG-001: Fixed Timestep (1/60s, max 4 substeps) in main loop — independent of AgentServer stepCount
        static float s_fixedAccum = 0.0f;
        constexpr float FIXED_DT = 1.0f / 60.0f;
        if (g_playState == PlayState::Playing) {
            s_fixedAccum = std::min(s_fixedAccum + dt, FIXED_DT * 4.0f);
            int substeps = 0;
            while (s_fixedAccum >= FIXED_DT && substeps < 4) {
                physicsWorld.step(FIXED_DT, ecs);
                if (auto* jolt = dynamic_cast<vero::JoltPhysicsBackend*>(physicsWorld.backend.get())) {
                    for (const auto& ev : jolt->pollTriggerEvents()) {
                        if (ev.entered) jsEngine.notifyTriggerEnter(ev.triggerEntityId, ev.otherEntityId);
                        else            jsEngine.notifyTriggerExit(ev.triggerEntityId, ev.otherEntityId);
                    }
                }
                jsEngine.step(FIXED_DT, [&](const std::string& rel) { return projectSys.resolveProjectPath(rel); });
                cppHost.step(FIXED_DT);
                vero::ModuleContext mctx{&ecs, &g_inputSys, FIXED_DT, double(elapsed)};
                g_modules.tickAll(mctx);
                s_fixedAccum -= FIXED_DT;
                ++substeps;
            }
            if (substeps > 0 && !ecs.entities.empty()) {
                projectSys.syncEcsToRenderScene(ecs, scene);
            }
        }

        // Update 3D audio listener from active camera
        {
            Vec3 cR, cU, cF;
            scene.camera.getBasis(cR, cU, cF);
            g_audioSys.setListener(scene.camera.position, cF, cU);
        }

        // BUG-007: Deterministic AgentServer step(dt, seed) using sdt strictly
        int stepCount = server.requestedStepFrames.exchange(0);
        if (stepCount > 0) {
            float sdt = server.requestedStepDt.load();
            std::srand(server.requestedStepSeed.load());
            for (int i = 0; i < stepCount; ++i) {
                physicsWorld.step(sdt, ecs);
                jsEngine.step(sdt, [&](const std::string& rel) { return projectSys.resolveProjectPath(rel); });
                cppHost.step(sdt);
                vero::ModuleContext mctx{&ecs, &g_inputSys, sdt, double(elapsed + i * sdt)};
                g_modules.tickAll(mctx);
                if (!ecs.entities.empty()) projectSys.syncEcsToRenderScene(ecs, scene);
                renderer.renderFrame(scene, &hud, elapsed + i * sdt, false, false, sdt);
            }
            server.stepDone = true;
        }

        // Smoke-test & Benchmark auto-exit handling
        static int s_frameCounter = 0;
        static std::vector<float> s_benchMs;
        ++s_frameCounter;
        if (cliSmokeTest && s_frameCounter >= 5) {
            bool pass = (jsEngine.errorCount == 0);
            VERO_LOG_INFO("SMOKE", "GPU smoke-test %s (5 ticks, jsErrors=%u)", pass ? "PASSED" : "FAILED", jsEngine.errorCount);
            PostQuitMessage(pass ? 0 : 1);
        }
        if (cliBenchmark || g_requestBenchmark) {
            s_benchMs.push_back(smoothMs);
            if (s_benchMs.size() >= 120) {
                auto sorted = s_benchMs;
                std::sort(sorted.begin(), sorted.end());
                float avgMs = 0.0f; for (float v : sorted) avgMs += v; avgMs /= float(sorted.size());
                float p99Ms = sorted[size_t(sorted.size() * 0.99f)];
                std::ofstream bf("benchmark_result.json");
                bf << "{\n  \"engine\": \"VERO Engine v0.6.1\",\n  \"frames\": " << sorted.size()
                   << ",\n  \"avgMs\": " << avgMs << ",\n  \"avgFps\": " << (avgMs > 0.0f ? 1000.0f / avgMs : 0.0f)
                   << ",\n  \"onePercentLowFps\": " << (p99Ms > 0.0f ? 1000.0f / p99Ms : 0.0f) << "\n}\n";
                VERO_LOG_INFO("BENCH", "Exported benchmark_result.json (avg %.1f FPS)", avgMs > 0.0f ? 1000.0f / avgMs : 0.0f);
                s_benchMs.clear();
                g_requestBenchmark = false;
                if (cliBenchmark) PostQuitMessage(0);
            }
        }

        // Update PS1 HUD at ~15Hz or immediately on state change
        hudTimer += dt;
        if (hudTimer >= 0.065f) {
            hudTimer = 0.0f;
            hudState.fps = smoothFps;
            hudState.frameMs = smoothMs;
            hudState.noclip = player.noclip;
            hudState.surface = toUpperStr(player.surfaceName());
            hudState.fov = int(std::round(scene.camera.fovDeg));
            hudState.rtBackendStatus = renderer.hwRtSupported ? "HARDWARE RT" : "SW-BVH";
            if (renderer.reconstructMode == ReconstructMode::DlssRR && !renderer.sl.isDlssRRActive()) {
                hudState.reconstructStatus = "SVGF (RR FB)";
            } else {
                hudState.reconstructStatus = reconstructModeName(renderer.reconstructMode);
            }
            hudState.rrPresetStatus = rrPresetName(renderer.rrPreset);
            hudState.dlssStatus = dlssModeName(renderer.sl.dlssMode);
            hudState.reflexStatus = renderer.sl.reflexSupported ? reflexModeName(renderer.sl.reflexMode) : "OFF";
            hudState.ptSpp = renderer.ptSpp;
            hudState.ptBounces = renderer.ptBounces;
            hudState.renderW = renderer.renderW;
            hudState.renderH = renderer.renderH;
            hudState.displayW = renderer.displayW;
            hudState.displayH = renderer.displayH;
            hudState.mouseCaptured = g_mouseCaptured;
            {
                std::lock_guard<std::mutex> lk(scene.mtx);
                hudState.debugMode = scene.env.debugMode;
                hudState.exposure = scene.env.exposure;
            }
            hud.render(hudState);
        }

        // Sync AgentServer telemetry
        server.renderW = renderer.renderW;
        server.renderH = renderer.renderH;
        server.displayW = renderer.displayW;
        server.displayH = renderer.displayH;
        server.dlssMode = int(renderer.sl.dlssMode);
        server.reflexMode = int(renderer.sl.reflexMode);
        server.reconstructMode = int(renderer.reconstructMode);
        server.rrPreset = int(renderer.rrPreset);
        server.ptSpp = renderer.ptSpp;
        server.ptBounces = renderer.ptBounces;

        renderer.sl.markSimulationEnd();

        bool wantShot = server.screenshotRequested.exchange(false);
        int savedPass = -1;
        int passOvr = server.screenshotPassOverride.exchange(-1);
        if (wantShot && passOvr >= 0) {
            std::lock_guard<std::mutex> lk(scene.mtx);
            savedPass = scene.env.debugMode;
            scene.env.debugMode = passOvr;
        }

        renderer.renderFrame(scene, &hud, elapsed, wantShot, drawImGuiThisFrame, dt);

        if (wantShot) {
            if (savedPass >= 0) {
                std::lock_guard<std::mutex> lk(scene.mtx);
                scene.env.debugMode = savedPass;
            }
            auto bmp = renderer.encodeBmpFromReadback();
            {
                std::lock_guard<std::mutex> lk(server.shotMtx);
                server.latestBmp = std::move(bmp);
            }
            server.screenshotReady = true;
        }

        // Update FPS & Window Title
        fpsAccum += dt;
        fpsFrames++;
        if (fpsAccum >= 0.4f) {
            smoothFps = float(fpsFrames) / fpsAccum;
            smoothMs = 1000.0f / std::max(1.0f, smoothFps);
            server.currentFps = smoothFps;
            server.currentFrameMs = smoothMs;
            fpsAccum = 0.0f;
            fpsFrames = 0;

            std::string recLbl = (renderer.reconstructMode == ReconstructMode::DlssRR && !renderer.sl.isDlssRRActive())
                ? "SVGF (RR FB)" : std::string(reconstructModeName(renderer.reconstructMode));

            std::ostringstream title;
            title << "VERO Engine v0.6.1 [Pure PT | " << (renderer.hwRtSupported ? "HARDWARE RT" : "SW-BVH") << "] | "
                  << std::fixed << std::setprecision(1) << smoothFps << " FPS (" << smoothMs << "ms) | "
                  << recLbl << " (" << renderer.ptSpp << "spp/" << renderer.ptBounces << "b, "
                  << renderer.renderW << "x" << renderer.renderH << "->" << renderer.displayW << "x" << renderer.displayH << ")"
                  << " | [F11] ImGui | [Alt+Enter] Fullscreen";
            SetWindowTextA(hwnd, title.str().c_str());
        }
    }

    server.stop();
    cppHost.shutdown();
    jsEngine.shutdown();
    physicsWorld.shutdown();
    renderer.shutdown();
    return 0;
}
