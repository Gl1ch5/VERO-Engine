// VERO Launcher — Native Windows x64 Application (Win32 + Microsoft Edge WebView2)
// Zero Python / Zero pywebview dependencies. Embeds Obsidian Mono v2.3 UI via WebView2.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <commdlg.h>
#include <winhttp.h>
#include <objbase.h>

#include <WebView2.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../../engine/src/json_lite.hpp"
#include "embedded_ui.hpp"

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

namespace fs = std::filesystem;

static constexpr const char* kLauncherVersion = "0.6.2.6";
static constexpr const char* kDefaultRepo     = "Gl1ch5/VERO-Engine";
static constexpr UINT        WM_RPC_RESPONSE  = WM_APP + 101;

struct RpcReply {
    int id = 0;
    std::string json;
};

static HWND                      g_hwnd = nullptr;
static ICoreWebView2Controller*  g_controller = nullptr;
static ICoreWebView2*            g_webview = nullptr;

// -----------------------------------------------------------------------------
// UTF-8 / UTF-16 & JSON helpers
// -----------------------------------------------------------------------------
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

static std::string jsonEsc(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back((char)c);
                }
        }
    }
    return out;
}

static std::string readFileUtf8(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static bool writeFileUtf8(const fs::path& p, const std::string& content) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(content.data(), (std::streamsize)content.size());
    return (bool)f;
}

static std::string base64Encode(const std::string& in) {
    static const char* kTab = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);
    int val = 0, valb = -6;
    for (unsigned char c : in) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(kTab[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(kTab[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

static std::string fileToDataUrl(const fs::path& p) {
    if (p.empty() || !fs::exists(p)) return {};
    std::error_code ec;
    auto sz = fs::file_size(p, ec);
    if (ec || sz == 0 || sz > 2 * 1024 * 1024) return {};
    std::string raw = readFileUtf8(p);
    if (raw.empty()) return {};
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){ return (char)std::tolower(c); });
    std::string mime = (ext == ".jpg" || ext == ".jpeg") ? "image/jpeg" : "image/png";
    return "data:" + mime + ";base64," + base64Encode(raw);
}

// -----------------------------------------------------------------------------
// Standard directories
// -----------------------------------------------------------------------------
static fs::path getExePath() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(std::wstring(buf, n));
}

static fs::path getExeDir() {
    return getExePath().parent_path();
}

static fs::path getLocalAppData() {
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p)) && p) {
        fs::path out(p);
        CoTaskMemFree(p);
        return out;
    }
    return getExeDir();
}

static fs::path getDocumentsDir() {
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &p)) && p) {
        fs::path out(p);
        CoTaskMemFree(p);
        return out;
    }
    return getExeDir();
}

static fs::path getDataRoot()      { return getLocalAppData() / L"VeroEngine"; }
static fs::path getVersionsDir()   { return getDataRoot() / L"versions"; }
static fs::path getUpdatesDir()    { return getDataRoot() / L"updates"; }
static fs::path getWebRoot()       { return getDataRoot() / L"launcher_web"; }
static fs::path getStateFile()     { return getDataRoot() / L"launcher_state.json"; }
static fs::path getDefaultProjDir(){ return getDocumentsDir() / L"VeroProjects"; }
static fs::path getToolchainDir()  { return getDataRoot() / L"toolchain" / L"zig"; }

static void writeBinaryFile(const fs::path& p, const unsigned char* data, size_t len) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (f && data && len > 0) f.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(len));
}

static void syncEmbeddedUiToDisk() {
    fs::path root = getWebRoot();
    writeBinaryFile(root / L"ui" / L"index.html", vero_embedded::kIndexHtml, vero_embedded::kIndexHtmlSize);
    writeBinaryFile(root / L"ui" / L"app.js",     vero_embedded::kAppJs,     vero_embedded::kAppJsSize);
    writeBinaryFile(root / L"ui" / L"style.css",  vero_embedded::kStyleCss,  vero_embedded::kStyleCssSize);
    writeBinaryFile(root / L"assets" / L"vero_logo.png", vero_embedded::kLogoPng, vero_embedded::kLogoPngSize);
}

// -----------------------------------------------------------------------------
// Persistent Launcher State
// -----------------------------------------------------------------------------
struct ProjectEntry {
    std::string name;
    std::string description;
    std::string path;      // path to project.vero
    std::string folder;    // parent folder
    std::string icon;      // path to icon.png
    std::string engineVersion = kLauncherVersion;
};

struct LauncherState {
    std::string repo = kDefaultRepo;
    std::string defaultEngineVersion;
    std::string projectsDir;
    std::string defaultLaunchMode = "studio";
    std::string rtBackend = "auto";
    std::string windowResolution = "default";
    std::string onLaunchAction = "keep";
    bool autoCheckUpdates = true;
    bool slVerbose = false;
    std::string extraArgs;
    std::vector<ProjectEntry> projects;
    std::vector<std::string> customEnginePaths;
};

static LauncherState loadState() {
    LauncherState st;
    std::string raw = readFileUtf8(getStateFile());
    if (raw.empty()) return st;
    try {
        auto root = aether::Json::parse(raw);
        if (root.has("repo")) st.repo = root["repo"].asStr(kDefaultRepo);
        if (root.has("defaultEngineVersion")) st.defaultEngineVersion = root["defaultEngineVersion"].asStr("");
        if (root.has("projectsDir")) st.projectsDir = root["projectsDir"].asStr("");
        if (root.has("defaultLaunchMode")) st.defaultLaunchMode = root["defaultLaunchMode"].asStr("studio");
        if (root.has("rtBackend")) st.rtBackend = root["rtBackend"].asStr("auto");
        if (root.has("windowResolution")) st.windowResolution = root["windowResolution"].asStr("default");
        if (root.has("onLaunchAction")) st.onLaunchAction = root["onLaunchAction"].asStr("keep");
        if (root.has("autoCheckUpdates")) st.autoCheckUpdates = root["autoCheckUpdates"].asBool(true);
        if (root.has("slVerbose")) st.slVerbose = root["slVerbose"].asBool(false);
        if (root.has("extraArgs")) st.extraArgs = root["extraArgs"].asStr("");
        if (root.has("projects") && root["projects"].isArray()) {
            for (const auto& item : root["projects"].aval) {
                ProjectEntry p;
                p.name          = item.has("name") ? item["name"].asStr() : "";
                p.description   = item.has("description") ? item["description"].asStr() : "";
                p.path          = item.has("path") ? item["path"].asStr() : "";
                p.folder        = item.has("folder") ? item["folder"].asStr() : "";
                p.icon          = item.has("icon") ? item["icon"].asStr() : "";
                p.engineVersion = item.has("engineVersion") ? item["engineVersion"].asStr(kLauncherVersion) : kLauncherVersion;
                if (!p.path.empty()) st.projects.push_back(std::move(p));
            }
        }
        if (root.has("customEnginePaths") && root["customEnginePaths"].isArray()) {
            for (const auto& item : root["customEnginePaths"].aval) {
                std::string s = item.asStr();
                if (!s.empty()) st.customEnginePaths.push_back(s);
            }
        }
    } catch (...) {}
    return st;
}

static void saveState(const LauncherState& st) {
    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"repo\": \"" << jsonEsc(st.repo) << "\",\n";
    ss << "  \"defaultEngineVersion\": \"" << jsonEsc(st.defaultEngineVersion) << "\",\n";
    ss << "  \"projectsDir\": \"" << jsonEsc(st.projectsDir) << "\",\n";
    ss << "  \"defaultLaunchMode\": \"" << jsonEsc(st.defaultLaunchMode) << "\",\n";
    ss << "  \"rtBackend\": \"" << jsonEsc(st.rtBackend) << "\",\n";
    ss << "  \"windowResolution\": \"" << jsonEsc(st.windowResolution) << "\",\n";
    ss << "  \"onLaunchAction\": \"" << jsonEsc(st.onLaunchAction) << "\",\n";
    ss << "  \"autoCheckUpdates\": " << (st.autoCheckUpdates ? "true" : "false") << ",\n";
    ss << "  \"slVerbose\": " << (st.slVerbose ? "true" : "false") << ",\n";
    ss << "  \"extraArgs\": \"" << jsonEsc(st.extraArgs) << "\",\n";
    ss << "  \"projects\": [\n";
    for (size_t i = 0; i < st.projects.size(); ++i) {
        const auto& p = st.projects[i];
        ss << "    {\"name\":\"" << jsonEsc(p.name)
           << "\",\"description\":\"" << jsonEsc(p.description)
           << "\",\"path\":\"" << jsonEsc(p.path)
           << "\",\"folder\":\"" << jsonEsc(p.folder)
           << "\",\"icon\":\"" << jsonEsc(p.icon)
           << "\",\"engineVersion\":\"" << jsonEsc(p.engineVersion) << "\"}"
           << (i + 1 < st.projects.size() ? "," : "") << "\n";
    }
    ss << "  ],\n";
    ss << "  \"customEnginePaths\": [";
    for (size_t i = 0; i < st.customEnginePaths.size(); ++i) {
        ss << "\"" << jsonEsc(st.customEnginePaths[i]) << "\""
           << (i + 1 < st.customEnginePaths.size() ? "," : "");
    }
    ss << "]\n}\n";
    writeFileUtf8(getStateFile(), ss.str());
}

struct EngineBuild {
    std::string version;
    std::string path;
};

struct SemverKey {
    bool isSemver = false;
    int major = -1;
    int minor = -1;
    int patch = -1;
    int hotfix = 0;
};

static SemverKey parseSemver(const std::string& v) {
    SemverKey k{};
    if (v.empty()) return k;
    size_t pos = (v[0] == 'v' || v[0] == 'V') ? 1 : 0;
    int parts[4] = {0, 0, 0, 0};
    int idx = 0;
    bool anyDigit = false;
    while (pos < v.size() && idx < 4) {
        if (v[pos] >= '0' && v[pos] <= '9') {
            anyDigit = true;
            parts[idx] = parts[idx] * 10 + (v[pos] - '0');
            ++pos;
        } else if (v[pos] == '.') {
            ++idx;
            ++pos;
        } else {
            break;
        }
    }
    if (anyDigit) {
        k.isSemver = true;
        k.major = parts[0];
        k.minor = parts[1];
        k.patch = parts[2];
        k.hotfix = parts[3];
    }
    return k;
}

static bool compareEngineBuildDesc(const EngineBuild& a, const EngineBuild& b) {
    SemverKey ka = parseSemver(a.version);
    SemverKey kb = parseSemver(b.version);
    if (ka.isSemver != kb.isSemver) return ka.isSemver;
    if (ka.isSemver && kb.isSemver) {
        if (ka.major != kb.major) return ka.major > kb.major;
        if (ka.minor != kb.minor) return ka.minor > kb.minor;
        if (ka.patch != kb.patch) return ka.patch > kb.patch;
        if (ka.hotfix != kb.hotfix) return ka.hotfix > kb.hotfix;
    }
    if (a.version == "bundled" && b.version != "bundled") return false;
    if (b.version == "bundled" && a.version != "bundled") return true;
    return a.version > b.version;
}

static std::vector<EngineBuild> scanInstalledVersions(const LauncherState& st) {
    std::vector<EngineBuild> out;
    auto addUnique = [&](const std::string& ver, const fs::path& exe) {
        if (!fs::exists(exe)) return;
        std::string pStr = toUtf8(exe.wstring());
        for (const auto& e : out) if (_stricmp(e.path.c_str(), pStr.c_str()) == 0) return;
        out.push_back({ver, pStr});
    };

    std::error_code ec;
    fs::path vDir = getVersionsDir();
    if (fs::exists(vDir, ec)) {
        for (const auto& entry : fs::directory_iterator(vDir, ec)) {
            if (!entry.is_directory()) continue;
            fs::path exe = entry.path() / L"VeroEngine.exe";
            if (fs::exists(exe, ec)) {
                addUnique(toUtf8(entry.path().filename().wstring()), exe);
            }
        }
    }
    for (const auto& cp : st.customEnginePaths) {
        fs::path exe(toWide(cp));
        if (fs::exists(exe, ec)) {
            std::string ver = toUtf8(exe.parent_path().filename().wstring());
            if (ver.empty()) ver = "local";
            addUnique(ver, exe);
        }
    }
    // Check next to launcher exe as fallback
    addUnique("bundled", getExeDir() / L"VeroEngine.exe");
    std::sort(out.begin(), out.end(), compareEngineBuildDesc);
    return out;
}

static const EngineBuild* resolveEngineBuild(
    const LauncherState& st,
    const std::vector<EngineBuild>& vers,
    const std::string& preferredVer) {
    if (vers.empty()) return nullptr;
    auto findByVer = [&](const std::string& target) -> const EngineBuild* {
        if (target.empty()) return nullptr;
        for (const auto& v : vers) {
            if (_stricmp(v.version.c_str(), target.c_str()) == 0) return &v;
        }
        return nullptr;
    };
    if (const auto* b = findByVer(preferredVer)) return b;
    if (const auto* b = findByVer(st.defaultEngineVersion)) return b;
    return &vers[0];
}

static std::string serializeProjectsArray(const std::vector<ProjectEntry>& projects) {
    std::ostringstream ss;
    ss << "[";
    for (size_t i = 0; i < projects.size(); ++i) {
        const auto& p = projects[i];
        std::string dataUrl = fileToDataUrl(fs::path(toWide(p.icon)));
        ss << "{\"name\":\"" << jsonEsc(p.name)
           << "\",\"description\":\"" << jsonEsc(p.description)
           << "\",\"path\":\"" << jsonEsc(p.path)
           << "\",\"folder\":\"" << jsonEsc(p.folder)
           << "\",\"icon\":\"" << jsonEsc(p.icon)
           << "\",\"iconDataUrl\":\"" << jsonEsc(dataUrl)
           << "\",\"engineVersion\":\"" << jsonEsc(p.engineVersion) << "\"}"
           << (i + 1 < projects.size() ? "," : "");
    }
    ss << "]";
    return ss.str();
}

static std::string serializeVersionsArray(const std::vector<EngineBuild>& vers) {
    std::ostringstream ss;
    ss << "[";
    for (size_t i = 0; i < vers.size(); ++i) {
        ss << "{\"version\":\"" << jsonEsc(vers[i].version)
           << "\",\"path\":\"" << jsonEsc(vers[i].path) << "\"}"
           << (i + 1 < vers.size() ? "," : "");
    }
    ss << "]";
    return ss.str();
}

// -----------------------------------------------------------------------------
// WinHTTP GET & Download (handles GitHub 302 redirects automatically)
// -----------------------------------------------------------------------------
static bool httpRequest(const std::string& urlUtf8, std::string* outBody, const fs::path* outFile, std::string& errOut) {
    std::wstring wUrl = toWide(urlUtf8);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t hostBuf[256] = {};
    wchar_t pathBuf[2048] = {};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = 2048;

    if (!WinHttpCrackUrl(wUrl.c_str(), (DWORD)wUrl.size(), 0, &uc)) {
        errOut = "Invalid URL";
        return false;
    }

    HINTERNET hSession = WinHttpOpen(L"VERO-Launcher/0.6.2.6", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) { errOut = "WinHttpOpen failed"; return false; }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); errOut = "WinHttpConnect failed"; return false; }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", pathBuf, nullptr, WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); errOut = "WinHttpOpenRequest failed"; return false; }

    WinHttpAddRequestHeaders(hReq, L"Accept: application/vnd.github+json\r\n", (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    bool ok = false;
    if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hReq, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status >= 200 && status < 300) {
            std::ofstream fileStream;
            if (outFile) {
                std::error_code ec;
                fs::create_directories(outFile->parent_path(), ec);
                fileStream.open(*outFile, std::ios::binary | std::ios::trunc);
                if (!fileStream) { errOut = "Cannot open destination file"; }
            }
            if (!outFile || fileStream) {
                char buf[65536];
                DWORD avail = 0;
                ok = true;
                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                    DWORD toRead = std::min<DWORD>(avail, sizeof(buf));
                    DWORD read = 0;
                    if (!WinHttpReadData(hReq, buf, toRead, &read) || read == 0) break;
                    if (outFile) fileStream.write(buf, (std::streamsize)read);
                    if (outBody) outBody->append(buf, read);
                }
            }
        } else {
            errOut = "HTTP status " + std::to_string(status);
        }
    } else {
        errOut = "Network request failed";
    }

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

// -----------------------------------------------------------------------------
// Silent ZIP extraction via built-in Windows tar.exe (with PowerShell fallback)
// -----------------------------------------------------------------------------
static bool extractZipSilent(const fs::path& zipFile, const fs::path& destDir) {
    std::error_code ec;
    fs::create_directories(destDir, ec);

    auto runHidden = [](const std::wstring& cmd) -> bool {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> buf(cmd.begin(), cmd.end());
        buf.push_back(L'\0');
        if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
            return false;
        WaitForSingleObject(pi.hProcess, 180000);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return code == 0;
    };

    std::wstring tarCmd = L"tar.exe -xf \"" + zipFile.wstring() + L"\" -C \"" + destDir.wstring() + L"\"";
    if (runHidden(tarCmd)) return true;

    std::wstring psCmd = L"powershell.exe -NoProfile -WindowStyle Hidden -Command \"Expand-Archive -LiteralPath '" +
                         zipFile.wstring() + L"' -DestinationPath '" + destDir.wstring() + L"' -Force\"";
    return runHidden(psCmd);
}

// -----------------------------------------------------------------------------
// Native Win32 File / Folder Pickers
// -----------------------------------------------------------------------------
static std::string openFileDialog(const wchar_t* filter, const wchar_t* title) {
    wchar_t fileBuf[MAX_PATH * 2] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = (DWORD)(sizeof(fileBuf) / sizeof(wchar_t));
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) return toUtf8(fileBuf);
    return {};
}

static std::string openFolderDialog(const wchar_t* title) {
    std::string result;
    IFileOpenDialog* pDlg = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pDlg))) && pDlg) {
        DWORD opts = 0;
        pDlg->GetOptions(&opts);
        pDlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        pDlg->SetTitle(title);
        if (SUCCEEDED(pDlg->Show(g_hwnd))) {
            IShellItem* pItem = nullptr;
            if (SUCCEEDED(pDlg->GetResult(&pItem)) && pItem) {
                PWSTR path = nullptr;
                if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                    result = toUtf8(path);
                    CoTaskMemFree(path);
                }
                pItem->Release();
            }
        }
        pDlg->Release();
    }
    return result;
}

// -----------------------------------------------------------------------------
// Helper: Load project metadata from a project.vero file and register it
// -----------------------------------------------------------------------------
static bool registerProjectVero(LauncherState& st, const fs::path& veroFile, ProjectEntry& outEntry, std::string& err) {
    if (!fs::exists(veroFile)) { err = "project.vero not found"; return false; }
    std::string raw = readFileUtf8(veroFile);
    ProjectEntry p;
    p.path = toUtf8(veroFile.wstring());
    p.folder = toUtf8(veroFile.parent_path().wstring());
    p.name = toUtf8(veroFile.parent_path().filename().wstring());
    p.description = "VERO Engine project";
    p.engineVersion = kLauncherVersion;

    try {
        auto j = aether::Json::parse(raw);
        if (j.has("name") && !j["name"].asStr().empty()) p.name = j["name"].asStr();
        if (j.has("description")) p.description = j["description"].asStr();
        if (j.has("engine_version") && !j["engine_version"].asStr().empty())
            p.engineVersion = j["engine_version"].asStr(kLauncherVersion);
        else if (j.has("engineVersion") && !j["engineVersion"].asStr().empty())
            p.engineVersion = j["engineVersion"].asStr(kLauncherVersion);
        if (j.has("icon")) {
            fs::path ic = veroFile.parent_path() / toWide(j["icon"].asStr());
            if (fs::exists(ic)) p.icon = toUtf8(ic.wstring());
        }
    } catch (...) {}

    if (p.icon.empty()) {
        fs::path defIc = veroFile.parent_path() / L"icon.png";
        if (fs::exists(defIc)) p.icon = toUtf8(defIc.wstring());
    }

    // Deduplicate by path
    st.projects.erase(
        std::remove_if(st.projects.begin(), st.projects.end(), [&](const ProjectEntry& e) {
            return _stricmp(e.path.c_str(), p.path.c_str()) == 0;
        }),
        st.projects.end()
    );
    st.projects.insert(st.projects.begin(), p);
    saveState(st);
    outEntry = p;
    return true;
}

static fs::path findProjectVeroRecursive(const fs::path& dir) {
    std::error_code ec;
    if (fs::exists(dir / L"project.vero", ec)) return dir / L"project.vero";
    for (const auto& entry : fs::recursive_directory_iterator(dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == L".vero") {
            return entry.path();
        }
    }
    return {};
}

static void updateProjectVeroEngineVersion(const fs::path& veroFile, const std::string& newVer) {
    if (veroFile.empty() || !fs::exists(veroFile) || newVer.empty()) return;
    std::string raw = readFileUtf8(veroFile);
    if (raw.empty()) return;
    auto replaceKey = [&](const std::string& key) -> bool {
        std::string needle = "\"" + key + "\"";
        size_t pos = raw.find(needle);
        if (pos == std::string::npos) return false;
        size_t colon = raw.find(':', pos + needle.size());
        if (colon == std::string::npos) return false;
        size_t q1 = raw.find('"', colon + 1);
        if (q1 == std::string::npos) return false;
        size_t q2 = raw.find('"', q1 + 1);
        if (q2 == std::string::npos) return false;
        raw.replace(q1 + 1, q2 - q1 - 1, jsonEsc(newVer));
        return true;
    };
    if (!replaceKey("engine_version") && !replaceKey("engineVersion")) {
        size_t brace = raw.find('{');
        if (brace != std::string::npos) {
            raw.insert(brace + 1, "\n  \"engine_version\": \"" + jsonEsc(newVer) + "\",");
        }
    }
    writeFileUtf8(veroFile, raw);
}

// -----------------------------------------------------------------------------
// RPC Dispatcher (handles calls from WebView2 JS)
// -----------------------------------------------------------------------------
static std::string handleRpcSync(const std::string& method, const aether::Json& params) {
    LauncherState st = loadState();

    if (method == "get_state") {
        auto vers = scanInstalledVersions(st);
        std::string effDef = st.defaultEngineVersion;
        if (effDef.empty() && !vers.empty()) effDef = vers[0].version;
        std::ostringstream ss;
        ss << "{\"launcherVersion\":\"" << kLauncherVersion
           << "\",\"repo\":\"" << jsonEsc(st.repo)
           << "\",\"versionsDir\":\"" << jsonEsc(toUtf8(getVersionsDir().wstring()))
           << "\",\"defaultProjectsDir\":\"" << jsonEsc(toUtf8(getDefaultProjDir().wstring()))
           << "\",\"projects\":" << serializeProjectsArray(st.projects)
           << ",\"installedVersions\":" << serializeVersionsArray(vers)
           << ",\"settings\":{"
           << "\"defaultEngineVersion\":\"" << jsonEsc(effDef) << "\","
           << "\"projectsDir\":\"" << jsonEsc(st.projectsDir) << "\","
           << "\"defaultLaunchMode\":\"" << jsonEsc(st.defaultLaunchMode) << "\","
           << "\"rtBackend\":\"" << jsonEsc(st.rtBackend) << "\","
           << "\"windowResolution\":\"" << jsonEsc(st.windowResolution) << "\","
           << "\"onLaunchAction\":\"" << jsonEsc(st.onLaunchAction) << "\","
           << "\"autoCheckUpdates\":" << (st.autoCheckUpdates ? "true" : "false") << ","
           << "\"slVerbose\":" << (st.slVerbose ? "true" : "false") << ","
           << "\"extraArgs\":\"" << jsonEsc(st.extraArgs) << "\""
           << "}}";
        return ss.str();
    }

    if (method == "save_settings") {
        if (params.has("repo")) {
            std::string r = params["repo"].asStr();
            if (!r.empty()) st.repo = r;
        }
        if (params.has("defaultEngineVersion")) st.defaultEngineVersion = params["defaultEngineVersion"].asStr("");
        if (params.has("projectsDir")) st.projectsDir = params["projectsDir"].asStr("");
        if (params.has("defaultLaunchMode")) st.defaultLaunchMode = params["defaultLaunchMode"].asStr("studio");
        if (params.has("rtBackend")) st.rtBackend = params["rtBackend"].asStr("auto");
        if (params.has("windowResolution")) st.windowResolution = params["windowResolution"].asStr("default");
        if (params.has("onLaunchAction")) st.onLaunchAction = params["onLaunchAction"].asStr("keep");
        if (params.has("autoCheckUpdates")) st.autoCheckUpdates = params["autoCheckUpdates"].asBool(true);
        if (params.has("slVerbose")) st.slVerbose = params["slVerbose"].asBool(false);
        if (params.has("extraArgs")) st.extraArgs = params["extraArgs"].asStr("");
        saveState(st);
        return "{\"ok\":true}";
    }

    if (method == "set_default_engine") {
        std::string ver = params.has("version") ? params["version"].asStr() : "";
        if (ver.empty()) return "{\"ok\":false,\"error\":\"Version is required\"}";
        st.defaultEngineVersion = ver;
        saveState(st);
        return "{\"ok\":true,\"defaultEngineVersion\":\"" + jsonEsc(st.defaultEngineVersion) + "\"}";
    }

    if (method == "set_project_engine") {
        std::string p = params.has("path") ? params["path"].asStr() : "";
        std::string ver = params.has("engineVersion") ? params["engineVersion"].asStr() : "";
        if (p.empty() || ver.empty()) return "{\"ok\":false,\"error\":\"Project path and version are required\"}";
        bool found = false;
        for (auto& proj : st.projects) {
            if (_stricmp(proj.path.c_str(), p.c_str()) == 0) {
                proj.engineVersion = ver;
                found = true;
                break;
            }
        }
        if (!found) return "{\"ok\":false,\"error\":\"Project not found\"}";
        updateProjectVeroEngineVersion(fs::path(toWide(p)), ver);
        saveState(st);
        return "{\"ok\":true,\"projects\":" + serializeProjectsArray(st.projects) + "}";
    }

    if (method == "remove_engine_version") {
        std::string ver = params.has("version") ? params["version"].asStr() : "";
        std::string exePathStr = params.has("path") ? params["path"].asStr() : "";
        if (ver == "bundled") return "{\"ok\":false,\"error\":\"Cannot remove bundled engine\"}";
        std::error_code ec;
        bool removed = false;
        // Remove from customEnginePaths if present
        auto oldSize = st.customEnginePaths.size();
        st.customEnginePaths.erase(
            std::remove_if(st.customEnginePaths.begin(), st.customEnginePaths.end(), [&](const std::string& cp) {
                return _stricmp(cp.c_str(), exePathStr.c_str()) == 0;
            }),
            st.customEnginePaths.end()
        );
        if (st.customEnginePaths.size() != oldSize) removed = true;
        // Remove managed version directory under getVersionsDir()
        if (!ver.empty()) {
            fs::path managedDir = getVersionsDir() / toWide(ver);
            if (fs::exists(managedDir, ec)) {
                fs::remove_all(managedDir, ec);
                if (!ec) removed = true;
            }
        }
        auto vers = scanInstalledVersions(st);
        if (st.defaultEngineVersion == ver) {
            st.defaultEngineVersion = vers.empty() ? "" : vers[0].version;
        }
        saveState(st);
        if (!removed) return "{\"ok\":false,\"error\":\"Engine version could not be removed\"}";
        return "{\"ok\":true,\"installedVersions\":" + serializeVersionsArray(vers) +
               ",\"defaultEngineVersion\":\"" + jsonEsc(st.defaultEngineVersion) + "\"}";
    }

    if (method == "pick_folder") {
        std::string p = openFolderDialog(L"Select Project Location");
        return "{\"ok\":true,\"path\":\"" + jsonEsc(p) + "\"}";
    }

    if (method == "pick_icon") {
        std::string p = openFileDialog(L"Images (*.png;*.jpg;*.jpeg)\0*.png;*.jpg;*.jpeg\0All Files (*.*)\0*.*\0", L"Choose Project Icon");
        return "{\"ok\":true,\"path\":\"" + jsonEsc(p) + "\"}";
    }

    if (method == "open_folder") {
        std::string p = params.has("path") ? params["path"].asStr() : "";
        if (!p.empty()) ShellExecuteW(g_hwnd, L"open", toWide(p).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return "{\"ok\":true}";
    }

    if (method == "remove_project") {
        std::string p = params.has("path") ? params["path"].asStr() : "";
        st.projects.erase(
            std::remove_if(st.projects.begin(), st.projects.end(), [&](const ProjectEntry& e) {
                return _stricmp(e.path.c_str(), p.c_str()) == 0;
            }),
            st.projects.end()
        );
        saveState(st);
        return "{\"ok\":true,\"projects\":" + serializeProjectsArray(st.projects) + "}";
    }

    if (method == "create_project") {
        std::string name = params.has("name") ? params["name"].asStr() : "";
        std::string desc = params.has("description") ? params["description"].asStr() : "VERO Engine project";
        std::string dir  = params.has("targetDir") ? params["targetDir"].asStr() : "";
        std::string icon = params.has("iconPath") ? params["iconPath"].asStr() : "";
        std::string engVer = params.has("engineVersion") ? params["engineVersion"].asStr() : "";
        if (name.empty()) return "{\"ok\":false,\"error\":\"Project name is required\"}";

        auto vers = scanInstalledVersions(st);
        if (engVer.empty()) {
            if (!st.defaultEngineVersion.empty()) engVer = st.defaultEngineVersion;
            else if (!vers.empty()) engVer = vers[0].version;
            else engVer = kLauncherVersion;
        }

        fs::path baseDir;
        if (!dir.empty()) baseDir = fs::path(toWide(dir));
        else if (!st.projectsDir.empty()) baseDir = fs::path(toWide(st.projectsDir));
        else baseDir = getDefaultProjDir();
        fs::path projDir = baseDir / toWide(name);

        std::error_code ec;
        fs::create_directories(projDir, ec);
        std::string tplId = params.has("template") ? params["template"].asStr("welcome_gym") : "welcome_gym";
        if (tplId.empty()) tplId = "welcome_gym";

        // Locate template folder: user-downloaded -> next to launcher -> inside installed engine version
        fs::path tplDir;
        if (tplId != "default") {
            fs::path userTplDir = getDataRoot() / L"templates" / toWide(tplId);
            fs::path bundledTplDir = getExeDir() / L"templates" / toWide(tplId);
            if (fs::exists(userTplDir, ec)) tplDir = userTplDir;
            else if (fs::exists(bundledTplDir, ec)) tplDir = bundledTplDir;
            else {
                for (const auto& v : vers) {
                    fs::path cand = fs::path(toWide(v.path)).parent_path() / L"templates" / toWide(tplId);
                    if (fs::exists(cand, ec)) { tplDir = cand; break; }
                }
            }
        } else {
            fs::path userDef = getDataRoot() / L"templates" / L"default";
            fs::path bundledDef = getExeDir() / L"templates" / L"default";
            if (fs::exists(userDef, ec)) tplDir = userDef;
            else if (fs::exists(bundledDef, ec)) tplDir = bundledDef;
        }

        if (!tplDir.empty() && fs::exists(tplDir, ec)) {
            fs::copy(tplDir, projDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        } else {
            fs::create_directories(projDir / L"scenes", ec);
            fs::create_directories(projDir / L"materials", ec);
            fs::create_directories(projDir / L"scripts", ec);
            fs::create_directories(projDir / L"assets", ec);
        }
        if (!icon.empty() && fs::exists(toWide(icon), ec)) {
            fs::copy_file(toWide(icon), projDir / L"icon.png", fs::copy_options::overwrite_existing, ec);
        } else if (!fs::exists(projDir / L"icon.png", ec)) {
            if (fs::exists(getWebRoot() / L"assets" / L"vero_logo.png", ec)) {
                fs::copy_file(getWebRoot() / L"assets" / L"vero_logo.png", projDir / L"icon.png", fs::copy_options::overwrite_existing, ec);
            } else if (fs::exists(getExeDir() / L"assets" / L"vero_logo.png", ec)) {
                fs::copy_file(getExeDir() / L"assets" / L"vero_logo.png", projDir / L"icon.png", fs::copy_options::overwrite_existing, ec);
            }
        }

        fs::path veroFile = projDir / L"project.vero";
        std::ostringstream pv;
        pv << "{\n"
           << "  \"format\": \"vero.project\",\n"
           << "  \"name\": \"" << jsonEsc(name) << "\",\n"
           << "  \"description\": \"" << jsonEsc(desc) << "\",\n"
           << "  \"engine_version\": \"" << jsonEsc(engVer) << "\",\n"
           << "  \"main_scene\": \"scenes/main.vscene\",\n"
           << "  \"icon\": \"icon.png\",\n"
           << "  \"template\": \"" << jsonEsc(tplId) << "\",\n"
           << "  \"render\": { \"spp\": 1, \"bounces\": 2, \"reconstruct\": \"DLSS_RR\", \"dlss_mode\": \"Quality\" }\n"
           << "}\n";
        writeFileUtf8(veroFile, pv.str());

        ProjectEntry entry;
        std::string err;
        if (!registerProjectVero(st, veroFile, entry, err)) {
            return "{\"ok\":false,\"error\":\"" + jsonEsc(err) + "\"}";
        }
        return "{\"ok\":true,\"projects\":" + serializeProjectsArray(st.projects) + "}";
    }

    if (method == "import_project") {
        std::string picked = openFileDialog(
            L"VERO Projects & Archives (*.vero;*.zip)\0*.vero;*.zip\0VERO Project (*.vero)\0*.vero\0ZIP Archive (*.zip)\0*.zip\0",
            L"Import VERO Project or Demo Archive"
        );
        if (picked.empty()) return "{\"ok\":false,\"cancelled\":true}";
        fs::path p(toWide(picked));
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){ return (char)std::tolower(c); });

        fs::path veroFile;
        if (ext == ".zip") {
            fs::path destDir = getDefaultProjDir() / p.stem();
            if (!extractZipSilent(p, destDir)) {
                return "{\"ok\":false,\"error\":\"Failed to extract project archive\"}";
            }
            veroFile = findProjectVeroRecursive(destDir);
            if (veroFile.empty()) {
                return "{\"ok\":false,\"error\":\"No project.vero file found inside archive\"}";
            }
        } else {
            veroFile = p;
        }

        ProjectEntry entry;
        std::string err;
        if (!registerProjectVero(st, veroFile, entry, err)) {
            return "{\"ok\":false,\"error\":\"" + jsonEsc(err) + "\"}";
        }
        return "{\"ok\":true,\"project\":{\"name\":\"" + jsonEsc(entry.name) + "\"},\"projects\":" + serializeProjectsArray(st.projects) + "}";
    }

    if (method == "import_engine") {
        std::string picked = openFileDialog(
            L"VERO Engine Executable (VeroEngine.exe)\0VeroEngine.exe\0All Executables (*.exe)\0*.exe\0",
            L"Select Local VeroEngine.exe"
        );
        if (picked.empty()) return "{\"ok\":false,\"cancelled\":true}";
        st.customEnginePaths.push_back(picked);
        saveState(st);
        auto vers = scanInstalledVersions(st);
        return "{\"ok\":true,\"version\":\"local\",\"installedVersions\":" + serializeVersionsArray(vers) + "}";
    }

    if (method == "list_templates") {
        std::error_code ec;
        auto vers = scanInstalledVersions(st);
        struct TplMeta { const char* id; const char* name; const char* desc; const char* tag; const char* url; };
        static const TplMeta catalog[] = {
            {"welcome_gym",  "Welcome Gym (Recommended)", "Interactive 6-zone VERO Studio 0.6.2.6 showcase: Path Tracing, WorldEnvironment HDRI, CSG, Jolt/XPBD, FluidVolume, Weather & Steam Audio", "Recommended", "https://github.com/Gl1ch5/VERO-Engine/releases/download/v0.6.2.6/VeroDemo-0.6.2.6.zip"},
            {"first_person", "First-Person Arena", "VERO Grid arena with Jolt physics, XPBD rope, trigger zone & QuickJS FPS controller", "3D / FPS", "https://github.com/Gl1ch5/VERO-Engine/releases/download/v0.6.2.6/VeroDemo-0.6.2.6.zip"},
            {"basic_sky",    "Basic Sky Starter",  "Clean 1.0M VERO Grid floor, reference cube & physical Nishita procedural skybox", "Starter",  "https://github.com/Gl1ch5/VERO-Engine/archive/refs/tags/v0.6.2.6.zip"},
            {"default",      "Empty Project",      "Minimal empty project with procedural skybox and main camera", "Minimal",  ""}
        };
        std::ostringstream ss;
        ss << "{\"ok\":true,\"templates\":[";
        for (size_t i = 0; i < sizeof(catalog) / sizeof(catalog[0]); ++i) {
            fs::path uDir = getDataRoot() / L"templates" / toWide(catalog[i].id);
            fs::path bDir = getExeDir() / L"templates" / toWide(catalog[i].id);
            bool installed = (std::string(catalog[i].id) == "default") ||
                             fs::exists(uDir / L"project.vero", ec) ||
                             fs::exists(bDir / L"project.vero", ec);
            if (!installed) {
                for (const auto& v : vers) {
                    fs::path cand = fs::path(toWide(v.path)).parent_path() / L"templates" / toWide(catalog[i].id) / L"project.vero";
                    if (fs::exists(cand, ec)) { installed = true; break; }
                }
            }
            if (i > 0) ss << ",";
            ss << "{\"id\":\"" << catalog[i].id
               << "\",\"name\":\"" << jsonEsc(catalog[i].name)
               << "\",\"description\":\"" << jsonEsc(catalog[i].desc)
               << "\",\"tag\":\"" << catalog[i].tag
               << "\",\"installed\":" << (installed ? "true" : "false")
               << ",\"downloadUrl\":\"" << catalog[i].url << "\"}";
        }
        ss << "]}";
        return ss.str();
    }

    if (method == "download_template") {
        std::string tplId = params.has("id") ? params["id"].asStr("first_person") : "first_person";
        std::string url   = params.has("url") ? params["url"].asStr("") : "";
        if (url.empty()) url = "https://github.com/Gl1ch5/VERO-Engine/releases/download/v0.6.2.6/VeroDemo-0.6.2.6.zip";
        std::error_code ec;
        fs::path tplRoot = getDataRoot() / L"templates";
        fs::path destDir = tplRoot / toWide(tplId);
        fs::path tmpZip  = tplRoot / (toWide(tplId) + L".zip");
        fs::create_directories(tplRoot, ec);
        std::string err;
        if (!httpRequest(url, nullptr, &tmpZip, err)) {
            return "{\"ok\":false,\"error\":\"Template download failed: " + jsonEsc(err) + "\"}";
        }
        fs::path extractTmp = tplRoot / (toWide(tplId) + L"_extract");
        fs::remove_all(extractTmp, ec);
        if (!extractZipSilent(tmpZip, extractTmp)) {
            fs::remove(tmpZip, ec);
            return "{\"ok\":false,\"error\":\"Failed to extract template archive\"}";
        }
        fs::remove(tmpZip, ec);
        // Locate template folder inside archive (VeroDemo-WelcomeGym / VeroDemo-FirstPerson / templates/<id> / recursive)
        fs::path foundVero;
        if (tplId == "welcome_gym")  foundVero = findProjectVeroRecursive(extractTmp / L"VeroDemo-WelcomeGym");
        if (tplId == "first_person") foundVero = findProjectVeroRecursive(extractTmp / L"VeroDemo-FirstPerson");
        if (foundVero.empty()) foundVero = findProjectVeroRecursive(extractTmp / L"templates" / toWide(tplId));
        if (foundVero.empty()) {
            // Also handle GitHub source zip root folder (VERO-Engine-0.6.2.6/templates/<id>)
            for (const auto& entry : fs::directory_iterator(extractTmp, ec)) {
                if (entry.is_directory()) {
                    fs::path cand = findProjectVeroRecursive(entry.path() / L"templates" / toWide(tplId));
                    if (!cand.empty()) { foundVero = cand; break; }
                }
            }
        }
        if (foundVero.empty()) foundVero = findProjectVeroRecursive(extractTmp);
        if (foundVero.empty()) {
            fs::remove_all(extractTmp, ec);
            return "{\"ok\":false,\"error\":\"No project.vero found inside downloaded template\"}";
        }
        fs::remove_all(destDir, ec);
        fs::create_directories(destDir, ec);
        fs::copy(foundVero.parent_path(), destDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        fs::remove_all(extractTmp, ec);
        return "{\"ok\":true,\"id\":\"" + jsonEsc(tplId) + "\"}";
    }

    if (method == "clone_project") {
        std::string srcVero = params.has("path") ? params["path"].asStr() : "";
        std::string newName = params.has("newName") ? params["newName"].asStr() : "";
        if (srcVero.empty()) return "{\"ok\":false,\"error\":\"Source project path required\"}";
        fs::path srcDir = fs::path(toWide(srcVero)).parent_path();
        if (newName.empty()) newName = toUtf8(srcDir.filename().wstring()) + "_Copy";
        fs::path dstDir = srcDir.parent_path() / toWide(newName);
        std::error_code ec;
        fs::create_directories(dstDir, ec);
        fs::copy(srcDir, dstDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        ProjectEntry entry; std::string err;
        registerProjectVero(st, dstDir / L"project.vero", entry, err);
        return "{\"ok\":true,\"projects\":" + serializeProjectsArray(st.projects) + "}";
    }

    if (method == "open_doc") {
        std::string doc = params.has("doc") ? params["doc"].asStr("AGENTS.md") : "AGENTS.md";
        std::string url = "https://github.com/" + st.repo + "/blob/main/" + doc;
        ShellExecuteW(g_hwnd, L"open", toWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return "{\"ok\":true}";
    }

    if (method == "launch_project") {
        std::string projPath      = params.has("path") ? params["path"].asStr() : "";
        bool hasPlayMode          = params.has("playMode");
        bool playMode             = hasPlayMode ? params["playMode"].asBool(false) : (st.defaultLaunchMode == "play");
        bool smokeTest            = params.has("smokeTest") && params["smokeTest"].asBool(false);
        std::string extraArgs     = params.has("extraArgs") ? params["extraArgs"].asStr("") : "";
        std::string enginePath    = params.has("enginePath") ? params["enginePath"].asStr("") : "";
        std::string engineVersion = params.has("engineVersion") ? params["engineVersion"].asStr("") : "";

        // If engineVersion not explicitly passed, look up saved version for this project
        if (engineVersion.empty() && !projPath.empty()) {
            for (const auto& proj : st.projects) {
                if (_stricmp(proj.path.c_str(), projPath.c_str()) == 0) {
                    engineVersion = proj.engineVersion;
                    break;
                }
            }
        }

        auto vers = scanInstalledVersions(st);
        fs::path exePath;
        std::string launchedVer;
        if (!enginePath.empty() && fs::exists(toWide(enginePath))) {
            exePath = fs::path(toWide(enginePath));
            launchedVer = engineVersion.empty() ? "custom" : engineVersion;
        } else if (const EngineBuild* chosen = resolveEngineBuild(st, vers, engineVersion)) {
            exePath = fs::path(toWide(chosen->path));
            launchedVer = chosen->version;
        } else {
            return "{\"ok\":false,\"error\":\"No VERO Engine build installed. Install it in the Engine tab or click Add local build.\"}";
        }

        std::wstring cmdArgs = L"--project \"" + toWide(projPath) + L"\"";
        if (playMode)   cmdArgs += L" --play";
        if (smokeTest)  cmdArgs += L" --smoke-test";
        if (st.rtBackend == "sw") cmdArgs += L" --sw-rt";
        if (st.windowResolution != "default" && !st.windowResolution.empty()) {
            size_t xPos = st.windowResolution.find('x');
            if (xPos != std::string::npos) {
                std::string wStr = st.windowResolution.substr(0, xPos);
                std::string hStr = st.windowResolution.substr(xPos + 1);
                if (!wStr.empty() && !hStr.empty()) {
                    cmdArgs += L" --width " + toWide(wStr) + L" --height " + toWide(hStr);
                }
            }
        }
        if (st.slVerbose) cmdArgs += L" --sl-verbose";
        if (!st.extraArgs.empty()) cmdArgs += L" " + toWide(st.extraArgs);
        if (!extraArgs.empty()) cmdArgs += L" " + toWide(extraArgs);

        HINSTANCE hRes = ShellExecuteW(g_hwnd, L"open", exePath.wstring().c_str(), cmdArgs.c_str(),
                                       exePath.parent_path().wstring().c_str(), SW_SHOWNORMAL);
        if ((INT_PTR)hRes <= 32) {
            return "{\"ok\":false,\"error\":\"Failed to launch VeroEngine.exe\"}";
        }
        if (st.onLaunchAction == "minimize" && g_hwnd) {
            ShowWindow(g_hwnd, SW_MINIMIZE);
        } else if (st.onLaunchAction == "close" && g_hwnd) {
            PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        }
        return "{\"ok\":true,\"launchedVersion\":\"" + jsonEsc(launchedVer) + "\"}";
    }

    if (method == "check_latest_release") {
        std::string body, err;
        std::string url = "https://api.github.com/repos/" + st.repo + "/releases/latest";
        if (!httpRequest(url, &body, nullptr, err)) {
            return "{\"ok\":false,\"error\":\"" + jsonEsc(err) + "\"}";
        }
        try {
            auto j = aether::Json::parse(body);
            std::string tag = j.has("tag_name") ? j["tag_name"].asStr() : "";
            std::string ver = (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) ? tag.substr(1) : tag;
            std::string name = j.has("name") ? j["name"].asStr(tag) : tag;
            std::string pub = j.has("published_at") ? j["published_at"].asStr() : "";

            std::ostringstream ss;
            ss << "{\"ok\":true,\"tag\":\"" << jsonEsc(tag)
               << "\",\"version\":\"" << jsonEsc(ver)
               << "\",\"name\":\"" << jsonEsc(name)
               << "\",\"publishedAt\":\"" << jsonEsc(pub) << "\",\"assets\":[";
            if (j.has("assets") && j["assets"].isArray()) {
                for (size_t i = 0; i < j["assets"].aval.size(); ++i) {
                    const auto& a = j["assets"].aval[i];
                    ss << "{\"name\":\"" << jsonEsc(a["name"].asStr())
                       << "\",\"url\":\"" << jsonEsc(a["browser_download_url"].asStr()) << "\"}"
                       << (i + 1 < j["assets"].aval.size() ? "," : "");
                }
            }
            ss << "]}";
            return ss.str();
        } catch (...) {
            return "{\"ok\":false,\"error\":\"Failed to parse GitHub response\"}";
        }
    }

    if (method == "fetch_changelogs") {
        std::string body, err;
        std::string url = "https://api.github.com/repos/" + st.repo + "/releases?per_page=10";
        if (!httpRequest(url, &body, nullptr, err)) {
            return "{\"ok\":false,\"releases\":[],\"error\":\"" + jsonEsc(err) + "\"}";
        }
        try {
            auto arr = aether::Json::parse(body);
            std::ostringstream ss;
            ss << "{\"ok\":true,\"releases\":[";
            if (arr.isArray()) {
                for (size_t i = 0; i < arr.aval.size(); ++i) {
                    const auto& r = arr.aval[i];
                    std::string tag = r.has("tag_name") ? r["tag_name"].asStr() : "";
                    std::string title = r.has("name") ? r["name"].asStr(tag) : tag;
                    std::string date = r.has("published_at") ? r["published_at"].asStr() : "";
                    if (date.size() > 10) date.resize(10);
                    std::string rbody = r.has("body") ? r["body"].asStr() : "";
                    ss << "{\"tag\":\"" << jsonEsc(tag)
                       << "\",\"title\":\"" << jsonEsc(title)
                       << "\",\"date\":\"" << jsonEsc(date)
                       << "\",\"body\":\"" << jsonEsc(rbody) << "\"}"
                       << (i + 1 < arr.aval.size() ? "," : "");
                }
            }
            ss << "]}";
            return ss.str();
        } catch (...) {
            return "{\"ok\":false,\"releases\":[]}";
        }
    }

    if (method == "install_engine_version") {
        std::string url = params.has("url") ? params["url"].asStr() : "";
        std::string ver = params.has("version") ? params["version"].asStr("latest") : "latest";
        fs::path tmpZip = getUpdatesDir() / toWide("VeroEngine-" + ver + ".zip");
        std::string err;
        if (!httpRequest(url, nullptr, &tmpZip, err)) {
            return "{\"ok\":false,\"error\":\"" + jsonEsc(err) + "\"}";
        }
        fs::path destDir = getVersionsDir() / toWide(ver);
        if (!extractZipSilent(tmpZip, destDir)) {
            return "{\"ok\":false,\"error\":\"Failed to extract engine zip\"}";
        }
        std::error_code ec;
        fs::remove(tmpZip, ec);
        st.defaultEngineVersion = ver;
        saveState(st);
        auto vers = scanInstalledVersions(st);
        return "{\"ok\":true,\"installedVersions\":" + serializeVersionsArray(vers) +
               ",\"defaultEngineVersion\":\"" + jsonEsc(st.defaultEngineVersion) + "\"}";
    }

    if (method == "install_demo_project") {
        std::string url = params.has("url") ? params["url"].asStr() : "";
        std::string name = params.has("name") ? params["name"].asStr("VeroDemo") : "VeroDemo";
        fs::path tmpZip = getUpdatesDir() / toWide(name + ".zip");
        std::string err;
        if (!httpRequest(url, nullptr, &tmpZip, err)) {
            return "{\"ok\":false,\"error\":\"" + jsonEsc(err) + "\"}";
        }
        fs::path destDir = getDefaultProjDir() / toWide(name);
        if (!extractZipSilent(tmpZip, destDir)) {
            return "{\"ok\":false,\"error\":\"Failed to extract demo archive\"}";
        }
        std::error_code ec;
        fs::remove(tmpZip, ec);
        fs::path veroFile = findProjectVeroRecursive(destDir);
        if (veroFile.empty()) {
            return "{\"ok\":false,\"error\":\"project.vero not found in demo archive\"}";
        }
        ProjectEntry entry;
        if (!registerProjectVero(st, veroFile, entry, err)) {
            return "{\"ok\":false,\"error\":\"" + jsonEsc(err) + "\"}";
        }
        return "{\"ok\":true,\"projects\":" + serializeProjectsArray(st.projects) + "}";
    }

    if (method == "export_build") {
        std::string projPath = params.has("path") ? params["path"].asStr() : "";
        if (projPath.empty()) return "{\"ok\":false,\"error\":\"Missing project path\"}";
        fs::path pDir = fs::path(toWide(projPath));
        if (pDir.filename() == L"project.vero") pDir = pDir.parent_path();
        fs::path outDir = pDir.parent_path() / (pDir.filename().wstring() + L"_Build");
        std::error_code ec;
        fs::create_directories(outDir / L"project", ec);
        fs::copy_file(getExeDir() / L"VeroEngine.exe", outDir / L"VeroEngine.exe", fs::copy_options::overwrite_existing, ec);
        std::ofstream bat(outDir / L"Play.bat", std::ios::binary);
        bat << "@echo off\r\ncd /d \"%~dp0\"\r\nstart \"\" \"VeroEngine.exe\" --project \"project\\project.vero\" --play\r\n";
        return "{\"ok\":true,\"outputDir\":\"" + jsonEsc(toUtf8(outDir.wstring())) + "\"}";
    }

    if (method == "self_update_launcher") {
        std::string url = params.has("url") ? params["url"].asStr() : "";
        std::string fname = params.has("filename") ? params["filename"].asStr("VeroLauncher-Setup.exe") : "VeroLauncher-Setup.exe";
        fs::path downloaded = getUpdatesDir() / toWide(fname);
        std::string err;
        if (!httpRequest(url, nullptr, &downloaded, err)) {
            return "{\"ok\":false,\"error\":\"" + jsonEsc(err) + "\"}";
        }

        // Launch detached background updater agent VeroUpdater.exe
        fs::path updaterExe = getExeDir() / L"VeroUpdater.exe";
        if (!fs::exists(updaterExe)) {
            return "{\"ok\":false,\"error\":\"VeroUpdater.exe not found next to launcher\"}";
        }
        DWORD pid = GetCurrentProcessId();
        std::wstring cmd = L"\"" + updaterExe.wstring() + L"\" --pid " + std::to_wstring(pid) +
                           L" --source \"" + downloaded.wstring() + L"\" --target \"" + getExePath().wstring() + L"\" --relaunch";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> buf(cmd.begin(), cmd.end());
        buf.push_back(L'\0');
        if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS | CREATE_NO_WINDOW,
                            nullptr, nullptr, &si, &pi)) {
            return "{\"ok\":false,\"error\":\"Failed to start background updater\"}";
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        return "{\"ok\":true}";
    }

    if (method == "copy_to_clipboard") {
        std::string text = params.has("text") ? params["text"].asStr() : "";
        std::wstring w = toWide(text);
        bool ok = false;
        if (OpenClipboard(g_hwnd)) {
            EmptyClipboard();
            HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
            if (hMem) {
                void* dst = GlobalLock(hMem);
                if (dst) {
                    memcpy(dst, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
                    GlobalUnlock(hMem);
                    SetClipboardData(CF_UNICODETEXT, hMem);
                    ok = true;
                }
            }
            CloseClipboard();
        }
        return ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"Clipboard open failed\"}";
    }

    if (method == "get_toolchain_status") {
        fs::path zigExe = getToolchainDir() / L"zig.exe";
        std::error_code ec;
        bool installed = fs::exists(zigExe, ec);
        return "{\"ok\":true,\"installed\":" + std::string(installed ? "true" : "false") +
               ",\"zigPath\":\"" + jsonEsc(installed ? toUtf8(zigExe.wstring()) : "") +
               "\",\"toolchainDir\":\"" + jsonEsc(toUtf8(getToolchainDir().wstring())) + "\"}";
    }

    if (method == "install_zig_toolchain") {
        const std::string zigUrl = "https://ziglang.org/download/0.14.1/zig-windows-x86_64-0.14.1.zip";
        fs::path tmpZip = getUpdatesDir() / L"zig-windows-x86_64-0.14.1.zip";
        std::string err;
        if (!httpRequest(zigUrl, nullptr, &tmpZip, err)) {
            return "{\"ok\":false,\"error\":\"Download failed: " + jsonEsc(err) + "\"}";
        }
        fs::path tmpExtract = getDataRoot() / L"toolchain" / L"zig_extract_tmp";
        std::error_code ec;
        fs::remove_all(tmpExtract, ec);
        if (!extractZipSilent(tmpZip, tmpExtract)) {
            fs::remove(tmpZip, ec);
            return "{\"ok\":false,\"error\":\"Failed to extract Zig archive\"}";
        }
        fs::remove(tmpZip, ec);

        // Locate zig.exe inside extracted archive (typically in zig-windows-x86_64-0.14.1/)
        fs::path srcRoot;
        for (const auto& entry : fs::recursive_directory_iterator(tmpExtract, ec)) {
            if (entry.is_regular_file() && entry.path().filename() == L"zig.exe") {
                srcRoot = entry.path().parent_path();
                break;
            }
        }
        if (srcRoot.empty()) {
            fs::remove_all(tmpExtract, ec);
            return "{\"ok\":false,\"error\":\"zig.exe not found inside archive\"}";
        }
        fs::path destDir = getToolchainDir();
        fs::remove_all(destDir, ec);
        fs::create_directories(destDir.parent_path(), ec);
        fs::rename(srcRoot, destDir, ec);
        if (ec) {
            fs::copy(srcRoot, destDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        }
        fs::remove_all(tmpExtract, ec);

        fs::path zigExe = destDir / L"zig.exe";
        bool installed = fs::exists(zigExe, ec);
        if (!installed) {
            return "{\"ok\":false,\"error\":\"Failed to finalize Zig toolchain install\"}";
        }
        return "{\"ok\":true,\"installed\":true,\"zigPath\":\"" + jsonEsc(toUtf8(zigExe.wstring())) +
               "\",\"toolchainDir\":\"" + jsonEsc(toUtf8(destDir.wstring())) + "\"}";
    }

    if (method == "list_project_addons") {
        std::string projPath = params.has("projectPath") ? params["projectPath"].asStr() : "";
        if (projPath.empty()) return "{\"ok\":true,\"addons\":[]}";
        fs::path pDir = fs::path(toWide(projPath));
        if (pDir.filename() == L"project.vero") pDir = pDir.parent_path();
        fs::path addonsDir = pDir / L"addons";
        std::error_code ec;
        std::string out = "{\"ok\":true,\"addons\":[";
        bool first = true;
        if (fs::exists(addonsDir, ec) && fs::is_directory(addonsDir, ec)) {
            for (const auto& dirIt : fs::directory_iterator(addonsDir, ec)) {
                if (!dirIt.is_directory()) continue;
                fs::path aj = dirIt.path() / L"addon.json";
                if (!fs::exists(aj, ec)) continue;
                std::string id = toUtf8(dirIt.path().filename().wstring());
                std::string name = id, ver = "1.0.0", type = "script", entry = "";
                std::ifstream ifs(aj, std::ios::binary);
                if (ifs) {
                    std::string raw((std::istreambuf_iterator<char>(ifs)), {});
                    try {
                        aether::Json j = aether::Json::parse(raw);
                        if (j.has("id")) id = j["id"].asStr(id);
                        if (j.has("name")) name = j["name"].asStr(name);
                        if (j.has("version")) ver = j["version"].asStr(ver);
                        if (j.has("type")) type = j["type"].asStr(type);
                        if (j.has("entry")) entry = j["entry"].asStr(entry);
                    } catch (...) {}
                }
                if (!first) out += ",";
                first = false;
                out += "{\"id\":\"" + jsonEsc(id) + "\",\"name\":\"" + jsonEsc(name) +
                       "\",\"version\":\"" + jsonEsc(ver) + "\",\"type\":\"" + jsonEsc(type) +
                       "\",\"entry\":\"" + jsonEsc(entry) + "\",\"dir\":\"" + jsonEsc(toUtf8(dirIt.path().wstring())) + "\"}";
            }
        }
        out += "]}";
        return out;
    }

    if (method == "submit_addon_optin") {
        std::string projPath = params.has("projectPath") ? params["projectPath"].asStr() : "";
        std::string addonId = params.has("addonId") ? params["addonId"].asStr() : "";
        std::string uploadUrl = params.has("uploadUrl") ? params["uploadUrl"].asStr() : "";
        bool doUpload = params.has("doUpload") && params["doUpload"].asBool(false);
        if (projPath.empty() || addonId.empty()) {
            return "{\"ok\":false,\"error\":\"Missing projectPath or addonId\"}";
        }
        fs::path pDir = fs::path(toWide(projPath));
        if (pDir.filename() == L"project.vero") pDir = pDir.parent_path();
        fs::path addonDir = pDir / L"addons" / toWide(addonId);
        std::error_code ec;
        if (!fs::exists(addonDir, ec)) {
            return "{\"ok\":false,\"error\":\"Addon folder not found\"}";
        }
        fs::path zipOut = pDir / L"addons" / toWide(addonId + "_share.zip");
        fs::remove(zipOut, ec);

        // Package addon directory into zip via PowerShell Compress-Archive
        std::wstring psCmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"Compress-Archive -Path '" +
                             addonDir.wstring() + L"\\*' -DestinationPath '" + zipOut.wstring() + L"' -Force\"";
        STARTUPINFOW si{}; si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> cmdBuf(psCmd.begin(), psCmd.end());
        cmdBuf.push_back(L'\0');
        if (CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, 30000);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        if (!fs::exists(zipOut, ec)) {
            return "{\"ok\":false,\"error\":\"Failed to package addon zip\"}";
        }
        std::string uploadNote = "Packaged locally (no upload requested)";
        if (doUpload && !uploadUrl.empty()) {
            std::wstring curlCmd = L"curl.exe -sS --max-time 25 -X POST -F \"addon_id=" + toWide(addonId) +
                                   L"\" -F \"file=@" + zipOut.wstring() + L"\" \"" + toWide(uploadUrl) + L"\"";
            STARTUPINFOW csi{}; csi.cb = sizeof(csi);
            PROCESS_INFORMATION cpi{};
            std::vector<wchar_t> cBuf(curlCmd.begin(), curlCmd.end());
            cBuf.push_back(L'\0');
            DWORD exitCode = 1;
            if (CreateProcessW(nullptr, cBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &csi, &cpi)) {
                WaitForSingleObject(cpi.hProcess, 30000);
                GetExitCodeProcess(cpi.hProcess, &exitCode);
                CloseHandle(cpi.hThread);
                CloseHandle(cpi.hProcess);
            }
            uploadNote = (exitCode == 0) ? "Uploaded to server" : "Packaged locally (server upload returned error or offline)";
        }
        return "{\"ok\":true,\"zipPath\":\"" + jsonEsc(toUtf8(zipOut.wstring())) +
               "\",\"note\":\"" + jsonEsc(uploadNote) + "\"}";
    }

    return "{\"ok\":false,\"error\":\"Unknown method\"}";
}

// -----------------------------------------------------------------------------
// Minimal COM callback template for WebView2 (works cleanly on MSVC & MinGW)
// -----------------------------------------------------------------------------
template <typename Interface, typename Fn>
class Wv2Callback final : public Interface {
    std::atomic<ULONG> m_ref{1};
    Fn m_fn;
public:
    explicit Wv2Callback(Fn fn) : m_fn(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown) { *ppv = static_cast<Interface*>(this); AddRef(); return S_OK; }
        *ppv = static_cast<Interface*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --m_ref;
        if (r == 0) delete this;
        return r;
    }
    template <typename... Args>
    HRESULT invoke(Args... args) { return m_fn(args...); }
};

class EnvCompletedHandler final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    std::atomic<ULONG> m_ref{1};
    std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> m_fn;
public:
    explicit EnvCompletedHandler(std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> fn) : m_fn(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --m_ref; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Environment* env) override { return m_fn(res, env); }
};

class CtrlCompletedHandler final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
    std::atomic<ULONG> m_ref{1};
    std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> m_fn;
public:
    explicit CtrlCompletedHandler(std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> fn) : m_fn(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --m_ref; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Controller* ctrl) override { return m_fn(res, ctrl); }
};

class MsgReceivedHandler final : public ICoreWebView2WebMessageReceivedEventHandler {
    std::atomic<ULONG> m_ref{1};
    std::function<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> m_fn;
public:
    explicit MsgReceivedHandler(std::function<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> fn) : m_fn(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_ref; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --m_ref; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) override { return m_fn(sender, args); }
};

static void resizeWebView() {
    if (!g_controller || !g_hwnd) return;
    RECT rc{};
    GetClientRect(g_hwnd, &rc);
    g_controller->put_Bounds(rc);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            resizeWebView();
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            mmi->ptMinTrackSize.x = 960;
            mmi->ptMinTrackSize.y = 620;
            return 0;
        }
        case WM_RPC_RESPONSE: {
            auto* rep = reinterpret_cast<RpcReply*>(lp);
            if (rep) {
                if (g_webview) {
                    std::string js = "window.__veroNativeResolve(" + std::to_string(rep->id) + "," + rep->json + ");";
                    g_webview->ExecuteScript(toWide(js).c_str(), nullptr);
                }
                delete rep;
            }
            return 0;
        }
        case WM_DESTROY:
            if (g_webview) { g_webview->Release(); g_webview = nullptr; }
            if (g_controller) { g_controller->Close(); g_controller->Release(); g_controller = nullptr; }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    HICON hIconBig = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    HICON hIconSm = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));

    if (!hIconBig || !hIconSm) {
        fs::path icoPath = getExeDir() / L"assets" / L"vero_logo.ico";
        if (fs::exists(icoPath)) {
            if (!hIconBig) {
                hIconBig = static_cast<HICON>(LoadImageW(
                    nullptr, icoPath.wstring().c_str(), IMAGE_ICON,
                    GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_LOADFROMFILE));
            }
            if (!hIconSm) {
                hIconSm = static_cast<HICON>(LoadImageW(
                    nullptr, icoPath.wstring().c_str(), IMAGE_ICON,
                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_LOADFROMFILE));
            }
        }
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = hIconBig;
    wc.hIconSm = hIconSm ? hIconSm : hIconBig;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(10, 10, 10));
    wc.lpszClassName = L"VeroLauncherWindowClass";
    RegisterClassExW(&wc);

    int w = 1180, h = 760;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    g_hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"VERO Launcher",
        WS_OVERLAPPEDWINDOW, sx, sy, w, h,
        nullptr, nullptr, hInst, nullptr
    );
    if (!g_hwnd) return 1;

    if (hIconBig) SendMessageW(g_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIconBig));
    if (hIconSm || hIconBig) SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIconSm ? hIconSm : hIconBig));

    // Sync embedded UI assets to %LOCALAPPDATA%\VeroEngine\launcher_web so self-updates
    // always reflect the latest UI even when VeroLauncher.exe is updated in place.
    syncEmbeddedUiToDisk();

    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(g_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));
    ShowWindow(g_hwnd, nCmdShow);
    UpdateWindow(g_hwnd);

    fs::path userDataDir = getDataRoot() / L"webview2_data";
    std::error_code ec;
    fs::create_directories(userDataDir, ec);

    auto* envHandler = new EnvCompletedHandler([](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
        if (FAILED(hr) || !env) {
            MessageBoxW(g_hwnd,
                        L"Microsoft Edge WebView2 Runtime is required to run VERO Launcher.\n"
                        L"Please install WebView2 Runtime from Microsoft.",
                        L"VERO Launcher", MB_OK | MB_ICONERROR);
            return hr;
        }
        auto* ctrlHandler = new CtrlCompletedHandler([](HRESULT hr2, ICoreWebView2Controller* ctrl) -> HRESULT {
            if (FAILED(hr2) || !ctrl) return hr2;
            g_controller = ctrl;
            g_controller->AddRef();
            g_controller->get_CoreWebView2(&g_webview);

            resizeWebView();

            if (g_webview) {
                // Disable default browser context menu / zoom clutter
                ICoreWebView2Settings* settings = nullptr;
                if (SUCCEEDED(g_webview->get_Settings(&settings)) && settings) {
                    settings->put_AreDefaultContextMenusEnabled(FALSE);
                    settings->put_IsStatusBarEnabled(FALSE);
                    settings->put_IsZoomControlEnabled(FALSE);
                    settings->Release();
                }

                // Map https://vero.local/ -> synced embedded web root in LocalAppData
                ICoreWebView2_3* wv3 = nullptr;
                if (SUCCEEDED(g_webview->QueryInterface(IID_ICoreWebView2_3, reinterpret_cast<void**>(&wv3))) && wv3) {
                    wv3->SetVirtualHostNameToFolderMapping(
                        L"vero.local", getWebRoot().wstring().c_str(),
                        COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
                    wv3->Release();
                }

                // Register JS -> C++ RPC handler
                EventRegistrationToken tok{};
                auto* msgHandler = new MsgReceivedHandler([](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                    LPWSTR wMsg = nullptr;
                    if (FAILED(args->TryGetWebMessageAsString(&wMsg)) || !wMsg) return S_OK;
                    std::string raw = toUtf8(wMsg);
                    CoTaskMemFree(wMsg);

                    int callId = 0;
                    std::string method;
                    aether::Json params;
                    try {
                        auto j = aether::Json::parse(raw);
                        callId = j.has("id") ? (int)j["id"].asNum(0) : 0;
                        method = j.has("method") ? j["method"].asStr() : "";
                        if (j.has("params")) params = j["params"];
                    } catch (...) {
                        return S_OK;
                    }

                    // UI dialogs must run on UI thread; network/download/extract run on worker thread
                    bool runOnUiThread = (method == "pick_folder" || method == "pick_icon" ||
                                          method == "import_project" || method == "import_engine" ||
                                          method == "open_folder" || method == "launch_project" || method == "copy_to_clipboard");
                    if (runOnUiThread) {
                        std::string resp = handleRpcSync(method, params);
                        PostMessageW(g_hwnd, WM_RPC_RESPONSE, 0, reinterpret_cast<LPARAM>(new RpcReply{callId, std::move(resp)}));
                    } else {
                        std::thread([callId, method, params]() {
                            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                            std::string resp = handleRpcSync(method, params);
                            PostMessageW(g_hwnd, WM_RPC_RESPONSE, 0, reinterpret_cast<LPARAM>(new RpcReply{callId, std::move(resp)}));
                            CoUninitialize();
                        }).detach();
                    }
                    return S_OK;
                });
                g_webview->add_WebMessageReceived(msgHandler, &tok);
                msgHandler->Release();

                g_webview->Navigate(L"https://vero.local/ui/index.html?v=0.6.2.6");
            }
            return S_OK;
        });
        env->CreateCoreWebView2Controller(g_hwnd, ctrlHandler);
        ctrlHandler->Release();
        return S_OK;
    });

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, userDataDir.wstring().c_str(), nullptr, envHandler);
    envHandler->Release();
    if (FAILED(hr)) {
        MessageBoxW(g_hwnd, L"Failed to initialize Microsoft Edge WebView2.", L"VERO Launcher", MB_OK | MB_ICONERROR);
        return 1;
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return 0;
}
