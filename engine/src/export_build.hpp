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

    if (opts.projectDir.empty() || opts.outputDir.empty() || opts.engineDir.empty()) {
        res.error = "Missing projectDir, engineDir, or outputDir";
        return res;
    }

    std::string safeName;
    for (char c : opts.projectName) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-') safeName.push_back(c);
        else safeName.push_back('_');
    }
    if (safeName.empty()) safeName = "VeroGame";

    fs::path eng(opts.engineDir);
    fs::path proj(opts.projectDir);
    ec.clear();
    if (!fs::exists(eng, ec) || !fs::exists(eng / "VeroEngine.exe", ec)) {
        res.error = "Engine runtime not found: missing VeroEngine.exe in " + opts.engineDir;
        return res;
    }
    ec.clear();
    if (!fs::exists(proj, ec) || !fs::exists(proj / "project.vero", ec)) {
        res.error = "Project manifest not found: missing project.vero in " + opts.projectDir;
        return res;
    }

    fs::path dest = fs::path(opts.outputDir) / (safeName + "_Build");
    {
        std::error_code ecC;
        auto canonProj = fs::weakly_canonical(proj, ecC);
        auto canonDest = fs::weakly_canonical(dest, ecC);
        if (!ecC && canonDest.generic_string().rfind(canonProj.generic_string() + "/", 0) == 0) {
            res.error = "outputDir cannot be inside projectDir (would recurse)";
            return res;
        }
    }

    ec.clear();
    fs::create_directories(dest, ec);
    if (ec) { res.error = "Failed to create build directory: " + ec.message(); return res; }
    res.buildDir = dest.string();

    auto copyFileIfExists = [&](const fs::path& src, const fs::path& dst) -> bool {
        ec.clear();
        if (!fs::exists(src, ec)) return false;
        fs::create_directories(dst.parent_path(), ec);
        ec.clear();
        if (fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec)) {
            res.filesCopied++;
            return true;
        }
        return false;
    };

    // 1. Copy VeroEngine.exe, DLLs (Streamline, Steam Audio phonon.dll), shaders, assets
    if (true) {
        if (!copyFileIfExists(eng / "VeroEngine.exe", dest / "VeroEngine.exe")) {
            res.error = "Failed to copy VeroEngine.exe";
            return res;
        }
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
        std::ofstream bat(dest / ("Play_" + safeName + ".bat"), std::ios::binary);
        if (!bat) { res.error = "Failed to write launch .bat"; return res; }
        bat << "@echo off\r\n"
            << "cd /d \"%~dp0\"\r\n"
            << "start \"\" \"VeroEngine.exe\" --project \"project\\project.vero\" --play\r\n";
        if (!bat.good()) { res.error = "Write error on launch .bat"; return res; }
        res.filesCopied++;
    }

    if (!fs::exists(dest / "VeroEngine.exe", ec) || !fs::exists(projDest / "project.vero", ec)) {
        res.error = "Export verification failed: missing VeroEngine.exe or project.vero in output";
        return res;
    }

    res.ok = true;
    return res;
}

} // namespace vero
