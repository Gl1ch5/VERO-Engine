#pragma once
#include "ecs.hpp"
#include "physics/physics_world.hpp"
#include "quickjs.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>

namespace vero {

struct JsScriptSlot {
    uint32_t entityId = 0;
    std::string fullPath;
    std::filesystem::file_time_type lastWrite{};
    bool loaded = false;
    bool started = false;
};

class JsScriptingEngine {
public:
    JSRuntime* rt = nullptr;
    JSContext* ctx = nullptr;
    ECSWorld* ecs = nullptr;
    PhysicsWorld* physics = nullptr;
    std::function<bool(int)> keyQueryFn;
    std::function<void(const std::string&, const std::string&)> uiEmitFn;

    std::unordered_map<uint32_t, JsScriptSlot> slots;
    float watchAccum = 0.0f;
    uint32_t reloadCount = 0;

    static JsScriptingEngine* getSelf(JSContext* c) {
        return static_cast<JsScriptingEngine*>(JS_GetContextOpaque(c));
    }

    static JSValue js_log_info(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        if (argc > 0) {
            const char* s = JS_ToCString(c, argv[0]);
            if (s) { std::cout << "[VERO JS] " << s << "\n"; JS_FreeCString(c, s); }
        }
        return JS_UNDEFINED;
    }

    static JSValue js_entity_find(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->ecs || argc < 1) return JS_NewInt32(c, 0);
        const char* name = JS_ToCString(c, argv[0]);
        uint32_t id = 0;
        if (name) {
            if (auto* e = self->ecs->findByName(name)) id = e->id;
            else if (auto* e2 = self->ecs->findByUid(name)) id = e2->id;
            JS_FreeCString(c, name);
        }
        return JS_NewUint32(c, id);
    }

    static JSValue js_entity_spawn(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->ecs) return JS_NewInt32(c, 0);
        std::string name = "SpawnedEntity";
        if (argc >= 1) {
            const char* s = JS_ToCString(c, argv[0]);
            if (s) { name = s; JS_FreeCString(c, s); }
        }
        double x = 0, y = 0, z = 0;
        if (argc >= 4) {
            JS_ToFloat64(c, &x, argv[1]);
            JS_ToFloat64(c, &y, argv[2]);
            JS_ToFloat64(c, &z, argv[3]);
        }
        Entity& e = self->ecs->createEntity(name);
        e.transform.position = Vec3(float(x), float(y), float(z));
        e.meshRenderer.enabled = true;
        return JS_NewUint32(c, e.id);
    }

    static JSValue js_entity_destroy(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->ecs || argc < 1) return JS_FALSE;
        uint32_t id = 0;
        JS_ToUint32(c, &id, argv[0]);
        return JS_NewBool(c, self->ecs->destroyById(id));
    }

    static JSValue js_transform_get_pos(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        JSValue obj = JS_NewObject(c);
        uint32_t id = 0;
        if (argc >= 1) JS_ToUint32(c, &id, argv[0]);
        Vec3 p{0, 0, 0};
        if (self && self->ecs) {
            if (auto* e = self->ecs->findById(id)) p = e->transform.position;
        }
        JS_SetPropertyStr(c, obj, "x", JS_NewFloat64(c, p.x));
        JS_SetPropertyStr(c, obj, "y", JS_NewFloat64(c, p.y));
        JS_SetPropertyStr(c, obj, "z", JS_NewFloat64(c, p.z));
        return obj;
    }

    static JSValue js_transform_set_pos(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->ecs || argc < 4) return JS_UNDEFINED;
        uint32_t id = 0;
        double x = 0, y = 0, z = 0;
        JS_ToUint32(c, &id, argv[0]);
        JS_ToFloat64(c, &x, argv[1]);
        JS_ToFloat64(c, &y, argv[2]);
        JS_ToFloat64(c, &z, argv[3]);
        if (auto* e = self->ecs->findById(id)) {
            e->transform.position = Vec3(float(x), float(y), float(z));
            self->ecs->dirty = true;
        }
        return JS_UNDEFINED;
    }

    static JSValue js_input_is_key_down(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        int32_t vk = 0;
        if (argc >= 1) JS_ToInt32(c, &vk, argv[0]);
        bool down = (self && self->keyQueryFn) ? self->keyQueryFn(vk) : false;
        return JS_NewBool(c, down);
    }

    static JSValue js_physics_raycast(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        JSValue obj = JS_NewObject(c);
        RayHit h{};
        if (self && self->physics && argc >= 7) {
            double ox, oy, oz, dx, dy, dz, md;
            JS_ToFloat64(c, &ox, argv[0]); JS_ToFloat64(c, &oy, argv[1]); JS_ToFloat64(c, &oz, argv[2]);
            JS_ToFloat64(c, &dx, argv[3]); JS_ToFloat64(c, &dy, argv[4]); JS_ToFloat64(c, &dz, argv[5]);
            JS_ToFloat64(c, &md, argv[6]);
            h = self->physics->raycast(Vec3(float(ox), float(oy), float(oz)),
                                       Vec3(float(dx), float(dy), float(dz)), float(md));
        }
        JS_SetPropertyStr(c, obj, "hit", JS_NewBool(c, h.hit));
        JS_SetPropertyStr(c, obj, "distance", JS_NewFloat64(c, h.distance));
        JS_SetPropertyStr(c, obj, "entityId", JS_NewUint32(c, h.entityId));
        return obj;
    }

    static JSValue js_physics_add_force(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->physics || argc < 4) return JS_UNDEFINED;
        uint32_t id = 0; double fx = 0, fy = 0, fz = 0;
        JS_ToUint32(c, &id, argv[0]);
        JS_ToFloat64(c, &fx, argv[1]); JS_ToFloat64(c, &fy, argv[2]); JS_ToFloat64(c, &fz, argv[3]);
        self->physics->addForce(id, Vec3(float(fx), float(fy), float(fz)));
        return JS_UNDEFINED;
    }

    static JSValue js_physics_set_vel(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->physics || argc < 4) return JS_UNDEFINED;
        uint32_t id = 0; double vx = 0, vy = 0, vz = 0;
        JS_ToUint32(c, &id, argv[0]);
        JS_ToFloat64(c, &vx, argv[1]); JS_ToFloat64(c, &vy, argv[2]); JS_ToFloat64(c, &vz, argv[3]);
        self->physics->setVelocity(id, Vec3(float(vx), float(vy), float(vz)));
        return JS_UNDEFINED;
    }

    static JSValue js_ui_emit(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (self && self->uiEmitFn && argc >= 2) {
            const char* ev = JS_ToCString(c, argv[0]);
            const char* pl = JS_ToCString(c, argv[1]);
            if (ev && pl) self->uiEmitFn(ev, pl);
            if (ev) JS_FreeCString(c, ev);
            if (pl) JS_FreeCString(c, pl);
        }
        return JS_UNDEFINED;
    }

    bool init(ECSWorld* world, PhysicsWorld* phys) {
        ecs = world;
        physics = phys;
        if (!rt) {
            rt = JS_NewRuntime();
            if (!rt) return false;
        }
        ctx = JS_NewContext(rt);
        if (!ctx) return false;
        JS_SetContextOpaque(ctx, this);

        JSValue global = JS_GetGlobalObject(ctx);

        JSValue logObj = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, logObj, "info", JS_NewCFunction(ctx, js_log_info, "info", 1));
        JS_SetPropertyStr(ctx, logObj, "warn", JS_NewCFunction(ctx, js_log_info, "warn", 1));
        JS_SetPropertyStr(ctx, global, "Log", logObj);

        JSValue entObj = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, entObj, "find", JS_NewCFunction(ctx, js_entity_find, "find", 1));
        JS_SetPropertyStr(ctx, entObj, "spawn", JS_NewCFunction(ctx, js_entity_spawn, "spawn", 4));
        JS_SetPropertyStr(ctx, entObj, "destroy", JS_NewCFunction(ctx, js_entity_destroy, "destroy", 1));
        JS_SetPropertyStr(ctx, global, "Entity", entObj);

        JSValue trObj = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, trObj, "getPosition", JS_NewCFunction(ctx, js_transform_get_pos, "getPosition", 1));
        JS_SetPropertyStr(ctx, trObj, "setPosition", JS_NewCFunction(ctx, js_transform_set_pos, "setPosition", 4));
        JS_SetPropertyStr(ctx, global, "Transform", trObj);

        JSValue inObj = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, inObj, "isKeyDown", JS_NewCFunction(ctx, js_input_is_key_down, "isKeyDown", 1));
        JS_SetPropertyStr(ctx, global, "Input", inObj);

        JSValue phObj = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, phObj, "raycast", JS_NewCFunction(ctx, js_physics_raycast, "raycast", 7));
        JS_SetPropertyStr(ctx, phObj, "addForce", JS_NewCFunction(ctx, js_physics_add_force, "addForce", 4));
        JS_SetPropertyStr(ctx, phObj, "setVelocity", JS_NewCFunction(ctx, js_physics_set_vel, "setVelocity", 4));
        JS_SetPropertyStr(ctx, global, "Physics", phObj);

        JSValue uiObj = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, uiObj, "emit", JS_NewCFunction(ctx, js_ui_emit, "emit", 2));
        JS_SetPropertyStr(ctx, global, "UI", uiObj);

        JS_FreeValue(ctx, global);
        std::cout << "[VERO JS] QuickJS-ng v0.8.0 scripting runtime initialized\n";
        return true;
    }

    bool evalFile(const std::string& path) {
        if (!ctx) return false;
        std::ifstream f(path);
        if (!f) return false;
        std::stringstream ss; ss << f.rdbuf();
        std::string code = ss.str();
        JSValue val = JS_Eval(ctx, code.c_str(), code.size(), path.c_str(), JS_EVAL_TYPE_GLOBAL);
        if (JS_IsException(val)) {
            JSValue ex = JS_GetException(ctx);
            const char* s = JS_ToCString(ctx, ex);
            std::cerr << "[VERO JS] Exception in " << path << ": " << (s ? s : "unknown") << "\n";
            if (s) JS_FreeCString(ctx, s);
            JS_FreeValue(ctx, ex);
            JS_FreeValue(ctx, val);
            return false;
        }
        JS_FreeValue(ctx, val);
        return true;
    }

    void callGlobal(const char* fnName, int argc, JSValue* argv) {
        if (!ctx) return;
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue fn = JS_GetPropertyStr(ctx, global, fnName);
        if (JS_IsFunction(ctx, fn)) {
            JSValue r = JS_Call(ctx, fn, global, argc, argv);
            if (JS_IsException(r)) {
                JSValue ex = JS_GetException(ctx);
                const char* s = JS_ToCString(ctx, ex);
                std::cerr << "[VERO JS] Error in " << fnName << ": " << (s ? s : "unknown") << "\n";
                if (s) JS_FreeCString(ctx, s);
                JS_FreeValue(ctx, ex);
            }
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, fn);
        JS_FreeValue(ctx, global);
    }

    void hotReloadAll() {
        // Recreate JSContext so top-level let/const declarations reload cleanly while ECS state persists
        if (ctx && rt) {
            JS_FreeContext(ctx);
            ctx = nullptr;
            init(ecs, physics);
        }
        for (auto& kv : slots) {
            if (std::filesystem::exists(kv.second.fullPath)) {
                kv.second.lastWrite = std::filesystem::last_write_time(kv.second.fullPath);
                if (evalFile(kv.second.fullPath)) {
                    kv.second.loaded = true;
                    kv.second.started = false;
                    reloadCount++;
                    std::cout << "[VERO JS] Hot-reloaded " << kv.second.fullPath << "\n";
                }
            }
        }
    }

    void step(float dt, const std::function<std::string(const std::string&)>& resolvePath) {
        if (!ctx || !ecs) return;
        watchAccum += dt;
        bool checkDisk = (watchAccum >= 0.4f);
        if (checkDisk) watchAccum = 0.0f;

        for (auto& e : ecs->entities) {
            if (!e.active || !e.script.enabled || e.script.jsPath.empty()) continue;
            auto& slot = slots[e.id];
            if (slot.fullPath.empty()) {
                slot.entityId = e.id;
                slot.fullPath = resolvePath(e.script.jsPath);
            }
            if (!std::filesystem::exists(slot.fullPath)) continue;

            auto mt = std::filesystem::last_write_time(slot.fullPath);
            if (!slot.loaded || (checkDisk && mt != slot.lastWrite)) {
                slot.lastWrite = mt;
                if (evalFile(slot.fullPath)) {
                    bool wasLoaded = slot.loaded;
                    slot.loaded = true;
                    slot.started = false;
                    if (wasLoaded) {
                        reloadCount++;
                        std::cout << "[VERO JS] Auto hot-reloaded " << slot.fullPath << "\n";
                    }
                }
            }
            if (slot.loaded && !slot.started) {
                JSValue args[1] = { JS_NewUint32(ctx, e.id) };
                callGlobal("onStart", 1, args);
                JS_FreeValue(ctx, args[0]);
                slot.started = true;
            }
            if (slot.loaded) {
                JSValue args[2] = { JS_NewUint32(ctx, e.id), JS_NewFloat64(ctx, dt) };
                callGlobal("onUpdate", 2, args);
                JS_FreeValue(ctx, args[0]);
                JS_FreeValue(ctx, args[1]);
            }
        }
    }

    void notifyCollision(uint32_t entA, uint32_t entB) {
        if (!ctx) return;
        JSValue args[2] = { JS_NewUint32(ctx, entA), JS_NewUint32(ctx, entB) };
        callGlobal("onCollision", 2, args);
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }

    void shutdown() {
        slots.clear();
        if (ctx) { JS_FreeContext(ctx); ctx = nullptr; }
        if (rt)  { JS_FreeRuntime(rt);  rt  = nullptr; }
    }
};

} // namespace vero
