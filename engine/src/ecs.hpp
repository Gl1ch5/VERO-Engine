#pragma once
#include "json_lite.hpp"
#include "math_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace vero {

using aether::Vec2;
using aether::Vec3;
using aether::Vec4;
using aether::Mat4;

struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;

    static Quat fromEulerDeg(const Vec3& deg) {
        constexpr float D2R = 3.14159265358979323846f / 180.0f;
        float cx = std::cos(deg.x * D2R * 0.5f), sx = std::sin(deg.x * D2R * 0.5f);
        float cy = std::cos(deg.y * D2R * 0.5f), sy = std::sin(deg.y * D2R * 0.5f);
        float cz = std::cos(deg.z * D2R * 0.5f), sz = std::sin(deg.z * D2R * 0.5f);
        Quat q;
        q.w = cx * cy * cz + sx * sy * sz;
        q.x = sx * cy * cz - cx * sy * sz;
        q.y = cx * sy * cz + sx * cy * sz;
        q.z = cx * cy * sz - sx * sy * cz;
        return q;
    }

    Vec3 toEulerDeg() const {
        constexpr float R2D = 180.0f / 3.14159265358979323846f;
        float sinr_cosp = 2.0f * (w * x + y * z);
        float cosr_cosp = 1.0f - 2.0f * (x * x + y * y);
        float roll = std::atan2(sinr_cosp, cosr_cosp);
        float sinp = std::clamp(2.0f * (w * y - z * x), -1.0f, 1.0f);
        float pitch = std::asin(sinp);
        float siny_cosp = 2.0f * (w * z + x * y);
        float cosy_cosp = 1.0f - 2.0f * (y * y + z * z);
        float yaw = std::atan2(siny_cosp, cosy_cosp);
        return Vec3(roll * R2D, pitch * R2D, yaw * R2D);
    }

    Quat normalized() const {
        float l = std::sqrt(x*x + y*y + z*z + w*w);
        if (l < 1e-6f) return {0, 0, 0, 1};
        return {x/l, y/l, z/l, w/l};
    }

    static Quat mul(const Quat& a, const Quat& b) {
        return {
            a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
            a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
            a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
            a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z
        };
    }

    Vec3 rotateVec(const Vec3& v) const {
        Vec3 qv(x, y, z);
        Vec3 t = aether::cross(qv, v) * 2.0f;
        return v + t * w + aether::cross(qv, t);
    }

    Mat4 toMat4() const {
        Quat q = normalized();
        float xx = q.x*q.x, yy = q.y*q.y, zz = q.z*q.z;
        float xy = q.x*q.y, xz = q.x*q.z, yz = q.y*q.z;
        float wx = q.w*q.x, wy = q.w*q.y, wz = q.w*q.z;
        Mat4 m{};
        m.m[0] = 1.0f - 2.0f*(yy + zz); m.m[4] = 2.0f*(xy - wz);        m.m[8]  = 2.0f*(xz + wy);        m.m[12] = 0.0f;
        m.m[1] = 2.0f*(xy + wz);        m.m[5] = 1.0f - 2.0f*(xx + zz); m.m[9]  = 2.0f*(yz - wx);        m.m[13] = 0.0f;
        m.m[2] = 2.0f*(xz - wy);        m.m[6] = 2.0f*(yz + wx);        m.m[10] = 1.0f - 2.0f*(xx + yy); m.m[14] = 0.0f;
        m.m[3] = 0.0f;                  m.m[7] = 0.0f;                  m.m[11] = 0.0f;                  m.m[15] = 1.0f;
        return m;
    }
};

struct TransformComponent {
    Vec3 position{0.0f, 0.0f, 0.0f};
    Vec3 rotationEulerDeg{0.0f, 0.0f, 0.0f};
    Quat rotationQuat{};
    Vec3 scale{1.0f, 1.0f, 1.0f};

    Vec3 prevPosition{0.0f, 0.0f, 0.0f};
    bool hasPrevPos = false;
    Vec3 worldPosition{0.0f, 0.0f, 0.0f};
    Quat worldRotation{};
    Vec3 worldScale{1.0f, 1.0f, 1.0f};
    Mat4 localMatrix{};
    Mat4 worldMatrix{};

    void syncQuatFromEuler() { rotationQuat = Quat::fromEulerDeg(rotationEulerDeg); }
    void syncEulerFromQuat() { rotationEulerDeg = rotationQuat.toEulerDeg(); }

    Mat4 computeLocalMatrix() const {
        Mat4 r = rotationQuat.toMat4();
        Mat4 m{};
        for (int row = 0; row < 3; ++row) {
            m.m[0*4 + row] = r.m[0*4 + row] * scale.x;
            m.m[1*4 + row] = r.m[1*4 + row] * scale.y;
            m.m[2*4 + row] = r.m[2*4 + row] * scale.z;
        }
        m.m[12] = position.x; m.m[13] = position.y; m.m[14] = position.z; m.m[15] = 1.0f;
        return m;
    }
};

struct MeshRendererComponent {
    bool enabled = false;
    std::string primitive = "box"; // "box", "sphere", "plane", "cylinder", "mesh"
    std::string meshPath;          // relative path to .glb/.gltf
    bool castShadows = true;
    uint32_t tlasMask = 0x01;      // 0x01=opaque, 0x02=water/glass, 0x04=foliage
};

struct MaterialComponent {
    bool enabled = false;
    std::string materialPath; // relative path to .vmat
    std::string materialName; // fallback scene material name
    Vec3 albedo{0.8f, 0.8f, 0.8f};
    float roughness = 0.5f;
    float metallic = 0.0f;
    float ior = 1.45f;
    Vec3 emissive{0.0f, 0.0f, 0.0f};
    float emissiveStrength = 0.0f;
    float transmission = 0.0f;
    float alphaCutoff = 0.0f;
    bool doubleSided = false;
    bool alphaTest = false;
    bool worldUV = false;
    float uvScaleX = 1.0f;
    float uvScaleY = 1.0f;
    std::string albedoTex;
    std::string normalTex;
    std::string roughnessTex;
};

enum class BodyMotionType : int { Static = 0, Dynamic = 1, Kinematic = 2 };

struct RigidBodyComponent {
    bool enabled = false;
    BodyMotionType motionType = BodyMotionType::Static;
    float mass = 1.0f;
    float friction = 0.5f;
    float restitution = 0.2f;
    bool useJolt = true;           // Can be disabled to attach a custom solver
    std::string customSolver;      // Optional custom solver name
    Vec3 linearVelocity{0.0f, 0.0f, 0.0f};
    Vec3 angularVelocity{0.0f, 0.0f, 0.0f};
    uint32_t joltBodyId = 0xFFFFFFFFu;
};

struct ColliderComponent {
    bool enabled = false;
    std::string shape = "box"; // "box", "sphere", "capsule", "mesh"
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    float radius = 0.5f;
    float halfHeight = 0.5f;
    bool isTrigger = false;
};

struct VehicleComponent {
    bool enabled = false;
    float wheelRadius = 0.35f;
    float suspensionRestLength = 0.3f;
    float maxTorque = 450.0f;
    float maxSteerAngleDeg = 32.0f;
    float throttle = 0.0f;
    float steer = 0.0f;
    float brake = 0.0f;
};

struct RopeXPBDComponent {
    bool enabled = false;
    int segmentCount = 16;
    float totalLength = 4.0f;
    float radius = 0.035f;
    float stiffness = 0.98f;
    float breakTension = 0.0f; // 0 = unbreakable
    float bendStiffness = 0.25f;
    int substeps = 12; // 8..16 substeps per frame
    bool pinStart = true;
    bool pinEnd = false;
    std::string pinStartEntityId;
    std::string pinEndEntityId;
    Vec3 endOffset{0.0f, -3.5f, 1.5f};
    uint32_t ropeHandle = 0xFFFFFFFFu;
};

struct LightComponent {
    bool enabled = false;
    std::string lightType = "point"; // "point", "directional", "spot"
    Vec3 color{1.0f, 0.96f, 0.90f};
    float intensity = 8.0f;
    float radius = 12.0f;
};

struct CameraComponent {
    bool enabled = false;
    float fovDeg = 74.0f;
    float nearPlane = 0.05f;
    float farPlane = 200.0f;
    bool isPrimary = false;
};

struct ScriptComponent {
    bool enabled = false;
    std::string jsPath;       // e.g. "scripts/player.js"
    std::string cppClassName; // e.g. "DemoGame"
    bool started = false;
};

struct DecalComponent {
    bool enabled = false;
    Vec3 color{0.18f, 0.18f, 0.18f};
    float opacity = 0.85f;
    float roughness = 0.05f;
    bool isWetPuddle = true;
};

struct ParticleEmitterComponent {
    bool enabled = false;
    int maxParticles = 64;
    float particleSize = 0.045f;
    float opacity = 0.72f;
    Vec3 color{1.0f, 0.95f, 0.85f};
};

struct AudioSourceComponent {
    bool enabled = false;
    std::string clipPath;
    float volume = 1.0f;
    float pitch = 1.0f;
    bool loop = false;
    bool spatial = true;
    bool playOnStart = false;
    float maxDistance = 25.0f;
};


struct FluidVolumeComponent {
    bool enabled = false;
    Vec3 extents{8.0f, 1.5f, 8.0f};
    int resolution = 256;
    float viscosity = 0.08f;
    float damping = 0.992f;
    float vorticity = 1.8f;
    Vec2 flowDir{0.35f, 0.0f};
    Vec3 foamColor{0.94f, 0.97f, 1.0f};
    Vec3 absorption{0.42f, 0.14f, 0.06f};
};

struct BuoyancyComponent {
    bool enabled = false;
    float buoyancyScale = 1.0f;
    float linearDrag = 2.4f;
    float angularDrag = 1.6f;
    float flowDrag = 1.8f;
};

struct ClothXPBDComponent {
    bool enabled = false;
    int widthVerts = 12;
    int heightVerts = 10;
    float widthM = 2.4f;
    float heightM = 1.8f;
    bool pinTopEdge = true;
    float breakTension = 0.0f;
};

struct AnimatorComponent {
    bool enabled = false;
    std::string clip;
    float speed = 1.0f;
    bool loop = true;
    bool playing = true;
    float currentTime = 0.0f;
    float crossfadeTime = 0.25f;
    std::string prevClip;
    float crossfadeProgress = 1.0f;
};

struct Entity {
    uint32_t id = 0;
    std::string uid;      // Stable string ID for JSON/AI/prefab refs (e.g. "ent_crate_01")
    std::string name;
    std::string parentUid;
    std::string prefabPath;
    bool active = true;

    TransformComponent       transform;
    MeshRendererComponent    meshRenderer;
    MaterialComponent        material;
    RigidBodyComponent       rigidBody;
    ColliderComponent        collider;
    VehicleComponent         vehicle;
    RopeXPBDComponent        rope;
    LightComponent           light;
    CameraComponent          camera;
    ScriptComponent          script;
    DecalComponent           decal;
    ParticleEmitterComponent particleEmitter;
    AudioSourceComponent     audioSource;
    FluidVolumeComponent     fluidVolume;
    BuoyancyComponent        buoyancy;
    ClothXPBDComponent       cloth;
    AnimatorComponent        animator;
    bool                     visible = true;
    std::map<std::string, aether::Json> customComponents;
};

struct DirtyFlags {
    bool transformDirty   = true;
    bool materialDirty    = true;
    bool geometryDirty    = true;
    bool lightingDirty    = true;
    bool textureDirty     = true;
    bool tlasDirty        = true;
    bool environmentDirty = true;
    bool historyDirty     = false;

    void setAll() {
        transformDirty = materialDirty = geometryDirty = lightingDirty =
        textureDirty = tlasDirty = environmentDirty = true;
    }
    void clearAll() {
        transformDirty = materialDirty = geometryDirty = lightingDirty =
        textureDirty = tlasDirty = environmentDirty = historyDirty = false;
    }
    bool any() const {
        return transformDirty || materialDirty || geometryDirty || lightingDirty ||
               textureDirty || tlasDirty || environmentDirty;
    }
};

class ECSWorld {
public:
    std::vector<Entity> entities;
    uint32_t nextNumericId = 1;
    bool dirty = true;
    DirtyFlags dirtyFlags;

    void updateHierarchyTransforms() {
        std::unordered_map<std::string, size_t> uidMap;
        uidMap.reserve(entities.size());
        for (size_t i = 0; i < entities.size(); ++i) {
            uidMap[entities[i].uid] = i;
            entities[i].transform.localMatrix = entities[i].transform.computeLocalMatrix();
        }
        std::vector<bool> resolved(entities.size(), false);
        auto resolve = [&](auto& self, size_t idx, int depth) -> void {
            if (resolved[idx] || depth > 32) return;
            Entity& e = entities[idx];
            if (!e.parentUid.empty()) {
                auto it = uidMap.find(e.parentUid);
                if (it != uidMap.end() && it->second != idx) {
                    self(self, it->second, depth + 1);
                    const Entity& p = entities[it->second];
                    e.transform.worldMatrix = Mat4::mul(p.transform.worldMatrix, e.transform.localMatrix);
                    Vec3 scaledLocal(e.transform.position.x * p.transform.worldScale.x,
                                     e.transform.position.y * p.transform.worldScale.y,
                                     e.transform.position.z * p.transform.worldScale.z);
                    e.transform.worldPosition = p.transform.worldPosition + p.transform.worldRotation.rotateVec(scaledLocal);
                    e.transform.worldRotation = Quat::mul(p.transform.worldRotation, e.transform.rotationQuat).normalized();
                    e.transform.worldScale    = Vec3(p.transform.worldScale.x * e.transform.scale.x,
                                                     p.transform.worldScale.y * e.transform.scale.y,
                                                     p.transform.worldScale.z * e.transform.scale.z);
                    resolved[idx] = true;
                    return;
                }
            }
            e.transform.worldMatrix   = e.transform.localMatrix;
            e.transform.worldPosition = e.transform.position;
            e.transform.worldRotation = e.transform.rotationQuat.normalized();
            e.transform.worldScale    = e.transform.scale;
            resolved[idx] = true;
        };
        for (size_t i = 0; i < entities.size(); ++i) resolve(resolve, i, 0);
    }

    void clear() {
        entities.clear();
        nextNumericId = 1;
        dirty = true;
    }

    Entity& createEntity(const std::string& name, const std::string& uid = "") {
        Entity e{};
        e.id = nextNumericId++;
        e.uid = uid.empty() ? ("ent_" + std::to_string(e.id)) : uid;
        e.name = name.empty() ? e.uid : name;
        e.transform.syncQuatFromEuler();
        entities.push_back(e);
        dirty = true;
        return entities.back();
    }

    Entity* findById(uint32_t id) {
        for (auto& e : entities) if (e.id == id) return &e;
        return nullptr;
    }

    Entity* findByUid(const std::string& uid) {
        for (auto& e : entities) if (e.uid == uid) return &e;
        return nullptr;
    }

    Entity* findByName(const std::string& name) {
        for (auto& e : entities) if (e.name == name) return &e;
        return nullptr;
    }

    bool destroyById(uint32_t id) {
        for (size_t i = 0; i < entities.size(); ++i) {
            if (entities[i].id == id) {
                entities.erase(entities.begin() + i);
                dirty = true;
                return true;
            }
        }
        return false;
    }

    bool destroyByUid(const std::string& uid) {
        for (size_t i = 0; i < entities.size(); ++i) {
            if (entities[i].uid == uid) {
                entities.erase(entities.begin() + i);
                dirty = true;
                return true;
            }
        }
        return false;
    }

    static Vec3 parseVec3(const aether::JsonValue* v, Vec3 def) {
        if (!v || !v->isArr() || v->aval.size() < 3) return def;
        return Vec3(float(v->aval[0].asNum(def.x)),
                    float(v->aval[1].asNum(def.y)),
                    float(v->aval[2].asNum(def.z)));
    }

    static void applyJsonToEntity(Entity& e, const aether::JsonValue& j) {
        if (auto* v = j.get("name")) e.name = v->asStr(e.name);
        if (auto* v = j.get("parent")) e.parentUid = v->asStr(e.parentUid);
        if (auto* v = j.get("prefab")) e.prefabPath = v->asStr(e.prefabPath);
        if (auto* v = j.get("active")) e.active = v->asBool(e.active);

        const aether::JsonValue* comps = j.get("components");
        if (!comps || !comps->isObj()) comps = &j;

        if (auto* tr = comps->get("Transform")) {
            e.transform.position = parseVec3(tr->get("position"), e.transform.position);
            e.transform.rotationEulerDeg = parseVec3(tr->get("rotation"), e.transform.rotationEulerDeg);
            e.transform.scale = parseVec3(tr->get("scale"), e.transform.scale);
            e.transform.syncQuatFromEuler();
        }
        if (auto* mr = comps->get("MeshRenderer")) {
            e.meshRenderer.enabled = mr->get("enabled") ? mr->get("enabled")->asBool(true) : true;
            if (auto* v = mr->get("primitive")) e.meshRenderer.primitive = v->asStr(e.meshRenderer.primitive);
            if (auto* v = mr->get("mesh")) e.meshRenderer.meshPath = v->asStr(e.meshRenderer.meshPath);
            if (auto* v = mr->get("castShadows")) e.meshRenderer.castShadows = v->asBool(true);
            if (auto* v = mr->get("tlasMask")) e.meshRenderer.tlasMask = uint32_t(v->asInt(1));
        }
        if (auto* mt = comps->get("Material")) {
            e.material.enabled = mt->get("enabled") ? mt->get("enabled")->asBool(true) : true;
            if (auto* v = mt->get("path")) e.material.materialPath = v->asStr(e.material.materialPath);
            if (auto* v = mt->get("name")) e.material.materialName = v->asStr(e.material.materialName);
            e.material.albedo = parseVec3(mt->get("albedo"), e.material.albedo);
            if (auto* v = mt->get("roughness")) e.material.roughness = float(v->asNum(e.material.roughness));
            if (auto* v = mt->get("metallic")) e.material.metallic = float(v->asNum(e.material.metallic));
            if (auto* v = mt->get("ior")) e.material.ior = float(v->asNum(e.material.ior));
            e.material.emissive = parseVec3(mt->get("emissive"), e.material.emissive);
            if (auto* v = mt->get("emissiveStrength")) e.material.emissiveStrength = float(v->asNum(0.0));
        }
        if (auto* rb = comps->get("RigidBody")) {
            e.rigidBody.enabled = rb->get("enabled") ? rb->get("enabled")->asBool(true) : true;
            if (auto* v = rb->get("motionType")) {
                std::string s = v->asStr("static");
                if (s == "dynamic") e.rigidBody.motionType = BodyMotionType::Dynamic;
                else if (s == "kinematic") e.rigidBody.motionType = BodyMotionType::Kinematic;
                else e.rigidBody.motionType = BodyMotionType::Static;
            }
            if (auto* v = rb->get("mass")) e.rigidBody.mass = float(v->asNum(1.0));
            if (auto* v = rb->get("friction")) e.rigidBody.friction = float(v->asNum(0.5));
            if (auto* v = rb->get("restitution")) e.rigidBody.restitution = float(v->asNum(0.2));
            if (auto* v = rb->get("useJolt")) e.rigidBody.useJolt = v->asBool(true);
            if (auto* v = rb->get("customSolver")) e.rigidBody.customSolver = v->asStr("");
        }
        if (auto* col = comps->get("Collider")) {
            e.collider.enabled = col->get("enabled") ? col->get("enabled")->asBool(true) : true;
            if (auto* v = col->get("shape")) e.collider.shape = v->asStr("box");
            e.collider.halfExtents = parseVec3(col->get("halfExtents"), e.collider.halfExtents);
            if (auto* v = col->get("radius")) e.collider.radius = float(v->asNum(0.5));
            if (auto* v = col->get("halfHeight")) e.collider.halfHeight = float(v->asNum(0.5));
        }
        if (auto* vh = comps->get("Vehicle")) {
            e.vehicle.enabled = vh->get("enabled") ? vh->get("enabled")->asBool(true) : true;
            if (auto* v = vh->get("wheelRadius")) e.vehicle.wheelRadius = float(v->asNum(0.35));
            if (auto* v = vh->get("maxTorque")) e.vehicle.maxTorque = float(v->asNum(450.0));
        }
        if (auto* rp = comps->get("RopeXPBD")) {
            e.rope.enabled = rp->get("enabled") ? rp->get("enabled")->asBool(true) : true;
            if (auto* v = rp->get("segments")) e.rope.segmentCount = std::clamp(v->asInt(16), 4, 64);
            if (auto* v = rp->get("length")) e.rope.totalLength = float(v->asNum(4.0));
            if (auto* v = rp->get("radius")) e.rope.radius = float(v->asNum(0.035));
            if (auto* v = rp->get("substeps")) e.rope.substeps = std::clamp(v->asInt(12), 4, 24);
            if (auto* v = rp->get("pinStart")) e.rope.pinStart = v->asBool(true);
            if (auto* v = rp->get("pinEnd")) e.rope.pinEnd = v->asBool(false);
            if (auto* v = rp->get("pinStartEntity")) e.rope.pinStartEntityId = v->asStr("");
            if (auto* v = rp->get("pinEndEntity")) e.rope.pinEndEntityId = v->asStr("");
            e.rope.endOffset = parseVec3(rp->get("endOffset"), e.rope.endOffset);
        }
        if (auto* lt = comps->get("Light")) {
            e.light.enabled = lt->get("enabled") ? lt->get("enabled")->asBool(true) : true;
            if (auto* v = lt->get("type")) e.light.lightType = v->asStr("point");
            e.light.color = parseVec3(lt->get("color"), e.light.color);
            if (auto* v = lt->get("intensity")) e.light.intensity = float(v->asNum(8.0));
            if (auto* v = lt->get("radius")) e.light.radius = float(v->asNum(12.0));
        }
        if (auto* cam = comps->get("Camera")) {
            e.camera.enabled = cam->get("enabled") ? cam->get("enabled")->asBool(true) : true;
            if (auto* v = cam->get("fov")) e.camera.fovDeg = float(v->asNum(74.0));
            if (auto* v = cam->get("primary")) e.camera.isPrimary = v->asBool(false);
        }
        if (auto* sc = comps->get("Script")) {
            e.script.enabled = sc->get("enabled") ? sc->get("enabled")->asBool(true) : true;
            if (auto* v = sc->get("js")) e.script.jsPath = v->asStr("");
            if (auto* v = sc->get("cppClass")) e.script.cppClassName = v->asStr("");
        }
        if (auto* dc = comps->get("Decal")) {
            e.decal.enabled = dc->get("enabled") ? dc->get("enabled")->asBool(true) : true;
            e.decal.color = parseVec3(dc->get("color"), e.decal.color);
            if (auto* v = dc->get("opacity")) e.decal.opacity = float(v->asNum(0.85));
            if (auto* v = dc->get("roughness")) e.decal.roughness = float(v->asNum(0.05));
            if (auto* v = dc->get("wetPuddle")) e.decal.isWetPuddle = v->asBool(true);
        }
        if (auto* pe = comps->get("ParticleEmitter")) {
            e.particleEmitter.enabled = pe->get("enabled") ? pe->get("enabled")->asBool(true) : true;
            if (auto* v = pe->get("maxParticles")) e.particleEmitter.maxParticles = v->asInt(64);
            if (auto* v = pe->get("size")) e.particleEmitter.particleSize = float(v->asNum(0.045));
        }
        if (auto* au = comps->get("AudioSource")) {
            e.audioSource.enabled = au->get("enabled") ? au->get("enabled")->asBool(true) : true;
            if (auto* v = au->get("clip")) e.audioSource.clipPath = v->asStr("");
            if (auto* v = au->get("volume")) e.audioSource.volume = float(v->asNum(1.0));
            if (auto* v = au->get("loop")) e.audioSource.loop = v->asBool(false);
        }
    }

    static std::string esc(const std::string& s) {
        std::string r;
        for (char c : s) {
            if (c == '"') r += "\\\"";
            else if (c == '\\') r += "\\\\";
            else if (c == '\n') r += "\\n";
            else r += c;
        }
        return r;
    }

    static std::string vec3Json(const Vec3& v) {
        std::ostringstream o;
        o << "[" << v.x << ", " << v.y << ", " << v.z << "]";
        return o.str();
    }

    std::string serializeEntityJson(const Entity& e, const std::string& indent = "    ") const {
        std::ostringstream o;
        o << indent << "{\n";
        o << indent << "  \"id\": \"" << esc(e.uid) << "\",\n";
        o << indent << "  \"name\": \"" << esc(e.name) << "\",\n";
        o << indent << "  \"parent\": \"" << esc(e.parentUid) << "\",\n";
        if (!e.prefabPath.empty())
            o << indent << "  \"prefab\": \"" << esc(e.prefabPath) << "\",\n";
        o << indent << "  \"components\": {\n";
        o << indent << "    \"Transform\": { \"position\": " << vec3Json(e.transform.position)
          << ", \"rotation\": " << vec3Json(e.transform.rotationEulerDeg)
          << ", \"scale\": " << vec3Json(e.transform.scale) << " }";
        if (e.meshRenderer.enabled) {
            o << ",\n" << indent << "    \"MeshRenderer\": { \"primitive\": \"" << esc(e.meshRenderer.primitive)
              << "\", \"mesh\": \"" << esc(e.meshRenderer.meshPath)
              << "\", \"tlasMask\": " << e.meshRenderer.tlasMask << " }";
        }
        if (e.material.enabled) {
            o << ",\n" << indent << "    \"Material\": { \"path\": \"" << esc(e.material.materialPath)
              << "\", \"name\": \"" << esc(e.material.materialName)
              << "\", \"albedo\": " << vec3Json(e.material.albedo)
              << ", \"roughness\": " << e.material.roughness
              << ", \"metallic\": " << e.material.metallic
              << ", \"ior\": " << e.material.ior << " }";
        }
        if (e.rigidBody.enabled) {
            const char* mt = e.rigidBody.motionType == BodyMotionType::Dynamic ? "dynamic"
                           : (e.rigidBody.motionType == BodyMotionType::Kinematic ? "kinematic" : "static");
            o << ",\n" << indent << "    \"RigidBody\": { \"motionType\": \"" << mt
              << "\", \"mass\": " << e.rigidBody.mass
              << ", \"friction\": " << e.rigidBody.friction
              << ", \"restitution\": " << e.rigidBody.restitution
              << ", \"useJolt\": " << (e.rigidBody.useJolt ? "true" : "false") << " }";
        }
        if (e.collider.enabled) {
            o << ",\n" << indent << "    \"Collider\": { \"shape\": \"" << esc(e.collider.shape)
              << "\", \"halfExtents\": " << vec3Json(e.collider.halfExtents)
              << ", \"radius\": " << e.collider.radius << " }";
        }
        if (e.vehicle.enabled) {
            o << ",\n" << indent << "    \"Vehicle\": { \"wheelRadius\": " << e.vehicle.wheelRadius
              << ", \"maxTorque\": " << e.vehicle.maxTorque << " }";
        }
        if (e.rope.enabled) {
            o << ",\n" << indent << "    \"RopeXPBD\": { \"segments\": " << e.rope.segmentCount
              << ", \"length\": " << e.rope.totalLength
              << ", \"radius\": " << e.rope.radius
              << ", \"substeps\": " << e.rope.substeps
              << ", \"pinStart\": " << (e.rope.pinStart ? "true" : "false")
              << ", \"pinEnd\": " << (e.rope.pinEnd ? "true" : "false")
              << ", \"endOffset\": " << vec3Json(e.rope.endOffset) << " }";
        }
        if (e.light.enabled) {
            o << ",\n" << indent << "    \"Light\": { \"type\": \"" << esc(e.light.lightType)
              << "\", \"color\": " << vec3Json(e.light.color)
              << ", \"intensity\": " << e.light.intensity
              << ", \"radius\": " << e.light.radius << " }";
        }
        if (e.camera.enabled) {
            o << ",\n" << indent << "    \"Camera\": { \"fov\": " << e.camera.fovDeg
              << ", \"primary\": " << (e.camera.isPrimary ? "true" : "false") << " }";
        }
        if (e.script.enabled) {
            o << ",\n" << indent << "    \"Script\": { \"js\": \"" << esc(e.script.jsPath)
              << "\", \"cppClass\": \"" << esc(e.script.cppClassName) << "\" }";
        }
        if (e.decal.enabled) {
            o << ",\n" << indent << "    \"Decal\": { \"color\": " << vec3Json(e.decal.color)
              << ", \"opacity\": " << e.decal.opacity
              << ", \"roughness\": " << e.decal.roughness
              << ", \"wetPuddle\": " << (e.decal.isWetPuddle ? "true" : "false") << " }";
        }
        if (e.particleEmitter.enabled) {
            o << ",\n" << indent << "    \"ParticleEmitter\": { \"maxParticles\": " << e.particleEmitter.maxParticles
              << ", \"size\": " << e.particleEmitter.particleSize << " }";
        }
        if (e.audioSource.enabled) {
            o << ",\n" << indent << "    \"AudioSource\": { \"clip\": \"" << esc(e.audioSource.clipPath)
              << "\", \"volume\": " << e.audioSource.volume << " }";
        }
        o << "\n" << indent << "  }\n";
        o << indent << "}";
        return o.str();
    }
};

} // namespace vero
