#pragma once
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace vero {

// Project & System TTF/OTF Font discovery and byte loader (backed by stb_truetype.h in Ps1Hud & Dear ImGui)
class FontLoader {
public:
    std::vector<std::string> discoveredFonts;

    void scanDirectory(const std::string& dirPath) {
        if (dirPath.empty() || !std::filesystem::exists(dirPath)) return;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(dirPath)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (ext == ".ttf" || ext == ".otf") {
                discoveredFonts.push_back(entry.path().string());
            }
        }
    }

    static bool loadFontBytes(const std::string& path, std::vector<uint8_t>& outBytes) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        f.seekg(0, std::ios::end);
        std::streamsize sz = f.tellg();
        if (sz <= 0) return false;
        f.seekg(0, std::ios::beg);
        outBytes.resize(size_t(sz));
        return bool(f.read(reinterpret_cast<char*>(outBytes.data()), sz));
    }
};

} // namespace vero
