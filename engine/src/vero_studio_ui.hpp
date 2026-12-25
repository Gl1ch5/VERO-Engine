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

// Canonical Obsidian Mono v2.3 Color Tokens (Strict 0% saturation)
namespace mono {
    inline ImVec4 bgCanvas()      { return ImVec4(0.035f, 0.035f, 0.035f, 1.00f); } // #090909
    inline ImVec4 surfaceWell()   { return ImVec4(0.051f, 0.051f, 0.051f, 1.00f); } // #0D0D0D
    inline ImVec4 surface1()      { return ImVec4(0.071f, 0.071f, 0.071f, 1.00f); } // #121212
    inline ImVec4 surface2()      { return ImVec4(0.106f, 0.106f, 0.106f, 1.00f); } // #1B1B1B
    inline ImVec4 surface3()      { return ImVec4(0.145f, 0.145f, 0.145f, 1.00f); } // #252525
    inline ImVec4 surfaceGlass()  { return ImVec4(0.063f, 0.063f, 0.063f, 0.88f); } // rgba(16,16,16,0.88)
    inline ImVec4 text1()         { return ImVec4(0.949f, 0.949f, 0.949f, 1.00f); } // #F2F2F2
    inline ImVec4 text2()         { return ImVec4(0.627f, 0.627f, 0.627f, 1.00f); } // #A0A0A0
    inline ImVec4 text3()         { return ImVec4(0.420f, 0.420f, 0.420f, 1.00f); } // #6B6B6B
    inline ImVec4 accent()        { return ImVec4(0.949f, 0.949f, 0.949f, 1.00f); } // #F2F2F2
    inline ImVec4 accentInk()     { return ImVec4(0.035f, 0.035f, 0.035f, 1.00f); } // #090909
    inline ImVec4 accentTint()    { return ImVec4(0.831f, 0.831f, 0.831f, 1.00f); } // #D4D4D4
    inline ImVec4 borderSubtle()  { return ImVec4(1.000f, 1.000f, 1.000f, 0.055f); }
    inline ImVec4 edgeHighlight() { return ImVec4(1.000f, 1.000f, 1.000f, 0.080f); }
    inline ImU32  u32(ImVec4 c)   { return ImGui::ColorConvertFloat4ToU32(c); }
}

enum class StudioIcon {
    Play, Pause, Stop, Step, Save, Export, Cube, Folder, File, Sliders, Profiler, Grid, Search, Eye, Trash, Plus, Keyframe
};

// Custom vector icons (24x24 optical grid, 1.8px rounded stroke, 0.16 duotone fill — zero emojis)
inline void drawStudioIcon(ImDrawList* dl, ImVec2 center, float size, StudioIcon icon, ImU32 col) {
    float r = size * 0.42f;
    ImU32 fillCol = (col & 0x00FFFFFFu) | (0x29u << 24); // ~0.16 alpha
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
        case StudioIcon::Step: {
            ImVec2 a(center.x - r * 0.75f, center.y - r * 0.75f);
            ImVec2 b(center.x + r * 0.25f, center.y);
            ImVec2 c(center.x - r * 0.75f, center.y + r * 0.75f);
            dl->AddTriangleFilled(a, b, c, fillCol);
            dl->AddTriangle(a, b, c, col, th);
            dl->AddLine(ImVec2(center.x + r * 0.65f, center.y - r * 0.75f), ImVec2(center.x + r * 0.65f, center.y + r * 0.75f), col, th);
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
    st.WindowPadding     = ImVec2(12.0f, 12.0f);
    st.FramePadding      = ImVec2(10.0f, 6.0f);
    st.CellPadding       = ImVec2(8.0f, 4.0f);
    st.ItemSpacing       = ImVec2(8.0f, 8.0f);
    st.ItemInnerSpacing  = ImVec2(6.0f, 4.0f);
    st.ScrollbarSize     = 6.0f;
    st.GrabMinSize       = 8.0f;

    st.WindowBorderSize  = 1.0f;
    st.ChildBorderSize   = 1.0f;
    st.PopupBorderSize   = 1.0f;
    st.FrameBorderSize   = 1.0f;
    st.TabBorderSize     = 0.0f;

    st.WindowRounding    = 8.0f;
    st.ChildRounding     = 8.0f;
    st.FrameRounding     = 8.0f;
    st.PopupRounding     = 12.0f;
    st.ScrollbarRounding = 4.0f;
    st.GrabRounding      = 4.0f;
    st.TabRounding       = 8.0f;

    auto* c = st.Colors;
    c[ImGuiCol_Text]                 = mono::text1();
    c[ImGuiCol_TextDisabled]         = mono::text3();
    c[ImGuiCol_WindowBg]             = mono::surface1();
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
    std::string type; // "folder", "vmat", "vscene", "venv", "glb", "js", "vseq", "image"
};

struct StudioState {
    bool initializedLayout = false;
    StudioPlayState playState = StudioPlayState::Editing;
    uint32_t selectedEntityId = 0;
    int gizmoOp = 0;      // 0=Translate(W), 1=Rotate(E), 2=Scale(R)
    int gizmoMode = 0;    // 0=World, 1=Local
    float snapStep = 0.5f; // 0.25 / 0.5 / 1.0
    bool showColliders = false;
    bool showGrid = true;
    bool showEnvPanel = false;
    bool showProfiler = false;
    bool showExportModal = false;
    int renderViewMode = 0; // 0=Final, 1=Albedo, 2=Normals, 3=Roughness, 4=Depth

    // Viewport debounced resize (~150ms)
    int viewportW = 1280;
    int viewportH = 720;
    int pendingViewportW = 1280;
    int pendingViewportH = 720;
    double lastResizeEventTime = 0.0;
    bool resizePending = false;
    ImTextureID viewportTexture = (ImTextureID)0;

    // Telemetry
    float fps = 120.0f;
    float gpuMs = 6.4f;
    float dlssMs = 1.9f;
    float fluidMs = 0.42f;
    float physicsMs = 0.35f;

    // Search & Content Browser
    char hierarchySearch[128] = "";
    char assetSearch[128] = "";
    char addCompSearch[128] = "";
    int assetFilter = 0; // 0=All, 1=Materials, 2=Scenes, 3=Meshes, 4=Scripts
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
    std::function<void(int, int)> onViewportResized; // debounced 150ms -> slDLSSDGetOptimalSettings
    std::function<void(float, float)> onViewportPick; // normalized [0..1] click -> raycast entity
    std::function<void(const std::string&)> onExportBuild;
    std::function<void(const std::string&, const Vec3&)> onSpawnPrimitive;
};

class VeroStudioUI {
public:
    static void buildDefaultDockLayout(ImGuiID dockspaceId) {
        ImGui::DockBuilderRemoveNode(dockspaceId);
        ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetMainViewport()->WorkSize);

        ImGuiID dockMain = dockspaceId;
        ImGuiID dockTop = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Up, 0.055f, nullptr, &dockMain);
        ImGuiID dockBottom = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Down, 0.27f, nullptr, &dockMain);
        ImGuiID dockLeft = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Left, 0.19f, nullptr, &dockMain);
        ImGuiID dockRight = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.24f, nullptr, &dockMain);

        ImGui::DockBuilderDockWindow("Toolbar", dockTop);
        ImGui::DockBuilderDockWindow("Hierarchy", dockLeft);
        ImGui::DockBuilderDockWindow("Viewport", dockMain);
        ImGui::DockBuilderDockWindow("Inspector", dockRight);
        ImGui::DockBuilderDockWindow("Content Browser", dockBottom);
        ImGui::DockBuilderDockWindow("Console", dockBottom);
        ImGui::DockBuilderDockWindow("Sequencer", dockBottom);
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

        // 1. Root fullscreen dockspace host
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

        // 2. Top Toolbar
        renderToolbar(st, undo);

        // 3. Left Hierarchy
        renderHierarchy(st, ecs, undo);

        // 4. Center Viewport
        renderViewport(st, scene, nowSec);

        // 5. Right Inspector
        renderInspector(st, ecs, scene, proj, undo);

        // 6. Bottom Docked Panels: Content Browser, Console, Sequencer
        renderContentBrowser(st, proj);
        renderConsole(st);
        renderSequencer(st, seq, scene);

        // 7. Optional Floating Panels (Environment / GPU Profiler / Export Build)
        if (st.showEnvPanel) renderEnvWindow(st, scene);
        if (st.showProfiler) renderProfilerWindow(st);
        if (st.showExportModal) renderExportModal(st, proj);
    }

private:
    static void renderToolbar(StudioState& st, UndoRedoStack& undo) {
        ImGuiWindowFlags tf = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                              ImGuiWindowFlags_NoTitleBar;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 8));
        ImGui::Begin("Toolbar", nullptr, tf);

        ImGui::TextColored(mono::text1(), "VERO Studio 0.6.1");
        ImGui::SameLine(0, 16);

        if (ImGui::Button("Save")) { if (st.onSaveScene) st.onSaveScene(); }
        ImGui::SameLine();
        if (ImGui::Button("Undo") && st.onUndo) { st.onUndo(); }
        ImGui::SameLine();
        if (ImGui::Button("Redo") && st.onRedo) { st.onRedo(); }
        ImGui::SameLine(0, 20);

        // Primary CTA (White inversion reserved for Play action per Obsidian Mono A16)
        bool isPlaying = (st.playState == StudioPlayState::Playing);
        if (!isPlaying) {
            ImGui::PushStyleColor(ImGuiCol_Button, mono::accent());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mono::accentTint());
            ImGui::PushStyleColor(ImGuiCol_Text, mono::accentInk());
            if (ImGui::Button("Play", ImVec2(68, 0))) {
                st.playState = StudioPlayState::Playing;
                if (st.onPlay) st.onPlay();
            }
            ImGui::PopStyleColor(3);
        } else {
            if (ImGui::Button("Pause", ImVec2(68, 0))) {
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

        ImGui::SameLine(0, 24);
        if (ImGui::Button(st.showEnvPanel ? "Environment *" : "Environment")) st.showEnvPanel = !st.showEnvPanel;
        ImGui::SameLine();
        if (ImGui::Button(st.showProfiler ? "GPU Profiler *" : "GPU Profiler")) st.showProfiler = !st.showProfiler;
        ImGui::SameLine();
        if (ImGui::Button("Export Build")) st.showExportModal = true;

        ImGui::End();
        ImGui::PopStyleVar();
    }

    static void renderHierarchy(StudioState& st, ECSWorld& ecs, UndoRedoStack& undo) {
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

            std::string label = (e.visible ? "" : "[hidden] ") + e.name + "##ent_" + std::to_string(e.id);
            bool open = ImGui::TreeNodeEx(label.c_str(), flags);
            if (ImGui::IsItemClicked()) {
                st.selectedEntityId = e.id;
                st.selectedAssetPath.clear();
            }

            // Drag & Drop reparenting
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

        // RMB Context Menu to spawn primitives & components
        if (ImGui::BeginPopupContextWindow("##hier_ctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
            auto spawn = [&](const char* typeName) {
                if (st.onSpawnPrimitive) st.onSpawnPrimitive(typeName, {0.0f, 1.0f, 0.0f});
                else {
                    auto& ne = ecs.createEntity(typeName);
                    ne.transform.position = {0.0f, 1.0f, 0.0f};
                    st.selectedEntityId = ne.id;
                }
            };
            if (ImGui::MenuItem("Create Empty")) spawn("Empty");
            if (ImGui::BeginMenu("3D Primitive (VERO Grid)")) {
                if (ImGui::MenuItem("Cube"))     spawn("Cube");
                if (ImGui::MenuItem("Sphere"))   spawn("Sphere");
                if (ImGui::MenuItem("Plane"))    spawn("Plane");
                if (ImGui::MenuItem("Cylinder")) spawn("Cylinder");
                if (ImGui::MenuItem("Ramp"))     spawn("Ramp");
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Light"))       spawn("Light");
            if (ImGui::MenuItem("Camera"))      spawn("Camera");
            if (ImGui::MenuItem("FluidVolume")) spawn("FluidVolume");
            if (ImGui::MenuItem("AudioSource")) spawn("AudioSource");
            if (ImGui::MenuItem("Trigger"))     spawn("Trigger");
            if (ImGui::MenuItem("RopeXPBD"))    spawn("RopeXPBD");
            if (ImGui::MenuItem("ClothXPBD"))   spawn("ClothXPBD");
            ImGui::EndPopup();
        }

        ImGui::End();
    }

    static void renderViewport(StudioState& st, aether::Scene& scene, double nowSec) {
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
        // Debounce ~150ms after mouse release before recreating render targets / slDLSSDGetOptimalSettings
        if (st.resizePending && !ImGui::IsMouseDown(0) && (nowSec - st.lastResizeEventTime) >= 0.15) {
            st.resizePending = false;
            st.viewportW = st.pendingViewportW;
            st.viewportH = st.pendingViewportH;
            if (st.onViewportResized) st.onViewportResized(st.viewportW, st.viewportH);
        }

        ImVec2 vpMin = ImGui::GetCursorScreenPos();
        ImVec2 vpMax = ImVec2(vpMin.x + avail.x, vpMin.y + avail.y);

        if (st.viewportTexture != (ImTextureID)0) {
            ImGui::Image(st.viewportTexture, avail);
        } else {
            // Subtle monochrome perspective viewport canvas when rendering headless/software preview
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(vpMin, vpMax, mono::u32(mono::bgCanvas()));
            if (st.showGrid) {
                ImU32 gridCol = IM_COL32(255, 255, 255, 16);
                ImU32 majorCol = IM_COL32(255, 255, 255, 34);
                float horizonY = vpMin.y + avail.y * 0.44f;
                float cx = vpMin.x + avail.x * 0.5f;
                for (int i = -10; i <= 10; ++i) {
                    ImU32 c = (i == 0) ? majorCol : gridCol;
                    dl->AddLine(ImVec2(cx + i * 28.0f, horizonY), ImVec2(cx + i * 115.0f, vpMax.y), c, 1.0f);
                }
                for (int r = 1; r <= 12; ++r) {
                    float t = float(r) / 12.0f;
                    float y = horizonY + (t * t) * (vpMax.y - horizonY);
                    dl->AddLine(ImVec2(vpMin.x, y), ImVec2(vpMax.x, y), (r % 4 == 0) ? majorCol : gridCol, 1.0f);
                }
                // Wireframe hero preview prism + water pool outline
                ImVec2 b0(cx - 110, horizonY + 12), b1(cx + 110, horizonY + 12);
                ImVec2 b2(cx + 150, horizonY + 110), b3(cx - 150, horizonY + 110);
                dl->AddQuadFilled(b0, b1, b2, b3, IM_COL32(255, 255, 255, 14));
                dl->AddQuad(b0, b1, b2, b3, IM_COL32(255, 255, 255, 90), 1.5f);
                // Gizmo axes (monochrome neutral hierarchy)
                ImVec2 g0(cx, horizonY + 42);
                dl->AddLine(g0, ImVec2(g0.x + 56, g0.y), IM_COL32(242, 242, 242, 220), 2.0f);
                dl->AddLine(g0, ImVec2(g0.x, g0.y - 56), IM_COL32(200, 200, 200, 220), 2.0f);
                dl->AddLine(g0, ImVec2(g0.x - 36, g0.y + 26), IM_COL32(140, 140, 140, 220), 2.0f);
                dl->AddCircleFilled(g0, 4.0f, IM_COL32(242, 242, 242, 255));
            }
            ImGui::Dummy(avail);
        }

        // LMB Picking
        if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(0) && !ImGui::IsKeyDown(ImGuiKey_LeftAlt)) {
            ImVec2 mp = ImGui::GetMousePos();
            float nx = (mp.x - vpMin.x) / std::max(avail.x, 1.0f);
            float ny = (mp.y - vpMin.y) / std::max(avail.y, 1.0f);
            if (st.onViewportPick) st.onViewportPick(nx, ny);
        }

        // Top-left Viewport Overlay (Render Mode, Colliders, Grid, Gizmo Snap, FPS / GPU ms)
        ImGui::SetCursorScreenPos(ImVec2(vpMin.x + 12.0f, vpMin.y + 12.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, mono::surfaceGlass());
        ImGui::BeginChild("##vp_overlay", ImVec2(std::min(avail.x - 24.0f, 700.0f), 36.0f), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        static const char* kViewModes[] = {"Final", "Albedo", "Normals", "Roughness", "Depth"};
        ImGui::SetNextItemWidth(96.0f);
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
        ImGui::SameLine(0, 16);
        ImGui::TextColored(mono::text2(), "%.0f FPS  |  %.1f ms GPU", st.fps, st.gpuMs);
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::End();
        ImGui::PopStyleVar();
    }

    static void renderInspector(StudioState& st, ECSWorld& ecs, aether::Scene& scene, ProjectSystem& proj, UndoRedoStack& undo) {
        (void)proj; (void)undo;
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
            if (ImGui::DragFloat3("Position", pos, 0.05f)) {
                e->transform.position = {pos[0], pos[1], pos[2]};
                ecs.dirty = true;
            }
            float rot[3] = {e->transform.rotationEulerDeg.x, e->transform.rotationEulerDeg.y, e->transform.rotationEulerDeg.z};
            if (ImGui::DragFloat3("Rotation", rot, 0.5f)) {
                e->transform.rotationEulerDeg = {rot[0], rot[1], rot[2]};
                ecs.dirty = true;
            }
            float scl[3] = {e->transform.scale.x, e->transform.scale.y, e->transform.scale.z};
            if (ImGui::DragFloat3("Scale", scl, 0.05f)) {
                e->transform.scale = {std::max(0.01f, scl[0]), std::max(0.01f, scl[1]), std::max(0.01f, scl[2])};
                ecs.dirty = true;
            }
            if (ImGui::Button("Reset Transform")) {
                e->transform.position = {0, 0, 0};
                e->transform.rotationEulerDeg = {0, 0, 0};
                e->transform.scale = {1, 1, 1};
                ecs.dirty = true;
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

        if (e->buoyancy.enabled && ImGui::CollapsingHeader("BuoyancyComponent", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Buoyancy Scale", &e->buoyancy.buoyancyScale, 0.1f, 3.0f);
            ImGui::SliderFloat("Linear Drag", &e->buoyancy.linearDrag, 0.0f, 8.0f);
            ImGui::SliderFloat("Flow Drag", &e->buoyancy.flowDrag, 0.0f, 6.0f);
        }

        if (e->cloth.enabled && ImGui::CollapsingHeader("ClothXPBD", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragInt("Width Verts", &e->cloth.widthVerts, 1, 4, 48);
            ImGui::DragInt("Height Verts", &e->cloth.heightVerts, 1, 4, 48);
            ImGui::Checkbox("Pin Top Edge", &e->cloth.pinTopEdge);
            ImGui::SliderFloat("Break Tension", &e->cloth.breakTension, 0.0f, 2.5f);
        }

        if (e->animator.enabled && ImGui::CollapsingHeader("Animator", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("Clip: %s", e->animator.clip.empty() ? "(none)" : e->animator.clip.c_str());
            ImGui::SliderFloat("Speed", &e->animator.speed, 0.0f, 3.0f);
            ImGui::Checkbox("Loop", &e->animator.loop);
            ImGui::SameLine();
            ImGui::Checkbox("Playing", &e->animator.playing);
        }

        if (ImGui::CollapsingHeader("Environment & Weather")) {
            ImGui::SliderFloat("Sun Elevation", &scene.env.sky.sunElevationDeg, -5.0f, 89.0f);
            ImGui::SliderFloat("Rain Intensity", &scene.env.rainIntensity, 0.0f, 1.0f);
            ImGui::SliderFloat("Wetness", &scene.env.wetness, 0.0f, 1.0f);
            ImGui::SliderFloat("Wind Strength", &scene.env.windStrength, 0.0f, 20.0f);
        }

        ImGui::Spacing();
        if (ImGui::Button("+ Add Component", ImVec2(-1.0f, 0.0f))) {
            ImGui::OpenPopup("##add_comp_popup");
        }
        if (ImGui::BeginPopup("##add_comp_popup")) {
            ImGui::InputTextWithHint("##ac_search", "Search component...", st.addCompSearch, sizeof(st.addCompSearch));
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
        ImGui::SetNextItemWidth(220.0f);
        ImGui::InputTextWithHint("##cb_search", "Search assets...", st.assetSearch, sizeof(st.assetSearch));
        ImGui::SameLine();
        static const char* kFilters[] = {"All", "Materials", "Scenes", "Meshes", "Scripts"};
        ImGui::SetNextItemWidth(110.0f);
        ImGui::Combo("##cb_filter", &st.assetFilter, kFilters, 5);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100.0f);
        ImGui::SliderFloat("Size", &st.thumbnailSize, 56.0f, 128.0f, "%.0f px");
        ImGui::Separator();

        ImGui::Columns(2, "##cb_cols", true);
        ImGui::SetColumnWidth(0, 190.0f);
        if (ImGui::Selectable("engine://dev_materials", st.activeAssetDir == "engine://dev_materials"))
            st.activeAssetDir = "engine://dev_materials";
        if (ImGui::Selectable("project://scenes", st.activeAssetDir == "project://scenes"))
            st.activeAssetDir = "project://scenes";
        if (ImGui::Selectable("project://scripts", st.activeAssetDir == "project://scripts"))
            st.activeAssetDir = "project://scripts";
        if (ImGui::Selectable("project://models", st.activeAssetDir == "project://models"))
            st.activeAssetDir = "project://models";
        ImGui::NextColumn();

        if (st.cachedAssets.empty()) {
            st.cachedAssets = {
                {"vero_grid_dark.vmat",   "engine://dev_materials/vero_grid_dark.vmat",   "vmat"},
                {"vero_grid_light.vmat",  "engine://dev_materials/vero_grid_light.vmat",  "vmat"},
                {"vero_grid_slate.vmat",  "engine://dev_materials/vero_grid_slate.vmat",  "vmat"},
                {"vero_grid_blue.vmat",   "engine://dev_materials/vero_grid_blue.vmat",   "vmat"},
                {"vero_grid_orange.vmat", "engine://dev_materials/vero_grid_orange.vmat", "vmat"},
                {"main.vscene",           "scenes/main.vscene",                           "vscene"},
                {"default.venv",          "scenes/default.venv",                          "venv"},
                {"fps_controller.js",     "scripts/fps_controller.js",                    "js"},
                {"intro.vseq",            "scenes/intro.vseq",                            "vseq"}
            };
        }

        float availW = ImGui::GetContentRegionAvail().x;
        int cols = std::max(1, int(availW / (st.thumbnailSize + 16.0f)));
        int col = 0;
        for (const auto& item : st.cachedAssets) {
            if (col > 0) ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::PushStyleColor(ImGuiCol_Button, mono::surface2());
            if (ImGui::Button(("##card_" + item.name).c_str(), ImVec2(st.thumbnailSize, st.thumbnailSize * 0.72f))) {
                st.selectedAssetPath = item.path;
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

        // Timeline track visualization (Obsidian Mono A13 clean ruler)
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImVec2 avail = ImGui::GetContentRegionAvail();
        float trackH = std::max(44.0f, avail.y - 8.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, ImVec2(p0.x + avail.x, p0.y + trackH), mono::u32(mono::surfaceWell()), 8.0f);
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

    static void renderEnvWindow(StudioState& st, aether::Scene& scene) {
        ImGui::Begin("Environment", &st.showEnvPanel);
        ImGui::SliderFloat("Sun Elevation", &scene.env.sky.sunElevationDeg, -5.0f, 89.0f);
        ImGui::SliderFloat("Sun Azimuth", &scene.env.sky.sunAzimuthDeg, 0.0f, 360.0f);
        ImGui::SliderFloat("Turbidity", &scene.env.sky.turbidity, 1.0f, 10.0f);
        ImGui::SliderFloat("Rain Intensity", &scene.env.rainIntensity, 0.0f, 1.0f);
        ImGui::SliderFloat("Wetness", &scene.env.wetness, 0.0f, 1.0f);
        ImGui::Checkbox("Auto Wetness", &scene.env.autoWetness);
        ImGui::SliderFloat("Wind Strength", &scene.env.windStrength, 0.0f, 20.0f);
        ImGui::End();
    }

    static void renderProfilerWindow(StudioState& st) {
        ImGui::Begin("GPU Profiler", &st.showProfiler);
        ImGui::Text("Total GPU Frame: %.2f ms (%.0f FPS)", st.gpuMs, st.fps);
        ImGui::Text("DLSS RR Denoise: %.2f ms", st.dlssMs);
        ImGui::Text("FluidVolume Sim: %.2f ms", st.fluidMs);
        ImGui::Text("Jolt + XPBD:     %.2f ms", st.physicsMs);
        ImGui::End();
    }

    static void renderExportModal(StudioState& st, ProjectSystem& proj) {
        ImGui::Begin("Export Build", &st.showExportModal);
        ImGui::Text("Project: %s", proj.project.name.empty() ? "VeroProject" : proj.project.name.c_str());
        static bool zipOpt = true;
        ImGui::Checkbox("Package as .zip archive", &zipOpt);
        ImGui::PushStyleColor(ImGuiCol_Button, mono::accent());
        ImGui::PushStyleColor(ImGuiCol_Text, mono::accentInk());
        if (ImGui::Button("Build Standalone Package")) {
            if (st.onExportBuild) st.onExportBuild(proj.project.rootDir);
            st.showExportModal = false;
        }
        ImGui::PopStyleColor(2);
        ImGui::End();
    }
};

} // namespace vero
