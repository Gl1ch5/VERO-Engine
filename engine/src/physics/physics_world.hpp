#pragma once
#include "../ecs.hpp"
#include "../math_types.hpp"
#include <memory>
#include <string>
#include <vector>

namespace vero {

struct RayHit {
    bool hit = false;
    float distance = 0.0f;
    Vec3 point{0.0f, 0.0f, 0.0f};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    uint32_t entityId = 0;
};

class IPhysicsBackend {
public:
    virtual ~IPhysicsBackend() = default;
    virtual bool init() = 0;
    virtual void shutdown() = 0;
    virtual void syncEntities(ECSWorld& ecs) = 0;
    virtual void resetAllBodies() {}
    virtual void step(float dt, ECSWorld& ecs) = 0;
    virtual RayHit raycast(const Vec3& origin, const Vec3& dir, float maxDist) const = 0;
    virtual RayHit sphereCast(const Vec3& origin, const Vec3& dir, float radius, float maxDist) const = 0;
    virtual void addForce(uint32_t entityId, const Vec3& force) = 0;
    virtual void setVelocity(uint32_t entityId, const Vec3& vel) = 0;
};

// Custom solver interface for combining domain-specific solvers (XPBD ropes, custom vehicles, water, destruction)
// with the main Jolt collision world via raycast() and sphereCast().
class ICustomSolver {
public:
    virtual ~ICustomSolver() = default;
    virtual const char* name() const = 0;
    virtual void step(float dt, ECSWorld& ecs, IPhysicsBackend& collisionWorld) = 0;
};

class PhysicsWorld {
public:
    std::unique_ptr<IPhysicsBackend> backend;
    std::vector<std::unique_ptr<ICustomSolver>> customSolvers;
    bool initialized = false;

    bool init(std::unique_ptr<IPhysicsBackend> primaryBackend) {
        backend = std::move(primaryBackend);
        if (!backend) return false;
        initialized = backend->init();
        return initialized;
    }

    void registerSolver(std::unique_ptr<ICustomSolver> solver) {
        if (solver) customSolvers.push_back(std::move(solver));
    }

    template <typename T>
    T* getSolver() {
        for (auto& s : customSolvers) {
            if (auto* p = dynamic_cast<T*>(s.get())) return p;
        }
        return nullptr;
    }

    void syncEntities(ECSWorld& ecs) {
        if (initialized && backend) backend->syncEntities(ecs);
    }

    void resetAllBodies() {
        if (initialized && backend) backend->resetAllBodies();
    }

    void step(float dt, ECSWorld& ecs) {
        if (!initialized || !backend || dt <= 0.0f) return;
        float clampedDt = std::min(dt, 1.0f / 30.0f);
        backend->syncEntities(ecs);
        backend->step(clampedDt, ecs);
        for (auto& solver : customSolvers) {
            solver->step(clampedDt, ecs, *backend);
        }
    }

    RayHit raycast(const Vec3& origin, const Vec3& dir, float maxDist) const {
        if (!initialized || !backend) return {};
        return backend->raycast(origin, dir, maxDist);
    }

    RayHit sphereCast(const Vec3& origin, const Vec3& dir, float radius, float maxDist) const {
        if (!initialized || !backend) return {};
        return backend->sphereCast(origin, dir, radius, maxDist);
    }

    void addForce(uint32_t entityId, const Vec3& force) {
        if (initialized && backend) backend->addForce(entityId, force);
    }

    void setVelocity(uint32_t entityId, const Vec3& vel) {
        if (initialized && backend) backend->setVelocity(entityId, vel);
    }

    void shutdown() {
        customSolvers.clear();
        if (backend) {
            backend->shutdown();
            backend.reset();
        }
        initialized = false;
    }
};

} // namespace vero
