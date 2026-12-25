#!/usr/bin/env python3
"""
VERO Engine v0.6.2.5 — Unified Reproducible Build Script
Discovers modules in engine/modules/, compiles GLSL -> SPIR-V (SW-BVH + HW-RT),
cross-compiles Jolt Physics, QuickJS-ng, ImGui, ImGuizmo, VeroEngine.exe,
VeroLauncher.exe, VeroUpdater.exe, and templates/first_person/bin/game.dll
for Windows x64 using zig c++ -target x86_64-windows-gnu.
"""

import glob
import json
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD_DIR = os.environ.get("VERO_BUILD_DIR", "/tmp/vero_build")
OUT_DIR = os.path.join(BUILD_DIR, "out")
OBJ_DIR = os.path.join(BUILD_DIR, "obj_win64")
ZIG = os.environ.get("VERO_ZIG", "/tmp/toolchain/zig/zig")
VK_INC = os.environ.get("VERO_VK_INC", "/tmp/toolchain/include")
WV2_INC = os.environ.get("VERO_WV2_INC", "/tmp/toolchain/webview2/build/native/include")
WV2_LIB = os.environ.get("VERO_WV2_LIB", "/tmp/toolchain/webview2/build/native/x64")

ENV = os.environ.copy()
ENV["ZIG_LOCAL_CACHE_DIR"] = "/tmp/zig_cache"
ENV["ZIG_GLOBAL_CACHE_DIR"] = "/tmp/zig_cache"


def run(cmd, cwd=REPO_ROOT):
    res = subprocess.run(cmd, cwd=cwd, env=ENV, capture_output=True, text=True)
    if res.returncode != 0:
        print("CMD FAILED:", " ".join(cmd))
        if res.stdout:
            print(res.stdout[-2000:])
        if res.stderr:
            print(res.stderr[-2000:])
        sys.exit(res.returncode)
    return res


def discover_modules():
    mods = []
    for mjson in sorted(glob.glob(os.path.join(REPO_ROOT, "engine", "modules", "*", "module.json"))):
        with open(mjson) as f:
            info = json.load(f)
        mods.append(info)
        print(f"[VERO Build] Discovered module: {info['name']} v{info.get('version', '0.6.2.5')}")
    return mods


def compile_shaders():
    sh_out = os.path.join(OUT_DIR, "shaders")
    rt_out = os.path.join(sh_out, "rt")
    os.makedirs(rt_out, exist_ok=True)
    glslang = shutil.which("glslangValidator") or "/tmp/toolchain/glslang/bin/glslang"
    for comp in sorted(glob.glob(os.path.join(REPO_ROOT, "engine", "shaders", "*.comp"))):
        base = os.path.splitext(os.path.basename(comp))[0]
        run([glslang, "-V", "--target-env", "vulkan1.2", comp, "-o", os.path.join(sh_out, f"{base}.comp.spv")])
        run([glslang, "-V", "--target-env", "vulkan1.2", "-DAETHER_USE_HW_RT", "-DUSE_HW_RT", comp, "-o", os.path.join(rt_out, f"{base}.comp.spv")])
    for gfx in ("particle.vert", "particle.frag"):
        src = os.path.join(REPO_ROOT, "engine", "shaders", gfx)
        if os.path.exists(src):
            run([glslang, "-V", "--target-env", "vulkan1.2", src, "-o", os.path.join(sh_out, f"{gfx}.spv")])
    print("[VERO Build] All GLSL shaders (SW-BVH + HW-RT + VFX) compiled cleanly.")


def compile_obj(args):
    src, obj, is_c, extra_flags = args
    if os.path.exists(obj) and os.path.getmtime(obj) >= os.path.getmtime(src):
        return obj
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    cmd = [ZIG, "cc" if is_c else "c++", "-target", "x86_64-windows-gnu", "-O2", "-c", src, "-o", obj] + extra_flags
    run(cmd)
    return obj


def build_static_libs():
    # 1. QuickJS-ng static lib
    qjs_dir = os.path.join(REPO_ROOT, "engine", "third_party", "quickjs")
    qjs_lib = os.path.join(BUILD_DIR, "libquickjs_win64.a")
    if not os.path.exists(qjs_lib):
        qjs_srcs = [f for f in sorted(glob.glob(os.path.join(qjs_dir, "*.c")))
                    if not os.path.basename(f).startswith(("qjs", "run-test", "unicode_gen"))]
        qjs_flags = [f"-I{qjs_dir}", "-D_GNU_SOURCE", "-DCONFIG_VERSION=\"0.8.0\"", "-Wno-unused-parameter", "-Wno-sign-compare"]
        tasks = [(s, os.path.join(OBJ_DIR, "qjs", os.path.basename(s) + ".o"), True, qjs_flags) for s in qjs_srcs]
        with ThreadPoolExecutor(max_workers=8) as ex:
            objs = list(ex.map(compile_obj, tasks))
        run([ZIG, "ar", "rcs", qjs_lib] + objs)
        print(f"[VERO Build] Built {qjs_lib} ({len(objs)} objs)")

    # 2. Jolt Physics static lib
    jolt_root = os.path.join(REPO_ROOT, "engine", "third_party", "jolt")
    jolt_lib = os.path.join(BUILD_DIR, "libjolt_win64.a")
    if not os.path.exists(jolt_lib):
        jolt_srcs = sorted(glob.glob(os.path.join(jolt_root, "Jolt", "**", "*.cpp"), recursive=True))
        jolt_flags = ["-std=c++20", f"-I{jolt_root}", "-DNDEBUG", "-DJPH_OBJECT_STREAM", "-Wno-everything"]
        tasks = [(s, os.path.join(OBJ_DIR, "jolt", os.path.relpath(s, jolt_root) + ".o"), False, jolt_flags) for s in jolt_srcs]
        with ThreadPoolExecutor(max_workers=8) as ex:
            objs = list(ex.map(compile_obj, tasks))
        run([ZIG, "ar", "rcs", jolt_lib] + objs)
        print(f"[VERO Build] Built {jolt_lib} ({len(objs)} objs)")

    return qjs_lib, jolt_lib



def bundle_and_validate_ui(ui_dir, label):
    """Concatenate modular styles/*.css and components/*.js and validate DOM/CSS/JS integrity."""
    import re as _re
    styles_dir = os.path.join(ui_dir, "styles")
    comps_dir  = os.path.join(ui_dir, "components")
    css_out    = os.path.join(ui_dir, "style.css")
    js_out     = os.path.join(ui_dir, "app.js")
    html_path  = os.path.join(ui_dir, "index.html")

    if os.path.isdir(styles_dir):
        css_parts = []
        for fn in sorted(os.listdir(styles_dir)):
            if fn.endswith(".css"):
                with open(os.path.join(styles_dir, fn), "r", encoding="utf-8") as cf:
                    css_parts.append(f"/* === {fn} === */\n" + cf.read())
        with open(css_out, "w", encoding="utf-8") as cf:
            cf.write("\n".join(css_parts))

    if os.path.isdir(comps_dir):
        js_parts = []
        for fn in sorted(os.listdir(comps_dir)):
            if fn.endswith(".js"):
                with open(os.path.join(comps_dir, fn), "r", encoding="utf-8") as jf:
                    js_parts.append(f"// === {fn} ===\n" + jf.read())
        with open(js_out, "w", encoding="utf-8") as jf:
            jf.write("\n".join(js_parts))

    css_text  = open(css_out, "r", encoding="utf-8").read()
    html_text = open(html_path, "r", encoding="utf-8").read()
    open_b, close_b = css_text.count("{"), css_text.count("}")
    if open_b != close_b:
        raise RuntimeError(f"[{label}] Unbalanced CSS braces: {{={open_b}, }}={close_b}")
    html_cls = set()
    for m in _re.findall(r'class="([^"]+)"', html_text):
        html_cls.update(m.split())
    css_cls = set(_re.findall(r'\.([a-zA-Z0-9_-]+)', css_text))
    missing_cls = sorted(html_cls - css_cls - {"active", "hidden", "primary"})
    if missing_cls:
        print(f"[VERO Build][WARN] [{label}] HTML classes not in CSS: {missing_cls}")
    else:
        print(f"[VERO Build] [{label}] UI integrity OK (CSS braces={open_b}, 0 missing HTML classes)")


def generate_embedded_studio_ui():
    """Embed VERO Studio WebView2 UI files + logo PNG into engine/src/embedded_studio_ui.hpp."""
    bundle_and_validate_ui(os.path.join(REPO_ROOT, "engine", "studio_ui"), "VERO Studio")
    files = [
        ("kStudioIndexHtml", os.path.join(REPO_ROOT, "engine", "studio_ui", "index.html")),
        ("kStudioAppJs",     os.path.join(REPO_ROOT, "engine", "studio_ui", "app.js")),
        ("kStudioStyleCss",  os.path.join(REPO_ROOT, "engine", "studio_ui", "style.css")),
        ("kStudioLogoPng",   os.path.join(REPO_ROOT, "launcher", "assets", "vero_logo.png")),
    ]
    out_hpp = os.path.join(REPO_ROOT, "engine", "src", "embedded_studio_ui.hpp")
    lines = [
        "#pragma once",
        "#include <cstddef>",
        "// Auto-generated by scripts/build.py — do not edit manually.",
        "namespace vero_studio_embedded {",
    ]
    for sym, path in files:
        with open(path, "rb") as f:
            data = f.read()
        lines.append(f"static constexpr size_t {sym}Size = {len(data)};")
        lines.append(f"static constexpr unsigned char {sym}[{max(1, len(data))}] = {{")
        if data:
            for i in range(0, len(data), 24):
                chunk = data[i:i+24]
                lines.append("  " + ",".join(str(b) for b in chunk) + ",")
        else:
            lines.append("  0")
        lines.append("};")
    lines.append("} // namespace vero_studio_embedded\n")
    with open(out_hpp, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    print(f"[VERO Build] Generated {out_hpp}")


def build_engine(qjs_lib, jolt_lib):
    generate_embedded_studio_ui()
    os.makedirs(OBJ_DIR, exist_ok=True)
    res_out = os.path.join(OBJ_DIR, "vero_launcher.res")
    run(
        [ZIG, "rc", "/fo", res_out, "--", "vero_launcher.rc"],
        cwd=os.path.join(REPO_ROOT, "launcher", "native")
    )
    imgui_dir = os.path.join(REPO_ROOT, "engine", "third_party", "imgui")
    gizmo_dir = os.path.join(REPO_ROOT, "engine", "third_party", "imguizmo")
    common_inc = [
        f"-I{os.path.join(REPO_ROOT, 'engine', 'src')}",
        f"-I{os.path.join(REPO_ROOT, 'engine', 'third_party', 'streamline', 'include')}",
        f"-I{imgui_dir}",
        f"-I{os.path.join(imgui_dir, 'backends')}",
        f"-I{gizmo_dir}",
        f"-I{os.path.join(REPO_ROOT, 'engine', 'third_party', 'cgltf')}",
        f"-I{os.path.join(REPO_ROOT, 'engine', 'third_party', 'jolt')}",
        f"-I{os.path.join(REPO_ROOT, 'engine', 'third_party', 'quickjs')}",
        f"-I{VK_INC}",
        f"-I{WV2_INC}",
    ]
    defs = [
        "-std=c++20", "-O2", "-DNDEBUG", "-DJPH_OBJECT_STREAM",
        "-D_WIN32_WINNT=0x0A00", "-DNTDDI_VERSION=0x0A000008",
        "-DVK_USE_PLATFORM_WIN32_KHR", "-DVK_NO_PROTOTYPES", "-DIMGUI_IMPL_VULKAN_NO_PROTOTYPES", "-DIMGUI_DEFINE_MATH_OPERATORS",
        "-Wno-unused-parameter", "-Wno-missing-field-initializers"
    ]
    ui_srcs = [
        os.path.join(imgui_dir, "imgui.cpp"),
        os.path.join(imgui_dir, "imgui_draw.cpp"),
        os.path.join(imgui_dir, "imgui_tables.cpp"),
        os.path.join(imgui_dir, "imgui_widgets.cpp"),
        os.path.join(imgui_dir, "backends", "imgui_impl_win32.cpp"),
        os.path.join(imgui_dir, "backends", "imgui_impl_vulkan.cpp"),
        os.path.join(gizmo_dir, "ImGuizmo.cpp"),
    ]
    tasks = [(s, os.path.join(OBJ_DIR, "ui", os.path.basename(s) + ".o"), False, defs + common_inc) for s in ui_srcs]
    with ThreadPoolExecutor(max_workers=8) as ex:
        ui_objs = list(ex.map(compile_obj, tasks))

    exe_out = os.path.join(OUT_DIR, "VeroEngine.exe")
    cmd = (
        [ZIG, "c++", "-target", "x86_64-windows-gnu"] + defs + common_inc
        + [os.path.join(REPO_ROOT, "engine", "src", "main_win32.cpp"), res_out]
        + ui_objs + [jolt_lib, qjs_lib, os.path.join(WV2_LIB, "WebView2Loader.dll.lib")]
        + ["-luser32", "-lgdi32", "-lws2_32", "-lwinmm", "-ldwmapi", "-lole32", "-lshell32", "-lshlwapi", "-luuid", "-o", exe_out]
    )
    run(cmd)
    print(f"[VERO Build] Built {exe_out} ({os.path.getsize(exe_out)/1048576:.2f} MB)")


def build_game_dll():
    src = os.path.join(REPO_ROOT, "templates", "first_person", "scripts", "game.cpp")
    dll_out = os.path.join(OUT_DIR, "game.dll")
    run([ZIG, "c++", "-target", "x86_64-windows-gnu", "-std=c++20", "-O2", "-shared", src, "-o", dll_out])
    print(f"[VERO Build] Built {dll_out} ({os.path.getsize(dll_out)/1024:.1f} KB)")


def generate_embedded_launcher_ui():
    bundle_and_validate_ui(os.path.join(REPO_ROOT, "launcher", "ui"), "VERO Launcher")
    """Embed launcher UI files + logo PNG into launcher/native/embedded_ui.hpp."""
    files = [
        ("kIndexHtml", os.path.join(REPO_ROOT, "launcher", "ui", "index.html")),
        ("kAppJs",     os.path.join(REPO_ROOT, "launcher", "ui", "app.js")),
        ("kStyleCss",  os.path.join(REPO_ROOT, "launcher", "ui", "style.css")),
        ("kLogoPng",   os.path.join(REPO_ROOT, "launcher", "assets", "vero_logo.png")),
    ]
    out_hpp = os.path.join(REPO_ROOT, "launcher", "native", "embedded_ui.hpp")
    lines = [
        "#pragma once",
        "#include <cstddef>",
        "// Auto-generated by scripts/build.py — do not edit manually.",
        "namespace vero_embedded {",
    ]
    for sym, path in files:
        with open(path, "rb") as f:
            data = f.read()
        lines.append(f"static constexpr size_t {sym}Size = {len(data)};")
        lines.append(f"static constexpr unsigned char {sym}[{max(1, len(data))}] = {{")
        if data:
            for i in range(0, len(data), 24):
                chunk = data[i:i+24]
                lines.append("  " + ",".join(str(b) for b in chunk) + ",")
        else:
            lines.append("  0")
        lines.append("};")
    lines.append("} // namespace vero_embedded\n")
    with open(out_hpp, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    print(f"[VERO Build] Generated {out_hpp}")


def build_launcher():
    os.makedirs(OBJ_DIR, exist_ok=True)
    generate_embedded_launcher_ui()
    launcher_out = os.path.join(OUT_DIR, "VeroLauncher.exe")
    updater_out = os.path.join(OUT_DIR, "VeroUpdater.exe")
    res_out = os.path.join(OBJ_DIR, "vero_launcher.res")
    run(
        [ZIG, "rc", "/fo", res_out, "--", "vero_launcher.rc"],
        cwd=os.path.join(REPO_ROOT, "launcher", "native")
    )
    run([
        ZIG, "c++", "-target", "x86_64-windows-gnu", "-std=c++20", "-O2",
        "-municode", "-Wl,--subsystem,windows", "-D_WIN32_WINNT=0x0A00", "-DNTDDI_VERSION=0x0A000008",
        f"-I{WV2_INC}", f"-I{os.path.join(REPO_ROOT, 'engine', 'src')}",
        os.path.join(REPO_ROOT, "launcher", "native", "vero_launcher.cpp"),
        res_out,
        os.path.join(WV2_LIB, "WebView2Loader.dll.lib"),
        "-luser32", "-lgdi32", "-lshell32", "-lole32", "-lshlwapi", "-lcomdlg32", "-lwinhttp", "-ldwmapi", "-luuid",
        "-o", launcher_out
    ])
    run([
        ZIG, "c++", "-target", "x86_64-windows-gnu", "-std=c++20", "-O2",
        "-municode", "-Wl,--subsystem,windows", "-D_WIN32_WINNT=0x0A00", "-DNTDDI_VERSION=0x0A000008",
        os.path.join(REPO_ROOT, "launcher", "native", "vero_updater.cpp"),
        "-luser32", "-lshell32", "-lwinhttp",
        "-o", updater_out
    ])
    print(f"[VERO Build] Built {launcher_out} ({os.path.getsize(launcher_out)/1048576:.2f} MB)")
    print(f"[VERO Build] Built {updater_out} ({os.path.getsize(updater_out)/1024:.1f} KB)")


if __name__ == "__main__":
    os.makedirs(OUT_DIR, exist_ok=True)
    discover_modules()
    compile_shaders()
    qjs_lib, jolt_lib = build_static_libs()
    build_engine(qjs_lib, jolt_lib)
    build_game_dll()
    build_launcher()
    print("=== VERO Engine v0.6.2.5 Windows x64 Build COMPLETE ===")
