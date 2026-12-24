// VERO Engine v0.6.0 — Automated Headless Integration Test Suite (13 Tests)
#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#define VERO_HEADLESS_AUDIO
#include "../engine/src/math_types.hpp"
#include "../engine/src/json_lite.hpp"
#include "../engine/src/ecs.hpp"
#include "../engine/src/scene.hpp"
#include "../engine/src/project_system.hpp"
#include "../engine/src/physics/physics_world.hpp"
#include "../engine/src/physics/jolt_backend.hpp"
#include "../engine/src/physics/xpbd_rope.hpp"
#include "../engine/src/scripting_js.hpp"
#include "../engine/src/undo_redo.hpp"
#include "../engine/src/logger.hpp"
#include "../engine/src/input_system.hpp"
#include "../engine/src/audio.hpp"
#include "../engine/src/module.hpp"
#include "../engine/modules/vehicle_arcade/vehicle_arcade_module.hpp"

static int g_pass = 0, g_fail = 0;

#define RUN_TEST(name, ...) do { \
    try { \
        __VA_ARGS__; \
        std::cout << "[PASS] " << name << "\n"; \
        g_pass++; \
    } catch (const std::exception& ex) { \
        std::cerr << "[FAIL] " << name << ": " << ex.what() << "\n"; \
        g_fail++; \
    } \
} while (0)

#define CHECK(cond, msg) do { if (!(cond)) throw std::runtime_error(msg); } while (0)

int main() {
    using namespace vero;
    Logger::instance().setMinLevel(LogLevel::Warn);

    // 1. Struct layout invariants (GpuObject 80B, GpuMaterial 80B, SceneUBO 432B)
    RUN_TEST("01_StructAlignment", {
        CHECK(sizeof(aether::GpuObject) == 80, "GpuObject != 80B");
        CHECK(sizeof(aether::GpuMaterial) == 80, "GpuMaterial != 80B");
        CHECK(sizeof(aether::SceneUBO) == 432, "SceneUBO != 432B");
    });

    // 2. BUG-002: Load -> Save -> Load preserves baseScene, env, scatter atomically
    RUN_TEST("02_BUG002_AtomicSaveLoad", {
        ProjectSystem ps;
        ps.engineRootDir = ".";
        ECSWorld ecs; aether::Scene sc; std::string err;
        ps.activeBaseScenePath = "scenes/base.json";
        ps.activeEnvPath = "scenes/default.venv";
        ps.activeScatterPath = "scenes/grass.vscatter";
        auto& e = ecs.createEntity("Cube", "ent_test_cube");
        e.meshRenderer.enabled = true; e.material.enabled = true;
        std::string tmpFile = "/tmp/vero_test_bug002.vscene";
        CHECK(ps.saveVScene(tmpFile, ecs, err), "saveVScene failed: " + err);
        ProjectSystem ps2; ps2.engineRootDir = ".";
        ECSWorld ecs2; aether::Scene sc2;
        CHECK(ps2.loadVScene(tmpFile, ecs2, sc2, err), "loadVScene failed: " + err);
        CHECK(ps2.activeBaseScenePath == "scenes/base.json", "baseScene lost");
        CHECK(ps2.activeEnvPath == "scenes/default.venv", "env lost");
        CHECK(ps2.activeScatterPath == "scenes/grass.vscatter", "scatter lost");
        CHECK(ecs2.entities.size() == 1, "entity count mismatch");
        std::filesystem::remove(tmpFile);
    });

    // 3. BUG-003: Material updates sync to existing GPU MaterialDef (incl. worldUV)
    RUN_TEST("03_BUG003_MaterialSync", {
        ProjectSystem ps; ps.engineRootDir = ".";
        ECSWorld ecs; aether::Scene sc;
        auto& e = ecs.createEntity("MatBox", "ent_mat");
        e.meshRenderer.enabled = true; e.material.enabled = true;
        e.material.materialName = "m_dyn"; e.material.roughness = 0.8f; e.material.worldUV = false;
        ps.syncEcsToRenderScene(ecs, sc);
        e.material.roughness = 0.15f; e.material.metallic = 0.9f; e.material.worldUV = true;
        ps.syncEcsToRenderScene(ecs, sc);
        bool ok = false;
        for (const auto& m : sc.materials) {
            if (m.name == "m_dyn") {
                ok = (std::fabs(m.roughness - 0.15f) < 1e-4f && std::fabs(m.metallic - 0.9f) < 1e-4f && m.worldUV);
            }
        }
        CHECK(ok, "Existing material did not update in Scene::materials");
    });

    // 4. BUG-004: Deactivation & deletion removes entity from visual scene and Jolt physics
    RUN_TEST("04_BUG004_DeactivationAndDeletion", {
        ProjectSystem ps; ps.engineRootDir = ".";
        ECSWorld ecs; aether::Scene sc;
        PhysicsWorld pw;
        pw.init(std::make_unique<JoltPhysicsBackend>());
        auto& e = ecs.createEntity("TempBox", "ent_temp");
        e.meshRenderer.enabled = true; e.material.enabled = true;
        e.rigidBody.enabled = true; e.rigidBody.motionType = BodyMotionType::Dynamic;
        e.collider.enabled = true;
        pw.syncEntities(ecs);
        ps.syncEcsToRenderScene(ecs, sc);
        CHECK(sc.objects.size() == 1, "Object should exist when active");
        e.active = false;
        pw.syncEntities(ecs);
        ps.syncEcsToRenderScene(ecs, sc);
        CHECK(sc.objects.empty(), "Deactivated object remained in visual scene");
        CHECK(e.rigidBody.joltBodyId == 0xFFFFFFFFu, "Jolt body not cleared on deactivation");
        pw.shutdown();
    });

    // 5. BUG-005: Parent-Child Hierarchy & Quaternion Rotation sync
    RUN_TEST("05_BUG005_HierarchyAndQuat", {
        ECSWorld ecs;
        auto& p = ecs.createEntity("Parent", "ent_p");
        p.transform.position = {10.0f, 0.0f, 0.0f};
        p.transform.rotationEulerDeg = {0.0f, 90.0f, 0.0f};
        p.transform.syncQuatFromEuler();
        auto& c = ecs.createEntity("Child", "ent_c");
        c.parentUid = "ent_p";
        c.transform.position = {0.0f, 0.0f, 2.0f};
        c.transform.syncQuatFromEuler();
        ecs.updateHierarchyTransforms();
        CHECK(std::fabs(c.transform.worldPosition.x - 12.0f) < 0.05f || std::fabs(c.transform.worldPosition.x - 8.0f) < 0.05f,
              "Child worldPosition not rotated by parent");
    });

    // 6. BUG-006: Per-object prevPosition populated for Object Motion Vectors
    RUN_TEST("06_BUG006_ObjectMotionVectors", {
        ProjectSystem ps; ps.engineRootDir = ".";
        ECSWorld ecs; aether::Scene sc;
        auto& e = ecs.createEntity("Mover", "ent_mv");
        e.meshRenderer.enabled = true; e.material.enabled = true;
        e.transform.position = {1.0f, 2.0f, 3.0f};
        ps.syncEcsToRenderScene(ecs, sc);
        e.transform.position = {4.0f, 2.0f, 3.0f};
        ps.syncEcsToRenderScene(ecs, sc);
        std::vector<aether::GpuObject> go; std::vector<aether::GpuMaterial> gm; std::vector<aether::GpuLight> gl;
        sc.packGpuBuffers(go, gm, gl);
        CHECK(go.size() == 1 && std::fabs(go[0].prevPos_pad.x - 1.0f) < 1e-4f && std::fabs(go[0].pos_type.x - 4.0f) < 1e-4f,
              "GpuObject prevPos_pad mismatch");
    });

    // 7. UndoRedoStack
    RUN_TEST("07_UndoRedoStack", {
        UndoRedoStack st(16);
        st.pushUndo("edit1", "{\"v\":1}");
        std::string out;
        CHECK(st.undo("{\"v\":2}", out) && out == "{\"v\":1}", "Undo failed");
        CHECK(st.redo("{\"v\":1}", out) && out == "{\"v\":2}", "Redo failed");
    });

    // 8. VehicleArcadeModule (Block 4)
    RUN_TEST("08_VehicleArcadeModule", {
        ECSWorld ecs; InputSystem inp; ModuleRegistry reg;
        auto mod = std::make_unique<VehicleArcadeModule>();
        auto* raw = mod.get();
        reg.registerModule(std::move(mod));
        auto& car = ecs.createEntity("Car", "ent_car");
        car.vehicle.enabled = true;
        ModuleContext ctx{&ecs, &inp, 1.0f / 60.0f, 0.0};
        CHECK(reg.initAll(ctx), "Module init failed");
        raw->setControls("ent_car", 1.0f, 0.2f, false);
        for (int i = 0; i < 30; ++i) reg.tickAll(ctx);
        CHECK(car.transform.position.z > 0.5f, "Vehicle did not accelerate");
        reg.shutdownAll(ctx);
    });

    // 9. Template: templates/basic_sky/project.vero + engine:// URI resolution
    RUN_TEST("09_Template_BasicSky", {
        ProjectSystem ps; ps.engineRootDir = ".";
        ECSWorld ecs; aether::Scene sc; std::string err;
        CHECK(ps.loadProject("templates/basic_sky/project.vero", err), "loadProject basic_sky failed: " + err);
        CHECK(ps.loadVScene(ps.project.mainScene, ecs, sc, err), "loadVScene basic_sky failed: " + err);
        CHECK(ecs.entities.size() >= 3, "basic_sky should have >= 3 entities");
        CHECK(sc.env.sky.skyMode == "procedural", "basic_sky should default to procedural sky");
        std::string resolved = ps.resolveProjectPath("engine://dev_materials/vero_grid_blue.vmat");
        CHECK(std::filesystem::exists(resolved), "engine:// URI did not resolve to existing file: " + resolved);
    });

    // 10. Template: templates/first_person/project.vero (5 ticks, Jolt + XPBD + QuickJS, 0 errors)
    RUN_TEST("10_Template_FirstPerson_5Ticks", {
        ProjectSystem ps; ps.engineRootDir = ".";
        ECSWorld ecs; aether::Scene sc; std::string err;
        CHECK(ps.loadProject("templates/first_person/project.vero", err), "loadProject first_person failed: " + err);
        CHECK(ps.loadVScene(ps.project.mainScene, ecs, sc, err), "loadVScene first_person failed: " + err);
        PhysicsWorld pw;
        pw.init(std::make_unique<JoltPhysicsBackend>());
        pw.registerSolver(std::make_unique<XpbdRopeSolver>());
        pw.syncEntities(ecs);
        InputSystem inp; inp.loadFromJson(ps.project.inputActions);
        AudioSystem aud; aud.init(true);
        JsScriptingEngine js;
        js.audio = &aud; js.input = &inp;
        CHECK(js.init(&ecs, &pw), "JS init failed");
        for (int t = 0; t < 5; ++t) {
            inp.beginFrame();
            pw.step(1.0f / 60.0f, ecs);
            js.step(1.0f / 60.0f, [&](const std::string& rel) { return ps.resolveProjectPath(rel); });
            ps.syncEcsToRenderScene(ecs, sc);
        }
        CHECK(js.errorCount == 0, "first_person JS script threw runtime errors");
        js.shutdown(); aud.shutdown(); pw.shutdown();
    });

    // 11. All 8 canonical validation scenes in tests/scenes/
    RUN_TEST("11_ValidationScenes_8of8", {
        ProjectSystem ps; ps.engineRootDir = ".";
        int loaded = 0;
        for (const auto& entry : std::filesystem::directory_iterator("tests/scenes")) {
            if (entry.path().extension() != ".vscene") continue;
            ECSWorld ecs; aether::Scene sc; std::string err;
            CHECK(ps.loadVScene(entry.path().string(), ecs, sc, err), "Failed loading " + entry.path().string() + ": " + err);
            CHECK(!ecs.entities.empty(), "Empty scene: " + entry.path().string());
            loaded++;
        }
        CHECK(loaded == 8, "Expected 8 validation scenes, got " + std::to_string(loaded));
    });

    // 12. QuickJS runtime exception isolation (faulty script never crashes engine)
    RUN_TEST("12_JS_ExceptionIsolation", {
        std::string badScript = "/tmp/vero_bad_script.js";
        { std::ofstream f(badScript); f << "function onUpdate(id, dt) { throw new Error('intentional_test_boom'); }\n"; }
        ECSWorld ecs; PhysicsWorld pw; JsScriptingEngine js;
        auto& e = ecs.createEntity("BadScriptEnt", "ent_bad");
        e.script.enabled = true; e.script.jsPath = badScript;
        CHECK(js.init(&ecs, &pw), "JS init failed");
        js.step(1.0f / 60.0f, [](const std::string& p) { return p; });
        CHECK(js.errorCount == 1, "Expected 1 caught JS exception");
        CHECK(js.slots[e.id].faulted == true, "Faulting script slot should be disabled");
        // Second tick must skip faulted script (errorCount stays 1)
        js.step(1.0f / 60.0f, [](const std::string& p) { return p; });
        CHECK(js.errorCount == 1, "Faulted script should not re-execute until hot-reload");
        js.shutdown();
        std::filesystem::remove(badScript);
    });

    // 13. Physical Camera EV100 & PostProcessToggles bitmask
    RUN_TEST("13_PhysicalCamera_PostToggles", {
        aether::PhysicalCameraSettings pc;
        pc.enabled = true; pc.iso = 100.0f; pc.aperture = 4.0f; pc.shutterSpeed = 1.0f / 125.0f;
        float ev = pc.computeEV100();
        CHECK(ev > 10.5f && ev < 11.5f, "Unexpected EV100 value");
        aether::PostProcessToggles pt;
        pt.bloomEnabled = true; pt.vignetteEnabled = true; pt.filmGrainEnabled = true;
        CHECK(pt.packBitmask() == (1u | 2u | 8u), "PostProcessToggles bitmask mismatch");
    });

    std::cout << "========================================\n";
    std::cout << "VERO v0.6.0 Tests: " << g_pass << " passed, " << g_fail << " failed\n";
    std::cout << "========================================\n";
    return g_fail == 0 ? 0 : 1;
}
