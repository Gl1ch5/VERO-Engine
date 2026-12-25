#pragma once
#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include "json_lite.hpp"
#include "scene.hpp"
#include "ecs.hpp"
#include "project_system.hpp"
#include "ui_bridge.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace aether {

// Lightweight zero-dependency HTTP/JSON-RPC server for AI agents & PS1 Web HUD
// Includes context-safe granular queries (list_objects, inspect_object),
// strict JSON validation, batched commands, deterministic step(dt), and offscreen AOV capture.
class AgentServer {
public:
    Scene* scene = nullptr;
    vero::ECSWorld* ecs = nullptr;
    vero::ProjectSystem* projectSys = nullptr;
    vero::UiBridge* uiBridge = nullptr;
    std::atomic<bool> running{false};
    std::atomic<float> currentFps{0.0f};
    std::atomic<float> currentFrameMs{0.0f};
    std::atomic<uint32_t> renderW{1280};
    std::atomic<uint32_t> renderH{720};
    std::atomic<uint32_t> displayW{1280};
    std::atomic<uint32_t> displayH{720};
    std::atomic<int> dlssMode{1};
    std::atomic<int> reflexMode{2};
    std::atomic<bool> reflexSupported{false};
    std::atomic<bool> dlssRRSupported{false};
    std::atomic<bool> hwRtSupported{false};
    std::atomic<int> reconstructMode{0};
    std::atomic<int> rrPreset{0};
    std::atomic<int> ptSpp{1};
    std::atomic<int> ptBounces{2};

    std::atomic<bool> reloadShadersRequested{false};
    std::atomic<int> requestedDlssMode{-1};
    std::atomic<int> requestedReflexMode{-1};
    std::atomic<int> requestedReconstructMode{-1};
    std::atomic<int> requestedRrPreset{-1};
    std::atomic<int> requestedPtSpp{-1};
    std::atomic<int> requestedPtBounces{-1};
    std::atomic<int> requestedStepFrames{0};
    std::atomic<float> requestedStepDt{0.0166667f};
    std::atomic<uint32_t> requestedStepSeed{1337u};
    std::atomic<bool> stepDone{false};
    std::function<bool(const std::string&, const Json&, Json&)> extendedCommandFn;
    std::mutex customCmdMtx;
    std::map<std::string, std::function<std::string(const std::string&)>> customAddonCommands;

    void registerCustomCommand(const std::string& action, std::function<std::string(const std::string&)> fn) {
        std::lock_guard<std::mutex> lk(customCmdMtx);
        customAddonCommands[action] = std::move(fn);
    }

    std::atomic<bool> screenshotRequested{false};
    std::atomic<int> screenshotPassOverride{-1};
    std::atomic<bool> screenshotReady{false};
    std::mutex shotMtx;
    std::vector<uint8_t> latestBmp;
    std::string gpuName = "Vulkan GPU";
    int port = 7777;

    bool start(Scene* s, const std::string& gpu, int listenPort = 7777) {
        scene = s;
        gpuName = gpu;
        port = listenPort;

        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;

        listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listenSock == INVALID_SOCKET) return false;

        int opt = 1;
        setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(uint16_t(port));

        if (bind(listenSock, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
            closesocket(listenSock);
            listenSock = INVALID_SOCKET;
            return false;
        }
        if (listen(listenSock, 16) == SOCKET_ERROR) {
            closesocket(listenSock);
            listenSock = INVALID_SOCKET;
            return false;
        }

        running = true;
        worker = std::thread([this]() { serveLoop(); });
        std::cout << "[VERO] AI-Agent HTTP/JSON-RPC Server listening on http://127.0.0.1:" << port << "\n";
        std::cout << "[VERO] PS1-Era Web HUD available at http://127.0.0.1:" << port << "/ui\n";
        return true;
    }

    void stop() {
        running = false;
        if (listenSock != INVALID_SOCKET) {
            closesocket(listenSock);
            listenSock = INVALID_SOCKET;
        }
        if (worker.joinable()) worker.join();
        WSACleanup();
    }

private:
    SOCKET listenSock = INVALID_SOCKET;
    std::thread worker;

    static std::string readFileBytes(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f.is_open()) return "";
        std::ostringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }

    static Json vec3Json(const Vec3& v) {
        Json a = Json::array();
        a.aval.push_back(v.x);
        a.aval.push_back(v.y);
        a.aval.push_back(v.z);
        return a;
    }

    static std::string toLower(std::string s) {
        for (char& c : s) c = char(std::tolower((unsigned char)c));
        return s;
    }

    static std::string getQueryParam(const std::string& query, const std::string& key) {
        size_t pos = 0;
        while (pos < query.size()) {
            size_t amp = query.find('&', pos);
            std::string pair = query.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
            size_t eq = pair.find('=');
            if (eq != std::string::npos && pair.substr(0, eq) == key) {
                return pair.substr(eq + 1);
            }
            if (amp == std::string::npos) break;
            pos = amp + 1;
        }
        return "";
    }

    static int parsePassName(const std::string& p) {
        std::string s = toLower(p);
        if (s == "final" || s == "0") return 0;
        if (s == "gi" || s == "rc" || s == "1") return 1;
        if (s == "refl" || s == "reflections" || s == "2") return 2;
        if (s == "gtao" || s == "ao" || s == "3") return 3;
        if (s == "normal" || s == "normals" || s == "4") return 4;
        if (s == "albedo" || s == "5") return 5;
        if (s == "direct" || s == "6") return 6;
        return -1;
    }

    static void sendResponse(SOCKET sock, int code, const std::string& status,
                             const std::string& contentType, const void* data, size_t len) {
        std::ostringstream hdr;
        hdr << "HTTP/1.1 " << code << " " << status << "\r\n"
            << "Content-Type: " << contentType << "\r\n"
            << "Content-Length: " << len << "\r\n"
            << "Access-Control-Allow-Origin: http://127.0.0.1\r\n"
            << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
            << "Access-Control-Allow-Headers: Content-Type\r\n"
            << "Connection: close\r\n\r\n";
        std::string h = hdr.str();
        send(sock, h.data(), int(h.size()), 0);
        if (len > 0 && data) {
            size_t sent = 0;
            const char* p = static_cast<const char*>(data);
            while (sent < len) {
                int n = send(sock, p + sent, int(std::min<size_t>(len - sent, 65536)), 0);
                if (n <= 0) break;
                sent += size_t(n);
            }
        }
    }

    static void sendText(SOCKET sock, int code, const std::string& status,
                         const std::string& contentType, const std::string& body) {
        sendResponse(sock, code, status, contentType, body.data(), body.size());
    }

    Json executeSingleCommand(const Json& cmd) {
        if (!cmd.isObject() || !cmd.has("action") || !cmd["action"].isString()) {
            Json err = Json::object();
            err["ok"] = false;
            err["error"] = "Invalid command schema: 'action' (string) is required.";
            return err;
        }
        std::string act = cmd["action"].asStr();
        if (act == "reloadShaders") {
            reloadShadersRequested = true;
            Json ok = Json::object();
            ok["ok"] = true;
            ok["reloading"] = true;
            return ok;
        }
        if (act == "setDlss") {
            if (!cmd.has("mode") || !cmd["mode"].isNumber()) {
                Json err = Json::object();
                err["ok"] = false;
                err["error"] = "setDlss requires numeric 'mode' (0=Off, 1=Quality, 2=Balanced, 3=Performance).";
                return err;
            }
            int m = std::max(0, std::min(3, int(cmd["mode"].asNum())));
            requestedDlssMode = m;
            Json ok = Json::object();
            ok["ok"] = true;
            ok["dlssMode"] = m;
            return ok;
        }
        if (act == "setPathTrace") {
            if (cmd.has("reconstruct")) requestedReconstructMode = std::max(0, std::min(2, int(cmd["reconstruct"].asNum())));
            if (cmd.has("rrPreset"))    requestedRrPreset        = std::max(0, std::min(3, int(cmd["rrPreset"].asNum())));
            if (cmd.has("spp"))         requestedPtSpp           = std::max(1, std::min(8, int(cmd["spp"].asNum())));
            if (cmd.has("bounces"))     requestedPtBounces       = std::max(1, std::min(4, int(cmd["bounces"].asNum())));
            Json ok = Json::object();
            ok["ok"] = true;
            return ok;
        }
        if (act == "setReflex") {
            if (!cmd.has("mode") || !cmd["mode"].isNumber()) {
                Json err = Json::object();
                err["ok"] = false;
                err["error"] = "setReflex requires numeric 'mode' (0=Off, 1=On, 2=On+Boost).";
                return err;
            }
            int m = std::max(0, std::min(2, int(cmd["mode"].asNum())));
            requestedReflexMode = m;
            Json ok = Json::object();
            ok["ok"] = true;
            ok["reflexMode"] = m;
            return ok;
        }
        if (act == "step") {
            int frames = cmd.has("frames") ? std::max(1, std::min(240, int(cmd["frames"].asNum()))) : 1;
            float dt = cmd.has("dt") ? float(std::max(0.001, std::min(0.1, cmd["dt"].asNum()))) : (1.0f / 60.0f);
            uint32_t seed = cmd.has("seed") ? uint32_t(cmd["seed"].asNum()) : 1337u;
            stepDone = false;
            requestedStepDt = dt;
            requestedStepSeed = seed;
            requestedStepFrames = frames;
            for (int i = 0; i < 300 && !stepDone.load() && running.load(); ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            Json ok = Json::object();
            ok["ok"] = true;
            ok["steppedFrames"] = frames;
            ok["dt"] = dt;
            ok["seed"] = double(seed);
            return ok;
        }
        if (act == "batch" && cmd.has("commands") && cmd["commands"].isArr()) {
            Json results = Json::array();
            bool allOk = true;
            for (const auto& sub : cmd["commands"].aval) {
                Json r = executeSingleCommand(sub);
                if (r.has("ok") && !r["ok"].asBool(true)) allOk = false;
                results.push(r);
            }
            Json ok = Json::object();
            ok["ok"] = allOk;
            ok["results"] = results;
            return ok;
        }
        {
            std::function<std::string(const std::string&)> customFn;
            {
                std::lock_guard<std::mutex> lk(customCmdMtx);
                auto it = customAddonCommands.find(act);
                if (it != customAddonCommands.end()) customFn = it->second;
            }
            if (customFn) {
                try {
                    std::string raw = customFn(cmd.dump());
                    return Json::parse(raw.empty() ? "{\"ok\":true}" : raw);
                } catch (...) {
                    Json r = Json::object();
                    r["ok"] = false;
                    r["error"] = "Custom addon command returned invalid JSON";
                    return r;
                }
            }
        }
        if (extendedCommandFn) {
            Json extResp = Json::object();
            if (extendedCommandFn(act, cmd, extResp)) return extResp;
        }
        return scene->applyCommand(cmd);
    }

    void handleClient(SOCKET client) {
        DWORD timeout = 3000;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));

        std::string req;
        char buf[4096];
        size_t headerEnd = std::string::npos;
        size_t contentLength = 0;

        while (req.size() < 2 * 1024 * 1024) {
            int n = recv(client, buf, sizeof(buf), 0);
            if (n <= 0) break;
            req.append(buf, size_t(n));
            if (headerEnd == std::string::npos) {
                headerEnd = req.find("\r\n\r\n");
                if (headerEnd != std::string::npos) {
                    std::string lower = toLower(req.substr(0, headerEnd));
                    size_t clPos = lower.find("content-length:");
                    if (clPos != std::string::npos) {
                        contentLength = size_t(std::strtoull(lower.c_str() + clPos + 15, nullptr, 10));
                    }
                }
            }
            if (headerEnd != std::string::npos && req.size() >= headerEnd + 4 + contentLength) {
                break;
            }
        }

        if (headerEnd == std::string::npos) {
            closesocket(client);
            return;
        }

        std::string reqLine = req.substr(0, req.find("\r\n"));
        std::istringstream iss(reqLine);
        std::string method, rawPath;
        iss >> method >> rawPath;
        std::string path = rawPath;
        std::string query;
        size_t qPos = rawPath.find('?');
        if (qPos != std::string::npos) {
            path = rawPath.substr(0, qPos);
            query = rawPath.substr(qPos + 1);
        }
        std::string body = req.substr(headerEnd + 4);

        if (method == "OPTIONS") {
            sendText(client, 204, "No Content", "text/plain", "");
            closesocket(client);
            return;
        }

        if (method == "GET" && (path == "/" || path == "/ui" || path == "/ui/hud.html")) {
            std::string html = readFileBytes("ui/hud.html");
            if (html.empty()) html = "<h1>VERO Engine v3.0 API</h1><p>ui/hud.html not found.</p>";
            sendText(client, 200, "OK", "text/html; charset=utf-8", html);
        } else if (method == "GET" && path == "/sdk/aether.js") {
            std::string js = readFileBytes("sdk/aether.js");
            sendText(client, 200, "OK", "application/javascript; charset=utf-8", js);
        } else if (method == "GET" && path.rfind("/fonts/", 0) == 0) {
            std::string fname = path.substr(7);
            if (fname.empty() || fname.find("..") != std::string::npos || fname.find('/') != std::string::npos || fname.find('\\') != std::string::npos || fname.find(':') != std::string::npos) {
                sendText(client, 400, "Bad Request", "text/plain", "Invalid font path");
            } else {
                std::string bytes = readFileBytes("fonts/" + fname);
                if (bytes.empty()) {
                    sendText(client, 404, "Not Found", "text/plain", "Font not found");
                } else {
                    sendResponse(client, 200, "OK", "font/ttf", bytes.data(), bytes.size());
                }
            }
        } else if (method == "GET" && path == "/api/state") {
            // Compact context-safe state (omits full object array unless requested via /api/objects)
            Json st = Json::object();
            st["engine"] = "VERO Engine 4.2 (Pure Path Tracing + HW RT-Cores VK_KHR_ray_query + DLSS RR / SVGF)";
            st["gpu"] = gpuName;
            st["fps"] = double(currentFps.load());
            st["frameMs"] = double(currentFrameMs.load());
            st["renderWidth"] = int(renderW.load());
            st["renderHeight"] = int(renderH.load());
            st["displayWidth"] = int(displayW.load());
            st["displayHeight"] = int(displayH.load());
            st["dlssMode"] = dlssMode.load();
            st["reflexMode"] = reflexMode.load();
            st["reflexSupported"] = reflexSupported.load();
            st["dlssRRSupported"] = dlssRRSupported.load();
            st["hwRtSupported"] = hwRtSupported.load();
            st["rtBackend"] = hwRtSupported.load() ? "HARDWARE_RT" : "SW_LINEAR_BVH";
            st["reconstructMode"] = reconstructMode.load();
            st["rrPreset"] = rrPreset.load();
            st["ptSpp"] = ptSpp.load();
            st["ptBounces"] = ptBounces.load();

            std::lock_guard<std::mutex> lock(scene->mtx);
            st["objectCount"] = int(scene->objects.size());
            st["materialCount"] = int(scene->materials.size());
            st["lightCount"] = int(scene->lights.size());

            Json cam = Json::object();
            cam["position"] = vec3Json(scene->camera.position);
            cam["yaw"] = scene->camera.yaw;
            cam["pitch"] = scene->camera.pitch;
            cam["fov"] = scene->camera.fovDeg;
            st["camera"] = cam;

            Json env = Json::object();
            env["debugMode"] = scene->env.debugMode;
            env["exposure"] = scene->env.exposure;
            env["sunIntensity"] = scene->env.sunIntensity;
            env["giStrength"] = scene->env.giStrength;
            env["aoStrength"] = scene->env.aoStrength;
            env["reflStrength"] = scene->env.reflStrength;
            st["environment"] = env;

            sendText(client, 200, "OK", "application/json", st.dump(2));
        } else if (method == "GET" && path == "/api/objects") {
            // Granular context-safe object listing with optional filter & limit
            int limit = 64;
            std::string limS = getQueryParam(query, "limit");
            if (!limS.empty()) limit = std::max(1, std::min(256, std::atoi(limS.c_str())));
            std::string qFilter = toLower(getQueryParam(query, "query"));
            std::string typeFilter = toLower(getQueryParam(query, "type"));

            Json out = Json::object();
            Json arr = Json::array();
            std::lock_guard<std::mutex> lock(scene->mtx);
            int matched = 0;
            for (const auto& o : scene->objects) {
                std::string tname = o.type;
                if (!typeFilter.empty() && tname != typeFilter) continue;
                if (!qFilter.empty() && toLower(o.name).find(qFilter) == std::string::npos &&
                    toLower(o.material).find(qFilter) == std::string::npos) continue;
                matched++;
                if (int(arr.aval.size()) < limit) {
                    Json item = Json::object();
                    item["name"] = o.name;
                    item["type"] = tname;
                    item["material"] = o.material;
                    item["position"] = vec3Json(o.position);
                    item["scale"] = vec3Json(o.size);
                    arr.aval.push_back(item);
                }
            }
            out["totalMatched"] = matched;
            out["returned"] = int(arr.aval.size());
            out["objects"] = arr;
            sendText(client, 200, "OK", "application/json", out.dump(2));
        } else if (method == "GET" && path == "/api/object") {
            std::string id = getQueryParam(query, "id");
            std::lock_guard<std::mutex> lock(scene->mtx);
            bool found = false;
            for (const auto& o : scene->objects) {
                if (o.name == id) {
                    Json item = Json::object();
                    item["ok"] = true;
                    item["name"] = o.name;
                    item["type"] = o.type;
                    item["material"] = o.material;
                    item["position"] = vec3Json(o.position);
                    item["scale"] = vec3Json(o.size);
                    for (const auto& mat : scene->materials) {
                        if (mat.name == o.material) {
                            Json m = Json::object();
                            m["albedo"] = vec3Json(mat.albedo);
                            m["roughness"] = mat.roughness;
                            m["metallic"] = mat.metallic;
                            m["clearcoat"] = mat.clearcoat;
                            item["materialDef"] = m;
                            break;
                        }
                    }
                    sendText(client, 200, "OK", "application/json", item.dump(2));
                    found = true;
                    break;
                }
            }
            if (!found) {
                sendText(client, 404, "Not Found", "application/json", "{\"ok\":false,\"error\":\"Object not found\"}");
            }
        } else if (method == "POST" && path == "/api/scene") {
            try {
                Json j = Json::parse(body);
                if (!j.isObject()) throw std::runtime_error("Scene payload must be a JSON object.");
                scene->loadFromJson(j);
                sendText(client, 200, "OK", "application/json", "{\"ok\":true}");
            } catch (const std::exception& ex) {
                Json err = Json::object();
                err["ok"] = false;
                err["error"] = ex.what();
                sendText(client, 400, "Bad Request", "application/json", err.dump());
            }
        } else if (method == "POST" && (path == "/api/command" || path == "/cmd")) {
            try {
                Json cmd = Json::parse(body);
                if (cmd.isObject() && cmd["action"].asStr() == "batch" && cmd["commands"].isArray()) {
                    Json results = Json::array();
                    bool allOk = true;
                    for (const auto& sub : cmd["commands"].aval) {
                        Json r = executeSingleCommand(sub);
                        if (r.has("ok") && !r["ok"].asBool(true)) allOk = false;
                        results.aval.push_back(r);
                    }
                    Json resp = Json::object();
                    resp["ok"] = allOk;
                    resp["results"] = results;
                    sendText(client, allOk ? 200 : 207, allOk ? "OK" : "Multi-Status", "application/json", resp.dump());
                } else {
                    Json res = executeSingleCommand(cmd);
                    int code = res["ok"].asBool(true) ? 200 : 400;
                    sendText(client, code, code == 200 ? "OK" : "Bad Request", "application/json", res.dump());
                }
            } catch (const std::exception& ex) {
                Json err = Json::object();
                err["ok"] = false;
                err["error"] = ex.what();
                sendText(client, 400, "Bad Request", "application/json", err.dump());
            }
        } else if (method == "GET" && (path == "/api/screenshot" || path == "/screenshot")) {
            int passOvr = parsePassName(getQueryParam(query, "pass"));
            screenshotReady = false;
            screenshotPassOverride = passOvr;
            screenshotRequested = true;
            for (int i = 0; i < 120 && !screenshotReady.load() && running.load(); ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
            std::lock_guard<std::mutex> lk(shotMtx);
            if (!latestBmp.empty()) {
                sendResponse(client, 200, "OK", "image/bmp", latestBmp.data(), latestBmp.size());
            } else {
                sendText(client, 503, "Service Unavailable", "application/json", "{\"ok\":false,\"error\":\"Frame not ready\"}");
            }
        } else {
            sendText(client, 404, "Not Found", "application/json", "{\"ok\":false,\"error\":\"Not found\"}");
        }

        closesocket(client);
    }

    void serveLoop() {
        while (running.load()) {
            sockaddr_in cli{};
            int len = sizeof(cli);
            SOCKET c = accept(listenSock, (sockaddr*)&cli, &len);
            if (c == INVALID_SOCKET) {
                if (!running.load()) break;
                continue;
            }
            handleClient(c);
        }
    }
};

} // namespace aether
#endif
