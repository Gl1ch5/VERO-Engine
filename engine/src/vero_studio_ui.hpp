#pragma once
// VERO Engine v0.6.1 — VERO Studio Full Docking Editor (Obsidian Mono v2.3 Design System)
// Opens by default when launching a project without --play (0.0 ms overhead in --play mode).

#ifndef IMGUI_DEFINE_MATH_OPERATORS
  #define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "../third_party/imgui/imgui.h"
#include "../third_party/imgui/imgui_internal.h"
#include "ecs.hpp"
#include "scene.hpp"
#include "project_system.hpp"
#include "undo_redo.hpp"
#include "sequencer.hpp"
#include "export_build.hpp"
#include "gpu_profiler.hpp"
#include "logger.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace vero {

// Canonical Obsidian Mono v2.3 Color Tokens (Strict 0% saturation, opaque surfaces)
namespace mono {
    inline ImVec4 bgCanvas()      { return ImVec4(0.035f, 0.035f, 0.035f, 1.00f); } // #090909
    inline ImVec4 surfaceWell()   { return ImVec4(0.051f, 0.051f, 0.051f, 1.00f); } // #0D0D0D
    inline ImVec4 surface1()      { return ImVec4(0.071f, 0.071f, 0.071f, 1.00f); } // #121212
    inline ImVec4 surface2()      { return ImVec4(0.106f, 0.106f, 0.106f, 1.00f); } // #1B1B1B
    inline ImVec4 surface3()      { return ImVec4(0.145f, 0.145f, 0.145f, 1.00f); } // #252525
    inline ImVec4 surfaceGlass()  { return ImVec4(0.063f, 0.063f, 0.063f, 0.92f); } // HUD overlay pill
    inline ImVec4 text1()         { return ImVec4(0.949f, 0.949f, 0.949f, 1.00f); } // #F2F2F2
    inline ImVec4 text2()         { return ImVec4(0.627f, 0.627f, 0.627f, 1.00f); } // #A0A0A0
    inline ImVec4 text3()         { return ImVec4(0.420f, 0.420f, 0.420f, 1.00f); } // #6B6B6B
    inline ImVec4 accent()        { return ImVec4(0.949f, 0.949f, 0.949f, 1.00f); } // #F2F2F2
    inline ImVec4 accentInk()     { return ImVec4(0.035f, 0.035f, 0.035f, 1.00f); } // #090909
    inline ImVec4 accentTint()    { return ImVec4(0.831f, 0.831f, 0.831f, 1.00f); } // #D4D4D4
    inline ImVec4 borderSubtle()  { return ImVec4(1.000f, 1.000f, 1.000f, 0.090f); }
    inline ImVec4 borderVisible() { return ImVec4(1.000f, 1.000f, 1.000f, 0.160f); }
    inline ImVec4 edgeHighlight() { return ImVec4(1.000f, 1.000f, 1.000f, 0.120f); }
    inline ImU32  u32(ImVec4 c)   { return ImGui::ColorConvertFloat4ToU32(c); }
}

enum class StudioIcon {
    Play, Pause, Stop, Step, Save, Export, Cube, Folder, File, Sliders, Profiler, Grid, Search, Eye, Trash, Plus, Keyframe
};

// Custom vector icons (24x24 optical grid, 1.8px rounded stroke, 0.16 duotone fill — zero emojis)
inline void drawStudioIcon(ImDrawList* dl, ImVec2 center, float size, StudioIcon icon, ImU32 col) {
    float r = size * 0.42f;
    ImU32 fillCol = (col & 0x00FFFFFFu) | (0x29u << 24);
    float th = std::max(1.4f, size * 0.09f);
    switch (icon) {
        case StudioIcon::Play: {
            ImVec2 a(center.x - r * 0.65f, center.y - r * 0.85f);
            ImVec2 b(center.x + r * 0.85f, center.y);
            ImVec2 c(center.x - r * 0.65f, center.y + r * 0.85f);
            dl->AddTriangleFilled(a, b, c, fillCol);
            dl->AddTriangle(a, b, c, col, th);
            break;
        }
        case StudioIcon::Pause: {
            dl->AddRectFilled(ImVec2(center.x - r * 0.7f, center.y - r * 0.8f), ImVec2(center.x - r * 0.2f, center.y + r * 0.8f), col, 1.5f);
            dl->AddRectFilled(ImVec2(center.x + r * 0.2f, center.y - r * 0.8f), ImVec2(center.x + r * 0.7f, center.y + r * 0.8f), col, 1.5f);
            break;
        }
        case StudioIcon::Stop: {
            dl->AddRectFilled(ImVec2(center.x - r * 0.75f, center.y - r * 0.75f), ImVec2(center.x + r * 0.75f, center.y + r * 0.75f), fillCol, 2.0f);
            dl->AddRect(ImVec2(center.x - r * 0.75f, center.y - r * 0.75f), ImVec2(center.x + r * 0.75f, center.y + r * 0.75f), col, 2.0f, 0, th);
            break;
        }
        case StudioIcon::Cube: {
            ImVec2 top(center.x, center.y - r * 0.9f);
            ImVec2 left(center.x - r * 0.82f, center.y - r * 0.4f);
            ImVec2 right(center.x + r * 0.82f, center.y - r * 0.4f);
            ImVec2 mid(center.x, center.y + r * 0.08f);
            ImVec2 bLeft(center.x - r * 0.82f, center.y + r * 0.55f);
            ImVec2 bRight(center.x + r * 0.82f, center.y + r * 0.55f);
            ImVec2 bot(center.x, center.y + r * 0.95f);
            ImVec2 poly[4] = {top, right, mid, left};
            dl->AddConvexPolyFilled(poly, 4, fillCol);
            dl->AddLine(top, right, col, th); dl->AddLine(right, mid, col, th);
            dl->AddLine(mid, left, col, th);  dl->AddLine(left, top, col, th);
            dl->AddLine(left, bLeft, col, th); dl->AddLine(bLeft, bot, col, th);
            dl->AddLine(bot, bRight, col, th); dl->AddLine(bRight, right, col, th);
            dl->AddLine(mid, bot, col, th);
            break;
        }
        case StudioIcon::Folder: {
            ImVec2 p0(center.x - r * 0.9f, center.y - r * 0.55f);
            ImVec2 p1(center.x + r * 0.9f, center.y + r * 0.75f);
            dl->AddRectFilled(p0, p1, fillCol, 2.0f);
            dl->AddRect(p0, p1, col, 2.0f, 0, th);
            dl->AddLine(ImVec2(p0.x, p0.y), ImVec2(p0.x + r * 0.65f, p0.y - r * 0.25f), col, th);
            break;
        }
        case StudioIcon::Keyframe: {
            ImVec2 pts[4] = {
                ImVec2(center.x, center.y - r * 0.8f), ImVec2(center.x + r * 0.8f, center.y),
                ImVec2(center.x, center.y + r * 0.8f), ImVec2(center.x - r * 0.8f, center.y)
            };
            dl->AddConvexPolyFilled(pts, 4, fillCol);
            dl->AddPolyline(pts, 4, col, ImDrawFlags_Closed, th);
            break;
        }
        default: {
            dl->AddCircleFilled(center, r * 0.75f, fillCol, 16);
            dl->AddCircle(center, r * 0.75f, col, 16, th);
            break;
        }
    }
}

inline void applyObsidianMonoTheme() {
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowPadding     = ImVec2(12.0f, 10.0f);
    st.FramePadding      = ImVec2(10.0f, 5.0f);
    st.CellPadding       = ImVec2(8.0f, 4.0f);
    st.ItemSpacing       = ImVec2(8.0f, 6.0f);
    st.ItemInnerSpacing  = ImVec2(6.0f, 4.0f);
    st.ScrollbarSize     = 6.0f;
    st.GrabMinSize       = 8.0f;

    st.WindowBorderSize  = 1.0f;
    st.ChildBorderSize   = 1.0f;
    st.PopupBorderSize   = 1.0f;
    st.FrameBorderSize   = 1.0f;
    st.TabBorderSize     = 0.0f;

    st.WindowRounding    = 6.0f;
    st.ChildRounding     = 6.0f;
    st.FrameRounding     = 6.0f;
    st.PopupRounding     = 8.0f;
    st.ScrollbarRounding = 4.0f;
    st.GrabRounding      = 4.0f;
    st.TabRounding       = 6.0f;

    auto* c = st.Colors;
    c[ImGuiCol_Text]                 = mono::text1();
    c[ImGuiCol_TextDisabled]         = mono::text3();
    c[ImGuiCol_WindowBg]             = mono::surface1(); // Alpha strictly 1.0 (opaque!)
    c[ImGuiCol_ChildBg]              = mono::surfaceWell();
    c[ImGuiCol_PopupBg]              = mono::surface2();
    c[ImGuiCol_Border]               = mono::borderSubtle();
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = mono::surfaceWell();
    c[ImGuiCol_FrameBgHovered]       = mono::surface2();
    c[ImGuiCol_FrameBgActive]        = mono::surface3();
    c[ImGuiCol_TitleBg]              = mono::bgCanvas();
    c[ImGuiCol_TitleBgActive]        = mono::surface1();
    c[ImGuiCol_TitleBgCollapsed]     = mono::bgCanvas();
    c[ImGuiCol_MenuBarBg]            = mono::bgCanvas();
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab]        = mono::surface3();
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.24f, 0.24f, 0.24f, 1.0f);
    c[ImGuiCol_ScrollbarGrabActive]  = mono::text3();
    c[ImGuiCol_CheckMark]            = mono::accent();
    c[ImGuiCol_SliderGrab]           = mono::accentTint();
    c[ImGuiCol_SliderGrabActive]     = mono::accent();
    c[ImGuiCol_Button]               = mono::surface2();
    c[ImGuiCol_ButtonHovered]        = mono::surface3();
    c[ImGuiCol_ButtonActive]         = ImVec4(0.22f, 0.22f, 0.22f, 1.0f);
    c[ImGuiCol_Header]               = mono::surface2();
    c[ImGuiCol_HeaderHovered]        = mono::surface3();
    c[ImGuiCol_HeaderActive]         = ImVec4(0.22f, 0.22f, 0.22f, 1.0f);
    c[ImGuiCol_Separator]            = mono::borderSubtle();
    c[ImGuiCol_SeparatorHovered]     = mono::edgeHighlight();
    c[ImGuiCol_SeparatorActive]      = mono::accentTint();
    c[ImGuiCol_ResizeGrip]           = ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_ResizeGripHovered]    = ImVec4(1, 1, 1, 0.22f);
    c[ImGuiCol_ResizeGripActive]     = mono::accent();
    c[ImGuiCol_Tab]                  = mono::bgCanvas();
    c[ImGuiCol_TabHovered]           = mono::surface2();
    c[ImGuiCol_TabSelected]          = mono::surface1();
    c[ImGuiCol_TabDimmed]            = mono::bgCanvas();
    c[ImGuiCol_TabDimmedSelected]    = mono::surface1();
    c[ImGuiCol_DockingPreview]       = ImVec4(1, 1, 1, 0.14f);
    c[ImGuiCol_DockingEmptyBg]       = mono::bgCanvas();
    c[ImGuiCol_TableHeaderBg]        = mono::surface2();
    c[ImGuiCol_TableBorderStrong]    = mono::borderSubtle();
    c[ImGuiCol_TableBorderLight]     = mono::borderSubtle();
    c[ImGuiCol_TableRowBg]           = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt]        = ImVec4(1, 1, 1, 0.02f);
    c[ImGuiCol_PlotLines]            = mono::accent();
    c[ImGuiCol_PlotHistogram]        = mono::accentTint();
    c[ImGuiCol_NavHighlight]         = mono::accentTint();
}

enum class StudioPlayState { Editing = 0, Playing = 1, Paused = 2 };

struct StudioContentEntry {
    std::string name;
    std::string path;
    std::string type; // "folder", "vmat", "vscene", "venv", "vprefab", "hdr", "glb", "js", "vseq"
};

struct StudioState {
    bool initializedLayout = false;
    StudioPlayState playState = StudioPlayState::Editing;
    uint32_t selectedEntityId = 0;
    int gizmoOp = 0;       // 0=Translate(W), 1=Rotate(E), 2=Scale(R)
    int gizmoMode = 0;     // 0=World, 1=Local
    float snapStep = 0.5f; // 0.25 / 0.5 / 1.0
    bool showColliders = false;
    bool showGrid = true;
    bool showEnvPanel = true;       // Docked tab alongside Inspector
    bool showProfiler = true;       // Docked tab alongside Console / Sequencer
    bool showExportModal = false;
    int renderViewMode = 0;         // 0=Final, 1=Albedo, 2=Normals, 3=Roughness, 4=Depth
    bool focusProfilerTab = false;
    bool focusEnvTab = false;

    // Viewport bounds & debounced resize (~150ms)
    ImVec2 vpMin{0, 0};
    ImVec2 vpMax{1280, 720};
    bool viewportHovered = false;
    bool viewportFocused = false;
    int viewportW = 1280;
    int viewportH = 720;
    int pendingViewportW = 1280;
    int pendingViewportH = 720;
    double lastResizeEventTime = 0.0;
    bool resizePending = false;
    ImTextureID viewportTexture = (ImTextureID)0;

    // Real Telemetry (zero hardcoded demo numbers — populated strictly from vkCmdWriteTimestamp + dt)
    GpuPassTimings gpuTimings{};
    float physicsMs = 0.0f;

    // Search & Content Browser
    char hierarchySearch[128] = "";
    char assetSearch[128] = "";
    char addCompSearch[128] = "";
    int assetFilter = 0; // 0=All, 1=Materials, 2=Prefabs, 3=Scenes, 4=Scripts, 5=HDRI
    float thumbnailSize = 84.0f;
    std::string activeAssetDir = "engine://dev_materials";
    std::string selectedAssetPath;
    bool renamingEntity = false;
    char renameBuf[128] = "";
    std::vector<StudioContentEntry> cachedAssets;

    // Console
    bool filterInfo = true;
    bool filterWarn = true;
    bool filterErr = true;

    // Callbacks
    std::function<void()> onSaveScene;
    std::function<void()> onUndo;
    std::function<void()> onRedo;
    std::function<void(const std::string&)> onPushUndoSnapshot;
    std::function<void()> onPlay;
    std::function<void()> onPause;
    std::function<void()> onStepFrame;
    std::function<void()> onStop;
    std::function<void(int, int)> onViewportResized;
    std::function<void(float, float)> onViewportPick;
    std::function<void(const std::string&)> onExportBuild;
    std::function<void(const std::string&, const Vec3&)> onSpawnPrimitive;
    std::function<void(uint32_t)> onBakeCsgToStaticMesh;
    std::function<void(const std::string&)> onSaveWorldEnvToVenv;
    std::function<void(const std::string&)> onSpawnPrefab;
    std::function<void(ImVec2, ImVec2)> onViewportOverlayDraw; // ImGuizmo / 3D debug lines over live viewport
};

class VeroStudioUI {
public:
    static void buildDefaultDockLayout(ImGuiID dockspaceId) {
        ImGui::DockBuilderRemoveNode(dockspaceId);
        ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetMainViewport()->WorkSize);

        ImGuiID dockMain   = dockspaceId;
        ImGuiID dockTop    = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Up,    0.048f, nullptr, &dockMain);
        ImGuiID dockBottom = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Down,  0.26f,  nullptr, &dockMain);
        ImGuiID dockLeft   = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Left,  0.19f,  nullptr, &dockMain);
        ImGuiID dockRight  = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.24f,  nullptr, &dockMain);

        // Hide extra "▼ Toolbar" tab bar so the top bar is compact and clean
        if (ImGuiDockNode* topNode = ImGui::DockBuilderGetNode(dockTop)) {
            topNode->LocalFlags |= ImGuiDockNodeFlags_NoTabBar | ImGuiDockNodeFlags_NoResizeY;
        }

        ImGui::DockBuilderDockWindow("Toolbar", dockTop);
        ImGui::DockBuilderDockWindow("Hierarchy", dockLeft);
        ImGui::DockBuilderDockWindow("Viewport", dockMain);
        ImGui::DockBuilderDockWindow("Inspector", dockRight);
        ImGui::DockBuilderDockWindow("Environment", dockRight);       // Docked right tab — zero overlap!
        ImGui::DockBuilderDockWindow("Content Browser", dockBottom);
        ImGui::DockBuilderDockWindow("Console", dockBottom);
        ImGui::DockBuilderDockWindow("Sequencer", dockBottom);
        ImGui::DockBuilderDockWindow("GPU Profiler", dockBottom);     // Docked bottom tab — zero overlap!
        ImGui::DockBuilderFinish(dockspaceId);
    }

    static void renderFrame(StudioState& st,
                            ECSWorld& ecs,
                            aether::Scene& scene,
                            ProjectSystem& proj,
                            UndoRedoStack& undo,
                            CameraSequencer& seq,
                            double nowSec) {
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::SetNextWindowViewport(vp->ID);
        ImGuiWindowFlags hostFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("##VeroStudioDockHost", nullptr, hostFlags);
        ImGui::PopStyleVar(2);

        ImGuiID dockspaceId = ImGui::GetID("VeroStudioDockSpace");
        ImGui::DockSpace(dockspaceId, ImVec2(0, 0), ImGuiDockNodeFlags_PassthruCentralNode);
        if (!st.initializedLayout) {
            st.initializedLayout = true;
            buildDefaultDockLayout(dockspaceId);
        }
        ImGui::End();

        renderToolbar(st, scene, undo);
        renderHierarchy(st, ecs, undo);
        renderViewport(st, ecs, scene, nowSec);
        renderInspector(st, ecs, scene, proj, undo);
        if (st.showEnvPanel) renderEnvWindow(st, ecs, scene, proj);
        renderContentBrowser(st, proj);
        renderConsole(st);
        renderSequencer(st, seq, scene);
        if (st.showProfiler) renderProfilerWindow(st);
        if (st.showExportModal) renderExportModal(st, proj);
    }

private:
    static void renderToolbar(StudioState& st, aether::Scene& scene, UndoRedoStack& undo) {
        (void)undo;
        ImGuiWindowFlags tf = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                              ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 7));
        ImGui::Begin("Toolbar", nullptr, tf);

        ImGui::TextColored(mono::text1(), "VERO Studio 0.6.1");
        ImGui::SameLine(0, 14);

        if (ImGui::Button("Save")) { if (st.onSaveScene) st.onSaveScene(); }
        ImGui::SameLine();
        if (ImGui::Button("Undo") && st.onUndo) { st.onUndo(); }
        ImGui::SameLine();
        if (ImGui::Button("Redo") && st.onRedo) { st.onRedo(); }
        ImGui::SameLine(0, 18);

        // GameMode selector right next to Play (Block 3)
        static const char* kGameModes[] = {"FirstPerson", "Vehicle", "FreeCam", "Custom"};
        int gmIdx = int(scene.gameMode);
        ImGui::SetNextItemWidth(116.0f);
        if (ImGui::Combo("##gamemode", &gmIdx, kGameModes, 4)) {
            scene.gameMode = static_cast<aether::GameMode>(gmIdx);
        }
        ImGui::SameLine();

        // Primary CTA (White inversion reserved strictly for Play per Obsidian Mono)
        bool isPlaying = (st.playState == StudioPlayState::Playing);
        if (!isPlaying) {
            ImGui::PushStyleColor(ImGuiCol_Button, mono::accent());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mono::accentTint());
            ImGui::PushStyleColor(ImGuiCol_Text, mono::accentInk());
            if (ImGui::Button("Play", ImVec2(64, 0))) {
                st.playState = StudioPlayState::Playing;
                if (st.onPlay) st.onPlay();
            }
            ImGui::PopStyleColor(3);
        } else {
            if (ImGui::Button("Pause", ImVec2(64, 0))) {
                st.playState = StudioPlayState::Paused;
                if (st.onPause) st.onPause();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Step")) { if (st.onStepFrame) st.onStepFrame(); }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            st.playState = StudioPlayState::Editing;
            if (st.onStop) st.onStop();
        }

        ImGui::SameLine(0, 18);
        if (ImGui::Button("Environment")) { st.showEnvPanel = true; st.focusEnvTab = true; }
        ImGui::SameLine();
        if (ImGui::Button("GPU Profiler")) { st.showProfiler = true; st.focusProfilerTab = true; }
        ImGui::SameLine();
        if (ImGui::Button("Export Build")) st.showExportModal = true;

        ImGui::End();
        ImGui::PopStyleVar();
    }

    static void renderHierarchy(StudioState& st, ECSWorld& ecs, UndoRedoStack& undo) {
        (void)undo;
        ImGui::Begin("Hierarchy");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##hier_search", "Filter entities...", st.hierarchySearch, sizeof(st.hierarchySearch));
        ImGui::Spacing();

        std::string query = st.hierarchySearch;
        std::transform(query.begin(), query.end(), query.begin(), ::tolower);

        for (auto& e : ecs.entities) {
            if (!e.active) continue;
            std::string low = e.name;
            std::transform(low.begin(), low.end(), low.begin(), ::tolower);
            if (!query.empty() && low.find(query) == std::string::npos) continue;

            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_Leaf;
            if (e.id == st.selectedEntityId) flags |= ImGuiTreeNodeFlags_Selected;

            std::string prefix;
            if (!e.visible) prefix += "[hidden] ";
            if (e.worldEnv.enabled) prefix += "[Env] ";
            else if (e.playerStart.enabled) prefix += "[Spawn] ";
            else if (e.csg.enabled) prefix += (e.csg.operation == "Subtraction" ? "[CSG-] " : "[CSG] ");
            if (!e.parentUid.empty()) prefix = "  " + prefix;

            std::string label = prefix + e.name + "##ent_" + std::to_string(e.id);
            bool open = ImGui::TreeNodeEx(label.c_str(), flags);
            if (ImGui::IsItemClicked()) {
                st.selectedEntityId = e.id;
                st.selectedAssetPath.clear();
            }

            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("VERO_ENTITY_ID", &e.id, sizeof(uint32_t));
                ImGui::Text("%s", e.name.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VERO_ENTITY_ID")) {
                    uint32_t childId = *(const uint32_t*)payload->Data;
                    if (childId != e.id) {
                        if (auto* child = ecs.findById(childId)) {
                            if (st.onPushUndoSnapshot) st.onPushUndoSnapshot("Reparent " + child->name);
                            child->parentUid = e.uid;
                            ecs.dirty = true;
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }
            if (open) ImGui::TreePop();
        }

        if (ImGui::BeginPopupContextWindow("##hier_ctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
            auto spawn = [&](const char* typeName) {
                if (st.onSpawnPrimitive) st.onSpawnPrimitive(typeName, {0.0f, 1.0f, 0.0f});
                else {
                    auto& ne = ecs.createEntity(typeName);
                    ne.transform.position = {0.0f, 1.0f, 0.0f};
                    st.selectedEntityId = ne.id;
                }
            };
            if (ImGui::MenuItem("Create Empty"))      spawn("Empty");
            if (ImGui::MenuItem("WorldEnvironment"))  spawn("WorldEnvironment");
            if (ImGui::MenuItem("EnvironmentVolume")) spawn("EnvironmentVolume");
            if (ImGui::MenuItem("PlayerStart"))       spawn("PlayerStart");
            ImGui::Separator();
            if (ImGui::BeginMenu("Blockout")) {
                const char* shapes[] = {"Cube", "Plane", "Sphere", "Cylinder", "Cone", "Torus", "Ramp", "Stairs", "Arch", "Pipe", "Corner"};
                for (const char* sh : shapes) {
                    if (ImGui::MenuItem(sh)) spawn(sh);
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("CSG")) {
                const char* csgs[] = {"CSGCombiner", "CSGBox", "CSGCylinder", "CSGSphere", "CSGTorus", "CSGPolygon"};
                for (const char* cs : csgs) {
                    if (ImGui::MenuItem(cs)) spawn(cs);
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Light"))       spawn("Light");
            if (ImGui::MenuItem("Camera"))      spawn("Camera");
            if (ImGui::MenuItem("FluidVolume")) spawn("FluidVolume");
            if (ImGui::MenuItem("AudioSource")) spawn("AudioSource");
            if (ImGui::MenuItem("RopeXPBD"))    spawn("RopeXPBD");
            if (ImGui::MenuItem("ClothXPBD"))   spawn("ClothXPBD");
            ImGui::EndPopup();
        }

        ImGui::End();
    }

    static void renderViewport(StudioState& st, ECSWorld& ecs, aether::Scene& scene, double nowSec) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Viewport");

        ImVec2 avail = ImGui::GetContentRegionAvail();
        int curW = std::max(64, int(avail.x));
        int curH = std::max(64, int(avail.y));
        if (curW != st.pendingViewportW || curH != st.pendingViewportH) {
            st.pendingViewportW = curW;
            st.pendingViewportH = curH;
            st.lastResizeEventTime = nowSec;
            st.resizePending = true;
        }
        if (st.resizePending && !ImGui::IsMouseDown(0) && (nowSec - st.lastResizeEventTime) >= 0.15) {
            st.resizePending = false;
            st.viewportW = st.pendingViewportW;
            st.viewportH = st.pendingViewportH;
            if (st.onViewportResized) st.onViewportResized(st.viewportW, st.viewportH);
        }

        ImVec2 vpMin = ImGui::GetCursorScreenPos();
        ImVec2 vpMax = ImVec2(vpMin.x + avail.x, vpMin.y + avail.y);
        st.vpMin = vpMin;
        st.vpMax = vpMax;
        st.viewportFocused = ImGui::IsWindowFocused();

        // 1. Live Vulkan Path Tracing image (or monochrome fallback in headless software screenshot tool)
        if (st.viewportTexture != (ImTextureID)0) {
            ImGui::Image(st.viewportTexture, avail);
        } else {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(vpMin, vpMax, mono::u32(mono::bgCanvas()));
            // Render subtle procedural sky gradient + 40x40m default grid floor preview
            float horizonY = vpMin.y + avail.y * 0.42f;
            dl->AddRectFilledMultiColor(vpMin, ImVec2(vpMax.x, horizonY),
                                        IM_COL32(28, 30, 34, 255), IM_COL32(28, 30, 34, 255),
                                        IM_COL32(54, 56, 60, 255), IM_COL32(54, 56, 60, 255));
            dl->AddRectFilledMultiColor(ImVec2(vpMin.x, horizonY), vpMax,
                                        IM_COL32(24, 24, 26, 255), IM_COL32(24, 24, 26, 255),
                                        IM_COL32(12, 12, 13, 255), IM_COL32(12, 12, 13, 255));
            ImGui::Dummy(avail);
        }
        st.viewportHovered = ImGui::IsItemHovered();

        // Accept Drag & Drop of .vprefab / .vmat / .hdr onto Viewport
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VERO_ASSET_PATH")) {
                std::string assetPath(static_cast<const char*>(payload->Data));
                if (assetPath.find(".vprefab") != std::string::npos && st.onSpawnPrefab) {
                    st.onSpawnPrefab(assetPath);
                } else if (assetPath.find(".hdr") != std::string::npos || assetPath.find(".exr") != std::string::npos) {
                    scene.env.sky.skyMode = "hdri";
                    scene.env.hdriPath = assetPath;
                    scene.hdriDirty = true;
                }
            }
            ImGui::EndDragDropTarget();
        }

        // 2. Overlays drawn ON TOP of live Path Tracing image (Grid / Colliders / PlayerStart / CSG Subtraction / ImGuizmo)
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (st.showGrid && st.viewportTexture == (ImTextureID)0) {
            ImU32 gridCol = IM_COL32(255, 255, 255, 20);
            ImU32 majorCol = IM_COL32(255, 255, 255, 42);
            float horizonY = vpMin.y + avail.y * 0.42f;
            float cx = vpMin.x + avail.x * 0.5f;
            for (int i = -10; i <= 10; ++i) {
                dl->AddLine(ImVec2(cx + i * 28.0f, horizonY), ImVec2(cx + i * 115.0f, vpMax.y), (i == 0) ? majorCol : gridCol, 1.0f);
            }
            for (int r = 1; r <= 12; ++r) {
                float t = float(r) / 12.0f;
                float y = horizonY + (t * t) * (vpMax.y - horizonY);
                dl->AddLine(ImVec2(vpMin.x, y), ImVec2(vpMax.x, y), (r % 4 == 0) ? majorCol : gridCol, 1.0f);
            }
        }

        // Highlight selected CSG Subtraction wireframe badge in viewport
        if (const Entity* sel = (st.selectedEntityId ? ecs.findById(st.selectedEntityId) : nullptr)) {
            if (sel->csg.enabled && sel->csg.operation == "Subtraction") {
                ImVec2 tagPos(vpMax.x - 190.0f, vpMin.y + 16.0f);
                dl->AddRectFilled(tagPos, ImVec2(vpMax.x - 12.0f, vpMin.y + 40.0f), IM_COL32(24, 24, 24, 220), 6.0f);
                dl->AddRect(tagPos, ImVec2(vpMax.x - 12.0f, vpMin.y + 40.0f), IM_COL32(242, 242, 242, 110), 6.0f);
                dl->AddText(ImVec2(tagPos.x + 10.0f, tagPos.y + 5.0f), IM_COL32(242, 242, 242, 230), "CSG Subtraction Volume");
            }
        }

        if (st.onViewportOverlayDraw) {
            st.onViewportOverlayDraw(vpMin, vpMax);
        }

        // LMB Picking
        if (st.viewportHovered && ImGui::IsMouseClicked(0) && !ImGui::IsKeyDown(ImGuiKey_LeftAlt)) {
            ImVec2 mp = ImGui::GetMousePos();
            float nx = (mp.x - vpMin.x) / std::max(avail.x, 1.0f);
            float ny = (mp.y - vpMin.y) / std::max(avail.y, 1.0f);
            if (st.onViewportPick) st.onViewportPick(nx, ny);
        }

        // Top-left Viewport Overlay (Render Mode, World/Local, Snap, Colliders, Grid, Real FPS / GPU ms)
        ImGui::SetCursorScreenPos(ImVec2(vpMin.x + 12.0f, vpMin.y + 12.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, mono::surfaceGlass());
        ImGui::BeginChild("##vp_overlay", ImVec2(std::min(avail.x - 24.0f, 760.0f), 36.0f), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        static const char* kViewModes[] = {"Final", "Albedo", "Normals", "Roughness", "Depth"};
        ImGui::SetNextItemWidth(92.0f);
        if (ImGui::Combo("##vmode", &st.renderViewMode, kViewModes, 5)) {
            scene.env.debugMode = st.renderViewMode;
        }
        ImGui::SameLine();
        if (ImGui::Button(st.gizmoMode == 0 ? "World" : "Local")) st.gizmoMode = 1 - st.gizmoMode;
        ImGui::SameLine();
        char snapLabel[32];
        std::snprintf(snapLabel, sizeof(snapLabel), "Snap %.2fm", st.snapStep);
        if (ImGui::Button(snapLabel)) {
            st.snapStep = (st.snapStep < 0.3f) ? 0.5f : (st.snapStep < 0.8f ? 1.0f : 0.25f);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Colliders", &st.showColliders);
        ImGui::SameLine();
        ImGui::Checkbox("Grid", &st.showGrid);
        ImGui::SameLine(0, 14);
        ImGui::TextColored(mono::text2(), "%.0f FPS | %.2f ms GPU | %.2f ms CPU",
                           st.gpuTimings.fps, st.gpuTimings.totalGpuMs, st.gpuTimings.cpuMs);
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::End();
        ImGui::PopStyleVar();
    }

    static void renderWorldEnvSections(WorldEnvironmentComponent& w, aether::Scene& scene, ProjectSystem& proj, StudioState& st) {
        if (ImGui::CollapsingHeader("Sky & HDRI", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* skyModes[] = {"Procedural (Nishita)", "HDRI Map"};
            int sm = (w.skyMode == "hdri") ? 1 : 0;
            if (ImGui::Combo("Sky Mode", &sm, skyModes, 2)) {
                w.skyMode = (sm == 1) ? "hdri" : "procedural";
                scene.environmentDirty = true;
            }
            ImGui::TextColored(mono::text2(), "HDRI: %s", w.hdriPath.empty() ? "(none)" : w.hdriPath.c_str());
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VERO_ASSET_PATH")) {
                    std::string p(static_cast<const char*>(pl->Data));
                    if (p.find(".hdr") != std::string::npos || p.find(".exr") != std::string::npos) {
                        w.hdriPath = p;
                        w.skyMode = "hdri";
                        scene.hdriDirty = true;
                    }
                }
                ImGui::EndDragDropTarget();
            }
            if (ImGui::Button("Use Demo HDRI (Kloofendal 2K)")) {
                w.hdriPath = "engine://hdri/kloofendal_48d_partly_cloudy_puresky_2k.hdr";
                w.skyMode = "hdri";
                scene.hdriDirty = true;
            }
            ImGui::SliderFloat("Sky Rotation", &w.skyRotation, 0.0f, 6.283f);
            ImGui::SliderFloat("Sky Intensity", &w.skyIntensity, 0.05f, 6.0f);
            ImGui::SliderFloat("Background Blur", &w.backgroundBlur, 0.0f, 1.0f);
        }
        if (ImGui::CollapsingHeader("Sun / Directional Light", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Sun Elevation", &w.sunElevation, -5.0f, 89.0f);
            ImGui::SliderFloat("Sun Azimuth", &w.sunAzimuth, 0.0f, 360.0f);
            ImGui::SliderFloat("Sun Intensity", &w.sunIntensity, 0.0f, 20.0f);
            ImGui::ColorEdit3("Sun Color", &w.sunColor.x);
            ImGui::SliderFloat("Sun Angular Size", &w.sunAngularSize, 0.1f, 8.0f);
        }
        if (ImGui::CollapsingHeader("Tonemapping & Camera")) {
            const char* tms[] = {"AgX", "ACES", "PBR Neutral", "Reinhard"};
            ImGui::Combo("Tonemapper", &w.tonemapper, tms, 4);
            ImGui::Checkbox("Auto Exposure", &w.autoExposure);
            ImGui::SliderFloat("EV100 / Exposure", &w.ev100, 0.1f, 4.0f);
            ImGui::SliderFloat("Contrast", &w.contrast, 0.5f, 1.8f);
            ImGui::SliderFloat("Saturation", &w.saturation, 0.0f, 2.0f);
            ImGui::TextColored(mono::text3(), "3D LUT: %s", w.lutPath.empty() ? "(none)" : w.lutPath.c_str());
        }
        if (ImGui::CollapsingHeader("Glow / Bloom & Fog")) {
            ImGui::SliderFloat("Bloom Threshold", &w.bloomThreshold, 0.2f, 4.0f);
            ImGui::SliderFloat("Bloom Intensity", &w.bloomIntensity, 0.0f, 1.0f);
            ImGui::SliderFloat("Bloom Radius", &w.bloomRadius, 0.1f, 2.0f);
            ImGui::SliderFloat("Fog Density", &w.fogDensity, 0.0f, 0.05f, "%.4f");
            ImGui::ColorEdit3("Fog Color", &w.fogColor.x);
            ImGui::SliderFloat("Fog Height", &w.fogHeight, 0.5f, 40.0f);
        }
        if (ImGui::CollapsingHeader("Weather")) {
            ImGui::SliderFloat("Rain Intensity", &w.rainIntensity, 0.0f, 1.0f);
            ImGui::SliderFloat("Wetness", &w.wetness, 0.0f, 1.0f);
            ImGui::Checkbox("Auto Wetness", &w.autoWetness);
            float wd[3] = {w.windDirection.x, w.windDirection.y, w.windDirection.z};
            if (ImGui::DragFloat3("Wind Direction", wd, 0.05f)) w.windDirection = {wd[0], wd[1], wd[2]};
            ImGui::SliderFloat("Wind Strength", &w.windStrength, 0.0f, 20.0f);
        }
        if (ImGui::CollapsingHeader("Ambient / Reflections")) {
            ImGui::SliderFloat("GI Multiplier", &w.giStrength, 0.0f, 3.0f);
            ImGui::SliderInt("Bounce Limit", &w.ptBounces, 1, 6);
            ImGui::SliderFloat("Reflection Multiplier", &w.reflStrength, 0.0f, 2.0f);
        }
        if (ImGui::Button("Save to .venv", ImVec2(-1.0f, 0.0f))) {
            std::string dst = w.venvPath.empty() ? "scenes/default.venv" : w.venvPath;
            if (st.onSaveWorldEnvToVenv) st.onSaveWorldEnvToVenv(dst);
            else proj.saveVEnv(dst, scene.env);
        }
    }

    static void renderInspector(StudioState& st, ECSWorld& ecs, aether::Scene& scene, ProjectSystem& proj, UndoRedoStack& undo) {
        (void)undo;
        ImGui::Begin("Inspector");
        Entity* e = (st.selectedEntityId != 0) ? ecs.findById(st.selectedEntityId) : nullptr;
        if (!e && !ecs.entities.empty()) {
            for (auto& cand : ecs.entities) { if (cand.active) { e = &cand; st.selectedEntityId = cand.id; break; } }
        }
        if (!e) {
            ImGui::TextColored(mono::text3(), "Select an entity or asset to inspect.");
            ImGui::End();
            return;
        }

        ImGui::TextColored(mono::text1(), "%s", e->name.c_str());
        ImGui::SameLine();
        ImGui::Checkbox("Visible", &e->visible);
        ImGui::Separator();

        if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
            float pos[3] = {e->transform.position.x, e->transform.position.y, e->transform.position.z};
            if (ImGui::DragFloat3("Position", pos, 0.05f)) { e->transform.position = {pos[0], pos[1], pos[2]}; ecs.dirty = true; }
            float rot[3] = {e->transform.rotationEulerDeg.x, e->transform.rotationEulerDeg.y, e->transform.rotationEulerDeg.z};
            if (ImGui::DragFloat3("Rotation", rot, 0.5f)) { e->transform.rotationEulerDeg = {rot[0], rot[1], rot[2]}; ecs.dirty = true; }
            float scl[3] = {e->transform.scale.x, e->transform.scale.y, e->transform.scale.z};
            if (ImGui::DragFloat3("Scale", scl, 0.05f)) {
                e->transform.scale = {std::max(0.01f, scl[0]), std::max(0.01f, scl[1]), std::max(0.01f, scl[2])};
                ecs.dirty = true;
            }
        }

        if (e->worldEnv.enabled && ImGui::CollapsingHeader("WorldEnvironment", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Active WorldEnvironment", &e->worldEnv.isActive);
            renderWorldEnvSections(e->worldEnv, scene, proj, st);
            proj.syncWorldEnvironmentToScene(ecs, scene);
        }

        if (e->envVolume.enabled && ImGui::CollapsingHeader("EnvironmentVolume", ImGuiTreeNodeFlags_DefaultOpen)) {
            float ext[3] = {e->envVolume.halfExtents.x, e->envVolume.halfExtents.y, e->envVolume.halfExtents.z};
            if (ImGui::DragFloat3("Half Extents", ext, 0.1f)) e->envVolume.halfExtents = {ext[0], ext[1], ext[2]};
            ImGui::SliderFloat("Blend Time (s)", &e->envVolume.blendTime, 0.05f, 10.0f);
            ImGui::SliderFloat("Blend Distance (m)", &e->envVolume.blendDistance, 0.0f, 15.0f);
            ImGui::DragInt("Priority", &e->envVolume.priority);
        }

        if (e->playerStart.enabled && ImGui::CollapsingHeader("PlayerStart", ImGuiTreeNodeFlags_DefaultOpen)) {
            char tagBuf[64];
            std::snprintf(tagBuf, sizeof(tagBuf), "%s", e->playerStart.tag.c_str());
            if (ImGui::InputText("Tag", tagBuf, sizeof(tagBuf))) e->playerStart.tag = tagBuf;
            ImGui::Checkbox("Primary Spawn", &e->playerStart.isPrimary);
        }

        if (e->csg.enabled && ImGui::CollapsingHeader("CSG Solid", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* shapes[] = {"CSGCombiner", "CSGBox", "CSGCylinder", "CSGSphere", "CSGTorus", "CSGPolygon"};
            int sIdx = 1;
            for (int i = 0; i < 6; ++i) if (e->csg.shape == shapes[i]) sIdx = i;
            if (ImGui::Combo("Shape", &sIdx, shapes, 6)) { e->csg.shape = shapes[sIdx]; e->csg.dirty = true; ecs.dirty = true; }

            const char* ops[] = {"Union", "Subtraction", "Intersection"};
            int oIdx = (e->csg.operation == "Subtraction") ? 1 : (e->csg.operation == "Intersection" ? 2 : 0);
            if (ImGui::Combo("Operation", &oIdx, ops, 3)) { e->csg.operation = ops[oIdx]; e->csg.dirty = true; ecs.dirty = true; }

            float sz[3] = {e->csg.size.x, e->csg.size.y, e->csg.size.z};
            if (ImGui::DragFloat3("Size", sz, 0.05f, 0.05f, 100.0f)) { e->csg.size = {sz[0], sz[1], sz[2]}; e->csg.dirty = true; ecs.dirty = true; }
            if (e->csg.shape == "CSGCylinder" || e->csg.shape == "CSGSphere" || e->csg.shape == "CSGTorus") {
                if (ImGui::DragFloat("Radius", &e->csg.radius, 0.05f, 0.05f, 50.0f)) { e->csg.dirty = true; ecs.dirty = true; }
                if (ImGui::DragInt("Sides", &e->csg.sides, 1, 3, 64)) { e->csg.dirty = true; ecs.dirty = true; }
            }
            if (e->csg.shape == "CSGCylinder") {
                if (ImGui::DragFloat("Height", &e->csg.height, 0.05f, 0.05f, 50.0f)) { e->csg.dirty = true; ecs.dirty = true; }
                if (ImGui::Checkbox("Cone", &e->csg.cone)) { e->csg.dirty = true; ecs.dirty = true; }
            }
            ImGui::Checkbox("Use Collision (Jolt MeshShape)", &e->csg.useCollision);
            if (ImGui::Button("Bake to Static Mesh", ImVec2(-1.0f, 0.0f))) {
                if (st.onBakeCsgToStaticMesh) st.onBakeCsgToStaticMesh(e->id);
            }
        }

        if (e->fluidVolume.enabled && ImGui::CollapsingHeader("FluidVolume", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragInt("Resolution", &e->fluidVolume.resolution, 16, 128, 512);
            ImGui::SliderFloat("Viscosity", &e->fluidVolume.viscosity, 0.0f, 0.5f);
            ImGui::SliderFloat("Damping", &e->fluidVolume.damping, 0.90f, 0.999f);
            ImGui::SliderFloat("Vorticity", &e->fluidVolume.vorticity, 0.0f, 5.0f);
            float fd[2] = {e->fluidVolume.flowDir.x, e->fluidVolume.flowDir.y};
            if (ImGui::DragFloat2("Flow Dir", fd, 0.05f)) e->fluidVolume.flowDir = {fd[0], fd[1]};
        }
        if (e->buoyancy.enabled && ImGui::CollapsingHeader("BuoyancyComponent")) {
            ImGui::SliderFloat("Buoyancy Scale", &e->buoyancy.buoyancyScale, 0.1f, 3.0f);
            ImGui::SliderFloat("Linear Drag", &e->buoyancy.linearDrag, 0.0f, 8.0f);
            ImGui::SliderFloat("Flow Drag", &e->buoyancy.flowDrag, 0.0f, 6.0f);
        }
        if (e->cloth.enabled && ImGui::CollapsingHeader("ClothXPBD")) {
            ImGui::DragInt("Width Verts", &e->cloth.widthVerts, 1, 4, 48);
            ImGui::DragInt("Height Verts", &e->cloth.heightVerts, 1, 4, 48);
            ImGui::Checkbox("Pin Top Edge", &e->cloth.pinTopEdge);
            ImGui::SliderFloat("Break Tension", &e->cloth.breakTension, 0.0f, 2.5f);
        }
        if (e->animator.enabled && ImGui::CollapsingHeader("Animator")) {
            ImGui::Text("Clip: %s", e->animator.clip.empty() ? "(none)" : e->animator.clip.c_str());
            ImGui::SliderFloat("Speed", &e->animator.speed, 0.0f, 3.0f);
            ImGui::Checkbox("Loop", &e->animator.loop);
            ImGui::SameLine();
            ImGui::Checkbox("Playing", &e->animator.playing);
        }

        ImGui::Spacing();
        if (ImGui::Button("+ Add Component", ImVec2(-1.0f, 0.0f))) ImGui::OpenPopup("##add_comp_popup");
        if (ImGui::BeginPopup("##add_comp_popup")) {
            if (ImGui::MenuItem("WorldEnvironment"))  e->worldEnv.enabled = true;
            if (ImGui::MenuItem("EnvironmentVolume")) e->envVolume.enabled = true;
            if (ImGui::MenuItem("PlayerStart"))       e->playerStart.enabled = true;
            if (ImGui::MenuItem("CSG"))               { e->csg.enabled = true; e->csg.dirty = true; }
            if (ImGui::MenuItem("FluidVolume"))       e->fluidVolume.enabled = true;
            if (ImGui::MenuItem("BuoyancyComponent")) e->buoyancy.enabled = true;
            if (ImGui::MenuItem("ClothXPBD"))         e->cloth.enabled = true;
            if (ImGui::MenuItem("RopeXPBD"))          e->rope.enabled = true;
            if (ImGui::MenuItem("Animator"))          e->animator.enabled = true;
            if (ImGui::MenuItem("AudioSource"))       e->audioSource.enabled = true;
            ImGui::EndPopup();
        }
        ImGui::End();
    }

    static void renderContentBrowser(StudioState& st, ProjectSystem& proj) {
        (void)proj;
        ImGui::Begin("Content Browser");
        ImGui::SetNextItemWidth(200.0f);
        ImGui::InputTextWithHint("##cb_search", "Search assets...", st.assetSearch, sizeof(st.assetSearch));
        ImGui::SameLine();
        static const char* kFilters[] = {"All", "Materials", "Prefabs", "Scenes", "Scripts", "HDRI"};
        ImGui::SetNextItemWidth(106.0f);
        ImGui::Combo("##cb_filter", &st.assetFilter, kFilters, 6);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(96.0f);
        ImGui::SliderFloat("Size", &st.thumbnailSize, 56.0f, 128.0f, "%.0f px");
        ImGui::Separator();

        ImGui::Columns(2, "##cb_cols", true);
        ImGui::SetColumnWidth(0, 195.0f);
        const char* dirs[] = {"engine://dev_materials", "engine://prefabs", "engine://hdri", "project://scenes", "project://scripts"};
        for (const char* d : dirs) {
            if (ImGui::Selectable(d, st.activeAssetDir == d)) st.activeAssetDir = d;
        }
        ImGui::NextColumn();

        if (st.cachedAssets.empty()) {
            st.cachedAssets = {
                {"vero_grid_dark.vmat",     "engine://dev_materials/vero_grid_dark.vmat",     "vmat"},
                {"vero_grid_light.vmat",    "engine://dev_materials/vero_grid_light.vmat",    "vmat"},
                {"vero_grid_slate.vmat",    "engine://dev_materials/vero_grid_slate.vmat",    "vmat"},
                {"vero_grid_blue.vmat",     "engine://dev_materials/vero_grid_blue.vmat",     "vmat"},
                {"vero_grid_orange.vmat",   "engine://dev_materials/vero_grid_orange.vmat",   "vmat"},
                {"vero_grid_green.vmat",    "engine://dev_materials/vero_grid_green.vmat",    "vmat"},
                {"vero_grid_glass.vmat",    "engine://dev_materials/vero_grid_glass.vmat",    "vmat"},
                {"vero_grid_emissive.vmat", "engine://dev_materials/vero_grid_emissive.vmat", "vmat"},
                {"door_hinged.vprefab",     "engine://prefabs/door_hinged.vprefab",           "vprefab"},
                {"window_glass.vprefab",    "engine://prefabs/window_glass.vprefab",          "vprefab"},
                {"wall_doorway.vprefab",    "engine://prefabs/wall_doorway.vprefab",          "vprefab"},
                {"wall_window.vprefab",     "engine://prefabs/wall_window.vprefab",           "vprefab"},
                {"pillar.vprefab",          "engine://prefabs/pillar.vprefab",                "vprefab"},
                {"crate_physics.vprefab",   "engine://prefabs/crate_physics.vprefab",         "vprefab"},
                {"lamp_panel.vprefab",      "engine://prefabs/lamp_panel.vprefab",            "vprefab"},
                {"kloofendal_2k.hdr",       "engine://hdri/kloofendal_48d_partly_cloudy_puresky_2k.hdr", "hdr"},
                {"main.vscene",             "scenes/main.vscene",                             "vscene"},
                {"default.venv",            "scenes/default.venv",                            "venv"},
                {"showcase.vseq",           "sequences/showcase.vseq",                        "vseq"}
            };
        }

        float availW = ImGui::GetContentRegionAvail().x;
        int cols = std::max(1, int(availW / (st.thumbnailSize + 16.0f)));
        int col = 0;
        std::string q = st.assetSearch;
        std::transform(q.begin(), q.end(), q.begin(), ::tolower);

        for (const auto& item : st.cachedAssets) {
            if (st.activeAssetDir == "engine://dev_materials" && item.type != "vmat") continue;
            if (st.activeAssetDir == "engine://prefabs" && item.type != "vprefab") continue;
            if (st.activeAssetDir == "engine://hdri" && item.type != "hdr") continue;
            if (st.activeAssetDir == "project://scenes" && item.type != "vscene" && item.type != "venv" && item.type != "vseq") continue;
            if (!q.empty()) {
                std::string nl = item.name;
                std::transform(nl.begin(), nl.end(), nl.begin(), ::tolower);
                if (nl.find(q) == std::string::npos) continue;
            }
            if (col > 0) ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::PushStyleColor(ImGuiCol_Button, mono::surface2());
            if (ImGui::Button(("##card_" + item.name).c_str(), ImVec2(st.thumbnailSize, st.thumbnailSize * 0.72f))) {
                st.selectedAssetPath = item.path;
            }
            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("VERO_ASSET_PATH", item.path.c_str(), item.path.size() + 1);
                ImGui::Text("%s", item.name.c_str());
                ImGui::EndDragDropSource();
            }
            ImGui::PopStyleColor();
            ImVec2 rMin = ImGui::GetItemRectMin();
            ImVec2 rMax = ImGui::GetItemRectMax();
            drawStudioIcon(ImGui::GetWindowDrawList(),
                           ImVec2((rMin.x + rMax.x) * 0.5f, (rMin.y + rMax.y) * 0.5f),
                           24.0f, item.type == "folder" ? StudioIcon::Folder : StudioIcon::Cube,
                           mono::u32(mono::text2()));
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + st.thumbnailSize);
            ImGui::TextColored(mono::text2(), "%s", item.name.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
            col = (col + 1) % cols;
        }
        ImGui::Columns(1);
        ImGui::End();
    }

    static void renderConsole(StudioState& st) {
        ImGui::Begin("Console");
        ImGui::Checkbox("Info", &st.filterInfo); ImGui::SameLine();
        ImGui::Checkbox("Warn", &st.filterWarn); ImGui::SameLine();
        ImGui::Checkbox("Error", &st.filterErr); ImGui::SameLine();
        if (ImGui::Button("Clear")) Logger::instance().clear();
        ImGui::Separator();

        ImGui::BeginChild("##console_scroll");
        auto entries = Logger::instance().getEntries(200);
        for (const auto& e : entries) {
            if (e.level == LogLevel::Info && !st.filterInfo) continue;
            if (e.level == LogLevel::Warn && !st.filterWarn) continue;
            if (e.level == LogLevel::Error && !st.filterErr) continue;
            ImVec4 col = (e.level == LogLevel::Error) ? mono::accent() :
                         (e.level == LogLevel::Warn)  ? mono::accentTint() : mono::text2();
            ImGui::TextColored(col, "[%s] %s", e.category.c_str(), e.message.c_str());
        }
        ImGui::EndChild();
        ImGui::End();
    }

    static void renderSequencer(StudioState& st, CameraSequencer& seq, aether::Scene& scene) {
        (void)st;
        ImGui::Begin("Sequencer");
        if (ImGui::Button(seq.playing ? "Pause" : "Play")) seq.playing = !seq.playing;
        ImGui::SameLine();
        if (ImGui::Button("Stop")) { seq.playing = false; seq.currentTime = 0.0f; }
        ImGui::SameLine();
        if (ImGui::Button("+ Keyframe")) {
            SequencerKeyframe kf{};
            kf.time = seq.currentTime;
            kf.sunElevation = scene.env.sky.sunElevationDeg;
            kf.rainIntensity = scene.env.rainIntensity;
            seq.addKeyframe(kf);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Loop", &seq.loop);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(220.0f);
        float maxT = std::max(10.0f, seq.duration() + 2.0f);
        ImGui::SliderFloat("Time (s)", &seq.currentTime, 0.0f, maxT, "%.2f s");
        ImGui::Separator();

        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImVec2 avail = ImGui::GetContentRegionAvail();
        float trackH = std::max(44.0f, avail.y - 8.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, ImVec2(p0.x + avail.x, p0.y + trackH), mono::u32(mono::surfaceWell()), 6.0f);
        for (int s = 0; s <= int(maxT); ++s) {
            float x = p0.x + (float(s) / maxT) * avail.x;
            dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p0.y + trackH), IM_COL32(255, 255, 255, 14));
        }
        for (const auto& kf : seq.keyframes) {
            float x = p0.x + (kf.time / maxT) * avail.x;
            drawStudioIcon(dl, ImVec2(x, p0.y + trackH * 0.5f), 14.0f, StudioIcon::Keyframe, mono::u32(mono::accent()));
        }
        float playX = p0.x + (seq.currentTime / maxT) * avail.x;
        dl->AddLine(ImVec2(playX, p0.y), ImVec2(playX, p0.y + trackH), mono::u32(mono::accent()), 2.0f);
        ImGui::Dummy(ImVec2(avail.x, trackH));
        ImGui::End();
    }

    static void renderEnvWindow(StudioState& st, ECSWorld& ecs, aether::Scene& scene, ProjectSystem& proj) {
        if (st.focusEnvTab) { ImGui::SetNextWindowFocus(); st.focusEnvTab = false; }
        ImGui::PushStyleColor(ImGuiCol_WindowBg, mono::surface1());
        ImGui::PushStyleColor(ImGuiCol_Border, mono::borderVisible());
        ImGui::Begin("Environment", &st.showEnvPanel);
        Entity* envEnt = nullptr;
        for (auto& e : ecs.entities) {
            if (e.active && e.worldEnv.enabled && e.worldEnv.isActive) { envEnt = &e; break; }
        }
        if (envEnt) {
            renderWorldEnvSections(envEnt->worldEnv, scene, proj, st);
            proj.syncWorldEnvironmentToScene(ecs, scene);
        } else {
            WorldEnvironmentComponent tmp{};
            tmp.skyMode = scene.env.sky.skyMode;
            tmp.hdriPath = scene.env.hdriPath;
            tmp.skyRotation = scene.env.hdriYaw;
            tmp.skyIntensity = scene.env.hdriExposure;
            tmp.sunElevation = scene.env.sky.sunElevationDeg;
            tmp.sunAzimuth = scene.env.sky.sunAzimuthDeg;
            tmp.sunIntensity = scene.env.sunIntensity;
            tmp.rainIntensity = scene.env.rainIntensity;
            tmp.wetness = scene.env.wetness;
            tmp.windStrength = scene.env.windStrength;
            renderWorldEnvSections(tmp, scene, proj, st);
            scene.env.sky.skyMode = tmp.skyMode;
            scene.env.hdriPath = tmp.hdriPath;
            scene.env.hdriYaw = tmp.skyRotation;
            scene.env.hdriExposure = tmp.skyIntensity;
            scene.env.sky.sunElevationDeg = tmp.sunElevation;
            scene.env.sky.sunAzimuthDeg = tmp.sunAzimuth;
            scene.env.sunIntensity = tmp.sunIntensity;
            scene.env.rainIntensity = tmp.rainIntensity;
            scene.env.wetness = tmp.wetness;
            scene.env.windStrength = tmp.windStrength;
        }
        ImGui::End();
        ImGui::PopStyleColor(2);
    }

    static void renderProfilerWindow(StudioState& st) {
        if (st.focusProfilerTab) { ImGui::SetNextWindowFocus(); st.focusProfilerTab = false; }
        ImGui::PushStyleColor(ImGuiCol_WindowBg, mono::surface1());
        ImGui::PushStyleColor(ImGuiCol_Border, mono::borderVisible());
        ImGui::Begin("GPU Profiler", &st.showProfiler);
        const auto& t = st.gpuTimings;
        ImGui::TextColored(mono::text1(), "Frame: %.1f FPS  |  Total GPU: %.2f ms  |  CPU: %.2f ms",
                           t.fps, t.totalGpuMs, t.cpuMs);
        ImGui::Separator();
        if (ImGui::BeginTable("##prof_tbl", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
            ImGui::TableSetupColumn("Pass", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Time (ms)", ImGuiTableColumnFlags_WidthFixed, 90.0f);
            ImGui::TableSetupColumn("Share", ImGuiTableColumnFlags_WidthFixed, 120.0f);
            ImGui::TableHeadersRow();
            float denom = std::max(t.totalGpuMs, 0.001f);
            auto row = [&](const char* name, float ms) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextColored(mono::text2(), "%s", name);
                ImGui::TableNextColumn(); ImGui::Text("%.2f ms", ms);
                ImGui::TableNextColumn(); ImGui::ProgressBar(std::clamp(ms / denom, 0.0f, 1.0f), ImVec2(-1.0f, 12.0f), "");
            };
            row("G-Buffer",      t.gbufferMs);
            row("Path Tracing",  t.pathtraceMs);
            row("DLSS RR",       t.reconMs);
            row("Fluid Sim",     t.fluidMs);
            row("Post-Process",  t.postMs);
            row("TLAS / Accel",  t.grassTlasMs);
            row("Jolt + XPBD (CPU)", st.physicsMs);
            ImGui::EndTable();
        }
        ImGui::End();
        ImGui::PopStyleColor(2);
    }

    static void renderExportModal(StudioState& st, ProjectSystem& proj) {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, mono::surface1());
        ImGui::PushStyleColor(ImGuiCol_Border, mono::borderVisible());
        ImGui::SetNextWindowSize(ImVec2(380, 160), ImGuiCond_FirstUseEver);
        ImGui::Begin("Export Build", &st.showExportModal);
        ImGui::Text("Project: %s", proj.project.name.empty() ? "VeroProject" : proj.project.name.c_str());
        static bool zipOpt = true;
        ImGui::Checkbox("Package as .zip archive", &zipOpt);
        ImGui::PushStyleColor(ImGuiCol_Button, mono::accent());
        ImGui::PushStyleColor(ImGuiCol_Text, mono::accentInk());
        if (ImGui::Button("Build Standalone Package", ImVec2(-1.0f, 0.0f))) {
            if (st.onExportBuild) st.onExportBuild(proj.project.rootDir);
            st.showExportModal = false;
        }
        ImGui::PopStyleColor(2);
        ImGui::End();
        ImGui::PopStyleColor(2);
    }
};

} // namespace vero
