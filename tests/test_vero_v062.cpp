// VERO Engine v0.6.2 — Audit Stabilization Regression Test Suite
#define VERO_AUDIO_IMPLEMENTATION
#include "math_types.hpp"
#include "ecs.hpp"
#include "scene.hpp"
#include "project_system.hpp"
#include "blockout_meshes.hpp"
#include "physics/physics_world.hpp"
#include "physics/xpbd_cloth.hpp"
#include "physics/xpbd_rope.hpp"
#include "scripting_js.hpp"
#include "save_system.hpp"
#include "export_build.hpp"
#include "../modules/csg/csg_module.hpp"
#include "../modules/vehicle_arcade/vehicle_arcade_module.hpp"
#include "../modules/steam_audio/steam_audio_module.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, name) do { \
    if (cond) { std::cout << "[PASS] " << name << "\n"; g_passed++; } \
    else { std::cerr << "[FAIL] " << name << " (line " << __LINE__ << ")\n"; g_failed++; } \
} while (0)

struct NullPhysBackend : vero::IPhysicsBackend {
    bool init() override { return true; }
    void shutdown() override {}
    void syncEntities(vero::ECSWorld&) override {}
    void step(float, vero::ECSWorld&) override {}
    vero::RayHit raycast(const aether::Vec3&, const aether::Vec3&, float) const override { return {}; }
    vero::RayHit sphereCast(const aether::Vec3&, const aether::Vec3&, float, float) const override { return {}; }
    void addForce(uint32_t, const aether::Vec3&) override {}
    void setVelocity(uint32_t, const aether::Vec3&) override {}
};

int main() {
    using namespace vero;
    namespace fs = std::filesystem;

    // 1. GPU struct alignment invariants
    CHECK(sizeof(aether::GpuMaterial) == 80, "GpuMaterial == 80 bytes");
    CHECK(sizeof(aether::GpuObject) == 80, "GpuObject == 80 bytes");
    CHECK(sizeof(aether::SceneUBO) == 432, "SceneUBO == 432 bytes");

    // 2. All 11 Blockout primitives map cleanly to ObjectDef::type (BUG-005)
    {
        ECSWorld ecs;
        aether::Scene scene;
        ProjectSystem proj;
        const std::vector<std::string> shapes = {
            "cube", "plane", "sphere", "cylinder", "cone", "torus",
            "ramp", "stairs", "arch", "pipe", "corner"
        };
        for (const auto& name : shapes) {
            auto& e = ecs.createEntity("Shape_" + name);
            e.meshRenderer.enabled = true;
            e.meshRenderer.primitive = name;
        }
        proj.syncEcsToRenderScene(ecs, scene);
        CHECK(scene.objects.size() == shapes.size(), "All 11 Blockout shapes synced to scene.objects");
        CHECK(scene.objects[0].type == "box", "cube -> box");
        CHECK(scene.objects[1].type == "plane", "plane -> plane");
        CHECK(scene.objects[2].type == "sphere", "sphere -> sphere");
        CHECK(scene.objects[3].type == "cylinder", "cylinder -> cylinder");
        int blockoutMeshCount = 0;
        for (size_t i = 4; i < scene.objects.size(); ++i) {
            if (scene.objects[i].type == shapes[i])
                blockoutMeshCount++;
        }
        CHECK(blockoutMeshCount == 7, "All 7 custom Blockout primitives preserved verbatim for blockout_meshes.hpp");

        // Unchanged scene must not re-dirty scene (BUG-013)
        scene.dirty = false;
        proj.syncEcsToRenderScene(ecs, scene);
        CHECK(!scene.dirty, "Unchanged scene keeps scene.dirty == false (BUG-013)");

        // 3. Changing primitive type updates existing render object (BUG-008)
        ecs.entities[0].meshRenderer.primitive = "sphere";
        ecs.dirty = true;
        proj.syncEcsToRenderScene(ecs, scene);
        CHECK(scene.objects[0].type == "sphere", "Model type change (cube -> sphere) propagates to render object");
    }

    // 4. Multi-entity .vprefab instantiation (BUG-006)
    {
        ECSWorld ecs;
        ProjectSystem proj;
        proj.engineRootDir = "/tmp/vero_engine/engine";
        auto* root = proj.instantiatePrefab("engine://prefabs/door_hinged.vprefab", ecs, "TestDoor", "", nullptr);
        CHECK(root != nullptr && ecs.entities.size() >= 2, "door_hinged.vprefab expands into multi-entity hierarchy");
    }

    // 5. CSG root sync + Welcome Gym JSON round-trip + FreeCam gameMode (BUG-007, BUG-009)
    {
        ECSWorld ecs;
        aether::Scene scene;
        ProjectSystem proj;
        proj.engineRootDir = "/tmp/vero_engine/engine";
        std::string err;
        bool loaded = proj.loadVScene("/tmp/vero_engine/templates/welcome_gym/scenes/main.vscene", ecs, scene, err);
        CHECK(loaded, "Welcome Gym vscene loads cleanly");
        CHECK(scene.gameMode == aether::GameMode::FirstPerson, "Welcome Gym gameMode parsed");

        auto& csgEnt = ecs.createEntity("CsgTestWall");
        csgEnt.csg.enabled = true;
        csgEnt.csg.operation = "Union";
        csgEnt.csg.shape = "CSGBox";
        csgEnt.csg.size = Vec3{4.0f, 3.0f, 0.5f};
        ecs.dirty = true;
        proj.syncEcsToRenderScene(ecs, scene);
        bool foundCsg = false;
        for (const auto& obj : scene.objects) {
            if (obj.name == csgEnt.uid && !obj.type.empty()) foundCsg = true;
        }
        CHECK(foundCsg, "Root CSG entity synced to render scene as mesh (BUG-007)");

        proj.activeGameModeStr = "FreeCam";
        ecs.entities[0].audioSource.enabled = true;
        ecs.entities[0].audioSource.loop = true;
        ecs.entities[0].worldEnv.enabled = true;
        ecs.entities[0].worldEnv.autoExposure = false;
        std::string dumped = proj.serializeVSceneString(ecs);
        CHECK(dumped.find("\"FreeCam\"") != std::string::npos, "Serialized JSON preserves FreeCam gameMode");

        ECSWorld ecs2;
        aether::Scene scene2;
        ProjectSystem proj2;
        proj2.engineRootDir = "/tmp/vero_engine/engine";
        bool reloaded = proj2.loadVSceneFromString(dumped, ecs2, scene2, err);
        CHECK(reloaded && scene2.gameMode == aether::GameMode::FreeCam, "JSON round-trip restores FreeCam gameMode (BUG-009)");
        CHECK(ecs2.entities[0].audioSource.loop == true, "JSON round-trip preserves AudioSource.loop");
        CHECK(ecs2.entities[0].worldEnv.autoExposure == false, "JSON round-trip preserves WorldEnvironment.autoExposure");
    }

    // 6. ExportBuild strict validation (BUG-012)
    {
        ExportBuildOptions badCfg;
        badCfg.engineDir = "/tmp/nonexistent_vero_bin_dir_xyz";
        badCfg.projectDir = "/tmp/nonexistent_vero_proj_dir_xyz";
        badCfg.outputDir = "/tmp/vero_export_fail_test";
        badCfg.projectName = "BadTest";
        auto badRes = exportStandaloneBuild(badCfg);
        CHECK(!badRes.ok, "ExportBuild rejects missing engine/project directories");

        fs::path tmpBin = "/tmp/vero_exp_test_bin";
        fs::path tmpProj = "/tmp/vero_exp_test_proj";
        fs::path tmpOut = "/tmp/vero_exp_test_out";
        fs::remove_all(tmpBin); fs::remove_all(tmpProj); fs::remove_all(tmpOut);
        fs::create_directories(tmpBin); fs::create_directories(tmpProj);
        { std::ofstream(tmpBin / "VeroEngine.exe") << "MZ_DUMMY"; }
        { std::ofstream(tmpProj / "project.vero") << "{\"name\":\"Good\"}"; }

        ExportBuildOptions goodCfg;
        goodCfg.engineDir = tmpBin.string();
        goodCfg.projectDir = tmpProj.string();
        goodCfg.outputDir = tmpOut.string();
        goodCfg.projectName = "Good Game";
        auto goodRes = exportStandaloneBuild(goodCfg);
        CHECK(goodRes.ok && fs::exists(fs::path(goodRes.buildDir) / "VeroEngine.exe") && fs::exists(fs::path(goodRes.buildDir) / "project" / "project.vero"),
              "ExportBuild succeeds on valid dirs and verifies outputs");
        fs::remove_all(tmpBin); fs::remove_all(tmpProj); fs::remove_all(tmpOut);
    }

    // 7. VehicleArcade turnRate in deg/s & SteamAudio honest flag
    {
        VehicleState st;
        CHECK(st.turnRate >= 60.0f && st.turnRate <= 150.0f, "VehicleArcade turnRate calibrated in deg/s");
        SteamAudioModule sa;
        auto prop = sa.evaluatePropagation(Vec3{0,0,0}, Vec3{0,0,5}, true, "concrete");
        CHECK(!prop.usedSteamAudio, "SteamAudio reports honest usedSteamAudio=false without IPL context");
    }

    // 8. XPBD Cloth real normals
    {
        XpbdClothSolver cloth;
        ClothConfig cfg;
        cfg.widthVerts = 4; cfg.heightVerts = 4;
        auto& ci = cloth.createCloth(1, Vec3{0, 2, 0}, cfg);
        ci.particles[5].pos.z += 0.5f;
        XpbdClothSolver::rebuildMesh(ci);
        bool hasNonDefaultNormal = false;
        for (const auto& nm : ci.mesh.normals) {
            if (std::fabs(nm.x) > 0.01f || std::fabs(nm.y) > 0.01f) hasNonDefaultNormal = true;
        }
        CHECK(hasNonDefaultNormal, "XPBD Cloth rebuildMesh computes real deformed normals");
    }

    // 9. QuickJS Input.isKeyJustPressed & Player.setPosition bindings
    {
        ECSWorld ecs;
        PhysicsWorld phys;
        phys.init(std::make_unique<NullPhysBackend>());
        InputSystem inp;
        JsScriptingEngine js;
        js.init(&ecs, &phys);
        js.input = &inp;
        bool teleported = false;
        Vec3 tpPos{0, 0, 0};
        js.playerSetPosFn = [&](const Vec3& p) { teleported = true; tpPos = p; };
        js.syncTimeObject();
        JSValue r = JS_Eval(js.ctx, "Player.setPosition(1, 2, 3); typeof Input.isKeyJustPressed;", 59, "test.js", JS_EVAL_TYPE_GLOBAL);
        const char* s = JS_ToCString(js.ctx, r);
        bool isFn = (s && std::string(s) == "function");
        if (s) JS_FreeCString(js.ctx, s);
        JS_FreeValue(js.ctx, r);
        CHECK(teleported && std::fabs(tpPos.x - 1.0f) < 1e-4f && std::fabs(tpPos.y - 2.0f) < 1e-4f && std::fabs(tpPos.z - 3.0f) < 1e-4f,
              "QuickJS Player.setPosition invokes callback");
        CHECK(isFn, "QuickJS Input.isKeyJustPressed is bound as function");
        js.shutdown();
        phys.shutdown();
    }

    std::cout << "\n=== VERO Engine v0.6.2 Regression Tests: " << g_passed << " passed, " << g_failed << " failed ===\n";
    return g_failed == 0 ? 0 : 1;
}
