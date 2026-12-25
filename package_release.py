#!/usr/bin/env python3
"""
VERO Engine v0.6.2 — Release Packager
Creates VeroEngine-0.6.2-win64.zip and VeroDemo-0.6.2.zip in /tmp/vero_release/.
"""

import glob
import os
import sys
import zipfile

VERSION = "0.6.2.6"
REPO_ROOT = os.path.dirname(os.path.abspath(__file__))
BUILD_OUT = os.environ.get("VERO_BUILD_OUT", "/tmp/vero_build/out")
SL_BINS = os.environ.get("VERO_SL_BINS", "/tmp/vero_sl_bins")
WV2_LIB = os.environ.get("VERO_WV2_LIB", "/tmp/toolchain/webview2/build/native/x64")
RUNTIME_ASSETS = os.environ.get("VERO_RUNTIME_ASSETS", "/tmp/vero_runtime_assets")
RELEASE_DIR = os.environ.get("VERO_RELEASE_DIR", "/tmp/vero_release")


def add_file(zf, src, arcname):
    if os.path.isfile(src):
        zf.write(src, arcname)
        return 1
    return 0


def add_dir(zf, src_dir, arc_prefix):
    count = 0
    if not os.path.isdir(src_dir):
        return 0
    for root, _, files in os.walk(src_dir):
        for fn in sorted(files):
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, src_dir)
            zf.write(full, os.path.join(arc_prefix, rel).replace("\\", "/"))
            count += 1
    return count


REQUIRED_SHADERS = (
    "gbuffer.comp.spv",
    "pathtrace.comp.spv",
    "pt_denoise.comp.spv",
    "volumetric_fog.comp.spv",
    "auto_exposure.comp.spv",
    "postprocess.comp.spv",
)


def validate_build_outputs():
    missing = []
    for exe in ("VeroEngine.exe", "VeroLauncher.exe", "VeroUpdater.exe"):
        if not os.path.isfile(os.path.join(BUILD_OUT, exe)):
            missing.append(os.path.join(BUILD_OUT, exe))
    shader_dir = os.path.join(BUILD_OUT, "shaders")
    for spv in REQUIRED_SHADERS:
        if not os.path.isfile(os.path.join(shader_dir, spv)):
            missing.append(os.path.join(shader_dir, spv))
    if missing:
        print("[Package] ERROR: Missing required build artifacts:", file=sys.stderr)
        for m in missing:
            print(f"  - {m}", file=sys.stderr)
        sys.exit(1)


def build_engine_zip():
    validate_build_outputs()
    os.makedirs(RELEASE_DIR, exist_ok=True)
    out_zip = os.path.join(RELEASE_DIR, f"VeroEngine-{VERSION}-win64.zip")
    n = 0
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for exe in ("VeroEngine.exe", "VeroLauncher.exe", "VeroUpdater.exe"):
            n += add_file(zf, os.path.join(BUILD_OUT, exe), exe)
        n += add_file(zf, os.path.join(WV2_LIB, "WebView2Loader.dll"), "WebView2Loader.dll")

        # NVIDIA Streamline SDK v2.14.16 + signed DLSS-RR DLLs
        if os.path.isdir(SL_BINS):
            for dll in sorted(glob.glob(os.path.join(SL_BINS, "*.dll"))):
                n += add_file(zf, dll, os.path.basename(dll))

        # Compiled SPIR-V shaders (SW-BVH + HW-RT)
        n += add_dir(zf, os.path.join(BUILD_OUT, "shaders"), "shaders")

        # VERO Grid PBR textures & materials
        n += add_dir(zf, os.path.join(REPO_ROOT, "engine", "assets", "dev_textures"), "assets/dev_textures")
        n += add_dir(zf, os.path.join(REPO_ROOT, "engine", "assets", "dev_materials"), "assets/dev_materials")
        n += add_dir(zf, os.path.join(REPO_ROOT, "engine", "assets", "hdri"), "assets/hdri")
        n += add_dir(zf, os.path.join(REPO_ROOT, "engine", "assets", "prefabs"), "assets/prefabs")
        n += add_dir(zf, os.path.join(REPO_ROOT, "engine", "assets", "scripts"), "assets/scripts")

        # Runtime fonts & LUTs
        n += add_dir(zf, os.path.join(RUNTIME_ASSETS, "assets", "fonts"), "assets/fonts")
        n += add_dir(zf, os.path.join(RUNTIME_ASSETS, "assets", "luts"), "assets/luts")

        # Launcher UI & assets
        n += add_dir(zf, os.path.join(REPO_ROOT, "launcher", "ui"), "ui")
        n += add_dir(zf, os.path.join(REPO_ROOT, "launcher", "assets"), "assets")

        # Project templates
        n += add_dir(zf, os.path.join(REPO_ROOT, "templates"), "templates")

        # Docs & AI guide
        for doc in ("README.md", "CHANGELOG.md", "AGENTS.md", "LICENSE"):
            n += add_file(zf, os.path.join(REPO_ROOT, doc), doc)
        n += add_dir(zf, os.path.join(REPO_ROOT, "docs", "schemas"), "docs/schemas")
        n += add_file(zf, os.path.join(REPO_ROOT, "docs", "API_LLM.md"), "docs/API_LLM.md")
        n += add_dir(zf, os.path.join(REPO_ROOT, "docs", "agent"), "docs/agent")
        n += add_dir(zf, os.path.join(REPO_ROOT, "sdk"), "sdk")

    sz_mb = os.path.getsize(out_zip) / (1024 * 1024)
    print(f"[Package] {out_zip}: {n} files ({sz_mb:.2f} MB)")
    return out_zip


def build_demo_zip():
    os.makedirs(RELEASE_DIR, exist_ok=True)
    out_zip = os.path.join(RELEASE_DIR, f"VeroDemo-{VERSION}.zip")
    n = 0
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        n += add_dir(zf, os.path.join(REPO_ROOT, "templates", "welcome_gym"), "VeroDemo-WelcomeGym")
        n += add_dir(zf, os.path.join(REPO_ROOT, "templates", "first_person"), "VeroDemo-FirstPerson")
        n += add_file(zf, os.path.join(BUILD_OUT, "game.dll"), "VeroDemo-FirstPerson/bin/game.dll")
    sz_kb = os.path.getsize(out_zip) / 1024
    print(f"[Package] {out_zip}: {n} files ({sz_kb:.1f} KB)")
    return out_zip


if __name__ == "__main__":
    build_engine_zip()
    build_demo_zip()

# Also copy standalone VeroLauncher-0.6.2-win64.exe for VeroUpdater.exe & direct launcher downloads
import shutil as _sh
_launcher_src = os.path.join(BUILD_OUT, "VeroLauncher.exe")
_launcher_dst = os.path.join(RELEASE_DIR, f"VeroLauncher-{VERSION}-win64.exe")
if os.path.exists(_launcher_src):
    _sh.copy2(_launcher_src, _launcher_dst)
    print(f"Packaged standalone {_launcher_dst} ({os.path.getsize(_launcher_dst)/1024:.1f} KB)")
