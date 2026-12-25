// VERO Engine v0.6.1 — Automated Integration & Headless Smoke-Test Suite
#define VERO_AUDIO_IMPLEMENTATION
#include "math_types.hpp"
#include "ecs.hpp"
#include "scene.hpp"
#include "project_system.hpp"
#include "blockout_meshes.hpp"
#include "physics/jolt_backend.hpp"
#include "physics/xpbd_rope.hpp"
#include "physics/xpbd_cloth.hpp"
#include "scripting_js.hpp"
#include "sequencer.hpp"
#include "save_system.hpp"
#include "export_build.hpp"
#include "module.hpp"
#include "../modules/csg/csg_module.hpp"
#include "../modules/fluid_sim/fluid_sim_module.hpp"
#include "../modules/steam_audio/steam_audio_module.hpp"
#include "../modules/weather/weather_module.hpp"
#include "../modules/physics_grabber/physics_grabber_module.hpp"

#include <cassert>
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

int main() {
    using namespace vero;

    // 1. Strict GPU alignment check: GpuMaterial MUST remain 80 bytes
    CHECK(sizeof(aether::GpuMaterial) == 80, "GpuMaterial stays strictly 80 bytes (acoustic/surfaceType CPU-only)");
    CHECK(sizeof(aether::GpuObject) == 80, "GpuObject stays 80 bytes");
    CHECK(sizeof(aether::SceneUBO) == 432, "SceneUBO stays 432 bytes");

    // 2. FluidSimModule + BuoyancyComponent
    FluidSimModule fluid;
    FluidVolumeConfig fcfg{};
    fcfg.center = {0, 0.5f, 0};
    fcfg.extents = {8, 1.5f, 8};
    auto& vol = fluid.createOrUpdateVolume(1, fcfg);
    vol.stampObstacleBox({3, 0.5f, 0}, {1, 1, 1});
    fluid.addWorldImpulse({{0, 2.0f, 0}, 1.0f, 0.8f, {1.2f, 0.0f}, 0.9f});
    ModuleContext mctx{}; mctx.dt = 1.0f / 60.0f;
    for (int i = 0; i < 5; ++i) fluid.onTick(mctx);
    FluidSample fs = fluid.sampleWorld({0, 1.0f, 0});
    CHECK(fs.inside && fs.foam > 0.01f && fs.reactiveMask > 0.01f, "FluidVolume advection/impulses/foam/ReactiveMask");
    BuoyancyConfig bcfg{};
    BuoyancyResult br = fluid.computeBuoyancy({0, 1.2f, 0}, {0.5f, 0.5f, 0.5f}, {0, -1.0f, 0}, 15.0f, bcfg);
    CHECK(br.inWater && br.totalForce.y > 100.0f && br.submergedFraction > 0.2f, "BuoyancyComponent multi-point upward force");

    // 3. SteamAudioModule fallback + CPU acoustic occlusion + ImpactAudio
    SteamAudioModule steamAudio;
    steamAudio.onInit(mctx);
    steamAudio.registerMaterialAcoustic("concrete_wall", {{0.1f, 0.2f, 0.4f}, 0.08f, "concrete"});
    steamAudio.syncStaticGeometry(1200, 240.0f);
    auto propOpen = steamAudio.evaluatePropagation({0, 1.7f, 0}, {5, 1.7f, 0}, false);
    auto propOcc  = steamAudio.evaluatePropagation({0, 1.7f, 0}, {5, 1.7f, 0}, true, "concrete_wall");
    CHECK(propOcc.directGain < propOpen.directGain && propOcc.reverbWet > 0.0f, "SteamAudio occlusion/transmission & reverb fallback");
    std::string playedClip;
    steamAudio.onPlayImpactClip = [&](const std::string& clip, Vec3, float, float) { playedClip = clip; };
    steamAudio.handleContactImpact({{0, 1, 0}, 5.5f, "metal", "concrete", false});
    CHECK(playedClip == "impact_metal", "ImpactAudio surface-pair sound routing");

    // 4. WeatherModule rain, auto-wetness & FluidVolume ripples
    WeatherModule weather;
    weather.fluidModule = &fluid;
    weather.onInit(mctx);
    weather.settings.rainIntensity = 0.8f;
    weather.settings.wetness = 0.0f;
    for (int i = 0; i < 30; ++i) weather.onTick(mctx);
    CHECK(weather.settings.wetness > 0.01f && weather.getWindVector().x > 0.0f, "WeatherModule auto-wetness, wind & rain ripples");

    // 5. XPBD Cloth + breakTension tearing
    XpbdClothSolver cloth;
    ClothConfig ccfg{};
    ccfg.widthVerts = 8; ccfg.heightVerts = 6; ccfg.breakTension = 0.05f;
    auto& ci = cloth.createCloth(10, {0, 3, 0}, ccfg);
    cloth.wind = {45.0f, 0.0f, 0.0f};
    for (int i = 0; i < 10; ++i) cloth.stepCloth(ci, 1.0f / 60.0f, 0.0f, float(i) * 0.016f);
    CHECK(!ci.mesh.indices.empty() && ci.tornConstraintCount > 0, "XpbdClothSolver wind simulation & breakTension tearing");

    // 6. PhysicsGrabberModule
    PhysicsGrabberModule grabber;
    Vec3 bodyPos{0, 1.7f, -2.5f}, bodyVel{0, 0, 0}, lastImp{0, 0, 0};
    grabber.raycastFn = [&](Vec3, Vec3, float) { return GrabberRaycastHit{true, 42, bodyPos, 2.5f, 10.0f, true}; };
    grabber.getBodyStateFn = [&](uint32_t, Vec3& p, Vec3& v) { p = bodyPos; v = bodyVel; return true; };
    grabber.setBodyVelFn = [&](uint32_t, Vec3 v) { bodyVel = v; };
    grabber.applyImpulseFn = [&](uint32_t, Vec3 imp) { lastImp = imp; };
    bool grabbed = grabber.tryGrab({0, 1.7f, 0}, {0, 0, -1});
    grabber.updateHold({0, 1.7f, 0}, {0, 0, -1}, 1.0f / 60.0f);
    bool thrown = grabber.throwObject({0, 0, -1}, 15.0f);
    CHECK(grabbed && thrown && lastImp.z < -10.0f && !grabber.isHolding(), "PhysicsGrabber tryGrab/updateHold/throwObject");

    // 7. CSG Module (BSP Subtraction + GLB bake) & All 11 Blockout Primitives
    csg::CsgModule csgMod;
    CHECK(csgMod.onInit(mctx), "CsgModule init via IVeroModule");
    ECSWorld csgEcs;
    auto& wallRef = csgEcs.createEntity("Wall");
    wallRef.csg.enabled = true; wallRef.csg.shape = "CSGBox"; wallRef.csg.operation = "Union"; wallRef.csg.size = {4.0f, 3.5f, 0.4f};
    uint32_t wallId = wallRef.id;
    std::string wallUid = wallRef.uid;
    auto& cut = csgEcs.createEntity("DoorCut");
    cut.parentUid = wallUid;
    cut.csg.enabled = true; cut.csg.shape = "CSGBox"; cut.csg.operation = "Subtraction"; cut.csg.size = {1.3f, 2.4f, 0.8f};
    csgEcs.updateHierarchyTransforms();
    auto baked = csgMod.evaluateHierarchy(csgEcs, *csgEcs.findById(wallId));
    CHECK(baked.vertices.size() >= 24 && baked.indices.size() >= 36, "CSG BSP Subtraction produces valid triangle mesh");
    CHECK(csg::bakeMeshToGlb(baked, "/tmp/test_csg_wall.glb"), "CSG Bake to Static Mesh (.glb) writes valid glTF binary");

    const char* shapes[] = {"Cube","Plane","Sphere","Cylinder","Cone","Torus","Ramp","Stairs","Arch","Pipe","Corner"};
    bool allBlockoutOk = true;
    for (const char* sh : shapes) {
        auto m = blockout::generateBlockoutMesh(sh, {2, 2, 2});
        if (m.vertices.empty() || m.indices.empty()) allBlockoutOk = false;
    }
    CHECK(allBlockoutOk, "All 11 Blockout Primitives generate valid meshes");

    // 8. Alt+Drag / Ctrl+D recursive duplicateEntity + WorldEnvironmentBlender smooth lerp
    size_t beforeCount = csgEcs.entities.size();
    auto* dup = csgEcs.duplicateEntity(wallId);
    CHECK(dup != nullptr && csgEcs.entities.size() == beforeCount + 2, "ECSWorld::duplicateEntity clones entity + child hierarchy");

    aether::EnvironmentDef dayEnv{}, nightEnv{};
    dayEnv.sunIntensity = 4.2f; dayEnv.rainIntensity = 0.0f;
    nightEnv.sunIntensity = 0.2f; nightEnv.rainIntensity = 0.8f;
    aether::WorldEnvironmentBlender blender;
    blender.blendTo(nightEnv, 1.0f);
    blender.step(dayEnv, 0.5f);
    bool midOk = (dayEnv.sunIntensity < 4.0f && dayEnv.rainIntensity > 0.1f);
    blender.step(dayEnv, 0.6f);
    CHECK(midOk && std::fabs(dayEnv.rainIntensity - 0.8f) < 0.02f, "WorldEnvironmentBlender smooth lerp & convergence");

    // 9. CameraSequencer (.vseq JSON + Catmull-Rom + slerp)
    CameraSequencer seq;
    seq.addKeyframe({0.0f, {0, 2, 10}, {0, 0, 0, 1}, 60.0f, 20.0f, 0.0f});
    seq.addKeyframe({2.0f, {5, 4, 5},  {0, 0.38268f, 0, 0.92388f}, 50.0f, 45.0f, 0.6f});
    auto sample = seq.evaluate(1.0f);
    bool savedSeq = seq.saveToFile("/tmp/test_v061.vseq");
    CameraSequencer seq2;
    bool loadedSeq = seq2.loadFromFile("/tmp/test_v061.vseq");
    CHECK(sample.valid && std::fabs(sample.fov - 55.0f) < 0.1f && savedSeq && loadedSeq && seq2.keyframes.size() == 2,
          "CameraSequencer Catmull-Rom/slerp & .vseq round-trip");

    // 10. SaveSystem + QuickJS-ng v0.6.1 bindings & Welcome Gym + prefab scripts validation
    SaveSystem saveSys;
    saveSys.projectName = "TestV061";
    saveSys.customRootDir = "/tmp/vero_test_saves";
    ECSWorld ecs;
    aether::Scene scene;
    JsScriptingEngine js;
    js.saveSystem = &saveSys;
    js.sequencer = &seq;
    js.grabber = &grabber;
    js.fluidSim = &fluid;
    js.weather = &weather;
    CHECK(js.init(&ecs, nullptr), "QuickJS-ng init with v0.6.1 bindings");
    { std::ofstream jf("/tmp/test_v061.js"); jf <<
        "Save.write('slot1', {hp: 95, level: 3});\n"
        "const d = Save.read('slot1');\n"
        "if (!Save.exists('slot1') || d.hp !== 95) throw new Error('Save failed');\n"
        "Fluid.addImpulse(0, 1, 0, 0.5, 0.5);\n"
        "Weather.setRain(0.75);\n"
        "Sequencer.play();\n"; }
    bool jsOk = js.evalFile("/tmp/test_v061.js");
    CHECK(jsOk && saveSys.exists("slot1") && std::fabs(weather.settings.rainIntensity - 0.75f) < 0.01f,
          "QuickJS-ng Save/Fluid/Weather/Sequencer live bindings");
    CHECK(js.evalFile("templates/first_person/scripts/fps_controller.js"), "QuickJS valid: templates/first_person/scripts/fps_controller.js");
    CHECK(js.evalFile("engine/assets/scripts/door_hinged.js"), "QuickJS valid: engine/assets/scripts/door_hinged.js");
    CHECK(js.evalFile("templates/welcome_gym/scripts/world_button.js"), "QuickJS valid: templates/welcome_gym/scripts/world_button.js");
    CHECK(js.evalFile("templates/welcome_gym/scripts/gym_manager.js"), "QuickJS valid: templates/welcome_gym/scripts/gym_manager.js");
    js.shutdown();

    // 11. Export Build utility (excludes .vero/thumbnails/)
    std::filesystem::create_directories("/tmp/vero_test_proj/.vero/thumbnails");
    { std::ofstream f("/tmp/vero_test_proj/.vero/thumbnails/skip.png"); f << "x"; }
    { std::ofstream f("/tmp/vero_test_proj/project.vero"); f << "{\"name\":\"Demo\"}"; }
    auto expRes = exportStandaloneBuild({"/tmp/vero_test_proj", "/tmp/vero_build/out", "/tmp/vero_test_export", "Demo", false});
    CHECK(expRes.ok &&
          std::filesystem::exists("/tmp/vero_test_export/Demo_Build/Play_Demo.bat") &&
          !std::filesystem::exists("/tmp/vero_test_export/Demo_Build/project/.vero/thumbnails/skip.png"),
          "Export Build copies clean package & excludes .vero/thumbnails/");

    // 12. Headless smoke-test across all 4 templates (including Welcome Gym) + all 8 tests/scenes/*.vscene
    ProjectSystem ps;
    ps.engineRootDir = ".";
    std::vector<std::string> smokeScenes = {
        "templates/welcome_gym/scenes/main.vscene",
        "templates/basic_sky/scenes/main.vscene",
        "templates/first_person/scenes/main.vscene",
        "templates/default/scenes/main.vscene",
        "tests/scenes/01_cornell_box.vscene",
        "tests/scenes/02_material_lab.vscene",
        "tests/scenes/03_moving_objects.vscene",
        "tests/scenes/04_physics_playground.vscene",
        "tests/scenes/05_vehicle_test.vscene",
        "tests/scenes/06_glass_room.vscene",
        "tests/scenes/07_night_city.vscene",
        "tests/scenes/08_large_world.vscene"
    };
    int loadedCount = 0;
    for (const auto& sp : smokeScenes) {
        ECSWorld w; aether::Scene sc; std::string err;
        if (ps.loadVScene(sp, w, sc, err)) loadedCount++;
        else std::cerr << "  [ERR] Failed to load " << sp << ": " << err << "\n";
    }
    CHECK(loadedCount == int(smokeScenes.size()), "Headless smoke-test loaded all 4 templates (incl. Welcome Gym) + 8 validation scenes (12/12)");

    std::cout << "\n=== VERO v0.6.1 TEST SUMMARY: " << g_passed << " passed, " << g_failed << " failed ===\n";
    return g_failed == 0 ? 0 : 1;
}
