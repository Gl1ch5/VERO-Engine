// === 01_state_bridge.js ===
let state = {
  launcherVersion: "0.6.2.6",
  repo: "Gl1ch5/VERO-Engine",
  versionsDir: "",
  defaultProjectsDir: "",
  projects: [],
  installedVersions: [],
  settings: {
    defaultEngineVersion: "",
    projectsDir: "",
    defaultLaunchMode: "studio",
    rtBackend: "auto",
    windowResolution: "default",
    onLaunchAction: "keep",
    autoCheckUpdates: true,
    slVerbose: false,
    extraArgs: ""
  }
};

let templatesCatalog = [
  {
    id: "welcome_gym",
    name: "Welcome Gym",
    description: "6-zone VERO Studio showcase: Path Tracing, HDRI, CSG, Jolt physics & audio.",
    tag: "Recommended",
    installed: false,
    downloadUrl: ""
  },
  {
    id: "first_person",
    name: "First-Person Arena",
    description: "VERO Grid arena with Jolt physics, XPBD rope, trigger zone & QuickJS FPS controller.",
    tag: "3D / FPS",
    installed: false,
    downloadUrl: ""
  },
  {
    id: "basic_sky",
    name: "Basic Sky Starter",
    description: "Clean 1.0M VERO Grid floor, reference cube & physical Nishita procedural skybox.",
    tag: "Starter",
    installed: false,
    downloadUrl: ""
  },
  {
    id: "default",
    name: "Empty Project",
    description: "Minimal blank project with procedural skybox and main camera.",
    tag: "Minimal",
    installed: true,
    downloadUrl: ""
  }
];

let selectedCreateTemplate = "welcome_gym";

// Native C++ WebView2 RPC bridge
const _pendingCalls = new Map();
let _nextCallId = 1;

window.__veroNativeResolve = function(id, jsonPayload) {
  const entry = _pendingCalls.get(id);
  if (!entry) return;
  _pendingCalls.delete(id);
  try {
    entry.resolve(typeof jsonPayload === "string" ? JSON.parse(jsonPayload) : jsonPayload);
  } catch (e) {
    entry.resolve({ ok: false, error: "Invalid bridge JSON" });
  }
};

function callNative(method, params = {}) {
  if (window.chrome && window.chrome.webview) {
    return new Promise((resolve) => {
      const id = _nextCallId++;
      _pendingCalls.set(id, { resolve });
      window.chrome.webview.postMessage(JSON.stringify({ id, method, params }));
    });
  }
  return Promise.resolve({ ok: false, error: "Native bridge unavailable" });
}

async function veroRpc(method, params) {
  return await callNative(method, params || {});
}

function escapeHtml(s) {
  return String(s || "").replace(/[&<>"']/g, c => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;", "'": "&#39;"
  }[c]));
}

function showToast(msg) {
  const el = document.getElementById("toast");
  if (!el) return;
  el.textContent = msg;
  el.hidden = false;
  clearTimeout(el._timer);
  el._timer = setTimeout(() => { el.hidden = true; }, 3800);
}

function getEffectiveDefaultVersion() {
  const def = state.settings && state.settings.defaultEngineVersion;
  const vers = state.installedVersions || [];
  if (def && vers.some(v => v.version === def)) return def;
  return vers.length > 0 ? vers[0].version : state.launcherVersion;
}

function switchTab(tabName) {
  document.querySelectorAll(".nav-item").forEach(btn => {
    btn.classList.toggle("active", btn.dataset.tab === tabName);
  });
  document.querySelectorAll(".tab-panel").forEach(p => {
    p.classList.toggle("active", p.id === `tab-${tabName}`);
  });
  if (tabName === "changelogs") loadChangelogs();
  if (tabName === "engine") checkLatestRelease();
  if (tabName === "templates") loadTemplatesCatalog();
  if (tabName === "settings") populateSettingsForm();
  if (tabName === "agent") renderAgentTab();
}

function buildVersionOptionsHtml(selectedVer) {
  const vers = state.installedVersions || [];
  const opts = [];
  let matched = false;
  vers.forEach(v => {
    const isSel = v.version === selectedVer;
    if (isSel) matched = true;
    const isDef = v.version === getEffectiveDefaultVersion();
    opts.push(`<option value="${escapeHtml(v.version)}" ${isSel ? "selected" : ""}>v${escapeHtml(v.version)}${isDef ? " (default)" : ""}</option>`);
  });
  if (selectedVer && !matched) {
    opts.unshift(`<option value="${escapeHtml(selectedVer)}" selected>v${escapeHtml(selectedVer)} (not installed)</option>`);
  }
  if (opts.length === 0) {
    opts.push(`<option value="">No engine installed</option>`);
  }
  return opts.join("");
}


// === 02_projects.js ===
function renderProjects() {
  const grid = document.getElementById("projects-grid");
  if (!grid) return;
  grid.innerHTML = "";
  if (!state.projects || state.projects.length === 0) {
    const empty = document.createElement("div");
    empty.className = "card";
    empty.innerHTML = `
      <h2>No projects yet</h2>
      <p class="muted">Create a new project from a starter template or import an existing project.vero file or VeroDemo .zip archive.</p>
      <div class="project-actions" style="margin-top:14px">
        <button class="btn-primary" id="btn-empty-create">Create project</button>
        <button class="btn-secondary" id="btn-empty-import">Import project or .zip</button>
      </div>
    `;
    grid.appendChild(empty);
    empty.querySelector("#btn-empty-import").onclick = handleImportProject;
    empty.querySelector("#btn-empty-create").onclick = () => openCreateModal();
    return;
  }

  const defLaunchPlay = state.settings && state.settings.defaultLaunchMode === "play";

  state.projects.forEach(p => {
    const card = document.createElement("div");
    card.className = "card project-card";
    const iconHtml = p.iconDataUrl
      ? `<img src="${p.iconDataUrl}" alt="" />`
      : `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M5 6L12 19L19 6H15.5L12 12.6L8.5 6H5Z" fill="currentColor" fill-opacity="0.16"/></svg>`;

    const projVer = p.engineVersion || getEffectiveDefaultVersion();

    card.innerHTML = `
      <div class="project-head">
        <div class="project-icon">${iconHtml}</div>
        <div class="project-meta">
          <div class="project-title">${escapeHtml(p.name)}</div>
          <div class="project-path" title="${escapeHtml(p.folder || p.path)}">${escapeHtml(p.folder || p.path)}</div>
        </div>
      </div>
      <p class="muted">${escapeHtml(p.description || "VERO Engine project")}</p>
      <div class="project-version-row">
        <span class="project-version-label">Engine version</span>
        <select class="version-select" data-act="version" title="Switch engine version for this project">
          ${buildVersionOptionsHtml(projVer)}
        </select>
      </div>
      <div class="project-actions">
        <button class="btn-primary" data-act="launch">${defLaunchPlay ? "Play" : "Open Studio"}</button>
        <button class="btn-secondary btn-sm" data-act="alt-launch">${defLaunchPlay ? "Studio" : "Play"}</button>
        <button class="btn-secondary btn-sm" data-act="open">Folder</button>
        <button class="btn-secondary btn-sm btn-danger" data-act="remove">Remove</button>
      </div>
    `;

    const verSelect = card.querySelector('[data-act="version"]');
    verSelect.onchange = async () => {
      const newVer = verSelect.value;
      const res = await callNative("set_project_engine", { path: p.path, engineVersion: newVer });
      if (res.ok) {
        state.projects = res.projects;
        p.engineVersion = newVer;
        showToast(`${p.name} switched to VERO Engine v${newVer}`);
      } else {
        showToast(res.error || "Failed to update project version");
      }
    };

    const doLaunch = async (playMode) => {
      const selectedVer = verSelect.value || p.engineVersion || getEffectiveDefaultVersion();
      const res = await callNative("launch_project", {
        path: p.path,
        engineVersion: selectedVer,
        playMode: playMode
      });
      if (res.ok) {
        const verTag = res.launchedVersion ? ` (v${res.launchedVersion})` : "";
        showToast(`Launched ${p.name}${verTag}`);
      } else {
        showToast(res.error || "Launch failed");
      }
    };

    card.querySelector('[data-act="launch"]').onclick = () => doLaunch(defLaunchPlay);
    card.querySelector('[data-act="alt-launch"]').onclick = () => doLaunch(!defLaunchPlay);
    card.querySelector('[data-act="open"]').onclick = async () => {
      await callNative("open_folder", { path: p.folder || p.path });
    };
    card.querySelector('[data-act="remove"]').onclick = async () => {
      const res = await callNative("remove_project", { path: p.path });
      if (res.ok) {
        state.projects = res.projects;
        renderProjects();
        showToast("Removed from list");
      }
    };

    grid.appendChild(card);
  });
}

async function handleImportProject() {
  showToast("Select a project.vero file or VeroDemo .zip archive...");
  const res = await callNative("import_project");
  if (res.cancelled) return;
  if (res.ok) {
    state.projects = res.projects;
    renderProjects();
    showToast(`Imported ${res.project ? res.project.name : "project"}`);
  } else {
    showToast(res.error || "Import failed");
  }
}

async function handleImportEngine() {
  const res = await callNative("import_engine");
  if (res.cancelled) return;
  if (res.ok) {
    state.installedVersions = res.installedVersions;
    if (res.defaultEngineVersion !== undefined) {
      state.settings.defaultEngineVersion = res.defaultEngineVersion;
    }
    renderVersions();
    renderProjects();
    populateSettingsForm();
    showToast(`Added VERO Engine ${res.version || ""}`);
  } else {
    showToast(res.error || "Could not add local engine build");
  }
}


// === 03_engine_versions.js ===
function renderVersions() {
  const list = document.getElementById("versions-list");
  if (!list) return;
  list.innerHTML = "";
  if (!state.installedVersions || state.installedVersions.length === 0) {
    list.innerHTML = `<p class="muted">No local engine builds installed yet. Download from GitHub above or click Add local build.</p>`;
    return;
  }
  const activeDef = getEffectiveDefaultVersion();
  state.installedVersions.forEach(v => {
    const isDef = v.version === activeDef;
    const row = document.createElement("div");
    row.className = "version-row";
    row.innerHTML = `
      <div class="version-info">
        <div class="version-title-line">
          <span>VERO Engine ${escapeHtml(v.version)}</span>
          ${isDef ? `<span class="badge badge-default">Default</span>` : ""}
        </div>
        <span class="mono-meta" title="${escapeHtml(v.path)}">${escapeHtml(v.path)}</span>
      </div>
      <div class="version-actions">
        ${!isDef ? `<button class="btn-secondary btn-sm" data-act="set-default">Set default</button>` : ""}
        <button class="btn-secondary btn-sm" data-act="open-dir">Open folder</button>
        ${v.version !== "bundled" ? `<button class="btn-secondary btn-sm btn-danger" data-act="remove-ver">Remove</button>` : ""}
      </div>
    `;

    const setDefBtn = row.querySelector('[data-act="set-default"]');
    if (setDefBtn) {
      setDefBtn.onclick = async () => {
        const res = await callNative("set_default_engine", { version: v.version });
        if (res.ok) {
          state.settings.defaultEngineVersion = v.version;
          renderVersions();
          renderProjects();
          populateSettingsForm();
          showToast(`Default engine set to v${v.version}`);
        } else {
          showToast(res.error || "Failed to set default engine");
        }
      };
    }

    row.querySelector('[data-act="open-dir"]').onclick = async () => {
      const folder = v.path.replace(/[\\/][^\\/]+$/, "");
      await callNative("open_folder", { path: folder });
    };

    const rmBtn = row.querySelector('[data-act="remove-ver"]');
    if (rmBtn) {
      rmBtn.onclick = async () => {
        const res = await callNative("remove_engine_version", { version: v.version, path: v.path });
        if (res.ok) {
          state.installedVersions = res.installedVersions;
          if (res.defaultEngineVersion !== undefined) {
            state.settings.defaultEngineVersion = res.defaultEngineVersion;
          }
          renderVersions();
          renderProjects();
          populateSettingsForm();
          showToast(`Removed VERO Engine ${v.version}`);
        } else {
          showToast(res.error || "Could not remove engine version");
        }
      };
    }

    list.appendChild(row);
  });
}

async function checkLatestRelease() {
  const titleEl = document.getElementById("latest-release-title");
  const metaEl = document.getElementById("latest-release-meta");
  const actionsEl = document.getElementById("release-actions");
  if (!metaEl || !actionsEl) return;
  metaEl.textContent = "Checking GitHub Releases...";
  const res = await callNative("check_latest_release");
  if (typeof updateSidebarLauncherBadge === "function") updateSidebarLauncherBadge(res);
  actionsEl.innerHTML = "";
  if (!res.ok) {
    metaEl.textContent = `Offline or unavailable (${res.error || "network error"})`;
    return;
  }
  titleEl.textContent = res.name || res.tag;
  metaEl.textContent = `${res.tag} · Published ${(res.publishedAt || "").slice(0, 10)}`;
  const engineAsset = (res.assets || []).find(a => a.name.startsWith("VeroEngine-") && a.name.endsWith(".zip"));
  const setupAsset = (res.assets || []).find(a => a.name.startsWith("VeroLauncher-") && a.name.endsWith(".exe"));
  const demoAsset = (res.assets || []).find(a => a.name.startsWith("VeroDemo-") && a.name.endsWith(".zip"));

  if (engineAsset) {
    const alreadyInstalled = (state.installedVersions || []).some(v => v.version === res.version);
    const btn = document.createElement("button");
    btn.className = "btn-primary";
    btn.textContent = alreadyInstalled ? `Reinstall Engine ${res.tag}` : `Install Engine ${res.tag}`;
    btn.onclick = async () => {
      btn.disabled = true;
      showToast(`Downloading ${engineAsset.name}...`);
      const inst = await callNative("install_engine_version", { url: engineAsset.url, version: res.version });
      btn.disabled = false;
      if (inst.ok) {
        state.installedVersions = inst.installedVersions;
        if (inst.defaultEngineVersion) {
          state.settings.defaultEngineVersion = inst.defaultEngineVersion;
        }
        renderVersions();
        renderProjects();
        populateSettingsForm();
        showToast(`Installed VERO Engine ${res.tag} and set as default`);
      } else {
        showToast(inst.error || "Download failed");
      }
    };
    actionsEl.appendChild(btn);
  }
  if (demoAsset) {
    const btn = document.createElement("button");
    btn.className = "btn-secondary";
    btn.textContent = "Install Demo";
    btn.onclick = async () => {
      btn.disabled = true;
      showToast(`Downloading ${demoAsset.name}...`);
      const inst = await callNative("install_demo_project", { url: demoAsset.url, name: `VeroDemo-${res.version}` });
      btn.disabled = false;
      if (inst.ok) {
        state.projects = inst.projects;
        renderProjects();
        showToast("Demo project installed and added to Projects");
      } else {
        showToast(inst.error || "Demo download failed");
      }
    };
    actionsEl.appendChild(btn);
  }
  if (setupAsset) {
    const isNewer = res.version && (typeof compareSemver4 === "function" ? compareSemver4(res.version, state.launcherVersion) > 0 : res.version !== state.launcherVersion);
    const btn = document.createElement("button");
    btn.className = "btn-secondary";
    btn.textContent = isNewer ? `Update launcher (${res.tag})` : "Reinstall launcher";
    btn.onclick = async () => {
      showToast("Downloading launcher update...");
      const up = await callNative("self_update_launcher", { url: setupAsset.url, filename: setupAsset.name });
      if (!up.ok) showToast(up.error || "Update failed");
    };
    actionsEl.appendChild(btn);
  }
}


// === 04_changelogs.js ===
function renderMarkdown(md) {
  const lines = String(md || "").replace(/\r\n/g, "\n").split("\n");
  let html = "";
  let inList = false;
  const fmtInline = (s) => escapeHtml(s)
    .replace(/`([^`]+)`/g, "<code>$1</code>")
    .replace(/\*\*([^*]+)\*\*/g, "<strong>$1</strong>")
    .replace(/\[([^\]]+)\]\((https?:\/\/[^)]+)\)/g, '<a href="$2" target="_blank" rel="noopener">$1</a>');
  for (const raw of lines) {
    const line = raw.trim();
    if (!line) {
      if (inList) { html += "</ul>"; inList = false; }
      continue;
    }
    if (line.startsWith("### ")) {
      if (inList) { html += "</ul>"; inList = false; }
      html += `<h4>${fmtInline(line.slice(4))}</h4>`;
    } else if (line.startsWith("## ") || line.startsWith("# ")) {
      if (inList) { html += "</ul>"; inList = false; }
      html += `<h3>${fmtInline(line.replace(/^#+\s+/, ""))}</h3>`;
    } else if (line.startsWith("- ") || line.startsWith("* ")) {
      if (!inList) { html += "<ul>"; inList = true; }
      html += `<li>${fmtInline(line.slice(2))}</li>`;
    } else {
      if (inList) { html += "</ul>"; inList = false; }
      html += `<p>${fmtInline(line)}</p>`;
    }
  }
  if (inList) html += "</ul>";
  return html;
}

async function loadChangelogs() {
  const list = document.getElementById("changelog-list");
  if (!list) return;
  list.innerHTML = `<div class="card"><p class="muted">Loading release notes...</p></div>`;
  const res = await callNative("fetch_changelogs");
  list.innerHTML = "";
  if (!res || !res.releases || res.releases.length === 0) {
    list.innerHTML = `<div class="card"><p class="muted">No releases found or offline.</p></div>`;
    return;
  }
  res.releases.forEach(rel => {
    const el = document.createElement("article");
    el.className = "changelog-entry";
    el.innerHTML = `
      <div class="changelog-head">
        <h2>${escapeHtml(rel.title || rel.tag)}</h2>
        <span class="mono-meta">${escapeHtml(rel.tag)} · ${escapeHtml(rel.date || "")}</span>
      </div>
      <div class="changelog-md">${renderMarkdown(rel.body || "")}</div>
    `;
    list.appendChild(el);
  });
}


// === 05_templates.js ===
function renderModalTemplatePicker() {
  const grid = document.getElementById("modal-template-grid");
  const sel = document.getElementById("tpl-select");
  if (!grid) return;
  grid.innerHTML = "";
  templatesCatalog.forEach(t => {
    const card = document.createElement("button");
    card.type = "button";
    card.className = "tpl-option" + (t.id === selectedCreateTemplate ? " selected" : "");
    card.innerHTML = `
      <div class="tpl-option-head">
        <span class="tpl-option-name">${escapeHtml(t.name)}</span>
        <span class="badge ${t.installed ? "badge-installed" : ""}">${t.installed ? "Ready" : escapeHtml(t.tag)}</span>
      </div>
      <span class="tpl-option-desc">${escapeHtml(t.description)}</span>
    `;
    card.onclick = () => {
      const prevTpl = templatesCatalog.find(x => x.id === selectedCreateTemplate);
      selectedCreateTemplate = t.id;
      if (sel) sel.value = t.id;
      const nameInput = document.getElementById("new-proj-name");
      if (nameInput && (!nameInput.value.trim() || (prevTpl && nameInput.value.trim() === prevTpl.name))) {
        nameInput.value = t.name;
      }
      renderModalTemplatePicker();
    };
    grid.appendChild(card);
  });
  if (sel) sel.value = selectedCreateTemplate;
}

async function openCreateModal(preselectTemplate) {
  if (preselectTemplate) {
    selectedCreateTemplate = preselectTemplate;
  }
  // Refresh template installed status quietly
  try {
    const res = await callNative("list_templates");
    if (res && res.ok && Array.isArray(res.templates) && res.templates.length > 0) {
      templatesCatalog = res.templates;
    }
  } catch (_) {}

  renderModalTemplatePicker();

  const engSel = document.getElementById("new-proj-engine");
  if (engSel) {
    engSel.innerHTML = buildVersionOptionsHtml(getEffectiveDefaultVersion());
  }

  const dirInput = document.getElementById("new-proj-dir");
  if (dirInput && !dirInput.value.trim()) {
    dirInput.value = (state.settings && state.settings.projectsDir) || state.defaultProjectsDir || "";
  }

  const modal = document.getElementById("modal-create");
  if (modal) modal.hidden = false;
}

async function loadTemplatesCatalog() {
  const grid = document.getElementById("templates-grid");
  if (!grid) return;
  grid.innerHTML = `<div class="card"><p class="muted">Loading template catalog...</p></div>`;
  const res = await callNative("list_templates");
  if (res && res.ok && Array.isArray(res.templates) && res.templates.length > 0) {
    templatesCatalog = res.templates;
  }
  grid.innerHTML = "";
  templatesCatalog.forEach(t => {
    const card = document.createElement("div");
    card.className = "card template-card-view";
    card.innerHTML = `
      <div class="card-row">
        <h3>${escapeHtml(t.name)}</h3>
        <span class="badge">${escapeHtml(t.tag)}</span>
      </div>
      <p class="muted">${escapeHtml(t.description)}</p>
      <div class="card-row" style="margin-top:auto;padding-top:8px;">
        <span class="badge ${t.installed ? "badge-installed" : ""}">${t.installed ? "Installed locally" : "Available online"}</span>
        <div class="card-actions">
          ${t.downloadUrl ? `<button class="btn-secondary btn-sm" data-act="dl">${t.installed ? "Re-download" : "Download"}</button>` : ""}
          <button class="btn-primary btn-sm" data-act="use">Use template</button>
        </div>
      </div>
    `;
    const dlBtn = card.querySelector('[data-act="dl"]');
    if (dlBtn) {
      dlBtn.onclick = async () => {
        dlBtn.disabled = true;
        dlBtn.textContent = "Downloading...";
        const dl = await callNative("download_template", { id: t.id, url: t.downloadUrl });
        dlBtn.disabled = false;
        if (dl && dl.ok) {
          showToast(`Template "${t.name}" downloaded`);
          await loadTemplatesCatalog();
        } else {
          dlBtn.textContent = "Retry";
          showToast((dl && dl.error) || "Template download failed");
        }
      };
    }
    card.querySelector('[data-act="use"]').onclick = () => {
      openCreateModal(t.id);
    };
    grid.appendChild(card);
  });
}

function useVeroTemplate(id) {
  openCreateModal(id);
}


// === 06_settings.js ===
function populateSettingsForm() {
  const s = state.settings || {};
  const defEngSel = document.getElementById("set-default-engine");
  if (defEngSel) {
    defEngSel.innerHTML = buildVersionOptionsHtml(getEffectiveDefaultVersion());
  }
  const setVal = (id, val) => {
    const el = document.getElementById(id);
    if (el) el.value = val ?? "";
  };
  const setChk = (id, val) => {
    const el = document.getElementById(id);
    if (el) el.checked = !!val;
  };
  setVal("set-repo", state.repo || "Gl1ch5/VERO-Engine");
  setVal("set-versions-dir", state.versionsDir || "");
  setVal("set-projects-dir", s.projectsDir || state.defaultProjectsDir || "");
  setVal("set-launch-mode", s.defaultLaunchMode || "studio");
  setVal("set-rt-backend", s.rtBackend || "auto");
  setVal("set-resolution", s.windowResolution || "default");
  setVal("set-on-launch", s.onLaunchAction || "keep");
  setVal("set-extra-args", s.extraArgs || "");
  setChk("set-auto-check", s.autoCheckUpdates !== false);
  setChk("set-sl-verbose", !!s.slVerbose);
}


function loadRenderPrefsUi() {
  try {
    const p = JSON.parse(localStorage.getItem("vero_render_prefs") || "{}");
    const setVal = (id, v) => { const el = document.getElementById(id); if (el && v !== undefined) el.value = String(v); };
    setVal("set-pt-bounces", p.ptBounces ?? 2);
    setVal("set-pt-spp", p.ptSpp ?? 1);
    setVal("set-dlss-mode", p.dlssMode ?? 2);
    setVal("set-tonemapper", p.tonemapper ?? 0);
  } catch (_) {}
}
function saveRenderPrefsUi() {
  const getVal = (id, def) => { const el = document.getElementById(id); return el ? +el.value : def; };
  localStorage.setItem("vero_render_prefs", JSON.stringify({
    ptBounces: getVal("set-pt-bounces", 2),
    ptSpp: getVal("set-pt-spp", 1),
    dlssMode: getVal("set-dlss-mode", 2),
    tonemapper: getVal("set-tonemapper", 0)
  }));
}

// === 06b_agent.js ===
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

// === 07_main.js ===
async function initApp() {
  document.querySelectorAll(".nav-item").forEach(btn => {
    btn.onclick = () => switchTab(btn.dataset.tab);
  });

  document.querySelectorAll("[data-doc]").forEach(btn => {
    btn.onclick = () => callNative("open_doc", { doc: btn.dataset.doc });
  });

  const modal = document.getElementById("modal-create");
  document.getElementById("btn-open-create").onclick = () => openCreateModal();
  document.getElementById("btn-import-project").onclick = handleImportProject;
  document.getElementById("btn-import-engine").onclick = handleImportEngine;
  document.getElementById("btn-close-create").onclick = () => { modal.hidden = true; };
  document.getElementById("btn-cancel-create").onclick = () => { modal.hidden = true; };
  document.getElementById("btn-refresh-templates").onclick = loadTemplatesCatalog;

  document.getElementById("btn-pick-dir").onclick = async () => {
    const res = await callNative("pick_folder");
    if (res && res.path) document.getElementById("new-proj-dir").value = res.path;
  };
  document.getElementById("btn-pick-icon").onclick = async () => {
    const res = await callNative("pick_icon");
    if (res && res.path) document.getElementById("new-proj-icon").value = res.path;
  };
  document.getElementById("btn-pick-projects-dir").onclick = async () => {
    const res = await callNative("pick_folder");
    if (res && res.path) document.getElementById("set-projects-dir").value = res.path;
  };
  document.getElementById("btn-open-versions-dir").onclick = async () => {
    if (state.versionsDir) await callNative("open_folder", { path: state.versionsDir });
  };

  document.getElementById("btn-confirm-create").onclick = async () => {
    const btn = document.getElementById("btn-confirm-create");
    const name = document.getElementById("new-proj-name").value.trim();
    const desc = document.getElementById("new-proj-desc").value.trim();
    const dir = document.getElementById("new-proj-dir").value.trim();
    const icon = document.getElementById("new-proj-icon").value.trim();
    const engineVersion = document.getElementById("new-proj-engine").value || getEffectiveDefaultVersion();
    const tpl = selectedCreateTemplate || "welcome_gym";

    const tplObj = templatesCatalog.find(x => x.id === tpl);
    const finalName = name || (tplObj ? tplObj.name : tpl);
    btn.disabled = true;
    const res = await callNative("create_project", {
      name: finalName,
      description: desc,
      template: tpl,
      engineVersion,
      targetDir: dir,
      iconPath: icon
    });
    btn.disabled = false;
    if (res.ok) {
      state.projects = res.projects;
      renderProjects();
      modal.hidden = true;
      document.getElementById("new-proj-name").value = "";
      document.getElementById("new-proj-desc").value = "";
      showToast(`Created ${finalName} (v${engineVersion})`);
    } else {
      showToast(res.error || "Could not create project");
    }
  };

  document.getElementById("btn-check-updates").onclick = checkLatestRelease;
  if (typeof bindAgentTabEvents === "function") bindAgentTabEvents();
  document.getElementById("btn-refresh-changelogs").onclick = loadChangelogs;

  document.getElementById("btn-save-settings").onclick = async () => {
    const payload = {
      repo: document.getElementById("set-repo").value.trim() || "Gl1ch5/VERO-Engine",
      defaultEngineVersion: document.getElementById("set-default-engine").value || "",
      projectsDir: document.getElementById("set-projects-dir").value.trim(),
      defaultLaunchMode: document.getElementById("set-launch-mode").value,
      rtBackend: document.getElementById("set-rt-backend").value,
      windowResolution: document.getElementById("set-resolution").value,
      onLaunchAction: document.getElementById("set-on-launch").value,
      autoCheckUpdates: document.getElementById("set-auto-check").checked,
      slVerbose: document.getElementById("set-sl-verbose").checked,
      extraArgs: document.getElementById("set-extra-args").value.trim()
    };
    const res = await saveRenderPrefsUi(); callNative("save_settings", payload);
    if (res.ok) {
      state.repo = payload.repo;
      state.settings = Object.assign({}, state.settings, payload);
      document.getElementById("repo-label").textContent = state.repo;
      renderVersions();
      renderProjects();
      showToast("Settings saved");
    } else {
      showToast(res.error || "Failed to save settings");
    }
  };

  document.getElementById("btn-reset-settings").onclick = async () => {
    const defaults = {
      repo: "Gl1ch5/VERO-Engine",
      defaultEngineVersion: (state.installedVersions[0] && state.installedVersions[0].version) || "",
      projectsDir: "",
      defaultLaunchMode: "studio",
      rtBackend: "auto",
      windowResolution: "default",
      onLaunchAction: "keep",
      autoCheckUpdates: true,
      slVerbose: false,
      extraArgs: ""
    };
    const res = await saveRenderPrefsUi(); callNative("save_settings", defaults);
    if (res.ok) {
      state.repo = defaults.repo;
      state.settings = Object.assign({}, state.settings, defaults);
      populateSettingsForm();
      renderVersions();
      renderProjects();
      showToast("Settings reset to defaults");
    }
  };

  const st = await callNative("get_state");
  if (st && st.launcherVersion) {
    state = st;
    if (!state.settings) state.settings = {};
  }

  document.getElementById("launcher-ver").textContent = `v${state.launcherVersion}`;
  document.getElementById("repo-label").textContent = state.repo;

  populateSettingsForm();
  renderProjects();
  renderVersions();
  loadTemplatesCatalog();

  if (state.settings && state.settings.autoCheckUpdates !== false) {
    checkLatestRelease();
  }
}

window.addEventListener("DOMContentLoaded", initApp);


