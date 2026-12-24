#pragma once
// VERO Engine v0.6.0 — Modular Plugin Architecture (IVeroModule + ModuleRegistry)

#include <memory>
#include <string>
#include <vector>
#include "json_lite.hpp"

namespace vero {

class ECSWorld;
class InputSystem;

struct CustomComponentDef {
    std::string typeName;
    std::string description;
    aether::Json defaultSchema;
};

struct ModuleContext {
    ECSWorld* world = nullptr;
    InputSystem* input = nullptr;
    float dt = 0.0f;
    double elapsedTime = 0.0;
};

class IVeroModule {
public:
    virtual ~IVeroModule() = default;
    virtual std::string getName() const = 0;
    virtual std::string getVersion() const = 0;
    virtual std::vector<CustomComponentDef> getCustomComponents() const { return {}; }
    virtual bool onInit(ModuleContext& ctx) { (void)ctx; return true; }
    virtual void onTick(ModuleContext& ctx) { (void)ctx; }
    virtual void onShutdown(ModuleContext& ctx) { (void)ctx; }
};

class ModuleRegistry {
public:
    void registerModule(std::unique_ptr<IVeroModule> mod) {
        if (!mod) return;
        modules_.push_back(std::move(mod));
    }

    bool initAll(ModuleContext& ctx) {
        bool ok = true;
        for (auto& m : modules_) ok &= m->onInit(ctx);
        return ok;
    }

    void tickAll(ModuleContext& ctx) {
        for (auto& m : modules_) m->onTick(ctx);
    }

    void shutdownAll(ModuleContext& ctx) {
        for (auto it = modules_.rbegin(); it != modules_.rend(); ++it) {
            (*it)->onShutdown(ctx);
        }
    }

    const std::vector<std::unique_ptr<IVeroModule>>& getModules() const { return modules_; }

    IVeroModule* findModule(const std::string& name) const {
        for (const auto& m : modules_) {
            if (m->getName() == name) return m.get();
        }
        return nullptr;
    }

private:
    std::vector<std::unique_ptr<IVeroModule>> modules_;
};

} // namespace vero
