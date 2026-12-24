#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#else
  #include <dirent.h>
#endif

namespace aether {

struct CubeLut3D {
    uint32_t size = 0; // e.g. 17, 32, 33
    std::string name;
    std::string path;
    std::vector<uint8_t> rgba8; // size * size * size * 4 (R fastest, G middle, B slowest)

    void makeIdentity(uint32_t n = 2) {
        size = n;
        name = "None (Identity)";
        path.clear();
        rgba8.resize(size_t(n) * n * n * 4);
        for (uint32_t b = 0; b < n; ++b) {
            for (uint32_t g = 0; g < n; ++g) {
                for (uint32_t r = 0; r < n; ++r) {
                    size_t idx = (size_t(b) * n * n + size_t(g) * n + r) * 4;
                    rgba8[idx + 0] = uint8_t(std::round(255.0f * float(r) / float(n - 1)));
                    rgba8[idx + 1] = uint8_t(std::round(255.0f * float(g) / float(n - 1)));
                    rgba8[idx + 2] = uint8_t(std::round(255.0f * float(b) / float(n - 1)));
                    rgba8[idx + 3] = 255;
                }
            }
        }
    }

    bool loadCubeFile(const std::string& filePath) {
        std::ifstream f(filePath);
        if (!f.is_open()) {
            std::cerr << "[Aether LUT] Failed to open .cube file: " << filePath << "\n";
            return false;
        }
        uint32_t lutSize = 0;
        std::vector<float> rgb;
        std::string line;
        while (std::getline(f, line)) {
            // Strip CR and comments
            auto hashPos = line.find('#');
            if (hashPos != std::string::npos) line.resize(hashPos);
            // Trim leading spaces
            size_t start = line.find_first_not_of(" \t\r\n");
            if (start == std::string::npos) continue;
            std::istringstream iss(line.substr(start));
            std::string tok;
            iss >> tok;
            if (tok.empty()) continue;
            if (tok == "LUT_3D_SIZE") {
                iss >> lutSize;
                if (lutSize >= 2 && lutSize <= 65) {
                    rgb.reserve(size_t(lutSize) * lutSize * lutSize * 3);
                }
                continue;
            }
            if (tok == "TITLE" || tok == "DOMAIN_MIN" || tok == "DOMAIN_MAX" || tok == "LUT_1D_SIZE") {
                continue;
            }
            // Parse 3 floats
            try {
                float r = std::stof(tok);
                float g = 0.0f, b = 0.0f;
                if (iss >> g >> b) {
                    rgb.push_back(std::clamp(r, 0.0f, 1.0f));
                    rgb.push_back(std::clamp(g, 0.0f, 1.0f));
                    rgb.push_back(std::clamp(b, 0.0f, 1.0f));
                }
            } catch (...) {
                // Ignore unrecognized metadata lines
            }
        }

        if (lutSize < 2 || lutSize > 65) {
            std::cerr << "[Aether LUT] Invalid LUT_3D_SIZE in " << filePath << "\n";
            return false;
        }
        size_t expected = size_t(lutSize) * lutSize * lutSize;
        if (rgb.size() < expected * 3) {
            std::cerr << "[Aether LUT] Incomplete .cube data in " << filePath
                      << " (got " << (rgb.size() / 3) << ", expected " << expected << ")\n";
            return false;
        }

        size = lutSize;
        path = filePath;
        size_t slash = filePath.find_last_of("/\\");
        name = (slash != std::string::npos) ? filePath.substr(slash + 1) : filePath;
        rgba8.resize(expected * 4);
        for (size_t i = 0; i < expected; ++i) {
            rgba8[i * 4 + 0] = uint8_t(std::round(rgb[i * 3 + 0] * 255.0f));
            rgba8[i * 4 + 1] = uint8_t(std::round(rgb[i * 3 + 1] * 255.0f));
            rgba8[i * 4 + 2] = uint8_t(std::round(rgb[i * 3 + 2] * 255.0f));
            rgba8[i * 4 + 3] = 255;
        }
        std::cout << "[Aether LUT] Loaded 3D LUT: " << name << " (" << size << "^3)\n";
        return true;
    }

    static std::vector<std::string> scanLutDirectory(const std::string& dir = "assets/luts") {
        std::vector<std::string> out;
#ifdef _WIN32
        std::string pattern = dir + "\\*.cube";
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    out.push_back(dir + "/" + std::string(fd.cFileName));
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
#else
        DIR* d = opendir(dir.c_str());
        if (d) {
            struct dirent* ent;
            while ((ent = readdir(d)) != nullptr) {
                std::string fn = ent->d_name;
                if (fn.size() > 5 && fn.substr(fn.size() - 5) == ".cube") {
                    out.push_back(dir + "/" + fn);
                }
            }
            closedir(d);
        }
#endif
        std::sort(out.begin(), out.end());
        return out;
    }
};

} // namespace aether
