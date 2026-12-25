let state = {
  launcherVersion: "0.6.1",
  repo: "Gl1ch5/VERO-Engine",
  versionsDir: "",
  projects: [],
  installedVersions: [],
  settings: { slVerbose: false }
};

// Native C++ WebView2 RPC bridge (zero Python / pywebview dependency)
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
  if (window.pywebview && window.pywebview.api && typeof window.pywebview.api[method] === "function") {
    return window.pywebview.api[method](...Object.values(params));
  }
  return Promise.resolve({ ok: false, error: "Native bridge unavailable" });
}

function showToast(msg) {
  const el = document.getElementById("toast");
  el.textContent = msg;
  el.hidden = false;
  clearTimeout(el._timer);
  el._timer = setTimeout(() => { el.hidden = true; }, 3800);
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
}

function renderProjects() {
  const grid = document.getElementById("projects-grid");
  grid.innerHTML = "";
  if (!state.projects || state.projects.length === 0) {
    const empty = document.createElement("div");
    empty.className = "card";
    empty.innerHTML = `
      <h2>No projects yet</h2>
      <p class="muted">Create a new workspace or import an existing project.vero file or VeroDemo .zip archive.</p>
      <div class="project-actions" style="margin-top:14px">
        <button class="btn-primary" id="btn-empty-import">Import project or .zip</button>
        <button class="btn-secondary" id="btn-empty-create">Create project</button>
      </div>
    `;
    grid.appendChild(empty);
    empty.querySelector("#btn-empty-import").onclick = handleImportProject;
    empty.querySelector("#btn-empty-create").onclick = () => { document.getElementById("modal-create").hidden = false; };
    return;
  }
  state.projects.forEach(p => {
    const card = document.createElement("div");
    card.className = "card project-card";
    const iconHtml = p.iconDataUrl
      ? `<img src="${p.iconDataUrl}" alt="" />`
      : `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M5 6L12 19L19 6H15.5L12 12.6L8.5 6H5Z" fill="currentColor" fill-opacity="0.16"/></svg>`;
    card.innerHTML = `
      <div class="project-head">
        <div class="project-icon">${iconHtml}</div>
        <div class="project-meta">
          <div class="project-title">${escapeHtml(p.name)}</div>
          <div class="project-path">${escapeHtml(p.folder || p.path)}</div>
        </div>
        <span class="mono-meta">v${escapeHtml(p.engineVersion || "0.6.1")}</span>
      </div>
      <p class="muted">${escapeHtml(p.description || "VERO Engine project")}</p>
      <div class="project-actions">
        <button class="btn-primary" data-act="launch">Launch</button>
        <button class="btn-secondary" data-act="open">Open folder</button>
        <button class="btn-secondary" data-act="remove">Remove</button>
      </div>
    `;
    card.querySelector('[data-act="launch"]').onclick = async () => {
      const res = await callNative("launch_project", { path: p.path });
      showToast(res.ok ? `Launched ${p.name}` : (res.error || "Launch failed"));
    };
    card.querySelector('[data-act="open"]').onclick = async () => {
      await callNative("open_folder", { path: p.folder || p.path });
    };
    card.querySelector('[data-act="remove"]').onclick = async () => {
      const res = await callNative("remove_project", { path: p.path });
      if (res.ok) { state.projects = res.projects; renderProjects(); showToast("Removed from list"); }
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
    renderVersions();
    showToast(`Added VERO Engine ${res.version || ""}`);
  } else {
    showToast(res.error || "Could not add local engine build");
  }
}

function renderVersions() {
  const list = document.getElementById("versions-list");
  list.innerHTML = "";
  if (!state.installedVersions || state.installedVersions.length === 0) {
    list.innerHTML = `<p class="muted">No local engine builds installed yet. Download from GitHub above or click Add local build.</p>`;
    return;
  }
  state.installedVersions.forEach(v => {
    const row = document.createElement("div");
    row.className = "version-row";
    row.innerHTML = `<span>VERO Engine ${escapeHtml(v.version)}</span><span class="mono-meta">${escapeHtml(v.path)}</span>`;
    list.appendChild(row);
  });
}

async function checkLatestRelease() {
  const titleEl = document.getElementById("latest-release-title");
  const metaEl = document.getElementById("latest-release-meta");
  const actionsEl = document.getElementById("release-actions");
  metaEl.textContent = "Checking GitHub Releases...";
  const res = await callNative("check_latest_release");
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
    const btn = document.createElement("button");
    btn.className = "btn-primary";
    btn.textContent = `Install Engine ${res.tag}`;
    btn.onclick = async () => {
      showToast(`Downloading ${engineAsset.name}...`);
      const inst = await callNative("install_engine_version", { url: engineAsset.url, version: res.version });
      if (inst.ok) {
        state.installedVersions = inst.installedVersions;
        renderVersions();
        showToast(`Installed VERO Engine ${res.tag}`);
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
      showToast(`Downloading ${demoAsset.name}...`);
      const inst = await callNative("install_demo_project", { url: demoAsset.url, name: `VeroDemo-${res.version}` });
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
  if (setupAsset && res.version !== state.launcherVersion) {
    const btn = document.createElement("button");
    btn.className = "btn-secondary";
    btn.textContent = "Update launcher";
    btn.onclick = async () => {
      showToast("Downloading update and starting background updater...");
      const up = await callNative("self_update_launcher", { url: setupAsset.url, filename: setupAsset.name });
      if (!up.ok) showToast(up.error || "Update failed");
    };
    actionsEl.appendChild(btn);
  }
}

async function loadChangelogs() {
  const list = document.getElementById("changelog-list");
  list.innerHTML = `<div class="card"><p class="muted">Loading release notes...</p></div>`;
  const res = await callNative("fetch_changelogs");
  list.innerHTML = "";
  (res.releases || []).forEach(rel => {
    const el = document.createElement("article");
    el.className = "changelog-entry";
    el.innerHTML = `
      <div class="changelog-head">
        <h2>${escapeHtml(rel.title || rel.tag)}</h2>
        <span class="mono-meta">${escapeHtml(rel.tag)} · ${escapeHtml(rel.date || "")}</span>
      </div>
      <pre class="changelog-body">${escapeHtml(rel.body || "")}</pre>
    `;
    list.appendChild(el);
  });
}

function escapeHtml(s) {
  return String(s || "").replace(/[&<>"']/g, c => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;", "'": "&#39;"
  }[c]));
}

async function initApp() {
  document.querySelectorAll(".nav-item").forEach(btn => {
    btn.onclick = () => switchTab(btn.dataset.tab);
  });

  const modal = document.getElementById("modal-create");
  document.getElementById("btn-open-create").onclick = () => { modal.hidden = false; };
  document.getElementById("btn-import-project").onclick = handleImportProject;
  document.getElementById("btn-import-engine").onclick = handleImportEngine;
  document.getElementById("btn-close-create").onclick = () => { modal.hidden = true; };
  document.getElementById("btn-cancel-create").onclick = () => { modal.hidden = true; };

  document.getElementById("btn-pick-dir").onclick = async () => {
    const res = await callNative("pick_folder");
    if (res && res.path) document.getElementById("new-proj-dir").value = res.path;
  };
  document.getElementById("btn-pick-icon").onclick = async () => {
    const res = await callNative("pick_icon");
    if (res && res.path) document.getElementById("new-proj-icon").value = res.path;
  };
  document.getElementById("btn-confirm-create").onclick = async () => {
    const name = document.getElementById("new-proj-name").value;
    const desc = document.getElementById("new-proj-desc").value;
    const dir = document.getElementById("new-proj-dir").value;
    const icon = document.getElementById("new-proj-icon").value;
    const res = await callNative("create_project", { name, description: desc, template: (document.getElementById("tpl-select") ? document.getElementById("tpl-select").value : "welcome_gym"), targetDir: dir, iconPath: icon });
    if (res.ok) {
      state.projects = res.projects;
      renderProjects();
      modal.hidden = true;
      showToast(`Created ${name}`);
    } else {
      showToast(res.error || "Could not create project");
    }
  };

  document.getElementById("btn-check-updates").onclick = checkLatestRelease;
  document.getElementById("btn-refresh-changelogs").onclick = loadChangelogs;
  document.getElementById("btn-save-settings").onclick = async () => {
    const res = await callNative("save_settings", {
      slVerbose: document.getElementById("set-sl-verbose").checked
    });
    if (res.ok) showToast("Settings saved");
  };

  const st = await callNative("get_state");
  if (st && st.launcherVersion) state = st;

  document.getElementById("launcher-ver").textContent = `v${state.launcherVersion}`;
  document.getElementById("repo-label").textContent = state.repo;
  document.getElementById("set-repo").value = state.repo;
  document.getElementById("set-versions-dir").value = state.versionsDir;
  document.getElementById("set-sl-verbose").checked = !!(state.settings && state.settings.slVerbose);

  renderProjects();
  renderVersions();
}

window.addEventListener("DOMContentLoaded", initApp);

// ---- VERO Hub v0.6.1: Downloadable Templates & Unity Hub / UE5 Actions ----
async function veroRpc(method, params) {
  if (typeof callNative === 'function') return await callNative(method, params || {});
  return { ok: false };
}

async function loadTemplatesCatalog() {
  const grid = document.getElementById('templates-grid');
  if (!grid) return;
  grid.innerHTML = '<div style="opacity:.7">Loading template catalog...</div>';
  const res = await veroRpc('list_templates', {});
  if (!res || !res.ok || !res.templates) {
    grid.innerHTML = '<div style="opacity:.7">Unable to load templates.</div>';
    return;
  }
  grid.innerHTML = res.templates.map(t => `
    <div style="padding:16px;border:1px solid #262930;border-radius:10px;background:#121316;display:flex;flex-direction:column;justify-content:space-between;gap:10px;">
      <div>
        <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px;">
          <strong style="font-size:15px;">${escapeHtml(t.name)}</strong>
          <span style="font-size:11px;padding:2px 7px;border-radius:999px;background:#1e222a;color:#93c5fd;">${escapeHtml(t.tag)}</span>
        </div>
        <p style="font-size:12.5px;opacity:.75;line-height:1.45;">${escapeHtml(t.description)}</p>
      </div>
      <div style="display:flex;gap:8px;align-items:center;justify-content:space-between;">
        <span style="font-size:11.5px;color:${t.installed ? '#4ade80' : '#fbbf24'};">${t.installed ? 'Installed' : 'Available Online'}</span>
        <div style="display:flex;gap:6px;">
          <button class="btn" data-tpl-dl="${escapeHtml(t.id)}" data-tpl-url="${escapeHtml(t.downloadUrl || '')}">${t.installed ? 'Re-Download' : 'Download'}</button>
          <button class="btn primary" data-tpl-use="${escapeHtml(t.id)}">Use</button>
        </div>
      </div>
    </div>
  `).join('');
  grid.querySelectorAll('[data-tpl-dl]').forEach(btn => {
    btn.addEventListener('click', () => downloadVeroTemplate(btn.dataset.tplDl, btn.dataset.tplUrl, btn));
  });
  grid.querySelectorAll('[data-tpl-use]').forEach(btn => {
    btn.addEventListener('click', () => useVeroTemplate(btn.dataset.tplUse));
  });
}

async function downloadVeroTemplate(id, url, btn) {
  if (btn) { btn.disabled = true; btn.textContent = 'Downloading...'; }
  const res = await veroRpc('download_template', { id, url });
  if (btn) { btn.disabled = false; btn.textContent = res && res.ok ? 'Installed' : 'Retry'; }
  if (res && res.ok) await loadTemplatesCatalog();
}

function useVeroTemplate(id) {
  const sel = document.getElementById('tpl-select');
  if (sel) sel.value = id;
  const newBtn = document.getElementById('btn-new-project');
  if (newBtn) newBtn.click();
}

document.addEventListener('DOMContentLoaded', () => {
  const refBtn = document.getElementById('btn-refresh-templates');
  if (refBtn) refBtn.addEventListener('click', loadTemplatesCatalog);
  document.querySelectorAll('.nav-item[data-tab="templates"]').forEach(el => {
    el.addEventListener('click', loadTemplatesCatalog);
  });
});
