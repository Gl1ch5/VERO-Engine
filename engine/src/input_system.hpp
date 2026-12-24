#pragma once
// VERO Engine v0.6.0 — Action-Based Input System (Keyboard + Mouse + XInput + AI Simulation)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "json_lite.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <xinput.h>
#endif

namespace vero {

struct InputActionBinding {
    std::string name;
    std::vector<std::string> keys; // e.g. ["KeyW", "ArrowUp", "GamepadA"]
};

class InputSystem {
public:
    InputSystem() {
        registerDefaultActions();
    }

    void registerDefaultActions() {
        actions_.clear();
        bindAction("MoveForward",  {"KeyW", "ArrowUp"});
        bindAction("MoveBackward", {"KeyS", "ArrowDown"});
        bindAction("MoveLeft",     {"KeyA", "ArrowLeft"});
        bindAction("MoveRight",    {"KeyD", "ArrowRight"});
        bindAction("Jump",         {"Space", "GamepadA"});
        bindAction("Sprint",       {"ShiftLeft", "ShiftRight", "GamepadLB"});
        bindAction("Crouch",       {"ControlLeft", "KeyC", "GamepadB"});
        bindAction("Interact",     {"KeyE", "GamepadX"});
        bindAction("Fire",         {"MouseLeft", "GamepadRT"});
        bindAction("AltFire",      {"MouseRight", "GamepadLT"});
    }

    void bindAction(const std::string& name, const std::vector<std::string>& keys) {
        actions_[name] = {name, keys};
    }

    void loadFromJson(const aether::Json& inputActionsObj) {
        if (!inputActionsObj.isObject()) return;
        for (const auto& kv : inputActionsObj.oval) {
            std::vector<std::string> keys;
            if (kv.second.isArray()) {
                for (const auto& item : kv.second.aval) {
                    if (item.isString()) keys.push_back(item.sval);
                }
            } else if (kv.second.isString()) {
                keys.push_back(kv.second.sval);
            }
            if (!keys.empty()) bindAction(kv.first, keys);
        }
    }

    void beginFrame() {
        prevKeyState_ = keyState_;
        prevActionState_ = actionState_;
        mouseDeltaX_ = 0.0f;
        mouseDeltaY_ = 0.0f;

#ifdef _WIN32
        pollWin32Keyboard();
        pollXInput();
#endif
        // Merge simulated inputs (decaying timers)
        for (auto it = simulatedKeys_.begin(); it != simulatedKeys_.end(); ) {
            keyState_[it->first] = true;
            if (it->second <= 0) it = simulatedKeys_.erase(it);
            else { it->second -= 1; ++it; }
        }

        // Recompute actions
        for (const auto& kv : actions_) {
            bool down = false;
            for (const auto& k : kv.second.keys) {
                auto ki = keyState_.find(k);
                if (ki != keyState_.end() && ki->second) { down = true; break; }
            }
            if (simulatedActions_.count(kv.first)) down = true;
            actionState_[kv.first] = down;
        }
        for (auto it = simulatedActions_.begin(); it != simulatedActions_.end(); ) {
            if (it->second <= 0) it = simulatedActions_.erase(it);
            else { it->second -= 1; ++it; }
        }
    }

    void setKeyState(const std::string& keyName, bool down) {
        keyState_[keyName] = down;
    }

    void addMouseDelta(float dx, float dy) {
        mouseDeltaX_ += dx;
        mouseDeltaY_ += dy;
    }

    // AI / Automated test simulation
    void simulateInput(const std::string& actionOrKey, int frames = 1) {
        int f = std::max(1, frames);
        if (actions_.count(actionOrKey)) {
            simulatedActions_[actionOrKey] = f;
            actionState_[actionOrKey] = true;
        } else {
            simulatedKeys_[actionOrKey] = f;
            keyState_[actionOrKey] = true;
        }
    }

    bool isKeyDown(const std::string& keyName) const {
        auto it = keyState_.find(keyName);
        return it != keyState_.end() && it->second;
    }

    bool isKeyPressed(const std::string& keyName) const {
        bool now = isKeyDown(keyName);
        auto it = prevKeyState_.find(keyName);
        bool prev = (it != prevKeyState_.end() && it->second);
        return now && !prev;
    }

    bool isActionDown(const std::string& action) const {
        auto it = actionState_.find(action);
        return it != actionState_.end() && it->second;
    }

    bool isActionPressed(const std::string& action) const {
        bool now = isActionDown(action);
        auto it = prevActionState_.find(action);
        bool prev = (it != prevActionState_.end() && it->second);
        return now && !prev;
    }

    float getAxis(const std::string& axisName) const {
        if (axisName == "Horizontal" || axisName == "MoveX") {
            float v = (isActionDown("MoveRight") ? 1.0f : 0.0f) - (isActionDown("MoveLeft") ? 1.0f : 0.0f);
            if (std::fabs(gamepadLX_) > 0.15f) v = std::clamp(v + gamepadLX_, -1.0f, 1.0f);
            return v;
        }
        if (axisName == "Vertical" || axisName == "MoveY") {
            float v = (isActionDown("MoveForward") ? 1.0f : 0.0f) - (isActionDown("MoveBackward") ? 1.0f : 0.0f);
            if (std::fabs(gamepadLY_) > 0.15f) v = std::clamp(v + gamepadLY_, -1.0f, 1.0f);
            return v;
        }
        if (axisName == "MouseX") return mouseDeltaX_;
        if (axisName == "MouseY") return mouseDeltaY_;
        return 0.0f;
    }

    const std::map<std::string, InputActionBinding>& getActions() const { return actions_; }

private:
#ifdef _WIN32
    void pollWin32Keyboard() {
        auto chk = [&](const char* name, int vk) {
            keyState_[name] = (GetAsyncKeyState(vk) & 0x8000) != 0;
        };
        chk("KeyW", 'W'); chk("KeyA", 'A'); chk("KeyS", 'S'); chk("KeyD", 'D');
        chk("KeyE", 'E'); chk("KeyQ", 'Q'); chk("KeyC", 'C'); chk("KeyR", 'R');
        chk("KeyF", 'F'); chk("Space", VK_SPACE);
        chk("ShiftLeft", VK_LSHIFT); chk("ShiftRight", VK_RSHIFT);
        chk("ControlLeft", VK_LCONTROL);
        chk("ArrowUp", VK_UP); chk("ArrowDown", VK_DOWN);
        chk("ArrowLeft", VK_LEFT); chk("ArrowRight", VK_RIGHT);
        chk("MouseLeft", VK_LBUTTON); chk("MouseRight", VK_RBUTTON);
    }

    void pollXInput() {
        using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
        static XInputGetStateFn fn = nullptr;
        static bool tried = false;
        if (!tried) {
            tried = true;
            HMODULE mod = LoadLibraryA("xinput1_4.dll");
            if (!mod) mod = LoadLibraryA("xinput9_1_0.dll");
            if (mod) fn = reinterpret_cast<XInputGetStateFn>(GetProcAddress(mod, "XInputGetState"));
        }
        if (!fn) return;
        XINPUT_STATE st{};
        if (fn(0, &st) == ERROR_SUCCESS) {
            gamepadLX_ = std::clamp(st.Gamepad.sThumbLX / 32767.0f, -1.0f, 1.0f);
            gamepadLY_ = std::clamp(st.Gamepad.sThumbLY / 32767.0f, -1.0f, 1.0f);
            keyState_["GamepadA"]  = (st.Gamepad.wButtons & XINPUT_GAMEPAD_A) != 0;
            keyState_["GamepadB"]  = (st.Gamepad.wButtons & XINPUT_GAMEPAD_B) != 0;
            keyState_["GamepadX"]  = (st.Gamepad.wButtons & XINPUT_GAMEPAD_X) != 0;
            keyState_["GamepadY"]  = (st.Gamepad.wButtons & XINPUT_GAMEPAD_Y) != 0;
            keyState_["GamepadLB"] = (st.Gamepad.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0;
            keyState_["GamepadRB"] = (st.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0;
            keyState_["GamepadLT"] = st.Gamepad.bLeftTrigger > 64;
            keyState_["GamepadRT"] = st.Gamepad.bRightTrigger > 64;
        }
    }
#endif

    std::map<std::string, InputActionBinding> actions_;
    std::map<std::string, bool> keyState_;
    std::map<std::string, bool> prevKeyState_;
    std::map<std::string, bool> actionState_;
    std::map<std::string, bool> prevActionState_;
    std::map<std::string, int> simulatedKeys_;
    std::map<std::string, int> simulatedActions_;
    float mouseDeltaX_ = 0.0f;
    float mouseDeltaY_ = 0.0f;
    float gamepadLX_ = 0.0f;
    float gamepadLY_ = 0.0f;
};

} // namespace vero
