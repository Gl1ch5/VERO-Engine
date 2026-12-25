#pragma once
// VERO Engine v0.6.1 — Export Build Utility (<ProjectName>_Build/ with --play launcher)
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace vero {

struct ExportBuildOptions {
    std::string projectDir;
    std::string engineDir;
    std::string outputDir;
    std::string projectName = "VeroGame";
    bool packageZip = false;
};

struct ExportBuildResult {
    bool ok = false;
    std::string buildDir;
    std::string error;
    size_t filesCopied = 0;
};

inline ExportBuildResult exportStandaloneBuild(const ExportBuildOptions& opts) {
    namespace fs = std::filesystem;
    ExportBuildResult res{};
    std::error_code ec;

    if (opts.projectDir.empty() || opts.outputDir.empty()) {
        res.error = "Missing projectDir or outputDir";
        return res;
    }

    fs::path dest = fs::path(opts.outputDir) / (opts.projectName + "_Build");
    fs::create_directories(dest, ec);
    if (ec) { res.error = "Failed to create build directory: " + ec.message(); return res; }
    res.buildDir = dest.string();

    auto copyFileIfExists = [&](const fs::path& src, const fs::path& dst) {
        if (!fs::exists(src, ec)) return;
        fs::create_directories(dst.parent_path(), ec);
        if (fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec)) {
            res.filesCopied++;
        }
    };

    // 1. Copy VeroEngine.exe, DLLs (Streamline, Steam Audio phonon.dll), shaders, assets
    fs::path eng(opts.engineDir);
    if (fs::exists(eng, ec)) {
        copyFileIfExists(eng / "VeroEngine.exe", dest / "VeroEngine.exe");
        for (const auto& entry : fs::directory_iterator(eng, ec)) {
            if (!entry.is_regular_file()) continue;
            auto ext = entry.path().extension().string();
            if (ext == ".dll" || ext == ".DLL") {
                copyFileIfExists(entry.path(), dest / entry.path().filename());
            }
        }
        for (const char* sub : {"shaders", "assets"}) {
            fs::path subSrc = eng / sub;
            if (!fs::exists(subSrc, ec)) continue;
            for (const auto& entry : fs::recursive_directory_iterator(subSrc, ec)) {
                if (!entry.is_regular_file()) continue;
                fs::path rel = fs::relative(entry.path(), eng, ec);
                copyFileIfExists(entry.path(), dest / rel);
            }
        }
    }

    // 2. Copy project files (strictly excluding .vero/thumbnails and caches)
    fs::path proj(opts.projectDir);
    fs::path projDest = dest / "project";
    if (fs::exists(proj, ec)) {
        for (const auto& entry : fs::recursive_directory_iterator(proj, ec)) {
            if (!entry.is_regular_file()) continue;
            std::string relStr = fs::relative(entry.path(), proj, ec).generic_string();
            if (relStr.find(".vero/") != std::string::npos ||
                relStr.find(".git/") != std::string::npos ||
                relStr.find("thumbnails/") != std::string::npos) {
                continue;
            }
            copyFileIfExists(entry.path(), projDest / fs::relative(entry.path(), proj, ec));
        }
    }

    // 3. Generate standalone --play launch script
    {
        std::ofstream bat(dest / ("Play_" + opts.projectName + ".bat"), std::ios::binary);
        bat << "@echo off\r\n"
            << "cd /d \"%~dp0\"\r\n"
            << "start \"\" \"VeroEngine.exe\" --project \"project\\project.vero\" --play\r\n";
        res.filesCopied++;
    }

    res.ok = true;
    return res;
}

} // namespace vero
