"""
VERO Engine Launcher (v0.5.0)
Python + pywebview desktop launcher using Obsidian Mono v2.3 UI.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

GITHUB_REPO = "Gl1ch5/VERO-Engine"
LAUNCHER_VERSION = "0.5.0"
USER_AGENT = "VeroLauncher/0.5.0"


def get_appdata_dir() -> Path:
    if sys.platform == "win32":
        base = Path(os.environ.get("APPDATA", Path.home() / "AppData" / "Roaming"))
    else:
        base = Path.home() / ".config"
    p = base / "VeroEngine"
    p.mkdir(parents=True, exist_ok=True)
    return p


def get_versions_dir() -> Path:
    if sys.platform == "win32":
        base = Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData" / "Local"))
    else:
        base = Path.home() / ".local" / "share"
    p = base / "VeroEngine" / "versions"
    p.mkdir(parents=True, exist_ok=True)
    return p


def get_resource_root() -> Path:
    if getattr(sys, "frozen", False) and hasattr(sys, "_MEIPASS"):
        return Path(sys._MEIPASS)
    return Path(__file__).resolve().parent


def github_api_get(endpoint: str):
    url = f"https://api.github.com/repos/{GITHUB_REPO}{endpoint}"
    req = urllib.request.Request(
        url,
        headers={
            "Accept": "application/vnd.github+json",
            "User-Agent": USER_AGENT,
        },
    )
    with urllib.request.urlopen(req, timeout=15) as resp:
        return json.loads(resp.read().decode("utf-8"))


class LauncherAPI:
    def __init__(self):
        self.config_dir = get_appdata_dir()
        self.projects_file = self.config_dir / "projects.json"
        self.settings_file = self.config_dir / "settings.json"
        self.versions_dir = get_versions_dir()
        self._window = None

    def attach_window(self, window):
        self._window = window

    def _load_projects(self):
        if not self.projects_file.exists():
            return []
        try:
            return json.loads(self.projects_file.read_text(encoding="utf-8"))
        except Exception:
            return []

    def _save_projects(self, items):
        self.projects_file.write_text(json.dumps(items, indent=2, ensure_ascii=False), encoding="utf-8")

    def get_state(self):
        settings = self.get_settings()
        return {
            "launcherVersion": LAUNCHER_VERSION,
            "repo": GITHUB_REPO,
            "versionsDir": str(self.versions_dir),
            "projects": self._load_projects(),
            "installedVersions": self.list_installed_versions(),
            "settings": settings,
        }

    def get_settings(self):
        defaults = {
            "repo": GITHUB_REPO,
            "slVerbose": False,
            "defaultEngineVersion": "0.5.0",
        }
        if self.settings_file.exists():
            try:
                defaults.update(json.loads(self.settings_file.read_text(encoding="utf-8")))
            except Exception:
                pass
        return defaults

    def save_settings(self, data):
        cur = self.get_settings()
        if isinstance(data, dict):
            cur.update(data)
        self.settings_file.write_text(json.dumps(cur, indent=2, ensure_ascii=False), encoding="utf-8")
        return {"ok": True, "settings": cur}

    def list_installed_versions(self):
        found = []
        if self.versions_dir.exists():
            for d in sorted(self.versions_dir.iterdir(), reverse=True):
                if d.is_dir() and (d / "VeroEngine.exe").exists():
                    found.append({"version": d.name, "path": str(d / "VeroEngine.exe")})
        # Also check next to launcher executable
        local_exe = Path(sys.executable).parent / "VeroEngine.exe"
        if local_exe.exists():
            found.append({"version": f"{LAUNCHER_VERSION} (local)", "path": str(local_exe)})
        return found

    def pick_folder(self):
        if self._window is None:
            return ""
        try:
            import webview
            res = self._window.create_file_dialog(webview.FOLDER_DIALOG)
            return res[0] if res else ""
        except Exception:
            return ""

    def pick_icon(self):
        if self._window is None:
            return ""
        try:
            import webview
            res = self._window.create_file_dialog(
                webview.OPEN_DIALOG, file_types=("Image Files (*.png;*.jpg)",)
            )
            return res[0] if res else ""
        except Exception:
            return ""

    def create_project(self, name: str, description: str, target_dir: str, icon_path: str = ""):
        name = (name or "").strip()
        if not name:
            return {"ok": False, "error": "Project name is required."}
        if not target_dir:
            return {"ok": False, "error": "Target folder is required."}

        dest = Path(target_dir) / name
        dest.mkdir(parents=True, exist_ok=True)

        # Copy templates/default if available
        res_root = get_resource_root()
        candidates = [
            res_root / "templates" / "default",
            res_root.parent / "templates" / "default",
        ]
        tpl_dir = next((c for c in candidates if c.exists()), None)
        if tpl_dir:
            for item in tpl_dir.iterdir():
                t = dest / item.name
                if item.is_dir():
                    shutil.copytree(item, t, dirs_exist_ok=True)
                else:
                    shutil.copy2(item, t)
        else:
            for sub in ["scenes", "materials", "prefabs", "scripts", "assets"]:
                (dest / sub).mkdir(exist_ok=True)

        if icon_path and Path(icon_path).is_file():
            shutil.copy2(icon_path, dest / "icon.png")

        manifest_path = dest / "project.vero"
        manifest = {
            "name": name,
            "description": description.strip(),
            "icon": "icon.png",
            "engine_version": LAUNCHER_VERSION,
            "main_scene": "scenes/main.vscene",
            "render": {
                "spp": 1,
                "bounces": 2,
                "reconstruct": "DLSS_RR",
                "dlss_mode": "Quality",
                "fog": False,
            },
        }
        manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")

        projects = self._load_projects()
        entry = {
            "name": name,
            "description": description.strip(),
            "path": str(manifest_path),
            "folder": str(dest),
            "engineVersion": LAUNCHER_VERSION,
            "icon": str(dest / "icon.png") if (dest / "icon.png").exists() else "",
        }
        projects = [p for p in projects if p.get("path") != entry["path"]]
        projects.insert(0, entry)
        self._save_projects(projects)
        return {"ok": True, "project": entry, "projects": projects}

    def remove_project(self, manifest_path: str):
        projects = [p for p in self._load_projects() if p.get("path") != manifest_path]
        self._save_projects(projects)
        return {"ok": True, "projects": projects}

    def open_folder(self, folder_path: str):
        p = Path(folder_path)
        if not p.exists():
            return {"ok": False, "error": "Folder does not exist."}
        if sys.platform == "win32":
            os.startfile(str(p))
        elif sys.platform == "darwin":
            subprocess.Popen(["open", str(p)])
        else:
            subprocess.Popen(["xdg-open", str(p)])
        return {"ok": True}

    def launch_project(self, manifest_path: str):
        versions = self.list_installed_versions()
        if not versions:
            return {"ok": False, "error": "No VERO Engine build installed. Open the Engine tab to download v0.5.0."}
        exe_path = versions[0]["path"]
        settings = self.get_settings()
        cmd = [exe_path, "--project", manifest_path]
        if settings.get("slVerbose"):
            cmd.append("--sl-verbose")
        subprocess.Popen(cmd, cwd=str(Path(exe_path).parent))
        return {"ok": True, "command": " ".join(cmd)}

    def check_latest_release(self):
        try:
            rel = github_api_get("/releases/latest")
            assets = [
                {"name": a["name"], "url": a["browser_download_url"], "size": a["size"]}
                for a in rel.get("assets", [])
            ]
            return {
                "ok": True,
                "tag": rel.get("tag_name", ""),
                "version": rel.get("tag_name", "").lstrip("v"),
                "name": rel.get("name", ""),
                "publishedAt": rel.get("published_at", ""),
                "body": rel.get("body", ""),
                "assets": assets,
            }
        except Exception as exc:
            return {"ok": False, "error": str(exc)}

    def fetch_changelogs(self):
        try:
            rels = github_api_get("/releases")
            items = []
            for r in rels[:10]:
                items.append({
                    "tag": r.get("tag_name", ""),
                    "title": r.get("name", r.get("tag_name", "")),
                    "date": (r.get("published_at", "") or "")[:10],
                    "body": r.get("body", ""),
                    "url": r.get("html_url", ""),
                })
            if items:
                return {"ok": True, "source": "github", "releases": items}
        except Exception:
            pass
        # Offline fallback with bundled v0.5.0 changelog
        return {
            "ok": True,
            "source": "bundled",
            "releases": [
                {
                    "tag": "v0.5.0",
                    "title": "VERO Engine v0.5.0 — Hardware Path Tracing, ECS, Jolt Physics & Dual Scripting",
                    "date": "2026-12-24",
                    "body": (
                        "- Rebranded to VERO Engine v0.5.0 with clean engine/launcher/templates architecture.\n"
                        "- Fixed Streamline DLSS Ray Reconstruction loading and bindless texIndex floor truncation.\n"
                        "- Added Unity/Godot-style ECS with 12 components and ImGui inspector (F11).\n"
                        "- Integrated Jolt Physics v5.2.0 + custom XPBD Rope solver (8-16 substeps + sphereCast).\n"
                        "- Integrated QuickJS-ng v0.8.0 (JS hot-reload) and C++ game.dll hot-reload via vero_api.h.\n"
                        "- Added AI-friendly text asset formats (.vero, .vscene, .vmat, .vprefab, .venv, .vscatter).\n"
                        "- Added Obsidian Mono v2.3 Python/pywebview Launcher with GitHub Releases updater."
                    ),
                    "url": f"https://github.com/{GITHUB_REPO}/releases/tag/v0.5.0",
                }
            ],
        }

    def install_engine_version(self, download_url: str, version: str):
        try:
            ver = version.lstrip("v") or LAUNCHER_VERSION
            target = self.versions_dir / ver
            target.mkdir(parents=True, exist_ok=True)
            req = urllib.request.Request(download_url, headers={"User-Agent": USER_AGENT})
            with tempfile.NamedTemporaryFile(suffix=".zip", delete=False) as tf:
                tmp_zip = Path(tf.name)
                with urllib.request.urlopen(req, timeout=120) as resp:
                    shutil.copyfileobj(resp, tf)
            with zipfile.ZipFile(tmp_zip, "r") as zf:
                zf.extractall(target)
            tmp_zip.unlink(missing_ok=True)
            return {"ok": True, "installedVersions": self.list_installed_versions()}
        except Exception as exc:
            return {"ok": False, "error": str(exc)}

    def self_update_launcher(self, exe_url: str):
        if sys.platform != "win32" or not getattr(sys, "frozen", False):
            return {"ok": False, "error": "Self-update is available in the packaged Windows .exe build."}
        try:
            cur_exe = Path(sys.executable).resolve()
            new_exe = cur_exe.parent / "VeroLauncher_new.exe"
            req = urllib.request.Request(exe_url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, timeout=120) as resp, open(new_exe, "wb") as out:
                shutil.copyfileobj(resp, out)
            bat = cur_exe.parent / "_vero_self_update.bat"
            bat.write_text(
                f"@echo off\n"
                f"timeout /t 2 /nobreak >nul\n"
                f"move /y \"{new_exe}\" \"{cur_exe}\"\n"
                f"start \"\" \"{cur_exe}\"\n"
                f"del \"%~f0\"\n",
                encoding="utf-8",
            )
            subprocess.Popen(["cmd", "/c", str(bat)], creationflags=0x08000000)
            os._exit(0)
        except Exception as exc:
            return {"ok": False, "error": str(exc)}


def main():
    import webview

    api = LauncherAPI()
    ui_index = get_resource_root() / "ui" / "index.html"
    win = webview.create_window(
        f"VERO Launcher v{LAUNCHER_VERSION}",
        url=ui_index.as_uri(),
        js_api=api,
        width=1160,
        height=740,
        min_size=(840, 560),
        background_color="#090909",
    )
    api.attach_window(win)
    webview.start()


if __name__ == "__main__":
    main()
