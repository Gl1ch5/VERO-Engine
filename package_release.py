"""
VERO Engine v0.5.0 Release Packager
Builds:
  1. VeroEngine-0.5.0-win64.zip   (VeroEngine.exe, SPIR-V shaders, system fonts, Streamline DLLs next to exe)
  2. VeroDemo-0.5.0.zip           (Complete demo project: pool, showcase hall, Jolt cube, XPBD rope, JS & C++ scripts + bin/game.dll)
  3. VeroLauncher-0.5.0-win64.exe (PyInstaller single-file Windows exe on Windows, or native Win64 launcher stub + bundle on Linux)
"""
import argparse
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

VERSION = "0.5.0"


def zip_items(out_zip: Path, items):
    out_zip.parent.mkdir(parents=True, exist_ok=True)
    count = 0
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for src, arc in items:
            src = Path(src)
            if src.is_file():
                zf.write(src, arc)
                count += 1
            elif src.is_dir():
                for root, _, files in os.walk(src):
                    for fn in sorted(files):
                        fp = Path(root) / fn
                        rel = fp.relative_to(src)
                        zf.write(fp, str(Path(arc) / rel))
                        count += 1
    mb = out_zip.stat().st_size / (1024 * 1024)
    print(f"[PACKAGED] {out_zip.name}: {count} files ({mb:.2f} MB)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", default="/tmp/vero_build", help="Directory with compiled VeroEngine.exe, game.dll, sl_bins/, assets/")
    ap.add_argument("--out-dir", default="/tmp/vero_release", help="Output directory for release artifacts")
    args = ap.parse_args()

    repo = Path(__file__).resolve().parent
    bdir = Path(args.build_dir)
    odir = Path(args.out_dir)
    odir.mkdir(parents=True, exist_ok=True)

    # 1. VeroEngine-0.5.0-win64.zip
    engine_items = [
        (bdir / "VeroEngine.exe", "VeroEngine.exe"),
        (repo / "README.md", "README.md"),
        (repo / "LICENSE", "LICENSE"),
        (repo / "CHANGELOG.md", "CHANGELOG.md"),
        (repo / "engine" / "assets" / "fonts", "assets/fonts"),
        (repo / "engine" / "assets" / "fonts", "fonts"),
    ]
    # Add all compiled .spv shaders (SW-BVH + HW-RT in shaders/rt/)
    for spv in sorted((repo / "engine" / "shaders").glob("*.spv")):
        engine_items.append((spv, f"shaders/{spv.name}"))
    for spv in sorted((repo / "engine" / "shaders" / "rt").glob("*.spv")):
        engine_items.append((spv, f"shaders/rt/{spv.name}"))

    # CRITICAL: Place all Streamline DLLs directly next to VeroEngine.exe AND in sl_bins/
    sl_dir = bdir / "sl_bins"
    if sl_dir.exists():
        for dll in sorted(sl_dir.glob("*.dll")):
            engine_items.append((dll, dll.name))
            engine_items.append((dll, f"sl_bins/{dll.name}"))

    # Include default HDRI / PBR / LUTs if available so standalone launch works out-of-the-box
    if (bdir / "assets").exists():
        engine_items.append((bdir / "assets", "assets"))

    zip_items(odir / f"VeroEngine-{VERSION}-win64.zip", engine_items)

    # 2. VeroDemo-0.5.0.zip
    demo_items = [
        (repo / "templates" / "default", "."),
    ]
    if (bdir / "game.dll").exists():
        demo_items.append((bdir / "game.dll", "bin/game.dll"))
    if (bdir / "white_hall_skylights.aether.json").exists():
        demo_items.append((bdir / "white_hall_skylights.aether.json", "scenes/white_hall_skylights.aether.json"))
    if (bdir / "scatter.json").exists():
        demo_items.append((bdir / "scatter.json", "scenes/scatter.json"))
    if (bdir / "assets").exists():
        demo_items.append((bdir / "assets", "assets"))

    zip_items(odir / f"VeroDemo-{VERSION}.zip", demo_items)

    # 3. VeroLauncher-0.5.0-win64.exe
    launcher_exe = odir / f"VeroLauncher-{VERSION}-win64.exe"
    if sys.platform == "win32":
        subprocess.check_call([
            sys.executable, "-m", "PyInstaller",
            "--onefile", "--windowed",
            "--name", f"VeroLauncher-{VERSION}-win64",
            "--add-data", f"{repo / 'launcher' / 'ui'};ui",
            "--add-data", f"{repo / 'templates' / 'default'};templates/default",
            "--distpath", str(odir),
            str(repo / "launcher" / "vero_launcher.py"),
        ])
    else:
        # Cross-compile native Windows x64 bootstrapper EXE via zig c++ that invokes launcher/vero_launcher.py
        zig = "/tmp/toolchain/zig/zig"
        stub_cpp = bdir / "vero_launcher_stub.cpp"
        stub_cpp.write_text(r'''
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string>

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string dir(buf);
    size_t p = dir.find_last_of("\\/");
    if (p != std::string::npos) dir = dir.substr(0, p);
    std::string script = dir + "\\launcher\\vero_launcher.py";
    if (GetFileAttributesA(script.c_str()) == INVALID_FILE_ATTRIBUTES) {
        script = dir + "\\vero_launcher.py";
    }
    if (GetFileAttributesA(script.c_str()) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxA(nullptr,
            "VERO Launcher v0.5.0\n\nPlace VeroLauncher next to launcher\\vero_launcher.py (Python 3.10+ with pywebview) or run:\n  pip install pywebview\n  python launcher/vero_launcher.py",
            "VERO Launcher v0.5.0", MB_ICONINFORMATION);
        return 0;
    }
    std::string args = "\"" + script + "\"";
    HINSTANCE r = ShellExecuteA(nullptr, "open", "pythonw.exe", args.c_str(), dir.c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) {
        ShellExecuteA(nullptr, "open", "python.exe", args.c_str(), dir.c_str(), SW_SHOWNORMAL);
    }
    return 0;
}
''', encoding="utf-8")
        subprocess.check_call([
            zig, "c++", "-target", "x86_64-windows-gnu", "-std=c++20", "-O2",
            str(stub_cpp), "-luser32", "-lshell32", "-Wl,--subsystem,windows",
            "-o", str(launcher_exe),
        ])
        mb = launcher_exe.stat().st_size / (1024 * 1024)
        print(f"[PACKAGED] {launcher_exe.name}: native Win64 launcher bootstrapper ({mb:.2f} MB)")


if __name__ == "__main__":
    main()
