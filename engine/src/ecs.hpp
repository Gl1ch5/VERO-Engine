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

struct WorldEnvironmentComponent {
    bool enabled = false;
    bool isActive = true;
    std::string venvPath;
    std::string skyMode = "hdri"; // "procedural" | "hdri"
    std::string hdriPath = "engine://hdri/kloofendal_48d_partly_cloudy_puresky_2k.hdr";
    float skyRotation = 0.45f;
    float skyIntensity = 1.20f;
    float backgroundBlur = 0.0f;
    float sunElevation = 36.0f;
    float sunAzimuth = 132.0f;
    float sunIntensity = 4.2f;
    Vec3  sunColor{1.0f, 0.96f, 0.89f};
    float sunAngularSize = 0.54f;
    int   tonemapper = 0; // 0=AgX, 1=ACES, 2=PBR Neutral, 3=Reinhard
    float ev100 = 1.0f;
    bool  autoExposure = true;
    float contrast = 1.0f;
    float saturation = 1.0f;
    std::string lutPath;
    float bloomThreshold = 1.0f;
    float bloomIntensity = 0.08f;
    float bloomRadius = 0.65f;
    float fogDensity = 0.0025f;
    Vec3  fogColor{0.68f, 0.75f, 0.84f};
    float fogHeight = 8.4f;
    float rainIntensity = 0.0f;
    float wetness = 0.0f;
    bool  autoWetness = true;
    Vec3  windDirection{0.7f, 0.0f, 0.7f};
    float windStrength = 1.5f;
    float giStrength = 1.15f;
    int   ptBounces = 3;
    float reflStrength = 1.0f;
};

struct EnvironmentVolumeComponent {
    bool enabled = false;
    Vec3 halfExtents{6.0f, 4.0f, 6.0f};
    std::string venvPath;
    float blendTime = 1.2f;
    float blendDistance = 2.5f;
    int   priority = 0;
};

struct PlayerStartComponent {
    bool enabled = false;
    std::string tag = "default";
    bool isPrimary = true;
};

struct CsgComponent {
    bool enabled = false;
    std::string shape = "CSGBox";        // CSGCombiner, CSGBox, CSGCylinder, CSGSphere, CSGTorus, CSGPolygon
    std::string operation = "Union";     // Union, Subtraction, Intersection
    Vec3  size{2.0f, 2.0f, 2.0f};
    float radius = 1.0f;
    float height = 2.0f;
    int   sides = 16;
    bool  cone = false;
    float innerRadius = 0.35f;
    bool  useCollision = true;
    std::string materialPath = "engine://dev_materials/vero_grid_light.vmat";
    std::string bakedMeshPath;
    bool  dirty = true;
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
    WorldEnvironmentComponent worldEnv;
    EnvironmentVolumeComponent envVolume;
    PlayerStartComponent     playerStart;
    CsgComponent             csg;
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

    // Deep-duplicates an entity and its direct/nested children (used by Alt+Drag and Ctrl+D)
    Entity* duplicateEntity(uint32_t sourceId) {
        Entity* src = findById(sourceId);
        if (!src) return nullptr;
        Entity srcCopy = *src;
        std::string origUid = srcCopy.uid;

        uint32_t newId = nextNumericId++;
        Entity clone = srcCopy;
        clone.id = newId;
        clone.uid = "ent_" + std::to_string(newId);
        clone.name = srcCopy.name + "_Copy";
        entities.push_back(clone);

        std::vector<uint32_t> childIds;
        for (const auto& e : entities) {
            if (e.active && e.parentUid == origUid && e.id != newId) childIds.push_back(e.id);
        }
        for (uint32_t cid : childIds) {
            if (Entity* childClone = duplicateEntity(cid)) {
                childClone->parentUid = clone.uid;
            }
        }
        dirty = true;
        dirtyFlags.setAll();
        return findById(newId);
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
        if (auto* fv = comps->get("FluidVolume")) {
            e.fluidVolume.enabled = true;
            e.fluidVolume.extents = parseVec3(fv->get("extents"), e.fluidVolume.extents);
            if (auto* v = fv->get("resolution")) e.fluidVolume.resolution = v->asInt(256);
            if (auto* v = fv->get("viscosity")) e.fluidVolume.viscosity = float(v->asNum(0.08));
            if (auto* v = fv->get("damping")) e.fluidVolume.damping = float(v->asNum(0.992));
            if (auto* v = fv->get("vorticity")) e.fluidVolume.vorticity = float(v->asNum(1.8));
            if (auto* v = fv->get("flowDir"); v && v->isArray() && v->aval.size() >= 2)
                e.fluidVolume.flowDir = {float(v->aval[0].asNum(0.0)), float(v->aval[1].asNum(0.0))};
        }
        if (auto* bu = comps->get("BuoyancyComponent")) {
            e.buoyancy.enabled = true;
            if (auto* v = bu->get("buoyancyScale")) e.buoyancy.buoyancyScale = float(v->asNum(1.0));
            if (auto* v = bu->get("linearDrag")) e.buoyancy.linearDrag = float(v->asNum(2.4));
            if (auto* v = bu->get("flowDrag")) e.buoyancy.flowDrag = float(v->asNum(1.8));
        }
        if (auto* cl = comps->get("ClothXPBD")) {
            e.cloth.enabled = true;
            if (auto* v = cl->get("widthVerts")) e.cloth.widthVerts = v->asInt(12);
            if (auto* v = cl->get("heightVerts")) e.cloth.heightVerts = v->asInt(10);
            if (auto* v = cl->get("pinTopEdge")) e.cloth.pinTopEdge = v->asBool(true);
            if (auto* v = cl->get("breakTension")) e.cloth.breakTension = float(v->asNum(0.0));
        }
        if (auto* an = comps->get("Animator")) {
            e.animator.enabled = true;
            if (auto* v = an->get("clip")) e.animator.clip = v->asStr("");
            if (auto* v = an->get("speed")) e.animator.speed = float(v->asNum(1.0));
            if (auto* v = an->get("loop")) e.animator.loop = v->asBool(true);
        }
        if (auto* we = comps->get("WorldEnvironment")) {
            e.worldEnv.enabled = true;
            if (auto* v = we->get("isActive")) e.worldEnv.isActive = v->asBool(true);
            if (auto* v = we->get("venvPath")) e.worldEnv.venvPath = v->asStr("");
            if (auto* v = we->get("skyMode")) e.worldEnv.skyMode = v->asStr("hdri");
            if (auto* v = we->get("hdriPath")) e.worldEnv.hdriPath = v->asStr(e.worldEnv.hdriPath);
            if (auto* v = we->get("skyRotation")) e.worldEnv.skyRotation = float(v->asNum(0.45));
            if (auto* v = we->get("skyIntensity")) e.worldEnv.skyIntensity = float(v->asNum(1.2));
            if (auto* v = we->get("backgroundBlur")) e.worldEnv.backgroundBlur = float(v->asNum(0.0));
            if (auto* v = we->get("sunElevation")) e.worldEnv.sunElevation = float(v->asNum(36.0));
            if (auto* v = we->get("sunAzimuth")) e.worldEnv.sunAzimuth = float(v->asNum(132.0));
            if (auto* v = we->get("sunIntensity")) e.worldEnv.sunIntensity = float(v->asNum(4.2));
            e.worldEnv.sunColor = parseVec3(we->get("sunColor"), e.worldEnv.sunColor);
            if (auto* v = we->get("sunAngularSize")) e.worldEnv.sunAngularSize = float(v->asNum(0.54));
            if (auto* v = we->get("tonemapper")) e.worldEnv.tonemapper = v->asInt(0);
            if (auto* v = we->get("ev100")) e.worldEnv.ev100 = float(v->asNum(1.0));
            if (auto* v = we->get("autoExposure")) e.worldEnv.autoExposure = v->asBool(true);
            if (auto* v = we->get("contrast")) e.worldEnv.contrast = float(v->asNum(1.0));
            if (auto* v = we->get("saturation")) e.worldEnv.saturation = float(v->asNum(1.0));
            if (auto* v = we->get("lutPath")) e.worldEnv.lutPath = v->asStr("");
            if (auto* v = we->get("bloomThreshold")) e.worldEnv.bloomThreshold = float(v->asNum(1.0));
            if (auto* v = we->get("bloomIntensity")) e.worldEnv.bloomIntensity = float(v->asNum(0.08));
            if (auto* v = we->get("bloomRadius")) e.worldEnv.bloomRadius = float(v->asNum(0.65));
            if (auto* v = we->get("fogDensity")) e.worldEnv.fogDensity = float(v->asNum(0.0025));
            e.worldEnv.fogColor = parseVec3(we->get("fogColor"), e.worldEnv.fogColor);
            if (auto* v = we->get("fogHeight")) e.worldEnv.fogHeight = float(v->asNum(8.4));
            if (auto* v = we->get("rainIntensity")) e.worldEnv.rainIntensity = float(v->asNum(0.0));
            if (auto* v = we->get("wetness")) e.worldEnv.wetness = float(v->asNum(0.0));
            if (auto* v = we->get("autoWetness")) e.worldEnv.autoWetness = v->asBool(true);
            e.worldEnv.windDirection = parseVec3(we->get("windDirection"), e.worldEnv.windDirection);
            if (auto* v = we->get("windStrength")) e.worldEnv.windStrength = float(v->asNum(1.5));
            if (auto* v = we->get("giStrength")) e.worldEnv.giStrength = float(v->asNum(1.15));
            if (auto* v = we->get("ptBounces")) e.worldEnv.ptBounces = v->asInt(3);
            if (auto* v = we->get("reflStrength")) e.worldEnv.reflStrength = float(v->asNum(1.0));
        }
        if (auto* ev = comps->get("EnvironmentVolume")) {
            e.envVolume.enabled = true;
            e.envVolume.halfExtents = parseVec3(ev->get("halfExtents"), e.envVolume.halfExtents);
            if (auto* v = ev->get("venvPath")) e.envVolume.venvPath = v->asStr("");
            if (auto* v = ev->get("blendTime")) e.envVolume.blendTime = float(v->asNum(1.2));
            if (auto* v = ev->get("blendDistance")) e.envVolume.blendDistance = float(v->asNum(2.5));
            if (auto* v = ev->get("priority")) e.envVolume.priority = v->asInt(0);
        }
        if (auto* ps = comps->get("PlayerStart")) {
            e.playerStart.enabled = true;
            if (auto* v = ps->get("tag")) e.playerStart.tag = v->asStr("default");
            if (auto* v = ps->get("isPrimary")) e.playerStart.isPrimary = v->asBool(true);
        }
        if (auto* cg = comps->get("CSG")) {
            e.csg.enabled = true;
            if (auto* v = cg->get("shape")) e.csg.shape = v->asStr("CSGBox");
            if (auto* v = cg->get("operation")) e.csg.operation = v->asStr("Union");
            e.csg.size = parseVec3(cg->get("size"), e.csg.size);
            if (auto* v = cg->get("radius")) e.csg.radius = float(v->asNum(1.0));
            if (auto* v = cg->get("height")) e.csg.height = float(v->asNum(2.0));
            if (auto* v = cg->get("sides")) e.csg.sides = v->asInt(16);
            if (auto* v = cg->get("cone")) e.csg.cone = v->asBool(false);
            if (auto* v = cg->get("innerRadius")) e.csg.innerRadius = float(v->asNum(0.35));
            if (auto* v = cg->get("useCollision")) e.csg.useCollision = v->asBool(true);
            if (auto* v = cg->get("material")) e.csg.materialPath = v->asStr(e.csg.materialPath);
            e.csg.dirty = true;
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
              << "\", \"volume\": " << e.audioSource.volume
              << ", \"loop\": " << (e.audioSource.loop ? "true" : "false") << " }";
        }
        if (e.fluidVolume.enabled) {
            o << ",\n" << indent << "    \"FluidVolume\": { \"extents\": " << vec3Json(e.fluidVolume.extents)
              << ", \"resolution\": " << e.fluidVolume.resolution
              << ", \"viscosity\": " << e.fluidVolume.viscosity
              << ", \"damping\": " << e.fluidVolume.damping
              << ", \"vorticity\": " << e.fluidVolume.vorticity
              << ", \"flowDir\": [" << e.fluidVolume.flowDir.x << ", " << e.fluidVolume.flowDir.y << "] }";
        }
        if (e.buoyancy.enabled) {
            o << ",\n" << indent << "    \"BuoyancyComponent\": { \"buoyancyScale\": " << e.buoyancy.buoyancyScale
              << ", \"linearDrag\": " << e.buoyancy.linearDrag << ", \"flowDrag\": " << e.buoyancy.flowDrag << " }";
        }
        if (e.cloth.enabled) {
            o << ",\n" << indent << "    \"ClothXPBD\": { \"widthVerts\": " << e.cloth.widthVerts
              << ", \"heightVerts\": " << e.cloth.heightVerts
              << ", \"pinTopEdge\": " << (e.cloth.pinTopEdge ? "true" : "false")
              << ", \"breakTension\": " << e.cloth.breakTension << " }";
        }
        if (e.worldEnv.enabled) {
            o << ",\n" << indent << "    \"WorldEnvironment\": { \"isActive\": " << (e.worldEnv.isActive ? "true" : "false")
              << ", \"venvPath\": \"" << esc(e.worldEnv.venvPath)
              << "\", \"skyMode\": \"" << esc(e.worldEnv.skyMode)
              << "\", \"hdriPath\": \"" << esc(e.worldEnv.hdriPath)
              << "\", \"skyRotation\": " << e.worldEnv.skyRotation
              << ", \"skyIntensity\": " << e.worldEnv.skyIntensity
              << ", \"sunElevation\": " << e.worldEnv.sunElevation
              << ", \"sunAzimuth\": " << e.worldEnv.sunAzimuth
              << ", \"sunIntensity\": " << e.worldEnv.sunIntensity
              << ", \"tonemapper\": " << e.worldEnv.tonemapper
              << ", \"autoExposure\": " << (e.worldEnv.autoExposure ? "true" : "false")
              << ", \"rainIntensity\": " << e.worldEnv.rainIntensity
              << ", \"wetness\": " << e.worldEnv.wetness << " }";
        }
        if (e.envVolume.enabled) {
            o << ",\n" << indent << "    \"EnvironmentVolume\": { \"halfExtents\": " << vec3Json(e.envVolume.halfExtents)
              << ", \"venvPath\": \"" << esc(e.envVolume.venvPath)
              << "\", \"blendTime\": " << e.envVolume.blendTime
              << ", \"blendDistance\": " << e.envVolume.blendDistance << " }";
        }
        if (e.playerStart.enabled) {
            o << ",\n" << indent << "    \"PlayerStart\": { \"tag\": \"" << esc(e.playerStart.tag)
              << "\", \"isPrimary\": " << (e.playerStart.isPrimary ? "true" : "false") << " }";
        }
        if (e.csg.enabled) {
            o << ",\n" << indent << "    \"CSG\": { \"shape\": \"" << esc(e.csg.shape)
              << "\", \"operation\": \"" << esc(e.csg.operation)
              << "\", \"size\": " << vec3Json(e.csg.size)
              << ", \"radius\": " << e.csg.radius << ", \"height\": " << e.csg.height
              << ", \"sides\": " << e.csg.sides << ", \"cone\": " << (e.csg.cone ? "true" : "false")
              << ", \"useCollision\": " << (e.csg.useCollision ? "true" : "false")
              << ", \"material\": \"" << esc(e.csg.materialPath) << "\" }";
        }
        o << "\n" << indent << "  }\n";
        o << indent << "}";
        return o.str();
    }
};

} // namespace vero
