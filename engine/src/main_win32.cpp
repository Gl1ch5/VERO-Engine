#define VERO_AUDIO_IMPLEMENTATION
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <dwmapi.h>
#include <objbase.h>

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
#include "addon_manager.hpp"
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
#include "studio_webview.hpp"
#include "studio_rpc.hpp"
#include "../modules/csg/csg_module.hpp"
#include "blockout_meshes.hpp"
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
static bool g_requestPlayHere = false;
static bool g_requestPause = false;
static bool g_requestStop = false;
static bool g_requestStepFrame = false;
static bool g_requestBenchmark = false;
static int  g_exitCode = 0;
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
static int g_menuClick = false;
static int g_menuClickX = 0;
static int g_menuClickY = 0;

// WebView2 VERO Studio state + Native Vulkan Child Viewport
static bool g_useWebStudio = false;
static HWND g_mainHwnd = nullptr;
static HWND g_viewportHwnd = nullptr;
static vero::StudioWebView g_studioWebView;
static RECT g_studioVpRect{250, 74, 950, 480};
static bool g_vpFlyMode = false;
static float g_editorFlySpeed = 7.0f;
static bool g_vpPickPending = false;
static int g_vpPickX = 0;
static int g_vpPickY = 0;
static bool g_requestFocusSelected = false;
static bool g_requestDeleteSelected = false;
static bool g_matDragActive = false;
static std::string g_matDragUri;
static uint32_t g_matDragHoverId = 0;
static vero::MaterialComponent g_matDragSaved{};
static bool g_matDragHasSaved = false;
static bool g_prefabDragActive = false;
static std::string g_prefabDragUri;
static bool g_prefabDragInVp = false;
static aether::Vec3 g_prefabDragPos{0.0f, 0.0f, 0.0f};
static aether::Vec3 g_prefabDragExtents{1.2f, 1.2f, 1.2f};
static std::string g_prefabDragLabel;
static bool g_gizmoDragging = false;
static bool g_studioVpVisible = true;
static bool g_snapEnabled = false;
static float g_snapPos = 0.5f;
static float g_snapAngle = 15.0f;
static bool g_gizmoLocal = false;
static bool g_gizmoStretchMode = false;
static int g_stretchAxis = -1; // 0=X, 1=Y, 2=Z
static int g_stretchSign = 0;  // +1 or -1
static Vec3 g_stretchStartPos{};
static Vec3 g_stretchStartScale{};
static ImVec2 g_stretchStartMouse{};

static void pushGizmoModeEvent() {
    if (!g_useWebStudio) return;
    int m = g_gizmoStretchMode ? 3 : ((g_gizmoOp == ImGuizmo::ROTATE) ? 1 : (g_gizmoOp == ImGuizmo::SCALE ? 2 : 0));
    g_studioWebView.pushEvent("gizmo_mode", "{\"op\":" + std::to_string(m) + "}");
}

static void drawStudioGizmoOverlay(VulkanRenderer& renderer, Scene& scene, PlayerController& player) {
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();

    if (g_ecsPtr && g_playState != PlayState::Playing &&
        (g_studioState.selectedEntityId != 0 || g_prefabDragActive || g_matDragHoverId != 0)) {
        float vpW = float(std::max(64u, renderer.displayW));
        float vpH = float(std::max(64u, renderer.displayH));
        Vec3 rightV, upV, fwd;
        scene.camera.getBasis(rightV, upV, fwd);
        float tanH = std::tan(scene.camera.fovDeg * 0.5f * 3.14159265f / 180.0f);
        float aspect = vpW / vpH;
        ImDrawList* dl = ImGui::GetForegroundDrawList();

        auto projectCam = [&](float cx, float cy, float cz) -> ImVec2 {
            float sx = (cx / (cz * tanH * aspect)) * 0.5f + 0.5f;
            float sy = 0.5f - (cy / (cz * tanH)) * 0.5f;
            return ImVec2(sx * vpW, sy * vpH);
        };
        auto projectPt = [&](const Vec3& wp, ImVec2& out) -> bool {
            Vec3 rel = wp - scene.camera.position;
            float z = dot(rel, fwd);
            if (z < 0.06f) return false;
            out = projectCam(dot(rel, rightV), dot(rel, upV), z);
            return true;
        };
        // Exact 3D near-plane + 2D Liang-Barsky screen-rect clipped line renderer (unlimited edge length)
        auto drawLine3D = [&](const Vec3& w0, const Vec3& w1, ImU32 col, float width) {
            Vec3 r0 = w0 - scene.camera.position;
            Vec3 r1 = w1 - scene.camera.position;
            float x0 = dot(r0, rightV), y0 = dot(r0, upV), z0 = dot(r0, fwd);
            float x1 = dot(r1, rightV), y1 = dot(r1, upV), z1 = dot(r1, fwd);
            const float zNear = 0.05f;
            if (z0 < zNear && z1 < zNear) return;
            if (z0 < zNear) {
                float t = (zNear - z0) / (z1 - z0);
                x0 += (x1 - x0) * t; y0 += (y1 - y0) * t; z0 = zNear;
            } else if (z1 < zNear) {
                float t = (zNear - z1) / (z0 - z1);
                x1 += (x0 - x1) * t; y1 += (y0 - y1) * t; z1 = zNear;
            }
            ImVec2 p0 = projectCam(x0, y0, z0);
            ImVec2 p1 = projectCam(x1, y1, z1);
            // 2D Liang-Barsky clip to viewport rect with small margin so ultra-long walls/beams never break
            float dx = p1.x - p0.x, dy = p1.y - p0.y;
            float t0 = 0.0f, t1 = 1.0f;
            const float margin = 4.0f;
            auto clipEdge = [&](float p, float q) -> bool {
                if (std::abs(p) < 1e-6f) return q >= 0.0f;
                float r = q / p;
                if (p < 0.0f) { if (r > t1) return false; if (r > t0) t0 = r; }
                else          { if (r < t0) return false; if (r < t1) t1 = r; }
                return true;
            };
            if (!clipEdge(-dx, p0.x + margin)) return;
            if (!clipEdge( dx, (vpW + margin) - p0.x)) return;
            if (!clipEdge(-dy, p0.y + margin)) return;
            if (!clipEdge( dy, (vpH + margin) - p0.y)) return;
            ImVec2 c0(p0.x + dx * t0, p0.y + dy * t0);
            ImVec2 c1(p0.x + dx * t1, p0.y + dy * t1);
            dl->AddLine(c0, c1, col, width);
        };
        auto qRot = [](const vero::Quat& q, const Vec3& v) -> Vec3 {
            Vec3 u{q.x, q.y, q.z};
            Vec3 t = cross(u, v) * 2.0f;
            return v + t * q.w + cross(u, t);
        };

        g_ecsPtr->updateHierarchyTransforms();
        std::function<void(vero::Entity*, ImU32, float)> drawEntityWireframe;
        drawEntityWireframe = [&](vero::Entity* ent, ImU32 col, float lw) {
            if (!ent || !ent->active) return;
            if (!ent->meshRenderer.enabled) {
                bool drewChild = false;
                for (auto& ce : g_ecsPtr->entities) {
                    if (ce.active && ce.parentUid == ent->uid) {
                        drawEntityWireframe(&ce, col, lw);
                        drewChild = true;
                    }
                }
                if (drewChild) return;
            }
            Vec3 wpCenter = ent->transform.worldPosition;
            vero::Quat wr = ent->transform.worldRotation;
            Vec3 ws = ent->transform.worldScale;
            std::string prim = ent->meshRenderer.enabled ? ent->meshRenderer.primitive : "box";
            if (prim == "sphere") {
                // VERO raytracer uses worldScale as sphere RADIUS
                Vec3 r = ws * 1.008f;
                float avgR = (r.x + r.y + r.z) * (1.0f / 3.0f);
                Vec3 toCam = scene.camera.position - wpCenter;
                float dist = length(toCam);
                if (dist > avgR * 1.02f) {
                    Vec3 vAxis = toCam / dist;
                    Vec3 refUp = (std::abs(vAxis.y) < 0.95f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
                    Vec3 tU = normalize(cross(refUp, vAxis));
                    Vec3 tV = cross(vAxis, tU);
                    float sin2 = std::min(0.98f, (avgR * avgR) / (dist * dist));
                    float silR = avgR * std::sqrt(std::max(0.02f, 1.0f - sin2));
                    Vec3 silCenter = wpCenter + vAxis * ((avgR * avgR) / dist);
                    const int segs = 64;
                    Vec3 prevW{};
                    for (int i = 0; i <= segs; ++i) {
                        float ang = float(i) / float(segs) * 6.2831853f;
                        Vec3 wp = silCenter + (tU * std::cos(ang) + tV * std::sin(ang)) * silR;
                        if (i > 0) drawLine3D(prevW, wp, col, lw + 0.6f);
                        prevW = wp;
                    }
                }
                ImU32 faintCol = (col & 0x00FFFFFFu) | (0x4Cu << 24);
                auto drawFullRing = [&](int axA, int axB) {
                    const int segs = 40;
                    Vec3 prevW{};
                    for (int i = 0; i <= segs; ++i) {
                        float ang = float(i) / float(segs) * 6.2831853f;
                        float c[3] = {0.0f, 0.0f, 0.0f};
                        c[axA] = std::cos(ang) * ((axA == 0) ? r.x : (axA == 1 ? r.y : r.z));
                        c[axB] = std::sin(ang) * ((axB == 0) ? r.x : (axB == 1 ? r.y : r.z));
                        Vec3 wp = wpCenter + qRot(wr, {c[0], c[1], c[2]});
                        if (i > 0) drawLine3D(prevW, wp, faintCol, 1.15f);
                        prevW = wp;
                    }
                };
                drawFullRing(0, 2);
                drawFullRing(0, 1);
                drawFullRing(2, 1);
            } else if (prim == "cylinder") {
                // VERO raytracer uses worldScale.x as radius and worldScale.y as halfHeight
                Vec3 hs = ws * 1.004f;
                auto drawCylRing = [&](float yOff) {
                    const int segs = 36;
                    Vec3 prevW{};
                    for (int i = 0; i <= segs; ++i) {
                        float ang = float(i) / float(segs) * 6.2831853f;
                        Vec3 wp = wpCenter + qRot(wr, {std::cos(ang)*hs.x, yOff, std::sin(ang)*hs.z});
                        if (i > 0) drawLine3D(prevW, wp, col, lw);
                        prevW = wp;
                    }
                };
                drawCylRing( hs.y);
                drawCylRing(-hs.y);
                const float dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                for (auto& d : dirs) {
                    Vec3 w0 = wpCenter + qRot(wr, {d[0]*hs.x, -hs.y, d[1]*hs.z});
                    Vec3 w1 = wpCenter + qRot(wr, {d[0]*hs.x,  hs.y, d[1]*hs.z});
                    drawLine3D(w0, w1, col, lw);
                }
            } else {
                // VERO raytracer uses worldScale directly as box HALF-EXTENTS (size = 2 * scale)
                Vec3 hs = ws * 1.004f;
                Vec3 wpts[8];
                const float signs[8][3] = {
                    {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
                    {-1,-1, 1},{1,-1, 1},{1,1, 1},{-1,1, 1}
                };
                for (int i = 0; i < 8; ++i) {
                    Vec3 lp{signs[i][0] * hs.x, signs[i][1] * hs.y, signs[i][2] * hs.z};
                    wpts[i] = wpCenter + qRot(wr, lp);
                }
                const int edges[12][2] = {
                    {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}
                };
                for (auto& e : edges) drawLine3D(wpts[e[0]], wpts[e[1]], col, lw);
            }
        };

        // Material Drag Hover Highlight Overlay
        if (g_matDragActive && g_matDragHoverId != 0) {
            if (auto* hov = g_ecsPtr->findById(g_matDragHoverId)) {
                drawEntityWireframe(hov, IM_COL32(56, 210, 255, 255), 2.6f);
                ImVec2 lp{};
                if (projectPt(hov->transform.position, lp)) {
                    std::string mStem = std::filesystem::path(g_matDragUri).stem().string();
                    std::string tag = "Paint: " + mStem + " -> " + hov->name;
                    ImVec2 ts = ImGui::CalcTextSize(tag.c_str());
                    ImVec2 p0(lp.x - ts.x * 0.5f - 8.0f, lp.y - 28.0f);
                    ImVec2 p1(lp.x + ts.x * 0.5f + 8.0f, lp.y - 8.0f);
                    dl->AddRectFilled(p0, p1, IM_COL32(14, 18, 24, 225), 4.0f);
                    dl->AddRect(p0, p1, IM_COL32(56, 210, 255, 220), 4.0f, 0, 1.2f);
                    dl->AddText(ImVec2(p0.x + 8.0f, p0.y + 3.0f), IM_COL32(235, 248, 255, 255), tag.c_str());
                }
            }
        }

        // Live 3D Ghost Preview for Prefab / System Drag-and-Drop
        if (g_prefabDragActive && g_prefabDragInVp) {
            Vec3 ext = g_prefabDragExtents;
            Vec3 hs = ext * 0.5f;
            Vec3 center = g_prefabDragPos + Vec3{0.0f, hs.y, 0.0f};
            ImU32 ghostCol = IM_COL32(56, 210, 255, 245);
            ImU32 reticleCol = IM_COL32(255, 196, 72, 230);
            Vec3 wpts[8];
            const float signs[8][3] = {
                {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
                {-1,-1, 1},{1,-1, 1},{1,1, 1},{-1,1, 1}
            };
            for (int i = 0; i < 8; ++i) {
                wpts[i] = center + Vec3{signs[i][0] * hs.x, signs[i][1] * hs.y, signs[i][2] * hs.z};
            }
            const int edges[12][2] = {
                {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}
            };
            for (auto& e : edges) drawLine3D(wpts[e[0]], wpts[e[1]], ghostCol, 2.2f);
            // Ground placement reticle + crosshair
            float retR = std::max(0.45f, std::min(2.5f, std::max(hs.x, hs.z) * 1.15f));
            Vec3 gp = g_prefabDragPos + Vec3{0.0f, 0.02f, 0.0f};
            drawLine3D(gp - Vec3{retR, 0, 0}, gp + Vec3{retR, 0, 0}, reticleCol, 1.8f);
            drawLine3D(gp - Vec3{0, 0, retR}, gp + Vec3{0, 0, retR}, reticleCol, 1.8f);
            const int rSegs = 32;
            Vec3 prevR{};
            for (int i = 0; i <= rSegs; ++i) {
                float a = float(i) / float(rSegs) * 6.2831853f;
                Vec3 wp = gp + Vec3{std::cos(a) * retR, 0.0f, std::sin(a) * retR};
                if (i > 0) drawLine3D(prevR, wp, reticleCol, 1.6f);
                prevR = wp;
            }
            ImVec2 lp{};
            if (projectPt(center + Vec3{0.0f, hs.y + 0.25f, 0.0f}, lp)) {
                char buf[160];
                snprintf(buf, sizeof(buf), "Place: %s (%.1f, %.1f, %.1f)",
                         g_prefabDragLabel.c_str(), g_prefabDragPos.x, g_prefabDragPos.y, g_prefabDragPos.z);
                ImVec2 ts = ImGui::CalcTextSize(buf);
                ImVec2 p0(lp.x - ts.x * 0.5f - 8.0f, lp.y - 22.0f);
                ImVec2 p1(lp.x + ts.x * 0.5f + 8.0f, lp.y - 2.0f);
                dl->AddRectFilled(p0, p1, IM_COL32(14, 18, 24, 230), 4.0f);
                dl->AddRect(p0, p1, ghostCol, 4.0f, 0, 1.2f);
                dl->AddText(ImVec2(p0.x + 8.0f, p0.y + 3.0f), IM_COL32(230, 248, 255, 255), buf);
            }
        }

        if (auto* sel = (g_studioState.selectedEntityId != 0) ? g_ecsPtr->findById(g_studioState.selectedEntityId) : nullptr; sel && sel->active) {
            Mat4 viewM = Mat4::viewMatrix(scene.camera.position, rightV, upV, fwd);
            Mat4 projM = Mat4::projMatrix(tanH, aspect, 0.05f, 300.0f);
            Mat4 modelM = sel->transform.computeLocalMatrix();
            Vec3 hs = sel->transform.worldScale * 1.004f;
            drawEntityWireframe(sel, IM_COL32(255, 196, 72, 240), 2.0f);

            // 2. Godot-style CSG / Box Face-Stretch Handles (Mode 3) OR ImGuizmo Transform Gizmo
            if (g_gizmoStretchMode) {
                ImGuiIO& io = ImGui::GetIO();
                const Vec3 axes[3] = {
                    qRot(sel->transform.rotationQuat, {1,0,0}),
                    qRot(sel->transform.rotationQuat, {0,1,0}),
                    qRot(sel->transform.rotationQuat, {0,0,1})
                };
                const ImU32 axCol[3] = {
                    IM_COL32(255, 92, 92, 245),
                    IM_COL32(92, 235, 130, 245),
                    IM_COL32(96, 170, 255, 245)
                };
                int hoveredAx = -1, hoveredSg = 0;
                for (int a = 0; a < 3; ++a) {
                    float hExtent = (a == 0 ? hs.x : (a == 1 ? hs.y : hs.z));
                    for (int sg : {-1, 1}) {
                        Vec3 faceWp = sel->transform.position + axes[a] * (float(sg) * hExtent);
                        ImVec2 fp{};
                        if (!projectPt(faceWp, fp)) continue;
                        float d2 = (io.MousePos.x - fp.x)*(io.MousePos.x - fp.x) + (io.MousePos.y - fp.y)*(io.MousePos.y - fp.y);
                        bool isAct = (g_stretchAxis == a && g_stretchSign == sg);
                        bool isHov = (d2 <= 121.0f);
                        if (isHov && g_stretchAxis < 0) { hoveredAx = a; hoveredSg = sg; }
                        float rad = (isAct || isHov) ? 7.5f : 5.5f;
                        dl->AddCircleFilled(fp, rad, isAct ? IM_COL32(255, 255, 255, 255) : axCol[a]);
                        dl->AddCircle(fp, rad + 1.0f, IM_COL32(15, 15, 18, 230), 16, 1.5f);
                    }
                }
                if (g_stretchAxis < 0 && hoveredAx >= 0 && io.MouseClicked[0]) {
                    g_stretchAxis = hoveredAx;
                    g_stretchSign = hoveredSg;
                    g_stretchStartPos = sel->transform.position;
                    g_stretchStartScale = sel->transform.scale;
                    g_stretchStartMouse = io.MousePos;
                    if (g_projPtr) g_undoStack.pushUndo("CSG Stretch", g_projPtr->serializeVSceneString(*g_ecsPtr));
                } else if (g_stretchAxis >= 0 && io.MouseDown[0]) {
                    Vec3 axisDir = axes[g_stretchAxis] * float(g_stretchSign);
                    ImVec2 p0{}, p1{};
                    if (projectPt(g_stretchStartPos, p0) && projectPt(g_stretchStartPos + axisDir, p1)) {
                        ImVec2 sd{p1.x - p0.x, p1.y - p0.y};
                        float sdLen2 = sd.x*sd.x + sd.y*sd.y;
                        if (sdLen2 > 4.0f) {
                            ImVec2 dm{io.MousePos.x - g_stretchStartMouse.x, io.MousePos.y - g_stretchStartMouse.y};
                            float delta = (dm.x * sd.x + dm.y * sd.y) / sdLen2;
                            if (g_snapEnabled && g_snapPos > 0.01f) delta = std::round(delta / g_snapPos) * g_snapPos;
                            Vec3 sc = g_stretchStartScale;
                            float& comp = (g_stretchAxis == 0) ? sc.x : (g_stretchAxis == 1 ? sc.y : sc.z);
                            float newComp = std::max(0.1f, comp + delta);
                            float actualDelta = newComp - comp;
                            comp = newComp;
                            sel->transform.scale = sc;
                            sel->transform.position = g_stretchStartPos + axisDir * (actualDelta * 0.5f);
                            g_ecsPtr->dirty = true;
                            g_ecsPtr->dirtyFlags.transformDirty = true;
                            g_ecsPtr->dirtyFlags.tlasDirty = true;
                        }
                    }
                } else if (g_stretchAxis >= 0 && !io.MouseDown[0]) {
                    g_stretchAxis = -1;
                    g_stretchSign = 0;
                    g_studioWebView.pushEvent("scene_changed", "{}");
                }
            } else {
                ImGuizmo::SetOrthographic(false);
                ImGuizmo::SetDrawlist(dl);
                ImGuizmo::SetRect(0.0f, 0.0f, vpW, vpH);
                float snapVals[3] = {g_snapPos, g_snapPos, g_snapPos};
                if (g_gizmoOp == ImGuizmo::ROTATE) snapVals[0] = g_snapAngle;
                const float* snapPtr = g_snapEnabled ? snapVals : nullptr;
                ImGuizmo::MODE gMode = g_gizmoLocal ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
                if (ImGuizmo::Manipulate(viewM.m, projM.m, g_gizmoOp, gMode, modelM.m, nullptr, snapPtr)) {
                    if (!g_gizmoDragging && g_projPtr) {
                        g_gizmoDragging = true;
                        g_undoStack.pushUndo("Gizmo Transform", g_projPtr->serializeVSceneString(*g_ecsPtr));
                    }
                    float t[3], r[3], sc[3];
                    ImGuizmo::DecomposeMatrixToComponents(modelM.m, t, r, sc);
                    sel->transform.position = {t[0], t[1], t[2]};
                    sel->transform.rotationEulerDeg = {r[0], r[1], r[2]};
                    sel->transform.scale = {std::max(0.01f, sc[0]), std::max(0.01f, sc[1]), std::max(0.01f, sc[2])};
                    sel->transform.syncQuatFromEuler();
                    g_ecsPtr->dirty = true;
                    g_ecsPtr->dirtyFlags.transformDirty = true;
                    g_ecsPtr->dirtyFlags.tlasDirty = true;
                } else if (g_gizmoDragging && !ImGuizmo::IsUsing()) {
                    g_gizmoDragging = false;
                    g_studioWebView.pushEvent("scene_changed", "{}");
                }
            }
        }
    }
    ImGui::Render();
    (void)player;
}

static void syncViewportChildBounds() {
    if (!g_useWebStudio || !g_viewportHwnd || !g_mainHwnd) return;
    if (g_playState == PlayState::Playing || g_imguiOpen) {
        RECT crc{};
        GetClientRect(g_mainHwnd, &crc);
        int cw = std::max(64, int(crc.right - crc.left));
        int ch = std::max(64, int(crc.bottom - crc.top));
        SetWindowPos(g_viewportHwnd, HWND_TOP, 0, 0, cw, ch, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else if (!g_studioVpVisible) {
        ShowWindow(g_viewportHwnd, SW_HIDE);
        return;
    } else {
        int x = g_studioVpRect.left;
        int y = g_studioVpRect.top;
        int w = std::max(64, int(g_studioVpRect.right - g_studioVpRect.left));
        int h = std::max(64, int(g_studioVpRect.bottom - g_studioVpRect.top));
        SetWindowPos(g_viewportHwnd, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    g_resizePending = true;
}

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

static LRESULT CALLBACK ViewportWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_imguiOpen || (g_useWebStudio && g_playState != PlayState::Playing)) {
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
        if (g_imguiOpen) return 1;
    }
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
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
        case WM_RBUTTONDOWN:
            SetFocus(hwnd);
            if (g_playState != PlayState::Playing && !g_imguiOpen) {
                g_vpFlyMode = true;
                setMouseCapture(hwnd, true);
            } else if (!g_imguiOpen) {
                setMouseCapture(hwnd, false);
            }
            return 0;
        case WM_RBUTTONUP:
            if (g_vpFlyMode) {
                g_vpFlyMode = false;
                setMouseCapture(hwnd, false);
            }
            return 0;
        case WM_MOUSEWHEEL:
            if (g_playState != PlayState::Playing && !g_imguiOpen) {
                short delta = GET_WHEEL_DELTA_WPARAM(wp);
                g_editorFlySpeed = std::clamp(g_editorFlySpeed * (delta > 0 ? 1.15f : 0.87f), 1.0f, 30.0f);
                std::ostringstream oss;
                oss << "{\"speed\":" << g_editorFlySpeed << "}";
                g_studioWebView.pushEvent("fly_speed", oss.str());
            }
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd);
            if (g_imguiOpen) return 0;
            if (g_playState != PlayState::Playing) {
                if (g_studioState.selectedEntityId != 0 && ImGuizmo::IsOver()) {
                    return 0;
                }
                g_vpPickPending = true;
                g_vpPickX = int(short(LOWORD(lp)));
                g_vpPickY = int(short(HIWORD(lp)));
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
        case WM_KEYDOWN:
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                if (wp == 'S') { g_requestSaveScene = true; return 0; }
                if (wp == 'Z') { g_requestUndo = true; return 0; }
                if (wp == 'Y') { g_requestRedo = true; return 0; }
            }
            if (wp < 256) g_keys[wp] = true;
            if (wp == VK_F11) { g_toggleImGui = true; return 0; }
            if (g_playState != PlayState::Playing && !g_imguiOpen) {
                if (!g_vpFlyMode) {
                    if (wp == VK_SPACE) {
                        if (!g_gizmoStretchMode && g_gizmoOp == ImGuizmo::TRANSLATE) g_gizmoOp = ImGuizmo::ROTATE;
                        else if (!g_gizmoStretchMode && g_gizmoOp == ImGuizmo::ROTATE) g_gizmoOp = ImGuizmo::SCALE;
                        else if (!g_gizmoStretchMode && g_gizmoOp == ImGuizmo::SCALE) g_gizmoStretchMode = true;
                        else { g_gizmoStretchMode = false; g_gizmoOp = ImGuizmo::TRANSLATE; }
                        pushGizmoModeEvent();
                        return 0;
                    }
                    if (wp == 'W') { g_gizmoStretchMode = false; g_gizmoOp = ImGuizmo::TRANSLATE; pushGizmoModeEvent(); return 0; }
                    if (wp == 'E') { g_gizmoStretchMode = false; g_gizmoOp = ImGuizmo::ROTATE; pushGizmoModeEvent(); return 0; }
                    if (wp == 'R') { g_gizmoStretchMode = false; g_gizmoOp = ImGuizmo::SCALE; pushGizmoModeEvent(); return 0; }
                    if (wp == 'T') { g_gizmoStretchMode = true; pushGizmoModeEvent(); return 0; }
                    if (wp == 'F') { g_requestFocusSelected = true; return 0; }
                    if (wp == VK_DELETE) { g_requestDeleteSelected = true; return 0; }
                }
                if (wp == VK_F5) { g_reloadShaders = true; g_hotReloadScripts = true; return 0; }
                if (wp >= '1' && wp <= '7') { g_setDebugMode = int(wp - '1'); return 0; }
                return 0;
            }
            if (wp == VK_ESCAPE) {
                if (g_useWebStudio && g_playState == PlayState::Playing) {
                    g_requestStop = true;
                    return 0;
                }
                if (g_menuOpen) g_toggleMenu = true;
                else if (g_mouseCaptured) setMouseCapture(hwnd, false);
                else g_toggleMenu = true;
                return 0;
            }
            if (wp == VK_TAB) { g_toggleMenu = true; return 0; }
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
        case WM_KILLFOCUS:
            g_vpFlyMode = false;
            setMouseCapture(hwnd, false);
            std::memset(g_keys, 0, sizeof(g_keys));
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_imguiOpen && !g_useWebStudio) {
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
                if (g_useWebStudio) {
                    g_studioWebView.resizeToParent();
                    syncViewportChildBounds();
                } else if (nw >= 64 && nh >= 64) {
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
    ImGuizmo::BeginFrame();

    // F11 in Play Mode (or when WebView2 VERO Studio is active): show sleek In-Game Graphics/DLSS/PT Settings Overlay
    if (g_useWebStudio || g_playState == PlayState::Playing) {
        ImGui::SetNextWindowPos(ImVec2(24.0f, 24.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(340.0f, 430.0f), ImGuiCond_FirstUseEver);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.058f, 0.068f, 0.94f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
        if (ImGui::Begin("VERO Graphics & DLSS [F11]", &g_imguiOpen, ImGuiWindowFlags_NoCollapse)) {
            ImGui::TextColored(ImVec4(0.92f, 0.94f, 0.98f, 1.0f), "%.0f FPS  |  %.2f ms  |  %s",
                               smoothFps, smoothMs, renderer.hwRtSupported ? "HARDWARE RT" : "SW-BVH");
            ImGui::TextDisabled("Render: %ux%u -> Display: %ux%u", renderer.renderW, renderer.renderH, renderer.displayW, renderer.displayH);
            ImGui::Separator();

            const char* dlssItems[] = {"Performance", "Balanced", "Quality", "DLAA", "Native"};
            int dm = int(renderer.sl.dlssMode);
            if (ImGui::Combo("DLSS-RR Scale", &dm, dlssItems, 5)) {
                renderer.setDlssMode(static_cast<aether::DlssMode>(dm));
            }
            const char* recItems[] = {"NVIDIA DLSS-RR", "SVGF Built-in", "Raw PT (Off)"};
            int rm = int(renderer.reconstructMode);
            if (ImGui::Combo("Reconstruct", &rm, recItems, 3)) {
                renderer.reconstructMode = static_cast<aether::ReconstructMode>(rm);
            }
            const char* refItems[] = {"Off", "On", "On + Boost"};
            int rfm = int(renderer.sl.reflexMode);
            if (ImGui::Combo("NVIDIA Reflex", &rfm, refItems, 3)) {
                renderer.sl.reflexMode = static_cast<aether::ReflexMode>(rfm);
            }
            ImGui::Separator();
            if (ImGui::SliderInt("PT Bounces", &renderer.ptBounces, 1, 8)) {
                std::lock_guard<std::mutex> lk(scene.mtx); scene.resetHistory = true;
            }
            if (ImGui::SliderInt("Samples / Pixel", &renderer.ptSpp, 1, 8)) {
                std::lock_guard<std::mutex> lk(scene.mtx); scene.resetHistory = true;
            }
            const char* aovItems[] = {"Final PT", "GI", "Reflections", "AO", "Normals", "Albedo", "Direct"};
            {
                std::lock_guard<std::mutex> lk(scene.mtx);
                if (ImGui::Combo("Debug AOV", &scene.env.debugMode, aovItems, 7)) {
                    scene.dirty = true; scene.resetHistory = true;
                }
                const char* tmItems[] = {"AgX", "ACES", "Neutral", "Reinhard"};
                if (ImGui::Combo("Tonemapper", &scene.env.tonemapper, tmItems, 4)) {
                    scene.dirty = true;
                }
                if (ImGui::SliderFloat("Exposure", &scene.env.exposure, 0.2f, 3.0f, "%.2f")) {
                    scene.dirty = true;
                }
                if (ImGui::Checkbox("Auto Exposure", &scene.env.autoExposure)) {
                    scene.dirty = true;
                }
                ImGui::SliderFloat("Camera FOV", &scene.camera.fovDeg, 50.0f, 110.0f, "%.0f deg");
            }
            ImGui::Separator();
            if (g_playState == PlayState::Playing) {
                if (ImGui::Button("Resume Game [F11]", ImVec2(-1, 30))) g_toggleImGui = true;
                if (g_useWebStudio && ImGui::Button("Exit to VERO Studio [Esc]", ImVec2(-1, 28))) {
                    g_imguiOpen = false;
                    g_requestStop = true;
                }
            } else {
                if (ImGui::Button("Close Overlay [F11]", ImVec2(-1, 30))) g_toggleImGui = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        ImGui::Render();
        (void)player; (void)hwnd;
        return;
    }

    if (!g_cliPlayMode && g_ecsPtr && g_projPtr) {
        static bool s_callbacksBound = false;
        static bool s_altDupTriggered = false;
        if (!s_callbacksBound) {
            s_callbacksBound = true;
            g_studioState.onSaveScene = []() { g_requestSaveScene = true; };
            g_studioState.onUndo      = []() { g_requestUndo = true; };
            g_studioState.onRedo      = []() { g_requestRedo = true; };
            g_studioState.onPlay      = []() { g_requestPlay = true; };
            g_studioState.onPause     = []() { g_requestPause = true; };
            g_studioState.onStop      = []() { g_requestStop = true; };
            g_studioState.onStepFrame = []() { g_requestStepFrame = true; };
            g_studioState.onExportBuild = [](const std::string& outDir) {
                if (!g_projPtr) return;
                vero::ExportBuildOptions opts{};
                opts.projectDir  = g_projPtr->project.rootDir;
                opts.engineDir   = g_projPtr->engineRootDir;
                opts.outputDir   = outDir;
                opts.projectName = g_projPtr->project.name;
                opts.packageZip  = true;
                auto res = vero::exportStandaloneBuild(opts);
                if (res.ok) {
                    VERO_LOG_INFO("EXPORT", "Exported build to %s (%zu files)", res.buildDir.c_str(), res.filesCopied);
                } else {
                    VERO_LOG_ERROR("EXPORT", "Export failed: %s", res.error.c_str());
                }
            };
            g_studioState.onPushUndoSnapshot = [](const std::string& label) {
                if (g_ecsPtr && g_projPtr) g_undoStack.pushUndo(label, g_projPtr->serializeVSceneString(*g_ecsPtr));
            };
            g_studioState.onViewportResized = [&renderer](int w, int h) {
                // BUG-002 fix: queue resize for start of next frame before ImGui fetches viewportTexture
                renderer.requestViewportResize(uint32_t(std::max(64, w)), uint32_t(std::max(64, h)));
            };
            g_studioState.onSaveWorldEnvToVenv = [&scene](const std::string& dst) {
                if (g_projPtr && g_projPtr->saveVEnv(dst, scene.env)) {
                    VERO_LOG_INFO("ENV", "Saved WorldEnvironment to %s", dst.c_str());
                }
            };
            g_studioState.onSpawnPrimitive = [](const std::string& typeName, const Vec3& pos) {
                if (!g_ecsPtr || !g_projPtr) return;
                g_undoStack.pushUndo("Spawn " + typeName, g_projPtr->serializeVSceneString(*g_ecsPtr));
                auto& ne = g_ecsPtr->createEntity(typeName);
                ne.transform.position = pos;
                if (typeName == "WorldEnvironment") {
                    ne.worldEnv.enabled = true;
                    ne.worldEnv.isActive = true;
                } else if (typeName == "EnvironmentVolume") {
                    ne.envVolume.enabled = true;
                } else if (typeName == "PlayerStart") {
                    ne.playerStart.enabled = true;
                } else if (typeName.rfind("CSG", 0) == 0) {
                    ne.csg.enabled = true;
                    ne.csg.shape = typeName;
                    ne.csg.operation = "Union";
                    ne.csg.useCollision = true;
                    ne.csg.dirty = true;
                    ne.material.enabled = true;
                    ne.material.materialPath = "engine://dev_materials/vero_grid_light.vmat";
                } else if (typeName == "FluidVolume") {
                    ne.fluidVolume.enabled = true;
                } else if (typeName == "AudioSource") {
                    ne.audioSource.enabled = true;
                } else if (typeName == "RopeXPBD") {
                    ne.rope.enabled = true;
                } else if (typeName == "ClothXPBD") {
                    ne.cloth.enabled = true;
                } else if (typeName == "Light") {
                    ne.light.enabled = true;
                } else if (typeName == "Camera") {
                    ne.camera.enabled = true;
                } else if (typeName != "Empty") {
                    ne.meshRenderer.enabled = true;
                    ne.meshRenderer.primitive = typeName;
                    ne.material.enabled = true;
                    ne.material.materialPath = vero::blockout::defaultDevMaterialForBlockout(typeName);
                    ne.collider.enabled = true;
                    ne.collider.shape = "box";
                    ne.collider.halfExtents = {0.5f, 0.5f, 0.5f};
                }
                g_studioState.selectedEntityId = ne.id;
                g_ecsPtr->dirty = true;
                g_ecsPtr->dirtyFlags.setAll();
            };
            g_studioState.onBakeCsgToStaticMesh = [](uint32_t entityId) {
                if (!g_ecsPtr || !g_projPtr) return;
                auto* ent = g_ecsPtr->findById(entityId);
                if (!ent || !ent->csg.enabled) return;
                g_ecsPtr->updateHierarchyTransforms();
                vero::csg::CsgModule csgMod;
                auto baked = csgMod.evaluateHierarchy(*g_ecsPtr, *ent);
                std::string relOut = "models/csg_" + ent->uid + ".glb";
                std::string absOut = g_projPtr->resolveProjectPath(relOut);
                if (vero::csg::bakeMeshToGlb(baked, absOut)) {
                    ent->csg.bakedMeshPath = relOut;
                    ent->csg.enabled = false;
                    ent->meshRenderer.enabled = true;
                    ent->meshRenderer.primitive = "mesh";
                    ent->meshRenderer.meshPath = relOut;
                    g_ecsPtr->dirty = true;
                    VERO_LOG_INFO("CSG", "Baked CSG entity '%s' to %s (%zu verts)", ent->name.c_str(), relOut.c_str(), baked.vertices.size());
                }
            };
            g_studioState.onSpawnPrefab = [](const std::string& prefabUri) {
                if (!g_ecsPtr || !g_projPtr) return;
                g_undoStack.pushUndo("Spawn Prefab", g_projPtr->serializeVSceneString(*g_ecsPtr));
                std::string stem = std::filesystem::path(prefabUri).stem().string();
                auto* rootEnt = g_projPtr->instantiatePrefab(prefabUri, *g_ecsPtr, "", stem, nullptr);
                if (rootEnt) {
                    rootEnt->transform.position = {0.0f, 1.0f, 0.0f};
                    g_studioState.selectedEntityId = rootEnt->id;
                }
                g_ecsPtr->dirty = true;
                g_ecsPtr->dirtyFlags.setAll();
                VERO_LOG_INFO("STUDIO", "Spawned prefab %s", prefabUri.c_str());
            };
        }

        // BUG-002 fix: apply any pending viewport resize BEFORE querying viewportTexture
        renderer.applyPendingViewportResize();

        // Feed real Vulkan Path Tracing viewport texture + real vkCmdWriteTimestamp timings
        g_studioState.viewportTexture = renderer.getViewportTextureId();
        g_studioState.gpuTimings.grassTlasMs = renderer.gpuTimings.grassTlasMs;
        g_studioState.gpuTimings.fluidMs     = renderer.gpuTimings.fluidMs;
        g_studioState.gpuTimings.gbufferMs   = renderer.gpuTimings.gbufferMs;
        g_studioState.gpuTimings.pathtraceMs = renderer.gpuTimings.pathtraceMs;
        g_studioState.gpuTimings.volFogMs    = renderer.gpuTimings.volFogMs;
        g_studioState.gpuTimings.reconMs     = renderer.gpuTimings.reconMs;
        g_studioState.gpuTimings.vfxMs       = renderer.gpuTimings.vfxMs;
        g_studioState.gpuTimings.postMs      = renderer.gpuTimings.postMs;
        g_studioState.gpuTimings.totalGpuMs  = renderer.gpuTimings.totalGpuMs;
        g_studioState.gpuTimings.fps = smoothFps;
        g_studioState.gpuTimings.cpuMs = smoothMs;

        // Keyboard shortcuts: Ctrl+D (duplicate), Del (delete), F (focus selected)
        ImGuiIO& io = ImGui::GetIO();
        if (!io.WantTextInput && g_studioState.selectedEntityId != 0) {
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D)) {
                g_undoStack.pushUndo("Duplicate Entity", g_projPtr->serializeVSceneString(*g_ecsPtr));
                if (auto* dup = g_ecsPtr->duplicateEntity(g_studioState.selectedEntityId)) {
                    g_studioState.selectedEntityId = dup->id;
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Delete)) {
                g_undoStack.pushUndo("Delete Entity", g_projPtr->serializeVSceneString(*g_ecsPtr));
                if (auto* ent = g_ecsPtr->findById(g_studioState.selectedEntityId)) {
                    ent->active = false;
                    g_studioState.selectedEntityId = 0;
                    g_ecsPtr->dirty = true;
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_F) && g_playState != PlayState::Playing) {
                if (auto* ent = g_ecsPtr->findById(g_studioState.selectedEntityId)) {
                    Vec3 fwd{std::cos(player.pitch) * std::sin(player.yaw), std::sin(player.pitch), std::cos(player.pitch) * std::cos(player.yaw)};
                    player.feetPos = ent->transform.position - fwd * 4.5f;
                }
            }
        }

        // Draw ImGuizmo (with Alt+Drag duplicate + Ctrl grid snap) ON TOP of Viewport image
        g_studioState.onViewportOverlayDraw = [&](ImVec2 vpMin, ImVec2 vpMax) {
            if (g_playState == PlayState::Playing || g_studioState.selectedEntityId == 0) return;
            auto* sel = g_ecsPtr->findById(g_studioState.selectedEntityId);
            if (!sel || !sel->active) return;

            float vpW = std::max(1.0f, vpMax.x - vpMin.x);
            float vpH = std::max(1.0f, vpMax.y - vpMin.y);
            ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
            ImGuizmo::SetRect(vpMin.x, vpMin.y, vpW, vpH);

            Vec3 fwd{std::cos(player.pitch) * std::sin(player.yaw), std::sin(player.pitch), std::cos(player.pitch) * std::cos(player.yaw)};
            Vec3 rightV = aether::normalize(aether::cross(fwd, {0, 1, 0}));
            Vec3 upV = aether::cross(rightV, fwd);
            Mat4 viewM = Mat4::viewMatrix(player.feetPos + Vec3{0.0f, 1.65f, 0.0f}, rightV, upV, fwd);
            Mat4 projM = Mat4::projMatrix(std::tan(scene.camera.fovDeg * 0.5f * 3.14159265f / 180.0f), vpW / vpH, 0.05f, 300.0f);
            Mat4 modelM = sel->transform.computeLocalMatrix();

            ImGuizmo::MODE gMode = (g_studioState.gizmoMode == 0) ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
            float snapVals[3] = {g_studioState.snapStep, g_studioState.snapStep, g_studioState.snapStep};
            const float* snapPtr = ImGui::GetIO().KeyCtrl ? snapVals : nullptr;

            // Alt + Drag: duplicate selected entity (and children) immediately on gizmo drag start
            if (ImGuizmo::IsUsing() && ImGui::GetIO().KeyAlt && !s_altDupTriggered) {
                s_altDupTriggered = true;
                g_undoStack.pushUndo("Alt+Drag Duplicate " + sel->name, g_projPtr->serializeVSceneString(*g_ecsPtr));
                if (auto* dup = g_ecsPtr->duplicateEntity(sel->id)) {
                    g_studioState.selectedEntityId = dup->id;
                    sel = dup;
                }
            }
            if (!ImGuizmo::IsUsing()) s_altDupTriggered = false;

            if (ImGuizmo::Manipulate(viewM.m, projM.m, g_gizmoOp, gMode, modelM.m, nullptr, snapPtr)) {
                float t[3], r[3], sc[3];
                ImGuizmo::DecomposeMatrixToComponents(modelM.m, t, r, sc);
                sel->transform.position = {t[0], t[1], t[2]};
                sel->transform.rotationEulerDeg = {r[0], r[1], r[2]};
                sel->transform.scale = {std::max(0.01f, sc[0]), std::max(0.01f, sc[1]), std::max(0.01f, sc[2])};
                if (sel->csg.enabled) sel->csg.dirty = true;
                g_ecsPtr->dirty = true;
            }
        };

        vero::VeroStudioUI::renderFrame(g_studioState, *g_ecsPtr, scene, *g_projPtr, g_undoStack, g_sequencer, ImGui::GetTime());
    }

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
    if (HMODULE u32 = GetModuleHandleA("user32.dll")) {
        using SetDpiCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        if (auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"))) {
            fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        }
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    g_cliPlayMode = cliPlay;
    g_useWebStudio = (!cliPlay && !cliSmokeTest && !cliSmokeTestHeadless && !cliBenchmark);
    if (cliPlay) { g_playState = PlayState::Playing; g_imguiOpen = false; }
    else { g_playState = PlayState::Stopped; g_imguiOpen = !g_useWebStudio; } // Studio starts in Stopped with WebView2 UI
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
    vero::AddonRenderHookRegistry addonRenderHooks;
    vero::AddonManager addonMgr;
    vero::UiBridge uiBridge;
    vero::FontLoader fontLoader;
    g_veroEcs = &ecs;
    g_veroProj = &projectSys;
    // P0 fix: bind g_ecsPtr/g_projPtr so VERO Studio branch in drawAetherImGui is actually reached!
    g_ecsPtr = &ecs;
    g_projPtr = &projectSys;

    HINSTANCE hInst = GetModuleHandleA(nullptr);
    WNDCLASSA wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "VeroEngineWindow";
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(14, 15, 18));
    RegisterClassA(&wc);

    WNDCLASSA vwc{};
    vwc.lpfnWndProc = ViewportWndProc;
    vwc.hInstance = hInst;
    vwc.lpszClassName = "VeroViewportChild";
    vwc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    vwc.style = CS_OWNDC;
    RegisterClassA(&vwc);

    const uint32_t initW = g_useWebStudio ? 1440 : 1280;
    const uint32_t initH = g_useWebStudio ? 860 : 720;
    RECT rc{0, 0, LONG(initW), LONG(initH)};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExA(
        0, wc.lpszClassName, "VERO Engine v0.6.2.6 [Pure Path Tracing] — Initializing...",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE | (g_useWebStudio ? WS_CLIPCHILDREN : 0),
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        std::cerr << "[VERO] Failed to create Win32 window.\n";
        return 1;
    }
    g_mainHwnd = hwnd;

    // Dark title bar + VERO icon on window and taskbar
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &darkMode, sizeof(darkMode));
    if (HICON hIconBig = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR))) {
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIconBig));
    }
    if (HICON hIconSm = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR))) {
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIconSm));
    }

    uint32_t vpInitW = initW;
    uint32_t vpInitH = initH;
    if (g_useWebStudio) {
        vpInitW = uint32_t(std::max(64L, g_studioVpRect.right - g_studioVpRect.left));
        vpInitH = uint32_t(std::max(64L, g_studioVpRect.bottom - g_studioVpRect.top));
        g_viewportHwnd = CreateWindowExA(
            0, vwc.lpszClassName, "",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
            g_studioVpRect.left, g_studioVpRect.top, int(vpInitW), int(vpInitH),
            hwnd, nullptr, hInst, nullptr);
    } else {
        g_viewportHwnd = hwnd;
    }

    Scene scene;
    std::string err;
    bool projectLoadFailed = false;
    if (!projectPath.empty()) {
        if (projectSys.loadProject(projectPath, err)) {
            std::string scErr;
            if (!projectSys.loadVScene(projectSys.project.mainScene, ecs, scene, scErr)) {
                projectLoadFailed = true;
            }
            if (!scErr.empty()) std::cerr << "[VERO] Scene note: " << scErr << "\n";
            fontLoader.scanDirectory(projectSys.resolveProjectPath("assets"));
        } else {
            projectLoadFailed = true;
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
    g_modules.registerModule(std::make_unique<vero::csg::CsgModule>());
    auto fMod = std::make_unique<vero::FluidSimModule>();
    g_fluidMod = fMod.get();
    g_modules.registerModule(std::move(fMod));
    auto saMod = std::make_unique<vero::SteamAudioModule>();
    g_steamAudioMod = saMod.get();
    g_modules.registerModule(std::move(saMod));
    auto wMod = std::make_unique<vero::WeatherModule>();
    g_weatherMod = wMod.get();
    g_modules.registerModule(std::move(wMod));
    auto grMod = std::make_unique<vero::PhysicsGrabberModule>();
    g_grabberMod = grMod.get();
    g_grabberMod->raycastFn = [&](Vec3 origin, Vec3 dir, float maxDist) -> vero::GrabberRaycastHit {
        vero::GrabberRaycastHit out{};
        auto rh = physicsWorld.raycast(origin, dir, maxDist);
        if (rh.hit && rh.entityId != 0) {
            if (auto* e = ecs.findById(rh.entityId)) {
                out.hit = true;
                out.entityId = e->id;
                out.point = rh.point;
                out.distance = rh.distance;
                out.mass = e->rigidBody.mass;
                out.isDynamic = e->rigidBody.enabled && e->rigidBody.motionType == vero::BodyMotionType::Dynamic;
                return out;
            }
        }
        uint32_t eid = projectSys.raycastEntity(ecs, origin, dir);
        if (eid != 0) {
            if (auto* e = ecs.findById(eid)) {
                float d = length(e->transform.worldPosition - origin);
                if (d <= maxDist + 1.5f) {
                    out.hit = true;
                    out.entityId = e->id;
                    out.point = e->transform.worldPosition;
                    out.distance = d;
                    out.mass = e->rigidBody.mass;
                    out.isDynamic = e->rigidBody.enabled && e->rigidBody.motionType == vero::BodyMotionType::Dynamic;
                }
            }
        }
        return out;
    };
    g_grabberMod->getBodyStateFn = [&](uint32_t entityId, Vec3& outPos, Vec3& outVel) -> bool {
        if (auto* e = ecs.findById(entityId)) {
            outPos = e->transform.worldPosition;
            outVel = e->rigidBody.linearVelocity;
            return e->active && e->rigidBody.enabled;
        }
        return false;
    };
    g_grabberMod->setBodyVelFn = [&](uint32_t entityId, Vec3 vel) {
        physicsWorld.setVelocity(entityId, vel);
    };
    g_grabberMod->applyImpulseFn = [&](uint32_t entityId, Vec3 imp) {
        physicsWorld.setVelocity(entityId, imp);
    };
    g_modules.registerModule(std::move(grMod));
    vero::ModuleContext modCtx{&ecs, &g_inputSys, 1.0f / 60.0f, 0.0};
    g_modules.initAll(modCtx);

    jsEngine.audio = &g_audioSys;
    jsEngine.input = &g_inputSys;
    jsEngine.debugDraw = &g_debugDraw;
    jsEngine.saveSystem = &g_saveSys;
    jsEngine.sequencer = &g_sequencer;
    jsEngine.fluidSim = g_fluidMod;
    jsEngine.weather = g_weatherMod;
    jsEngine.grabber = g_grabberMod;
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
        bool pass = (!projectLoadFailed && jsEngine.errorCount == 0);
        VERO_LOG_INFO("SMOKE", "Headless smoke-test %s (entities=%zu, jsErrors=%u, loadFailed=%d)",
                      pass ? "PASSED" : "FAILED", ecs.entities.size(), jsEngine.errorCount, int(projectLoadFailed));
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
    if (!renderer.init(vpInitW, vpInitH, shaderDir, hInst, g_viewportHwnd)) {
        MessageBoxA(hwnd, "Failed to initialize Vulkan compute renderer.\nEnsure up-to-date GPU drivers are installed.", "VERO Engine v0.6.2.6", MB_ICONERROR);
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
    jsEngine.playerSetPosFn = [&](const Vec3& pos) {
        player.feetPos = pos;
        player.velocity = Vec3(0.0f, 0.0f, 0.0f);
    };
    player.initFromCamera(scene.camera);

    AgentServer server;
    server.ecs = &ecs;
    server.projectSys = &projectSys;
    server.uiBridge = &uiBridge;
    server.start(&scene, renderer.gpuName, 7777);

    // Initialize Unified Portable Addon Manager (JS + Native C ABI v2 DLLs)
    renderer.onAddonComputePrePass = [&](const VeroRenderFrameInfo& info) {
        return addonRenderHooks.invokeComputePrePass(info);
    };
    renderer.onAddonVfxPass = [&](const VeroRenderFrameInfo& info) {
        return addonRenderHooks.invokeVfxPass(info);
    };
    renderer.onAddonPostPass = [&](const VeroRenderFrameInfo& info) {
        return addonRenderHooks.invokePostPass(info);
    };
    addonMgr.ctx.ecs = &ecs;
    addonMgr.ctx.physics = &physicsWorld;
    addonMgr.ctx.proj = &projectSys;
    addonMgr.ctx.scene = &scene;
    addonMgr.ctx.js = &jsEngine;
    addonMgr.ctx.renderHooks = &addonRenderHooks;
    addonMgr.ctx.keyQueryFn = jsEngine.keyQueryFn;
    addonMgr.ctx.vkContextQueryFn = [&](VeroVulkanContext* outVk) {
        return renderer.fillAddonVulkanContext(outVk);
    };
    addonMgr.ctx.agentCmdRegisterFn = [&](const std::string& actName, VeroAgentCmdFn fn, void* ud) {
        server.registerCustomCommand(actName, [fn, ud](const std::string& paramsJson) -> std::string {
            std::vector<char> buf(65536, 0);
            int32_t n = fn(ud, paramsJson.c_str(), buf.data(), int32_t(buf.size()));
            if (n <= 0) return "{\"ok\":true}";
            return std::string(buf.data(), size_t(std::min<int32_t>(n, int32_t(buf.size() - 1))));
        });
    };
    addonMgr.discoverAndLoad();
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
    std::cout << "  VERO ENGINE v0.6.2.6 — Hardware Path Tracing + Jolt + XPBD + QuickJS-ng + DLSS RR\n";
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

    vero::StudioRpcContext studioRpcCtx{};
    if (g_useWebStudio) {
        studioRpcCtx.ecs = &ecs;
        studioRpcCtx.proj = &projectSys;
        studioRpcCtx.scene = &scene;
        studioRpcCtx.renderer = &renderer;
        studioRpcCtx.player = &player;
        studioRpcCtx.undoStack = &g_undoStack;
        studioRpcCtx.selectedEntityId = &g_studioState.selectedEntityId;
        studioRpcCtx.playState = reinterpret_cast<int*>(&g_playState);
        studioRpcCtx.flySpeed = &g_editorFlySpeed;
        studioRpcCtx.smoothFps = &smoothFps;
        studioRpcCtx.smoothMs = &smoothMs;
        studioRpcCtx.onSetViewportRect = [](int x, int y, int w, int h) {
            g_studioVpRect = RECT{x, y, x + std::max(64, w), y + std::max(64, h)};
            syncViewportChildBounds();
        };
        studioRpcCtx.onPlay  = []() { g_requestPlay = true; g_requestPlayHere = false; };
        studioRpcCtx.onPlayHere = []() { g_requestPlay = true; g_requestPlayHere = true; };
        studioRpcCtx.onPause = []() { g_requestPause = true; };
        studioRpcCtx.onStep  = []() { g_requestStepFrame = true; };
        studioRpcCtx.onStop  = []() { g_requestStop = true; };
        studioRpcCtx.onSave  = []() { g_requestSaveScene = true; };
        studioRpcCtx.onUndo  = []() { g_requestUndo = true; };
        studioRpcCtx.onRedo  = []() { g_requestRedo = true; };
        studioRpcCtx.onOpenScene = [](const std::string& p) { g_pendingSceneLoad = p; };
        studioRpcCtx.onBeginMaterialDrag = [](const std::string& uri) {
            g_matDragActive = true;
            g_matDragUri = uri;
            g_matDragHoverId = 0;
            g_matDragHasSaved = false;
        };
        studioRpcCtx.onBeginPrefabDrag = [](const std::string& uri) {
            g_prefabDragActive = true;
            g_prefabDragUri = uri;
            g_prefabDragInVp = false;
            if (uri.rfind("system://", 0) == 0) {
                std::string sid = uri.substr(9);
                g_prefabDragLabel = sid;
                g_prefabDragExtents = vero::studioSystemPreviewExtents(sid);
            } else {
                g_prefabDragLabel = std::filesystem::path(uri).stem().string();
                g_prefabDragExtents = {1.2f, 1.2f, 1.2f};
                if (g_projPtr) {
                    std::string absP = g_projPtr->resolveProjectPath(uri);
                    aether::Json pj; std::string perr;
                    if (aether::parseJson(vero::studioReadTextFile(absP), pj, perr)) {
                        if (auto* nm = pj.get("name")) g_prefabDragLabel = nm->asStr(g_prefabDragLabel);
                        if (auto* ents = pj.get("entities"); ents && ents->type == aether::Json::Array && !ents->aval.empty()) {
                            Vec3 mn{ 1e6f,  1e6f,  1e6f}, mx{-1e6f, -1e6f, -1e6f};
                            bool anyBox = false;
                            for (const auto& ej : ents->aval) {
                                if (auto* comp = ej.get("components")) {
                                    if (auto* tr = comp->get("Transform")) {
                                        Vec3 p = vero::studioParseVec3(tr->get("position"), {0,0,0});
                                        Vec3 s = vero::studioParseVec3(tr->get("scale"), {0.5f,0.5f,0.5f});
                                        mn.x = std::min(mn.x, p.x - s.x); mn.y = std::min(mn.y, p.y - s.y); mn.z = std::min(mn.z, p.z - s.z);
                                        mx.x = std::max(mx.x, p.x + s.x); mx.y = std::max(mx.y, p.y + s.y); mx.z = std::max(mx.z, p.z + s.z);
                                        anyBox = true;
                                    }
                                }
                            }
                            if (anyBox) {
                                g_prefabDragExtents = {
                                    std::max(0.3f, mx.x - mn.x),
                                    std::max(0.3f, mx.y - mn.y),
                                    std::max(0.3f, mx.z - mn.z)
                                };
                            }
                        }
                    }
                }
            }
        };
        studioRpcCtx.onSetViewportVisible = [](bool vis) {
            g_studioVpVisible = vis;
            syncViewportChildBounds();
        };
        studioRpcCtx.onSetSnap = [](bool en, float ps, float as, bool loc) {
            g_snapEnabled = en;
            g_snapPos = ps;
            g_snapAngle = as;
            g_gizmoLocal = loc;
        };
        studioRpcCtx.snapEnabled = &g_snapEnabled;
        studioRpcCtx.snapPos = &g_snapPos;
        studioRpcCtx.snapAngle = &g_snapAngle;
        studioRpcCtx.gizmoLocal = &g_gizmoLocal;
        studioRpcCtx.onSetGizmoOp = [](int op) {
            if (op == 3) {
                g_gizmoStretchMode = true;
            } else {
                g_gizmoStretchMode = false;
                if (op == 1) g_gizmoOp = ImGuizmo::ROTATE;
                else if (op == 2) g_gizmoOp = ImGuizmo::SCALE;
                else g_gizmoOp = ImGuizmo::TRANSLATE;
            }
            pushGizmoModeEvent();
        };

        std::string engAssetsDir = (exeDir / "assets").string();
        if (!std::filesystem::exists(engAssetsDir)) engAssetsDir = "assets";
        g_studioWebView.init(hwnd, engAssetsDir, [&studioRpcCtx](const std::string& method, const aether::Json& params) {
            return vero::handleStudioRpc(studioRpcCtx, method, params);
        });
    }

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
            GetClientRect(g_viewportHwnd, &crect);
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
                g_vpFlyMode = false;
                setMouseCapture(g_viewportHwnd, false);
                hudState.menuOpen = false;
                g_menuOpen = false;
            }
            syncViewportChildBounds();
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

        // Editor Viewport LMB Raycast Picking + Keyboard Shortcuts (F focus, Del delete)
        if (g_vpPickPending && g_playState != PlayState::Playing && !g_imguiOpen) {
            g_vpPickPending = false;
            RECT vrc{};
            GetClientRect(g_viewportHwnd, &vrc);
            float vw = float(std::max(1L, vrc.right - vrc.left));
            float vh = float(std::max(1L, vrc.bottom - vrc.top));
            float ndcX = (2.0f * (float(g_vpPickX) + 0.5f) / vw) - 1.0f;
            float ndcY = 1.0f - (2.0f * (float(g_vpPickY) + 0.5f) / vh);
            Vec3 r, u, f;
            float fovRad = scene.camera.fovDeg * 3.14159265f / 180.0f;
            float tanHalf = std::tan(fovRad * 0.5f);
            float aspect = vw / vh;
            scene.camera.getBasis(r, u, f);
            Vec3 rayDir = normalize(f + r * (ndcX * aspect * tanHalf) + u * (ndcY * tanHalf));
            uint32_t hitId = projectSys.raycastEntity(ecs, scene.camera.position, rayDir);
            g_studioState.selectedEntityId = hitId;
            if (g_useWebStudio) {
                g_studioWebView.pushEvent("selection_changed", "{\"id\":" + std::to_string(hitId) + "}");
            }
        }
        if (g_requestFocusSelected) {
            g_requestFocusSelected = false;
            if (auto* ent = ecs.findById(g_studioState.selectedEntityId)) {
                Vec3 r, u, fwd;
                scene.camera.getBasis(r, u, fwd);
                float dist = std::max(3.5f, std::max({ent->transform.scale.x, ent->transform.scale.y, ent->transform.scale.z}) * 2.5f);
                player.feetPos = ent->transform.position - fwd * dist - Vec3{0.0f, 1.65f, 0.0f};
            }
        }
        if (g_requestDeleteSelected) {
            g_requestDeleteSelected = false;
            if (g_studioState.selectedEntityId != 0) {
                g_undoStack.pushUndo("Delete Entity", projectSys.serializeVSceneString(ecs));
                if (ecs.destroyById(g_studioState.selectedEntityId)) {
                    g_studioState.selectedEntityId = 0;
                    ecs.dirty = true;
                    ecs.dirtyFlags.setAll();
                    if (g_useWebStudio) g_studioWebView.pushEvent("scene_changed", "{}");
                }
            }
        }

        // Poll mouse delta when captured and no menu is open
        g_mouseDX = 0.0f;
        g_mouseDY = 0.0f;
        if (g_mouseCaptured && !hudState.menuOpen && !g_imguiOpen) {
            RECT crect;
            GetClientRect(g_viewportHwnd, &crect);
            POINT center{(crect.right - crect.left) / 2, (crect.bottom - crect.top) / 2};
            POINT cur;
            GetCursorPos(&cur);
            ScreenToClient(g_viewportHwnd, &cur);
            g_mouseDX = float(cur.x - center.x);
            g_mouseDY = float(cur.y - center.y);
            POINT scr = center;
            ClientToScreen(g_viewportHwnd, &scr);
            SetCursorPos(scr.x, scr.y);
            player.addMouseDelta(g_mouseDX, g_mouseDY);
        }

        // Live Drag-and-Drop Material Hover Preview & Drop Commit across WebView2 -> Native Viewport
        if (g_matDragActive && g_useWebStudio && g_playState != PlayState::Playing) {
            auto restorePreview = [&]() {
                if (g_matDragHasSaved && g_matDragHoverId != 0) {
                    if (auto* prev = ecs.findById(g_matDragHoverId)) {
                        prev->material = g_matDragSaved;
                        ecs.dirty = true;
                        ecs.dirtyFlags.materialDirty = true;
                    }
                }
                g_matDragHoverId = 0;
                g_matDragHasSaved = false;
            };
            bool lmbDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(g_viewportHwnd, &pt);
            RECT vrc{};
            GetClientRect(g_viewportHwnd, &vrc);
            bool inVp = (pt.x >= 0 && pt.y >= 0 && pt.x < vrc.right && pt.y < vrc.bottom);
            uint32_t hitId = 0;
            if (inVp) {
                SetCursor(LoadCursorA(nullptr, IDC_HAND));
                float vw = float(std::max(1L, vrc.right - vrc.left));
                float vh = float(std::max(1L, vrc.bottom - vrc.top));
                float ndcX = (2.0f * (float(pt.x) + 0.5f) / vw) - 1.0f;
                float ndcY = 1.0f - (2.0f * (float(pt.y) + 0.5f) / vh);
                Vec3 r, u, f;
                float tanHalf = std::tan(scene.camera.fovDeg * 0.5f * 3.14159265f / 180.0f);
                scene.camera.getBasis(r, u, f);
                Vec3 rayDir = normalize(f + r * (ndcX * (vw / vh) * tanHalf) + u * (ndcY * tanHalf));
                hitId = projectSys.raycastEntity(ecs, scene.camera.position, rayDir);
            }
            if (lmbDown) {
                if (hitId != g_matDragHoverId) {
                    restorePreview();
                    if (hitId != 0) {
                        if (auto* ent = ecs.findById(hitId)) {
                            g_matDragHoverId = hitId;
                            g_matDragSaved = ent->material;
                            g_matDragHasSaved = true;
                            if (!projectSys.applyVMatToMaterial(g_matDragUri, ent->material)) {
                                ent->material.enabled = true;
                                ent->material.materialPath = g_matDragUri;
                            }
                            ecs.dirty = true;
                            ecs.dirtyFlags.materialDirty = true;
                            ecs.dirtyFlags.tlasDirty = true;
                        }
                    }
                }
            } else {
                // Mouse released: commit if hovering an entity, otherwise restore
                if (g_matDragHoverId != 0 && g_matDragHasSaved) {
                    uint32_t targetId = g_matDragHoverId;
                    restorePreview();
                    g_undoStack.pushUndo("Drop Material", projectSys.serializeVSceneString(ecs));
                    if (auto* ent = ecs.findById(targetId)) {
                        if (!projectSys.applyVMatToMaterial(g_matDragUri, ent->material)) {
                            ent->material.enabled = true;
                            ent->material.materialPath = g_matDragUri;
                        }
                        ecs.dirty = true;
                        ecs.dirtyFlags.setAll();
                        g_studioState.selectedEntityId = targetId;
                        VERO_LOG_INFO("STUDIO", "Painted material %s -> %s", g_matDragUri.c_str(), ent->name.c_str());
                        g_studioWebView.pushEvent("selection_changed", "{\"id\":" + std::to_string(targetId) + "}");
                        g_studioWebView.pushEvent("scene_changed", "{}");
                    }
                } else {
                    restorePreview();
                }
                g_matDragActive = false;
                g_matDragUri.clear();
            }
        }

        // Cross-boundary Prefab & System Drag-and-Drop (Live 3D Ghost Preview + Safe Spawn)
        if (g_prefabDragActive && g_useWebStudio && g_viewportHwnd && g_playState != PlayState::Playing) {
            bool lmbDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(g_viewportHwnd, &pt);
            RECT vrc{};
            GetClientRect(g_viewportHwnd, &vrc);
            bool inVp = (pt.x >= 0 && pt.y >= 0 && pt.x < vrc.right && pt.y < vrc.bottom);
            g_prefabDragInVp = inVp;
            if (inVp) {
                SetCursor(LoadCursorA(nullptr, IDC_CROSS));
                float vw = float(std::max(1L, vrc.right - vrc.left));
                float vh = float(std::max(1L, vrc.bottom - vrc.top));
                float ndcX = (2.0f * (float(pt.x) + 0.5f) / vw) - 1.0f;
                float ndcY = 1.0f - (2.0f * (float(pt.y) + 0.5f) / vh);
                Vec3 r, u, f;
                float tanHalf = std::tan(scene.camera.fovDeg * 0.5f * 3.14159265f / 180.0f);
                scene.camera.getBasis(r, u, f);
                Vec3 rayDir = normalize(f + r * (ndcX * (vw / vh) * tanHalf) + u * (ndcY * tanHalf));
                Vec3 dropPos = scene.camera.position + rayDir * 6.0f;
                // Intersect ground plane y=0 when looking downward
                if (rayDir.y < -0.04f && scene.camera.position.y > 0.04f) {
                    float tGround = -scene.camera.position.y / rayDir.y;
                    if (tGround > 0.4f && tGround < 45.0f) dropPos = scene.camera.position + rayDir * tGround;
                }
                if (g_snapEnabled && g_snapPos > 0.01f) {
                    dropPos.x = std::round(dropPos.x / g_snapPos) * g_snapPos;
                    dropPos.y = std::round(dropPos.y / g_snapPos) * g_snapPos;
                    dropPos.z = std::round(dropPos.z / g_snapPos) * g_snapPos;
                }
                g_prefabDragPos = dropPos;
            }
            if (!lmbDown) {
                if (inVp && !g_prefabDragUri.empty()) {
                    Vec3 dropPos = g_prefabDragPos;
                    g_undoStack.pushUndo("Drop Asset", projectSys.serializeVSceneString(ecs));
                    uint32_t spawnedId = 0;
                    if (g_prefabDragUri.rfind("system://", 0) == 0) {
                        std::string sysId = g_prefabDragUri.substr(9);
                        if (auto* root = vero::studioSpawnSystem(sysId, ecs, projectSys, dropPos)) {
                            spawnedId = root->id;
                            VERO_LOG_INFO("STUDIO", "Dropped System %s at (%.1f, %.1f, %.1f)", sysId.c_str(), dropPos.x, dropPos.y, dropPos.z);
                        }
                    } else {
                        std::string stem = std::filesystem::path(g_prefabDragUri).stem().string();
                        if (auto* root = projectSys.instantiatePrefab(g_prefabDragUri, ecs, "", stem, nullptr)) {
                            spawnedId = root->id;
                            root->transform.position = dropPos;
                            ecs.updateHierarchyTransforms();
                            VERO_LOG_INFO("STUDIO", "Dropped Prefab %s at (%.1f, %.1f, %.1f)", g_prefabDragUri.c_str(), dropPos.x, dropPos.y, dropPos.z);
                        }
                    }
                    if (spawnedId != 0) {
                        ecs.dirty = true;
                        ecs.dirtyFlags.setAll();
                        g_studioState.selectedEntityId = spawnedId;
                        g_studioWebView.pushEvent("selection_changed", "{\"id\":" + std::to_string(spawnedId) + "}");
                        g_studioWebView.pushEvent("scene_changed", "{}");
                    }
                }
                g_prefabDragActive = false;
                g_prefabDragInVp = false;
                g_prefabDragUri.clear();
                g_prefabDragLabel.clear();
            }
        }

        // Camera & Movement: Editor RMB+WASD Free-Fly (exact camera basis!) vs Play Mode PlayerController
        if (g_useWebStudio && g_playState != PlayState::Playing && !g_imguiOpen) {
            {
                std::lock_guard<std::mutex> lk(scene.mtx);
                scene.camera.yaw = player.yaw;
                scene.camera.pitch = player.pitch;
            }
            if (g_vpFlyMode) {
                Vec3 rightV, camUp, fwd;
                scene.camera.getBasis(rightV, camUp, fwd);
                Vec3 worldUp{0.0f, 1.0f, 0.0f};
                Vec3 move{0.0f, 0.0f, 0.0f};
                if (g_keys['W']) move = move + fwd;
                if (g_keys['S']) move = move - fwd;
                if (g_keys['D']) move = move + rightV;
                if (g_keys['A']) move = move - rightV;
                if (g_keys['E'] || g_keys[VK_SPACE]) move = move + worldUp;
                if (g_keys['Q'] || g_keys[VK_CONTROL]) move = move - worldUp;
                float mlen = std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
                if (mlen > 1e-4f) {
                    float spd = g_editorFlySpeed * (g_keys[VK_SHIFT] ? 2.5f : 1.0f);
                    player.feetPos = player.feetPos + (move * (spd * dt / mlen));
                }
            }
            {
                std::lock_guard<std::mutex> lk(scene.mtx);
                scene.camera.position = player.feetPos + Vec3{0.0f, 1.65f, 0.0f};
                scene.camera.yaw = player.yaw;
                scene.camera.pitch = player.pitch;
            }
        } else if (!hudState.menuOpen && !g_imguiOpen) {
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

        // Build ImGui draw data: full fallback ImGui (F11) OR transparent 3D Selection + Gizmo overlay in Web Studio
        bool drawImGuiThisFrame = false;
        if (g_imguiOpen && renderer.imguiInitialized) {
            drawImGuiThisFrame = true;
            drawAetherImGui(renderer, scene, player, hwnd, smoothFps, smoothMs);
        } else if (g_useWebStudio && g_playState != PlayState::Playing && (g_studioState.selectedEntityId != 0 || g_prefabDragActive || g_matDragHoverId != 0) && renderer.imguiInitialized) {
            drawImGuiThisFrame = true;
            drawStudioGizmoOverlay(renderer, scene, player);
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
            g_vpFlyMode = false;
            bool wasStopped = (g_playState == PlayState::Stopped);
            if (wasStopped) {
                g_playSnapshotJson = projectSys.serializeVSceneString(ecs);
                // Locate primary PlayerStart only when entering Play from Stopped (and NOT Play Here)
                if (!g_requestPlayHere) {
                    const vero::Entity* spawnEnt = nullptr;
                    for (const auto& e : ecs.entities) {
                        if (e.active && e.playerStart.enabled) {
                            if (!spawnEnt || e.playerStart.isPrimary) spawnEnt = &e;
                        }
                    }
                    if (spawnEnt) {
                        player.feetPos = spawnEnt->transform.position;
                        player.yaw = spawnEnt->transform.rotationEulerDeg.y * 3.14159265f / 180.0f;
                    }
                }
                g_requestPlayHere = false;
            }
            player.noclip = (scene.gameMode == aether::GameMode::FreeCam);
            g_playState = PlayState::Playing;
            hudState.hudVisible = true;
            syncViewportChildBounds();
            SetFocus(g_viewportHwnd);
            setMouseCapture(g_viewportHwnd, true);
            if (g_useWebStudio) g_studioWebView.pushEvent("play_state", "{\"state\":\"Playing\"}");
            VERO_LOG_INFO("EDITOR", "%s Play Mode (%s)", wasStopped ? "Entered" : "Resumed", aether::gameModeToStr(scene.gameMode));
        }
        if (g_requestPause) {
            g_requestPause = false;
            if (g_playState == PlayState::Playing) {
                g_playState = PlayState::Paused;
                setMouseCapture(g_viewportHwnd, false);
                syncViewportChildBounds();
                if (g_useWebStudio) g_studioWebView.pushEvent("play_state", "{\"state\":\"Paused\"}");
            }
        }
        if (g_requestStop) {
            g_requestStop = false;
            if (g_grabberMod) g_grabberMod->release();
            g_playState = PlayState::Stopped;
            g_vpFlyMode = false;
            setMouseCapture(g_viewportHwnd, false);
            syncViewportChildBounds();
            if (!g_playSnapshotJson.empty()) {
                std::string rErr;
                projectSys.loadVSceneFromString(g_playSnapshotJson, ecs, scene, rErr);
                physicsWorld.resetAllBodies();
                physicsWorld.syncEntities(ecs);
            }
            if (g_useWebStudio) {
                g_studioWebView.pushEvent("play_state", "{\"state\":\"Stopped\"}");
                g_studioWebView.pushEvent("scene_changed", "{}");
            }
            VERO_LOG_INFO("EDITOR", "Stopped Play Mode — restored snapshot & reset physics");
        }
        if (g_requestUndo) {
            g_requestUndo = false;
            std::string restoreJson, lbl;
            if (g_undoStack.undo(projectSys.serializeVSceneString(ecs), restoreJson, &lbl)) {
                std::string uErr;
                projectSys.loadVSceneFromString(restoreJson, ecs, scene, uErr);
                physicsWorld.syncEntities(ecs);
                if (g_useWebStudio) g_studioWebView.pushEvent("scene_changed", "{}");
            }
        }
        if (g_requestRedo) {
            g_requestRedo = false;
            std::string restoreJson, lbl;
            if (g_undoStack.redo(projectSys.serializeVSceneString(ecs), restoreJson, &lbl)) {
                std::string uErr;
                projectSys.loadVSceneFromString(restoreJson, ecs, scene, uErr);
                physicsWorld.syncEntities(ecs);
                if (g_useWebStudio) g_studioWebView.pushEvent("scene_changed", "{}");
            }
        }
        if (!g_pendingSceneLoad.empty()) {
            std::string nextP = g_pendingSceneLoad;
            g_pendingSceneLoad.clear();
            std::string lErr;
            if (projectSys.loadVScene(nextP, ecs, scene, lErr)) {
                physicsWorld.syncEntities(ecs);
                player.initFromCamera(scene.camera);
                if (g_useWebStudio) g_studioWebView.pushEvent("scene_changed", "{}");
            }
        }

        // BUG-001: Fixed Timestep (1/60s, max 4 substeps) in main loop — independent of AgentServer stepCount
        static float s_fixedAccum = 0.0f;
        constexpr float FIXED_DT = 1.0f / 60.0f;
        if (g_playState == PlayState::Playing) {
            // Instant Physics Grabber in Play Mode: E = Grab/Drop, LMB = Throw
            if (g_grabberMod && !hudState.menuOpen && !g_imguiOpen) {
                static bool s_prevE = false, s_prevLmb = false;
                bool curE = (GetAsyncKeyState('E') & 0x8000) != 0;
                bool curLmb = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                Vec3 rV, uV, fwd;
                scene.camera.getBasis(rV, uV, fwd);
                if (curE && !s_prevE) {
                    if (g_grabberMod->isHolding()) g_grabberMod->release();
                    else g_grabberMod->tryGrab(scene.camera.position, fwd);
                }
                if (curLmb && !s_prevLmb && g_grabberMod->isHolding()) {
                    g_grabberMod->throwObject(fwd);
                }
                s_prevE = curE;
                s_prevLmb = curLmb;
            }
            s_fixedAccum = std::min(s_fixedAccum + dt, FIXED_DT * 4.0f);
            int substeps = 0;
            while (s_fixedAccum >= FIXED_DT && substeps < 4) {
                if (g_grabberMod && g_grabberMod->isHolding()) {
                    Vec3 rV, uV, fwd;
                    scene.camera.getBasis(rV, uV, fwd);
                    g_grabberMod->updateHold(scene.camera.position, fwd, FIXED_DT);
                }
                physicsWorld.step(FIXED_DT, ecs);
                if (auto* jolt = dynamic_cast<vero::JoltPhysicsBackend*>(physicsWorld.backend.get())) {
                    for (const auto& ev : jolt->pollTriggerEvents()) {
                        if (ev.entered) jsEngine.notifyTriggerEnter(ev.triggerEntityId, ev.otherEntityId);
                        else            jsEngine.notifyTriggerExit(ev.triggerEntityId, ev.otherEntityId);
                    }
                }
                jsEngine.step(FIXED_DT, [&](const std::string& rel) { return projectSys.resolveProjectPath(rel); });
                cppHost.step(FIXED_DT);
                addonMgr.step(FIXED_DT, double(elapsed), renderer.frameIndex);
                vero::ModuleContext mctx{&ecs, &g_inputSys, FIXED_DT, double(elapsed)};
                g_modules.tickAll(mctx);
                s_fixedAccum -= FIXED_DT;
                ++substeps;
            }
            if (substeps > 0 && !ecs.entities.empty()) {
                projectSys.syncEcsToRenderScene(ecs, scene);
            }
        } else if (g_requestStepFrame) {
            g_requestStepFrame = false;
            if (g_playState == PlayState::Stopped) {
                g_playSnapshotJson = projectSys.serializeVSceneString(ecs);
                g_playState = PlayState::Paused;
            }
            physicsWorld.step(FIXED_DT, ecs);
            if (auto* jolt = dynamic_cast<vero::JoltPhysicsBackend*>(physicsWorld.backend.get())) {
                for (const auto& ev : jolt->pollTriggerEvents()) {
                    if (ev.entered) jsEngine.notifyTriggerEnter(ev.triggerEntityId, ev.otherEntityId);
                    else            jsEngine.notifyTriggerExit(ev.triggerEntityId, ev.otherEntityId);
                }
            }
            jsEngine.step(FIXED_DT, [&](const std::string& rel) { return projectSys.resolveProjectPath(rel); });
            cppHost.step(FIXED_DT);
            addonMgr.step(FIXED_DT, double(elapsed), renderer.frameIndex);
            vero::ModuleContext mctx{&ecs, &g_inputSys, FIXED_DT, double(elapsed)};
            g_modules.tickAll(mctx);
            if (!ecs.entities.empty()) projectSys.syncEcsToRenderScene(ecs, scene);
        } else if (!ecs.entities.empty()) {
            // Keep viewport synced with editor edits (gizmo, inspector, blockout, prefab) while Stopped/Paused
            projectSys.syncEcsToRenderScene(ecs, scene);
        }

        // Blend EnvironmentVolume overrides for current camera position
        if (!ecs.entities.empty()) {
            projectSys.updateEnvironmentVolumes(ecs, scene.camera.position, scene, dt);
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
                addonMgr.step(sdt, double(elapsed + i * sdt), renderer.frameIndex);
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
            bool pass = (!projectLoadFailed && jsEngine.errorCount == 0);
            VERO_LOG_INFO("SMOKE", "GPU smoke-test %s (5 ticks, jsErrors=%u, loadFailed=%d)",
                          pass ? "PASSED" : "FAILED", jsEngine.errorCount, int(projectLoadFailed));
            g_exitCode = pass ? 0 : 1;
            g_running = false;
            PostQuitMessage(g_exitCode);
        }
        if (cliBenchmark || g_requestBenchmark) {
            // Record raw per-frame frametime in ms (not EMA-smoothed smoothMs)
            s_benchMs.push_back(dt * 1000.0f);
            if (s_benchMs.size() >= 120) {
                auto sorted = s_benchMs;
                std::sort(sorted.begin(), sorted.end());
                float avgMs = 0.0f; for (float v : sorted) avgMs += v; avgMs /= float(sorted.size());
                float p99Ms = sorted[std::min(sorted.size() - 1, size_t(sorted.size() * 0.99f))];
                std::ofstream bf("benchmark_result.json");
                bf << "{\n  \"engine\": \"VERO Engine v0.6.2.6\",\n  \"frames\": " << sorted.size()
                   << ",\n  \"avgMs\": " << avgMs << ",\n  \"avgFps\": " << (avgMs > 0.0f ? 1000.0f / avgMs : 0.0f)
                   << ",\n  \"onePercentLowFps\": " << (p99Ms > 0.0f ? 1000.0f / p99Ms : 0.0f) << "\n}\n";
                VERO_LOG_INFO("BENCH", "Exported benchmark_result.json (avg %.1f FPS, 1%% low %.1f FPS)",
                              avgMs > 0.0f ? 1000.0f / avgMs : 0.0f, p99Ms > 0.0f ? 1000.0f / p99Ms : 0.0f);
                s_benchMs.clear();
                g_requestBenchmark = false;
                if (cliBenchmark) { g_exitCode = 0; g_running = false; PostQuitMessage(0); }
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
            bool prevHudVis = hudState.hudVisible;
            if (g_useWebStudio && g_playState != PlayState::Playing) hudState.hudVisible = false;
            hud.render(hudState);
            hudState.hudVisible = prevHudVis;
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
            title << "VERO Engine v0.6.2.6 [Pure PT | " << (renderer.hwRtSupported ? "HARDWARE RT" : "SW-BVH") << "] | "
                  << std::fixed << std::setprecision(1) << smoothFps << " FPS (" << smoothMs << "ms) | "
                  << recLbl << " (" << renderer.ptSpp << "spp/" << renderer.ptBounces << "b, "
                  << renderer.renderW << "x" << renderer.renderH << "->" << renderer.displayW << "x" << renderer.displayH << ")"
                  << " | [F11] ImGui | [Alt+Enter] Fullscreen";
            SetWindowTextA(hwnd, title.str().c_str());
        }
    }

    if (g_useWebStudio) g_studioWebView.shutdown();
    server.stop();
    addonMgr.shutdown();
    cppHost.shutdown();
    jsEngine.shutdown();
    physicsWorld.shutdown();
    renderer.shutdown();
    CoUninitialize();
    return g_exitCode;
}
