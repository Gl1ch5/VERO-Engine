#pragma once
// VERO Studio v0.6.2 — Embedded WebView2 Editor Shell (HTML/CSS/JS + Native Vulkan Child Viewport)
#ifdef _WIN32

#include <windows.h>
#include <shlobj.h>
#include <objbase.h>
#include <WebView2.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <string>

#include "json_lite.hpp"
#include "embedded_studio_ui.hpp"

namespace vero {

class StudioWebView {
public:
    using RpcHandler = std::function<std::string(const std::string& method, const aether::Json& params)>;

    HWND mainHwnd = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2* webview = nullptr;
    bool ready = false;
    RpcHandler rpcHandler;

    static std::wstring toWide(const std::string& s) {
        if (s.empty()) return {};
        int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
        std::wstring w(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
        return w;
    }

    static std::string toUtf8(const std::wstring& w) {
        if (w.empty()) return {};
        int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string s(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
        return s;
    }

    static std::filesystem::path getStudioDataRoot() {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p)) && p) {
            std::filesystem::path out(p);
            CoTaskMemFree(p);
            return out / L"VeroEngine";
        }
        return std::filesystem::current_path();
    }

    static void writeBin(const std::filesystem::path& p, const unsigned char* data, size_t len) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        if (f && data && len > 0) f.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(len));
    }

    static std::filesystem::path syncEmbeddedUi() {
        auto root = getStudioDataRoot() / L"studio_web";
        writeBin(root / L"index.html",    vero_studio_embedded::kStudioIndexHtml, vero_studio_embedded::kStudioIndexHtmlSize);
        writeBin(root / L"app.js",        vero_studio_embedded::kStudioAppJs,     vero_studio_embedded::kStudioAppJsSize);
        writeBin(root / L"style.css",     vero_studio_embedded::kStudioStyleCss,  vero_studio_embedded::kStudioStyleCssSize);
        writeBin(root / L"vero_logo.png", vero_studio_embedded::kStudioLogoPng,   vero_studio_embedded::kStudioLogoPngSize);
        return root;
    }

    struct EnvCb final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
        std::atomic<ULONG> ref{1};
        std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> fn;
        explicit EnvCb(std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> f) : fn(std::move(f)) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++ref; }
        ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref; if (!r) delete this; return r; }
        HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr, ICoreWebView2Environment* env) override { return fn(hr, env); }
    };

    struct CtrlCb final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
        std::atomic<ULONG> ref{1};
        std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> fn;
        explicit CtrlCb(std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> f) : fn(std::move(f)) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++ref; }
        ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref; if (!r) delete this; return r; }
        HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr, ICoreWebView2Controller* ctrl) override { return fn(hr, ctrl); }
    };

    struct MsgCb final : public ICoreWebView2WebMessageReceivedEventHandler {
        std::atomic<ULONG> ref{1};
        std::function<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> fn;
        explicit MsgCb(std::function<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> f) : fn(std::move(f)) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++ref; }
        ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref; if (!r) delete this; return r; }
        HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* s, ICoreWebView2WebMessageReceivedEventArgs* a) override { return fn(s, a); }
    };

    bool init(HWND parentHwnd, const std::string& engineAssetsDir, RpcHandler handler) {
        mainHwnd = parentHwnd;
        rpcHandler = std::move(handler);
        auto webRoot = syncEmbeddedUi();
        auto userDataDir = getStudioDataRoot() / L"studio_webview2_data";
        std::error_code ec;
        std::filesystem::create_directories(userDataDir, ec);
        std::wstring assetsW = toWide(engineAssetsDir);

        auto* envCb = new EnvCb([this, webRoot, assetsW](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(hr) || !env) {
                std::cerr << "[VERO Studio] WebView2 environment init failed (hr=0x" << std::hex << hr << std::dec << ")\n";
                return hr;
            }
            auto* ctrlCb = new CtrlCb([this, webRoot, assetsW](HRESULT hr2, ICoreWebView2Controller* ctrl) -> HRESULT {
                if (FAILED(hr2) || !ctrl) return hr2;
                controller = ctrl;
                controller->AddRef();
                controller->get_CoreWebView2(&webview);
                resizeToParent();

                if (webview) {
                    ICoreWebView2Settings* s = nullptr;
                    if (SUCCEEDED(webview->get_Settings(&s)) && s) {
                        s->put_AreDefaultContextMenusEnabled(FALSE);
                        s->put_IsStatusBarEnabled(FALSE);
                        s->put_IsZoomControlEnabled(FALSE);
                        s->Release();
                    }
                    ICoreWebView2_3* wv3 = nullptr;
                    if (SUCCEEDED(webview->QueryInterface(IID_ICoreWebView2_3, reinterpret_cast<void**>(&wv3))) && wv3) {
                        wv3->SetVirtualHostNameToFolderMapping(
                            L"vero.studio", webRoot.wstring().c_str(),
                            COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
                        if (!assetsW.empty() && std::filesystem::exists(assetsW)) {
                            wv3->SetVirtualHostNameToFolderMapping(
                                L"vero.assets", assetsW.c_str(),
                                COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
                        }
                        wv3->Release();
                    }

                    EventRegistrationToken tok{};
                    auto* msgCb = new MsgCb([this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                        LPWSTR wMsg = nullptr;
                        if (FAILED(args->TryGetWebMessageAsString(&wMsg)) || !wMsg) return S_OK;
                        std::string raw = toUtf8(wMsg);
                        CoTaskMemFree(wMsg);

                        int callId = 0;
                        std::string method;
                        aether::Json params = aether::Json::object();
                        aether::Json j;
                        std::string jErr;
                        if (aether::parseJson(raw, j, jErr)) {
                            if (auto* idv = j.get("id")) callId = int(idv->asNum(0));
                            if (auto* mv = j.get("method")) method = mv->asStr("");
                            if (auto* pv = j.get("params")) params = *pv;
                        } else {
                            return S_OK;
                        }
                        std::string resp = rpcHandler ? rpcHandler(method, params) : "{\"ok\":false,\"error\":\"No handler\"}";
                        resolveRpc(callId, resp);
                        return S_OK;
                    });
                    webview->add_WebMessageReceived(msgCb, &tok);
                    msgCb->Release();

                    webview->Navigate(L"https://vero.studio/index.html?v=0.6.2.1");
                    ready = true;
                    std::cout << "[VERO Studio] WebView2 HTML/CSS/JS Editor initialized (Obsidian Mono v2.3).\n";
                }
                return S_OK;
            });
            env->CreateCoreWebView2Controller(mainHwnd, ctrlCb);
            ctrlCb->Release();
            return S_OK;
        });

        HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, userDataDir.wstring().c_str(), nullptr, envCb);
        envCb->Release();
        return SUCCEEDED(hr);
    }

    void resizeToParent() {
        if (!controller || !mainHwnd) return;
        RECT rc{};
        GetClientRect(mainHwnd, &rc);
        controller->put_Bounds(rc);
    }

    void resolveRpc(int id, const std::string& json) {
        if (!webview) return;
        std::string js = "window.__veroStudioResolve(" + std::to_string(id) + "," + json + ");";
        webview->ExecuteScript(toWide(js).c_str(), nullptr);
    }

    void pushEvent(const std::string& name, const std::string& json) {
        if (!webview || !ready) return;
        std::string js = "window.__veroStudioEvent(\"" + name + "\"," + json + ");";
        webview->ExecuteScript(toWide(js).c_str(), nullptr);
    }

    void shutdown() {
        ready = false;
        if (webview) { webview->Release(); webview = nullptr; }
        if (controller) { controller->Close(); controller->Release(); controller = nullptr; }
    }
};

} // namespace vero
#endif
