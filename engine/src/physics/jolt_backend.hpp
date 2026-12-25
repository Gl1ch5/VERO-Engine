#pragma once
#include "physics_world.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <iostream>
#include <thread>
#include <unordered_map>

namespace vero {

namespace jolt_layers {
    static constexpr JPH::ObjectLayer NON_MOVING = 0;
    static constexpr JPH::ObjectLayer MOVING     = 1;
    static constexpr JPH::ObjectLayer NUM_LAYERS = 2;

    static constexpr JPH::BroadPhaseLayer BP_NON_MOVING(0);
    static constexpr JPH::BroadPhaseLayer BP_MOVING(1);
    static constexpr uint32_t NUM_BP_LAYERS = 2;
}

class VeroBPLayerInterface final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::BroadPhaseLayer mMap[jolt_layers::NUM_LAYERS];
    VeroBPLayerInterface() {
        mMap[jolt_layers::NON_MOVING] = jolt_layers::BP_NON_MOVING;
        mMap[jolt_layers::MOVING]     = jolt_layers::BP_MOVING;
    }
    JPH::uint GetNumBroadPhaseLayers() const override { return jolt_layers::NUM_BP_LAYERS; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override { return mMap[l]; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer l) const override {
        return (l == jolt_layers::BP_NON_MOVING) ? "NON_MOVING" : "MOVING";
    }
#endif
};

class VeroObjVsBPLayerFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer l1, JPH::BroadPhaseLayer l2) const override {
        if (l1 == jolt_layers::NON_MOVING) return l2 == jolt_layers::BP_MOVING;
        return true;
    }
};

class VeroObjLayerPairFilter final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer l1, JPH::ObjectLayer l2) const override {
        if (l1 == jolt_layers::NON_MOVING) return l2 == jolt_layers::MOVING;
        return true;
    }
};

struct TriggerEvent { uint32_t triggerEntityId = 0; uint32_t otherEntityId = 0; bool entered = true; };

class JoltPhysicsBackend final : public IPhysicsBackend {
public:
    std::unique_ptr<JPH::TempAllocatorImpl> tempAlloc;
    std::unique_ptr<JPH::JobSystemThreadPool> jobSystem;
    VeroBPLayerInterface bpLayerIface;
    VeroObjVsBPLayerFilter objVsBpFilter;
    VeroObjLayerPairFilter objPairFilter;
    JPH::PhysicsSystem physicsSystem;

    std::unordered_map<uint32_t, JPH::BodyID> entityToBody;
    std::unordered_map<uint32_t, uint32_t> bodyRawToEntity;
    std::unordered_map<uint32_t, JPH::Ref<JPH::VehicleConstraint>> entityVehicles;
    bool ready = false;
    std::unordered_map<uint64_t, bool> activeOverlaps;
    std::vector<TriggerEvent> pendingTriggerEvents;

    std::vector<TriggerEvent> pollTriggerEvents() {
        auto out = pendingTriggerEvents;
        pendingTriggerEvents.clear();
        return out;
    }

    static JPH::Vec3 toJph(const Vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
    static JPH::RVec3 toJphR(const Vec3& v) { return JPH::RVec3(v.x, v.y, v.z); }
    static Vec3 fromJph(JPH::RVec3 v) { return Vec3(float(v.GetX()), float(v.GetY()), float(v.GetZ())); }
    static Vec3 fromJph3(JPH::Vec3 v) { return Vec3(v.GetX(), v.GetY(), v.GetZ()); }

    bool init() override {
        static bool joltGlobalInited = false;
        if (!joltGlobalInited) {
            JPH::RegisterDefaultAllocator();
            JPH::Factory::sInstance = new JPH::Factory();
            JPH::RegisterTypes();
            joltGlobalInited = true;
        }
        tempAlloc = std::make_unique<JPH::TempAllocatorImpl>(8 * 1024 * 1024);
        int threads = std::max(1, int(std::thread::hardware_concurrency()) - 1);
        jobSystem = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads);

        const uint32_t maxBodies = 2048;
        const uint32_t numBodyMutexes = 0;
        const uint32_t maxBodyPairs = 4096;
        const uint32_t maxContactConstraints = 2048;
        physicsSystem.Init(maxBodies, numBodyMutexes, maxBodyPairs, maxContactConstraints,
                           bpLayerIface, objVsBpFilter, objPairFilter);
        physicsSystem.SetGravity(JPH::Vec3(0.0f, -9.81f, 0.0f));

        // Ensure a default static floor plane at y=0 exists so dynamic bodies & XPBD ropes always collide
        JPH::BoxShapeSettings floorShape(JPH::Vec3(120.0f, 0.5f, 120.0f));
        JPH::BodyCreationSettings floorSettings(
            floorShape.Create().Get(),
            JPH::RVec3(0.0f, -0.5f, 0.0f),
            JPH::Quat::sIdentity(),
            JPH::EMotionType::Static,
            jolt_layers::NON_MOVING);
        floorSettings.mFriction = 0.7f;
        physicsSystem.GetBodyInterface().CreateAndAddBody(floorSettings, JPH::EActivation::DontActivate);

        ready = true;
        std::cout << "[VERO Physics] Jolt Physics v5.2.0 initialized (" << threads << " worker threads)\n";
        return true;
    }

    void shutdown() override {
        if (!ready) return;
        for (auto& kv : entityVehicles) {
            physicsSystem.RemoveStepListener(kv.second);
            physicsSystem.RemoveConstraint(kv.second);
        }
        entityVehicles.clear();
        entityToBody.clear();
        bodyRawToEntity.clear();
        jobSystem.reset();
        tempAlloc.reset();
        ready = false;
    }

    JPH::ShapeRefC createShapeForEntity(const Entity& e) const {
        if (e.collider.shape == "sphere") {
            float r = std::max(0.05f, e.collider.radius);
            return JPH::SphereShapeSettings(r).Create().Get();
        }
        if (e.collider.shape == "capsule") {
            float r = std::max(0.05f, e.collider.radius);
            float hh = std::max(0.05f, e.collider.halfHeight);
            return JPH::CapsuleShapeSettings(hh, r).Create().Get();
        }
        Vec3 he = e.collider.enabled ? e.collider.halfExtents : (e.transform.scale * 0.5f);
        he.x = std::max(0.05f, std::abs(he.x));
        he.y = std::max(0.05f, std::abs(he.y));
        he.z = std::max(0.05f, std::abs(he.z));
        return JPH::BoxShapeSettings(toJph(he)).Create().Get();
    }

    void resetAllBodies() override {
        if (!ready) return;
        for (auto& kv : entityVehicles) {
            physicsSystem.RemoveStepListener(kv.second);
            physicsSystem.RemoveConstraint(kv.second);
        }
        entityVehicles.clear();
        auto& bi = physicsSystem.GetBodyInterface();
        for (auto& kv : entityToBody) {
            if (bi.IsAdded(kv.second)) bi.RemoveBody(kv.second);
            bi.DestroyBody(kv.second);
        }
        entityToBody.clear();
        bodyRawToEntity.clear();
        activeOverlaps.clear();
        pendingTriggerEvents.clear();
    }

    void syncEntities(ECSWorld& ecs) override {
        if (!ready) return;
        auto& biClean = physicsSystem.GetBodyInterface();
        // BUG-004: Remove bodies for entities that were deleted or deactivated
        std::unordered_map<uint32_t, bool> activePhysIds;
        for (const auto& e : ecs.entities) {
            if (e.active && e.rigidBody.enabled && e.rigidBody.useJolt) activePhysIds[e.id] = true;
        }
        for (auto it = entityToBody.begin(); it != entityToBody.end(); ) {
            if (!activePhysIds.count(it->first)) {
                auto vit = entityVehicles.find(it->first);
                if (vit != entityVehicles.end()) {
                    physicsSystem.RemoveStepListener(vit->second);
                    physicsSystem.RemoveConstraint(vit->second);
                    entityVehicles.erase(vit);
                }
                bodyRawToEntity.erase(it->second.GetIndexAndSequenceNumber());
                if (biClean.IsAdded(it->second)) biClean.RemoveBody(it->second);
                biClean.DestroyBody(it->second);
                it = entityToBody.erase(it);
            } else {
                ++it;
            }
        }
        for (auto& e : ecs.entities) {
            if ((!e.active || !e.rigidBody.enabled) && e.rigidBody.joltBodyId != 0xFFFFFFFFu) {
                e.rigidBody.joltBodyId = 0xFFFFFFFFu;
            }
        }
        auto& bi = physicsSystem.GetBodyInterface();
        for (auto& e : ecs.entities) {
            if (!e.active || !e.rigidBody.enabled || !e.rigidBody.useJolt) continue;
            if (entityToBody.find(e.id) != entityToBody.end()) continue;

            JPH::ShapeRefC shape = createShapeForEntity(e);
            JPH::EMotionType mt = JPH::EMotionType::Static;
            JPH::ObjectLayer layer = jolt_layers::NON_MOVING;
            if (e.rigidBody.motionType == BodyMotionType::Dynamic) {
                mt = JPH::EMotionType::Dynamic;
                layer = jolt_layers::MOVING;
            } else if (e.rigidBody.motionType == BodyMotionType::Kinematic) {
                mt = JPH::EMotionType::Kinematic;
                layer = jolt_layers::MOVING;
            }
            JPH::Quat q(e.transform.rotationQuat.x, e.transform.rotationQuat.y,
                        e.transform.rotationQuat.z, e.transform.rotationQuat.w);
            if (q.LengthSq() < 0.001f) q = JPH::Quat::sIdentity();
            else q = q.Normalized();

            JPH::BodyCreationSettings bcs(shape, toJphR(e.transform.position), q, mt, layer);
            bcs.mFriction = e.rigidBody.friction;
            bcs.mRestitution = e.rigidBody.restitution;
            if (mt == JPH::EMotionType::Dynamic && e.rigidBody.mass > 0.01f) {
                bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                bcs.mMassPropertiesOverride.mMass = e.rigidBody.mass;
            }
            JPH::Body* body = bi.CreateBody(bcs);
            if (!body) continue;
            bi.AddBody(body->GetID(), (mt == JPH::EMotionType::Dynamic) ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
            entityToBody[e.id] = body->GetID();
            bodyRawToEntity[body->GetID().GetIndexAndSequenceNumber()] = e.id;
            e.rigidBody.joltBodyId = body->GetID().GetIndexAndSequenceNumber();

            // Attach Jolt VehicleConstraint if VehicleComponent is enabled
            if (e.vehicle.enabled && mt == JPH::EMotionType::Dynamic) {
                JPH::VehicleConstraintSettings vcs;
                vcs.mUp = JPH::Vec3(0, 1, 0);
                vcs.mForward = JPH::Vec3(0, 0, -1);
                auto* ctrl = new JPH::WheeledVehicleControllerSettings();
                ctrl->mEngine.mMaxTorque = e.vehicle.maxTorque;
                vcs.mController = ctrl;
                const float wx = 0.85f, wz = 1.35f;
                JPH::Vec3 wheelPos[4] = {
                    {-wx, -0.25f, -wz}, {wx, -0.25f, -wz},
                    {-wx, -0.25f,  wz}, {wx, -0.25f,  wz}
                };
                for (int w = 0; w < 4; ++w) {
                    auto* ws = new JPH::WheelSettingsWV();
                    ws->mPosition = wheelPos[w];
                    ws->mRadius = e.vehicle.wheelRadius;
                    ws->mWidth = 0.22f;
                    ws->mSuspensionMaxLength = e.vehicle.suspensionRestLength;
                    ws->mMaxSteerAngle = (w < 2) ? (e.vehicle.maxSteerAngleDeg * 3.14159265f / 180.0f) : 0.0f;
                    vcs.mWheels.push_back(ws);
                }
                JPH::Ref<JPH::VehicleConstraint> vc = new JPH::VehicleConstraint(*body, vcs);
                vc->SetVehicleCollisionTester(new JPH::VehicleCollisionTesterRay(jolt_layers::MOVING));
                physicsSystem.AddConstraint(vc);
                physicsSystem.AddStepListener(vc);
                entityVehicles[e.id] = vc;
            }
        }
    }

    void step(float dt, ECSWorld& ecs) override {
        if (!ready) return;
        // Apply vehicle inputs
        for (auto& e : ecs.entities) {
            if (!e.vehicle.enabled) continue;
            auto it = entityVehicles.find(e.id);
            if (it != entityVehicles.end()) {
                auto* ctrl = static_cast<JPH::WheeledVehicleController*>(it->second->GetController());
                ctrl->SetDriverInput(e.vehicle.throttle, e.vehicle.steer, e.vehicle.brake, 0.0f);
            }
        }

        physicsSystem.Update(dt, 1, tempAlloc.get(), jobSystem.get());

        // Sync dynamic body transforms back into ECS TransformComponent
        auto& bi = physicsSystem.GetBodyInterface();
        for (auto& e : ecs.entities) {
            if (!e.active || !e.rigidBody.enabled || !e.rigidBody.useJolt) continue;
            if (e.rigidBody.motionType != BodyMotionType::Dynamic) continue;
            auto it = entityToBody.find(e.id);
            if (it == entityToBody.end()) continue;
            JPH::RVec3 pos;
            JPH::Quat rot;
            bi.GetPositionAndRotation(it->second, pos, rot);
            e.transform.position = fromJph(pos);
            e.transform.rotationQuat = {rot.GetX(), rot.GetY(), rot.GetZ(), rot.GetW()};
            e.transform.syncEulerFromQuat();
            e.rigidBody.linearVelocity = fromJph3(bi.GetLinearVelocity(it->second));
            e.rigidBody.angularVelocity = fromJph3(bi.GetAngularVelocity(it->second));
        }
    }

    RayHit raycast(const Vec3& origin, const Vec3& dir, float maxDist) const override {
        RayHit out{};
        if (!ready) return out;
        Vec3 d = aether::normalize(dir);
        JPH::RRayCast ray(toJphR(origin), toJph(d * maxDist));
        JPH::RayCastResult res;
        if (physicsSystem.GetNarrowPhaseQuery().CastRay(ray, res)) {
            out.hit = true;
            out.distance = res.mFraction * maxDist;
            out.point = origin + d * out.distance;
            out.normal = Vec3(0.0f, 1.0f, 0.0f);
            auto it = bodyRawToEntity.find(res.mBodyID.GetIndexAndSequenceNumber());
            if (it != bodyRawToEntity.end()) out.entityId = it->second;
        }
        return out;
    }

    RayHit sphereCast(const Vec3& origin, const Vec3& dir, float radius, float maxDist) const override {
        RayHit out{};
        if (!ready) return out;
        float len = aether::length(dir);
        if (len < 1e-6f) return out;
        Vec3 d = dir / len;
        JPH::SphereShape sphere(std::max(0.01f, radius));
        JPH::RShapeCast shapeCast = JPH::RShapeCast::sFromWorldTransform(
            &sphere,
            JPH::Vec3::sReplicate(1.0f),
            JPH::RMat44::sTranslation(toJphR(origin)),
            toJph(d * maxDist));
        JPH::ShapeCastSettings settings;
        JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
        physicsSystem.GetNarrowPhaseQuery().CastShape(shapeCast, settings, JPH::RVec3::sZero(), collector);
        if (collector.HadHit()) {
            out.hit = true;
            out.distance = collector.mHit.mFraction * maxDist;
            out.point = origin + d * out.distance;
            out.normal = aether::normalize(-fromJph3(collector.mHit.mPenetrationAxis));
            auto it = bodyRawToEntity.find(collector.mHit.mBodyID2.GetIndexAndSequenceNumber());
            if (it != bodyRawToEntity.end()) out.entityId = it->second;
        }
        return out;
    }

    void addForce(uint32_t entityId, const Vec3& force) override {
        auto it = entityToBody.find(entityId);
        if (it != entityToBody.end()) {
            physicsSystem.GetBodyInterface().AddForce(it->second, toJph(force));
        }
    }

    void setVelocity(uint32_t entityId, const Vec3& vel) override {
        auto it = entityToBody.find(entityId);
        if (it != entityToBody.end()) {
            physicsSystem.GetBodyInterface().SetLinearVelocity(it->second, toJph(vel));
        }
    }
};

} // namespace vero
