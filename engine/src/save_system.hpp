#pragma once
// VERO Engine v0.6.1 — Lightweight JSON Save/Load System (%APPDATA%\VeroEngine\saves\<project_name>\)
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace vero {

class SaveSystem {
public:
    std::string projectName = "DefaultProject";
    std::string customRootDir; // optional override for deterministic unit tests

    std::filesystem::path getSaveDir() const {
        namespace fs = std::filesystem;
        fs::path root;
        if (!customRootDir.empty()) {
            root = fs::path(customRootDir);
        } else {
#ifdef _WIN32
            const char* appdata = std::getenv("APPDATA");
            root = appdata ? (fs::path(appdata) / "VeroEngine" / "saves") : fs::path("saves");
#else
            const char* home = std::getenv("HOME");
            root = home ? (fs::path(home) / ".local" / "share" / "VeroEngine" / "saves") : fs::path("/tmp/vero_saves");
#endif
        }
        std::string safeProj = sanitize(projectName.empty() ? "DefaultProject" : projectName);
        return root / safeProj;
    }

    std::filesystem::path getSlotPath(const std::string& slot) const {
        return getSaveDir() / (sanitize(slot.empty() ? "slot0" : slot) + ".json");
    }

    bool write(const std::string& slot, const std::string& jsonData) const {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::create_directories(getSaveDir(), ec);
        fs::path p = getSlotPath(slot);
        fs::path tmp = p;
        tmp += ".tmp";
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            if (!f) return false;
            f << jsonData;
            if (!f.good()) return false;
        }
        fs::rename(tmp, p, ec);
        if (ec) {
            fs::path bak = p; bak += ".bak";
            std::error_code ecBak, ecSwap, ecRestore;
            fs::remove(bak, ecBak); ecBak.clear();
            bool hasOrig = fs::exists(p, ecBak);
            if (hasOrig) {
                fs::rename(p, bak, ecBak);
                if (ecBak) return false;
            }
            fs::rename(tmp, p, ecSwap);
            if (ecSwap) {
                if (hasOrig) fs::rename(bak, p, ecRestore);
                return false;
            }
            if (hasOrig) fs::remove(bak, ecBak);
            return true;
        }
        return true;
    }

    bool exists(const std::string& slot) const {
        std::error_code ec;
        return std::filesystem::exists(getSlotPath(slot), ec);
    }

    std::string read(const std::string& slot, bool* okOut = nullptr) const {
        std::ifstream f(getSlotPath(slot), std::ios::binary);
        if (!f) {
            if (okOut) *okOut = false;
            return "";
        }
        std::ostringstream ss;
        ss << f.rdbuf();
        if (okOut) *okOut = true;
        return ss.str();
    }

    bool remove(const std::string& slot) const {
        std::error_code ec;
        return std::filesystem::remove(getSlotPath(slot), ec);
    }

private:
    static std::string sanitize(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (char c : s) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '_' || c == '-') {
                out.push_back(c);
            } else {
                out.push_back('_');
            }
        }
        return out.empty() ? "default" : out;
    }
};

} // namespace vero
