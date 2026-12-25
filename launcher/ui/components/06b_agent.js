// VERO Launcher — Agent Tab, Prompt Builder, Zig Toolchain & Sidebar Launcher Updater

let _latestLauncherRelease = null;
let _toolchainStatus = { installed: false, zigPath: "", toolchainDir: "" };
let _agentProjectAddons = [];

function compareSemver4(a, b) {
  const pa = String(a || "0").replace(/^v/i, "").split(".").map(x => parseInt(x, 10) || 0);
  const pb = String(b || "0").replace(/^v/i, "").split(".").map(x => parseInt(x, 10) || 0);
  const n = Math.max(pa.length, pb.length, 4);
  for (let i = 0; i < n; i++) {
    const va = pa[i] || 0;
    const vb = pb[i] || 0;
    if (va !== vb) return va > vb ? 1 : -1;
  }
  return 0;
}

function updateSidebarLauncherBadge(releaseRes) {
  const updateBtn = document.getElementById("btn-sidebar-launcher-update");
  const checkBtn = document.getElementById("btn-check-launcher-update");
  if (!updateBtn) return;

  if (!releaseRes || !releaseRes.ok) {
    if (checkBtn) checkBtn.textContent = "Check";
    return;
  }
  const setupAsset = (releaseRes.assets || []).find(
    a => a.name.startsWith("VeroLauncher-") && a.name.endsWith(".exe")
  );
  const remoteVer = releaseRes.version || String(releaseRes.tag || "").replace(/^v/i, "");
  const hasNewer = setupAsset && remoteVer && compareSemver4(remoteVer, state.launcherVersion) > 0;

  if (hasNewer) {
    _latestLauncherRelease = { version: remoteVer, tag: releaseRes.tag, url: setupAsset.url, name: setupAsset.name };
    updateBtn.textContent = `Update to v${remoteVer}`;
    updateBtn.hidden = false;
    if (checkBtn) checkBtn.textContent = "New";
  } else {
    _latestLauncherRelease = null;
    updateBtn.hidden = true;
    if (checkBtn) checkBtn.textContent = "Up to date";
  }
}

async function checkLauncherUpdateSidebar(manual) {
  const checkBtn = document.getElementById("btn-check-launcher-update");
  if (checkBtn) {
    checkBtn.disabled = true;
    checkBtn.textContent = "...";
  }
  const res = await callNative("check_latest_release");
  if (checkBtn) checkBtn.disabled = false;
  updateSidebarLauncherBadge(res);
  if (manual) {
    if (!res || !res.ok) {
      showToast(res && res.error ? res.error : "Could not check launcher updates");
    } else if (_latestLauncherRelease) {
      showToast(`VERO Launcher v${_latestLauncherRelease.version} is available`);
    } else {
      showToast(`VERO Launcher v${state.launcherVersion} is up to date`);
    }
  }
}

async function triggerSidebarLauncherUpdate() {
  if (!_latestLauncherRelease) return;
  const btn = document.getElementById("btn-sidebar-launcher-update");
  if (btn) {
    btn.disabled = true;
    btn.textContent = "Downloading...";
  }
  showToast(`Downloading ${_latestLauncherRelease.name}...`);
  const up = await callNative("self_update_launcher", {
    url: _latestLauncherRelease.url,
    filename: _latestLauncherRelease.name
  });
  if (!up.ok) {
    if (btn) {
      btn.disabled = false;
      btn.textContent = `Update to v${_latestLauncherRelease.version}`;
    }
    showToast(up.error || "Launcher update failed");
  }
}

function getSelectedAgentPaths() {
  const projSel = document.getElementById("agent-project");
  const engSel = document.getElementById("agent-engine");
  const projPath = projSel ? projSel.value : "";
  const engVer = engSel ? engSel.value : getEffectiveDefaultVersion();

  const engObj = (state.installedVersions || []).find(v => v.version === engVer) ||
                 (state.installedVersions && state.installedVersions[0]) || null;
  const engineExe = engObj ? engObj.path : "<ENGINE_DIR>\\VeroEngine.exe";
  const engineDir = engineExe.replace(/[\\/][^\\/]+$/, "");
  const projectDir = projPath ? projPath.replace(/[\\/][^\\/]+$/, "") : "<PROJECT_DIR>";
  const projectVero = projPath || "<PROJECT_DIR>\\project.vero";

  return { engVer, engineExe, engineDir, projectDir, projectVero };
}

function buildAgentPromptText() {
  const profileEl = document.getElementById("agent-profile");
  const profile = profileEl ? profileEl.value : "core";
  const p = getSelectedAgentPaths();
  const addonsSummary = _agentProjectAddons.length > 0
    ? _agentProjectAddons.map(a => `${a.id} (${a.type}, v${a.version})`).join(", ")
    : "none yet";
  const zigLine = _toolchainStatus.installed
    ? `Managed Zig C++: ${_toolchainStatus.zigPath}`
    : `Managed Zig C++: not installed (install in VERO Launcher > Agent tab, or use clang++/MSVC)`;

  let focusBlock = "";
  if (profile === "js") {
    focusBlock = `## Focus: Gameplay & Portable JS Addons
- Read \`${p.engineDir}\\docs\\agent\\03_JS_ADDONS.md\` first.
- Put scripts in \`${p.projectDir}\\addons\\<id>\\index.js\` + \`addon.json\` and register in \`${p.projectDir}\\addons\\manifest.json\`.
- Hot-reload is automatic (~0.5s).`;
  } else if (profile === "native") {
    focusBlock = `## Focus: Native C++ Addons SDK (PhysX / Niagara-like GPU VFX / Custom Subsystems)
- Read \`${p.engineDir}\\docs\\agent\\04_NATIVE_SDK_HOOKS.md\` and \`${p.engineDir}\\sdk\\include\\vero_addon_api.h\`.
- Build command: \`"${p.engineDir}\\sdk\\build_addon.bat" "${p.projectDir}\\addons\\<id>\\main.cpp" "${p.projectDir}\\addons\\<id>\\<id>.dll"\`
- Templates: \`${p.engineDir}\\sdk\\templates\\\` (\`native_basic\`, \`native_physx_provider\`, \`native_vfx_hook\`).
- You can replace Jolt with NVIDIA PhysX via \`api->registerPhysicsBackend\`, add solvers via \`registerCustomSolver\`, or hook Vulkan compute/VFX via \`getVulkanContext\` + \`registerRenderHook\`.`;
  } else {
    focusBlock = `## Context-Efficient Docs Index (Read ONLY what your current task needs)
- Start here: \`${p.engineDir}\\docs\\agent\\00_INDEX.md\`
  - \`01_ENGINE_INVARIANTS.md\` — half-extents scale, water vs glass, TLAS masks, VERO Grid materials.
  - \`02_CLI_AND_HTTP_API.md\` — CLI launch flags, smoke tests, HTTP control API on localhost:7777.
  - \`03_JS_ADDONS.md\` — QuickJS portable addons in \`<project>/addons/<id>/\`.
  - \`04_NATIVE_SDK_HOOKS.md\` — C ABI v2 DLL addons (PhysX replacement, Vulkan Niagara-like VFX hooks, custom Agent commands).
  - \`05_AGENT_PLAYBOOK.md\` — practical tips, debugging loop & pitfalls.`;
  }

  return `# VERO Engine v${p.engVer || state.launcherVersion} — AI Agent Pack

## Environment Paths
- Engine executable: \`${p.engineExe}\`
- Engine directory: \`${p.engineDir}\`
- Native SDK & builder: \`${p.engineDir}\\sdk\\include\\vero_addon_api.h\` | \`${p.engineDir}\\sdk\\build_addon.bat\`
- Active project: \`${p.projectVero}\`
- Project addons folder: \`${p.projectDir}\\addons\\\` (installed: ${addonsSummary})
- ${zigLine}

## Non-Negotiable Architecture Rules
1. **Never edit files inside \`${p.engineDir}\`**: engine updates replace them. Put ALL game systems, custom physics, GPU VFX, shaders, and scripts inside \`${p.projectDir}\\addons\\<id>\\\`.
2. **Scale = half-extents**: a box of 20x1x20 m uses \`scale: [10, 0.5, 10]\`.
3. **Pure Path Tracing (Vulkan 1.2 + DLSS-RR)**: water uses \`transmission: 2.0, ior: 1.333, roughness: 0.01, tlasMask: 2\`; glass uses \`transmission: 1.0, ior: 1.5\`.
4. **Keep context lean**: read only the targeted \`docs\\agent\\0X_*.md\` file for your task.

## Launch, Smoke-Test & Live Control
- Editor: \`"${p.engineExe}" --project "${p.projectVero}"\`
- Play Mode: \`"${p.engineExe}" --project "${p.projectVero}" --play\`
- Fast Automated Test: \`"${p.engineExe}" --project "${p.projectVero}" --smoke-test\`
- Live HTTP API (while running): \`http://127.0.0.1:7777\`
  - \`GET /api/state\`, \`GET /api/objects\`, \`GET /api/screenshot\`
  - \`POST /api/command\` with \`{"action":"getConsoleLogs"}\`, \`{"action":"step","frames":10,"dt":0.016667}\`, \`{"action":"batch","commands":[...]}\`, or any addon-registered command.

${focusBlock}
`;
}

function refreshAgentPromptPreview() {
  const box = document.getElementById("agent-prompt-preview");
  const meta = document.getElementById("agent-token-meta");
  if (!box) return;
  const text = buildAgentPromptText();
  box.value = text;
  if (meta) {
    const estTok = Math.max(1, Math.round(text.length / 4));
    meta.textContent = `${text.length} chars · ~${estTok} tokens`;
  }
}

async function refreshAgentProjectAddons() {
  const projSel = document.getElementById("agent-project");
  const addonSel = document.getElementById("agent-share-addon");
  const projPath = projSel ? projSel.value : "";
  _agentProjectAddons = [];
  if (projPath) {
    const res = await callNative("list_project_addons", { projectPath: projPath });
    if (res && res.ok && Array.isArray(res.addons)) {
      _agentProjectAddons = res.addons;
    }
  }
  if (addonSel) {
    addonSel.innerHTML = "";
    if (_agentProjectAddons.length === 0) {
      addonSel.innerHTML = `<option value="">No project addons found in addons/</option>`;
    } else {
      _agentProjectAddons.forEach(a => {
        const opt = document.createElement("option");
        opt.value = a.id;
        opt.textContent = `${a.name} (${a.id} · ${a.type})`;
        addonSel.appendChild(opt);
      });
    }
  }
  refreshAgentPromptPreview();
}

async function refreshToolchainStatus() {
  const stEl = document.getElementById("agent-zig-status");
  const btn = document.getElementById("btn-install-zig");
  const res = await callNative("get_toolchain_status");
  if (res && res.ok) {
    _toolchainStatus = res;
    if (stEl) {
      stEl.textContent = res.installed
        ? `Installed: ${res.zigPath}`
        : `Not installed (installs once to ${res.toolchainDir})`;
    }
    if (btn) {
      btn.textContent = res.installed ? "Reinstall Zig C++" : "Install Zig C++ (~50 MB)";
    }
  }
  refreshAgentPromptPreview();
}

async function renderAgentTab() {
  const projSel = document.getElementById("agent-project");
  const engSel = document.getElementById("agent-engine");
  if (projSel) {
    const prev = projSel.value;
    projSel.innerHTML = "";
    if (!state.projects || state.projects.length === 0) {
      projSel.innerHTML = `<option value="">No projects yet (uses placeholder paths)</option>`;
    } else {
      state.projects.forEach(pr => {
        const opt = document.createElement("option");
        opt.value = pr.path;
        opt.textContent = `${pr.name} (v${pr.engineVersion || getEffectiveDefaultVersion()})`;
        projSel.appendChild(opt);
      });
      if (prev && state.projects.some(pr => pr.path === prev)) projSel.value = prev;
    }
  }
  if (engSel) {
    const prevE = engSel.value;
    engSel.innerHTML = buildVersionOptionsHtml(prevE || getEffectiveDefaultVersion());
  }
  await refreshToolchainStatus();
  await refreshAgentProjectAddons();
}

function bindAgentTabEvents() {
  const projSel = document.getElementById("agent-project");
  const engSel = document.getElementById("agent-engine");
  const profSel = document.getElementById("agent-profile");
  if (projSel) projSel.onchange = refreshAgentProjectAddons;
  if (engSel) engSel.onchange = refreshAgentPromptPreview;
  if (profSel) profSel.onchange = refreshAgentPromptPreview;

  const copyBtn = document.getElementById("btn-copy-agent-prompt");
  if (copyBtn) {
    copyBtn.onclick = async () => {
      const text = buildAgentPromptText();
      const res = await callNative("copy_to_clipboard", { text });
      if (res && res.ok) {
        showToast("Agent prompt copied to clipboard");
      } else if (navigator.clipboard) {
        await navigator.clipboard.writeText(text);
        showToast("Agent prompt copied to clipboard");
      } else {
        showToast("Copy failed — select and copy from preview box");
      }
    };
  }

  const openDocsBtn = document.getElementById("btn-open-agent-docs");
  if (openDocsBtn) {
    openDocsBtn.onclick = async () => {
      const p = getSelectedAgentPaths();
      await callNative("open_folder", { path: `${p.engineDir}\\docs\\agent` });
    };
  }

  const openSdkBtn = document.getElementById("btn-open-sdk");
  if (openSdkBtn) {
    openSdkBtn.onclick = async () => {
      const p = getSelectedAgentPaths();
      await callNative("open_folder", { path: `${p.engineDir}\\sdk` });
    };
  }

  const zigBtn = document.getElementById("btn-install-zig");
  if (zigBtn) {
    zigBtn.onclick = async () => {
      zigBtn.disabled = true;
      zigBtn.textContent = "Downloading Zig 0.14.1...";
      showToast("Downloading Zig C++ 0.14.1 (~50 MB)...");
      const res = await callNative("install_zig_toolchain");
      zigBtn.disabled = false;
      if (res && res.ok) {
        showToast("Zig C++ toolchain installed");
        await refreshToolchainStatus();
      } else {
        zigBtn.textContent = "Install Zig C++ (~50 MB)";
        showToast((res && res.error) || "Zig download failed");
      }
    };
  }

  const shareBtn = document.getElementById("btn-share-addon");
  if (shareBtn) {
    shareBtn.onclick = async () => {
      const projPath = document.getElementById("agent-project")?.value || "";
      const addonId = document.getElementById("agent-share-addon")?.value || "";
      const uploadUrl = document.getElementById("agent-share-url")?.value.trim() || "";
      const doUpload = !!document.getElementById("agent-share-upload")?.checked;
      if (!projPath || !addonId) {
        showToast("Select a project and an addon to package");
        return;
      }
      shareBtn.disabled = true;
      const res = await callNative("submit_addon_optin", { projectPath: projPath, addonId, uploadUrl, doUpload });
      shareBtn.disabled = false;
      if (res && res.ok) {
        showToast(`${res.note}: ${res.zipPath}`);
      } else {
        showToast((res && res.error) || "Failed to package addon");
      }
    };
  }

  const checkLauncherBtn = document.getElementById("btn-check-launcher-update");
  if (checkLauncherBtn) {
    checkLauncherBtn.onclick = () => checkLauncherUpdateSidebar(true);
  }
  const updateLauncherBtn = document.getElementById("btn-sidebar-launcher-update");
  if (updateLauncherBtn) {
    updateLauncherBtn.onclick = triggerSidebarLauncherUpdate;
  }
}
