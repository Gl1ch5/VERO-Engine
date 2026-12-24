#pragma once
#include "ecs.hpp"
#include "logger.hpp"
#include "audio.hpp"
#include "input_system.hpp"
#include "debug_draw.hpp"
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
    bool faulted = false;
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
    uint32_t errorCount = 0;
    AudioSystem* audio = nullptr;
    InputSystem* input = nullptr;
    DebugDraw* debugDraw = nullptr;
    float timeDt = 1.0f / 60.0f;
    double timeElapsed = 0.0;
    float timeScale = 1.0f;
    std::function<bool(const std::string&)> sceneLoadFn;
    std::function<bool()> sceneReloadFn;
    std::function<void(uint32_t, float, float, float)> vehicleInputFn;
    std::function<float(uint32_t)> vehicleSpeedFn;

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


    static JSValue js_log_warn(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        if (argc > 0) {
            const char* s = JS_ToCString(c, argv[0]);
            if (s) { VERO_LOG_WARN("JS", "%s", s); JS_FreeCString(c, s); }
        }
        return JS_UNDEFINED;
    }

    static JSValue js_log_error(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        if (argc > 0) {
            const char* s = JS_ToCString(c, argv[0]);
            if (s) { VERO_LOG_ERROR("JS", "%s", s); JS_FreeCString(c, s); }
        }
        return JS_UNDEFINED;
    }

    static JSValue js_audio_play(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->audio || !self->ecs || argc < 1) return JS_NewBool(c, 0);
        uint32_t id = 0; JS_ToUint32(c, &id, argv[0]);
        auto* e = self->ecs->findById(id);
        if (!e || !e->audioSource.enabled || e->audioSource.clipPath.empty()) return JS_NewBool(c, 0);
        bool ok = e->audioSource.spatial
            ? self->audio->playSound3D(e->audioSource.clipPath, e->transform.position, e->audioSource.volume, e->audioSource.maxDistance, e->audioSource.loop)
            : self->audio->playSound(e->audioSource.clipPath, e->audioSource.volume, e->audioSource.loop);
        return JS_NewBool(c, ok ? 1 : 0);
    }

    static JSValue js_audio_stop(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->audio || !self->ecs || argc < 1) return JS_UNDEFINED;
        uint32_t id = 0; JS_ToUint32(c, &id, argv[0]);
        if (auto* e = self->ecs->findById(id)) {
            if (!e->audioSource.clipPath.empty()) self->audio->stopSound(e->audioSource.clipPath);
        }
        return JS_UNDEFINED;
    }

    static JSValue js_audio_play_oneshot(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->audio || argc < 1) return JS_NewBool(c, 0);
        const char* path = JS_ToCString(c, argv[0]);
        if (!path) return JS_NewBool(c, 0);
        double vol = 1.0;
        if (argc >= 3) JS_ToFloat64(c, &vol, argv[2]);
        bool ok = self->audio->playSound(path, float(vol), false);
        JS_FreeCString(c, path);
        return JS_NewBool(c, ok ? 1 : 0);
    }

    static JSValue js_input_action_pressed(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->input || argc < 1) return JS_NewBool(c, 0);
        const char* name = JS_ToCString(c, argv[0]);
        bool res = name ? self->input->isActionDown(name) : false;
        if (name) JS_FreeCString(c, name);
        return JS_NewBool(c, res ? 1 : 0);
    }

    static JSValue js_input_action_just_pressed(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->input || argc < 1) return JS_NewBool(c, 0);
        const char* name = JS_ToCString(c, argv[0]);
        bool res = name ? self->input->isActionPressed(name) : false;
        if (name) JS_FreeCString(c, name);
        return JS_NewBool(c, res ? 1 : 0);
    }

    static JSValue js_input_get_axis(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->input || argc < 1) return JS_NewFloat64(c, 0.0);
        if (argc == 1) {
            const char* axis = JS_ToCString(c, argv[0]);
            float v = axis ? self->input->getAxis(axis) : 0.0f;
            if (axis) JS_FreeCString(c, axis);
            return JS_NewFloat64(c, v);
        }
        const char* neg = JS_ToCString(c, argv[0]);
        const char* pos = JS_ToCString(c, argv[1]);
        float v = (pos && self->input->isActionDown(pos) ? 1.0f : 0.0f) - (neg && self->input->isActionDown(neg) ? 1.0f : 0.0f);
        if (neg) JS_FreeCString(c, neg);
        if (pos) JS_FreeCString(c, pos);
        return JS_NewFloat64(c, v);
    }

    static JSValue js_scene_load(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->sceneLoadFn || argc < 1) return JS_NewBool(c, 0);
        const char* p = JS_ToCString(c, argv[0]);
        bool ok = p ? self->sceneLoadFn(p) : false;
        if (p) JS_FreeCString(c, p);
        return JS_NewBool(c, ok ? 1 : 0);
    }

    static JSValue js_scene_reload(JSContext* c, JSValueConst, int, JSValueConst*) {
        auto* self = getSelf(c);
        if (!self || !self->sceneReloadFn) return JS_NewBool(c, 0);
        return JS_NewBool(c, self->sceneReloadFn() ? 1 : 0);
    }

    static JSValue js_debug_draw_line(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->debugDraw || argc < 6) return JS_UNDEFINED;
        double x1=0,y1=0,z1=0,x2=0,y2=0,z2=0;
        JS_ToFloat64(c,&x1,argv[0]); JS_ToFloat64(c,&y1,argv[1]); JS_ToFloat64(c,&z1,argv[2]);
        JS_ToFloat64(c,&x2,argv[3]); JS_ToFloat64(c,&y2,argv[4]); JS_ToFloat64(c,&z2,argv[5]);
        self->debugDraw->addLine({float(x1),float(y1),float(z1)}, {float(x2),float(y2),float(z2)});
        return JS_UNDEFINED;
    }

    static JSValue js_debug_draw_box(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->debugDraw || argc < 6) return JS_UNDEFINED;
        double x=0,y=0,z=0,hx=0.5,hy=0.5,hz=0.5;
        JS_ToFloat64(c,&x,argv[0]); JS_ToFloat64(c,&y,argv[1]); JS_ToFloat64(c,&z,argv[2]);
        JS_ToFloat64(c,&hx,argv[3]); JS_ToFloat64(c,&hy,argv[4]); JS_ToFloat64(c,&hz,argv[5]);
        self->debugDraw->addBox({float(x),float(y),float(z)}, {float(hx),float(hy),float(hz)});
        return JS_UNDEFINED;
    }

    static JSValue js_debug_draw_ray(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || !self->debugDraw || argc < 6) return JS_UNDEFINED;
        double ox=0,oy=0,oz=0,dx=0,dy=0,dz=-1,len=2.0;
        JS_ToFloat64(c,&ox,argv[0]); JS_ToFloat64(c,&oy,argv[1]); JS_ToFloat64(c,&oz,argv[2]);
        JS_ToFloat64(c,&dx,argv[3]); JS_ToFloat64(c,&dy,argv[4]); JS_ToFloat64(c,&dz,argv[5]);
        if (argc >= 7) JS_ToFloat64(c,&len,argv[6]);
        self->debugDraw->addRay({float(ox),float(oy),float(oz)}, {float(dx),float(dy),float(dz)}, float(len));
        return JS_UNDEFINED;
    }

    static JSValue js_vehicle_set_input(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || argc < 4) return JS_UNDEFINED;
        uint32_t id = 0; double throttle = 0, brake = 0, steer = 0;
        JS_ToUint32(c, &id, argv[0]);
        JS_ToFloat64(c, &throttle, argv[1]);
        JS_ToFloat64(c, &brake, argv[2]);
        JS_ToFloat64(c, &steer, argv[3]);
        if (self->ecs) {
            if (auto* e = self->ecs->findById(id)) {
                e->vehicle.throttle = float(throttle);
                e->vehicle.brake    = float(brake);
                e->vehicle.steer    = float(steer);
            }
        }
        if (self->vehicleInputFn) self->vehicleInputFn(id, float(throttle), float(brake), float(steer));
        return JS_UNDEFINED;
    }

    static JSValue js_vehicle_get_speed(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* self = getSelf(c);
        if (!self || argc < 1) return JS_NewFloat64(c, 0.0);
        uint32_t id = 0; JS_ToUint32(c, &id, argv[0]);
        float spd = self->vehicleSpeedFn ? self->vehicleSpeedFn(id) : 0.0f;
        return JS_NewFloat64(c, spd);
    }

    void syncTimeObject() {
        if (!ctx) return;
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue tObj = JS_GetPropertyStr(ctx, global, "Time");
        if (JS_IsObject(tObj)) {
            JS_SetPropertyStr(ctx, tObj, "dt", JS_NewFloat64(ctx, timeDt));
            JS_SetPropertyStr(ctx, tObj, "elapsed", JS_NewFloat64(ctx, timeElapsed));
            JS_SetPropertyStr(ctx, tObj, "timeScale", JS_NewFloat64(ctx, timeScale));
        }
        JS_FreeValue(ctx, tObj);
        // Register v0.6.0 Log.warn/error, Audio, Input Actions, Time, Scene, Debug, Vehicle
        {
            JSValue logObj = JS_GetPropertyStr(ctx, global, "Log");
            if (JS_IsObject(logObj)) {
                JS_SetPropertyStr(ctx, logObj, "warn",  JS_NewCFunction(ctx, js_log_warn,  "warn",  1));
                JS_SetPropertyStr(ctx, logObj, "error", JS_NewCFunction(ctx, js_log_error, "error", 1));
            }
            JS_FreeValue(ctx, logObj);

            JSValue inpObj = JS_GetPropertyStr(ctx, global, "Input");
            if (JS_IsObject(inpObj)) {
                JS_SetPropertyStr(ctx, inpObj, "isActionPressed",     JS_NewCFunction(ctx, js_input_action_pressed,      "isActionPressed",     1));
                JS_SetPropertyStr(ctx, inpObj, "isActionJustPressed", JS_NewCFunction(ctx, js_input_action_just_pressed, "isActionJustPressed", 1));
                JS_SetPropertyStr(ctx, inpObj, "getAxis",             JS_NewCFunction(ctx, js_input_get_axis,            "getAxis",             2));
            }
            JS_FreeValue(ctx, inpObj);

            JSValue audObj = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, audObj, "play",        JS_NewCFunction(ctx, js_audio_play,         "play",        1));
            JS_SetPropertyStr(ctx, audObj, "stop",        JS_NewCFunction(ctx, js_audio_stop,         "stop",        1));
            JS_SetPropertyStr(ctx, audObj, "playOneShot", JS_NewCFunction(ctx, js_audio_play_oneshot, "playOneShot", 3));
            JS_SetPropertyStr(ctx, global, "Audio", audObj);

            JSValue timeObj = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, timeObj, "dt",        JS_NewFloat64(ctx, timeDt));
            JS_SetPropertyStr(ctx, timeObj, "elapsed",   JS_NewFloat64(ctx, timeElapsed));
            JS_SetPropertyStr(ctx, timeObj, "timeScale", JS_NewFloat64(ctx, timeScale));
            JS_SetPropertyStr(ctx, global, "Time", timeObj);

            JSValue scnObj = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, scnObj, "load",   JS_NewCFunction(ctx, js_scene_load,   "load",   1));
            JS_SetPropertyStr(ctx, scnObj, "reload", JS_NewCFunction(ctx, js_scene_reload, "reload", 0));
            JS_SetPropertyStr(ctx, global, "Scene", scnObj);

            JSValue dbgObj = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, dbgObj, "drawLine", JS_NewCFunction(ctx, js_debug_draw_line, "drawLine", 6));
            JS_SetPropertyStr(ctx, dbgObj, "drawBox",  JS_NewCFunction(ctx, js_debug_draw_box,  "drawBox",  6));
            JS_SetPropertyStr(ctx, dbgObj, "drawRay",  JS_NewCFunction(ctx, js_debug_draw_ray,  "drawRay",  7));
            JS_SetPropertyStr(ctx, global, "Debug", dbgObj);

            JSValue vehObj = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, vehObj, "setInput", JS_NewCFunction(ctx, js_vehicle_set_input, "setInput", 4));
            JS_SetPropertyStr(ctx, vehObj, "getSpeed", JS_NewCFunction(ctx, js_vehicle_get_speed, "getSpeed", 1));
            JS_SetPropertyStr(ctx, global, "Vehicle", vehObj);
        }

        JS_FreeValue(ctx, global);
    }

    void logJsException(const char* where) {
        errorCount++;
        JSValue ex = JS_GetException(ctx);
        const char* msg = JS_ToCString(ctx, ex);
        JSValue stackVal = JS_GetPropertyStr(ctx, ex, "stack");
        const char* stk = JS_IsUndefined(stackVal) ? nullptr : JS_ToCString(ctx, stackVal);
        VERO_LOG_ERROR("JS", "Exception in %s: %s%s%s",
                       where ? where : "script",
                       msg ? msg : "unknown",
                       stk ? "\n" : "",
                       stk ? stk : "");
        if (stk) JS_FreeCString(ctx, stk);
        if (msg) JS_FreeCString(ctx, msg);
        JS_FreeValue(ctx, stackVal);
        JS_FreeValue(ctx, ex);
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
            logJsException(path.c_str());
            JS_FreeValue(ctx, val);
            return false;
        }
        JS_FreeValue(ctx, val);
        return true;
    }

    bool callGlobal(const char* fnName, int argc, JSValue* argv) {
        if (!ctx) return false;
        bool ok = true;
        JSValue global = JS_GetGlobalObject(ctx);
        JSValue fn = JS_GetPropertyStr(ctx, global, fnName);
        if (JS_IsFunction(ctx, fn)) {
            JSValue r = JS_Call(ctx, fn, global, argc, argv);
            if (JS_IsException(r)) {
                logJsException(fnName);
                ok = false;
            }
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, fn);
        JS_FreeValue(ctx, global);
        return ok;
    }

    void notifyTriggerEnter(uint32_t triggerId, uint32_t otherId) {
        if (!ctx) return;
        JSValue args[2] = { JS_NewUint32(ctx, triggerId), JS_NewUint32(ctx, otherId) };
        callGlobal("onTriggerEnter", 2, args);
        JS_FreeValue(ctx, args[0]); JS_FreeValue(ctx, args[1]);
    }

    void notifyTriggerExit(uint32_t triggerId, uint32_t otherId) {
        if (!ctx) return;
        JSValue args[2] = { JS_NewUint32(ctx, triggerId), JS_NewUint32(ctx, otherId) };
        callGlobal("onTriggerExit", 2, args);
        JS_FreeValue(ctx, args[0]); JS_FreeValue(ctx, args[1]);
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
                    kv.second.faulted = false;
                    reloadCount++;
                    std::cout << "[VERO JS] Hot-reloaded " << kv.second.fullPath << "\n";
                }
            }
        }
    }

    void step(float dt, const std::function<std::string(const std::string&)>& resolvePath) {
        if (!ctx || !ecs) return;
        timeDt = dt * timeScale;
        timeElapsed += timeDt;
        syncTimeObject();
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
            if (slot.faulted && !(checkDisk && mt != slot.lastWrite)) continue;
            if (!slot.loaded || (checkDisk && mt != slot.lastWrite)) {
                slot.lastWrite = mt;
                if (evalFile(slot.fullPath)) {
                    bool wasLoaded = slot.loaded;
                    slot.loaded = true;
                    slot.started = false;
                    slot.faulted = false;
                    if (wasLoaded) {
                        reloadCount++;
                        std::cout << "[VERO JS] Auto hot-reloaded " << slot.fullPath << "\n";
                    }
                }
            }
            if (slot.loaded && !slot.started) {
                JSValue args[1] = { JS_NewUint32(ctx, e.id) };
                if (!callGlobal("onStart", 1, args)) slot.faulted = true;
                JS_FreeValue(ctx, args[0]);
                slot.started = true;
            }
            if (slot.loaded) {
                JSValue args[2] = { JS_NewUint32(ctx, e.id), JS_NewFloat64(ctx, dt) };
                if (!slot.faulted && !callGlobal("onUpdate", 2, args)) slot.faulted = true;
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
