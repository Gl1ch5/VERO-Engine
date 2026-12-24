let state = {
  launcherVersion: "0.5.0",
  repo: "Gl1ch5/VERO-Engine",
  versionsDir: "",
  projects: [],
  installedVersions: [],
  settings: { slVerbose: false }
};

function api() {
  return window.pywebview && window.pywebview.api ? window.pywebview.api : null;
}

function showToast(msg) {
  const el = document.getElementById("toast");
  el.textContent = msg;
  el.hidden = false;
  clearTimeout(el._timer);
  el._timer = setTimeout(() => { el.hidden = true; }, 3200);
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
    empty.innerHTML = `<h2>No projects yet</h2><p class="muted">Create a project to initialize a VERO Engine workspace with templates.</p>`;
    grid.appendChild(empty);
    return;
  }
  state.projects.forEach(p => {
    const card = document.createElement("div");
    card.className = "card project-card";
    const iconHtml = p.icon
      ? `<img src="file:///${p.icon.replace(/\\/g, "/")}" alt="" />`
      : `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M5 6L12 19L19 6H15.5L12 12.6L8.5 6H5Z" fill="currentColor" fill-opacity="0.16"/></svg>`;
    card.innerHTML = `
      <div class="project-head">
        <div class="project-icon">${iconHtml}</div>
        <div class="project-meta">
          <div class="project-title">${escapeHtml(p.name)}</div>
          <div class="project-path">${escapeHtml(p.folder || p.path)}</div>
        </div>
        <span class="mono-meta">v${escapeHtml(p.engineVersion || "0.5.0")}</span>
      </div>
      <p class="muted">${escapeHtml(p.description || "VERO Engine project")}</p>
      <div class="project-actions">
        <button class="btn-primary" data-act="launch">Launch</button>
        <button class="btn-secondary" data-act="open">Open folder</button>
        <button class="btn-secondary" data-act="remove">Remove</button>
      </div>
    `;
    card.querySelector('[data-act="launch"]').onclick = async () => {
      if (!api()) return;
      const res = await api().launch_project(p.path);
      showToast(res.ok ? `Launched ${p.name}` : (res.error || "Launch failed"));
    };
    card.querySelector('[data-act="open"]').onclick = async () => {
      if (!api()) return;
      await api().open_folder(p.folder || p.path);
    };
    card.querySelector('[data-act="remove"]').onclick = async () => {
      if (!api()) return;
      const res = await api().remove_project(p.path);
      if (res.ok) { state.projects = res.projects; renderProjects(); showToast("Removed from list"); }
    };
    grid.appendChild(card);
  });
}

function renderVersions() {
  const list = document.getElementById("versions-list");
  list.innerHTML = "";
  if (!state.installedVersions || state.installedVersions.length === 0) {
    list.innerHTML = `<p class="muted">No local engine builds installed yet.</p>`;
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
  if (!api()) return;
  const titleEl = document.getElementById("latest-release-title");
  const metaEl = document.getElementById("latest-release-meta");
  const actionsEl = document.getElementById("release-actions");
  metaEl.textContent = "Checking GitHub Releases...";
  const res = await api().check_latest_release();
  actionsEl.innerHTML = "";
  if (!res.ok) {
    metaEl.textContent = `Offline or unavailable (${res.error || "network error"})`;
    return;
  }
  titleEl.textContent = res.name || res.tag;
  metaEl.textContent = `${res.tag} · Published ${(res.publishedAt || "").slice(0, 10)}`;
  const engineAsset = (res.assets || []).find(a => a.name.startsWith("VeroEngine-") && a.name.endsWith(".zip"));
  const launcherAsset = (res.assets || []).find(a => a.name.startsWith("VeroLauncher-") && a.name.endsWith(".exe"));
  if (engineAsset) {
    const btn = document.createElement("button");
    btn.className = "btn-primary";
    btn.textContent = `Download ${res.tag}`;
    btn.onclick = async () => {
      showToast(`Downloading ${engineAsset.name}...`);
      const inst = await api().install_engine_version(engineAsset.url, res.version);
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
  if (launcherAsset && res.version !== state.launcherVersion) {
    const btn = document.createElement("button");
    btn.className = "btn-secondary";
    btn.textContent = "Update launcher";
    btn.onclick = async () => {
      const up = await api().self_update_launcher(launcherAsset.url);
      if (!up.ok) showToast(up.error || "Update failed");
    };
    actionsEl.appendChild(btn);
  }
}

async function loadChangelogs() {
  const list = document.getElementById("changelog-list");
  if (!api()) return;
  list.innerHTML = `<div class="card"><p class="muted">Loading release notes...</p></div>`;
  const res = await api().fetch_changelogs();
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
  document.getElementById("btn-close-create").onclick = () => { modal.hidden = true; };
  document.getElementById("btn-cancel-create").onclick = () => { modal.hidden = true; };

  document.getElementById("btn-pick-dir").onclick = async () => {
    if (!api()) return;
    const p = await api().pick_folder();
    if (p) document.getElementById("new-proj-dir").value = p;
  };
  document.getElementById("btn-pick-icon").onclick = async () => {
    if (!api()) return;
    const p = await api().pick_icon();
    if (p) document.getElementById("new-proj-icon").value = p;
  };
  document.getElementById("btn-confirm-create").onclick = async () => {
    if (!api()) return;
    const name = document.getElementById("new-proj-name").value;
    const desc = document.getElementById("new-proj-desc").value;
    const dir = document.getElementById("new-proj-dir").value;
    const icon = document.getElementById("new-proj-icon").value;
    const res = await api().create_project(name, desc, dir, icon);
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
    if (!api()) return;
    const res = await api().save_settings({
      slVerbose: document.getElementById("set-sl-verbose").checked
    });
    if (res.ok) showToast("Settings saved");
  };

  if (api()) {
    state = await api().get_state();
  }
  document.getElementById("launcher-ver").textContent = `v${state.launcherVersion}`;
  document.getElementById("repo-label").textContent = state.repo;
  document.getElementById("set-repo").value = state.repo;
  document.getElementById("set-versions-dir").value = state.versionsDir;
  document.getElementById("set-sl-verbose").checked = !!(state.settings && state.settings.slVerbose);

  renderProjects();
  renderVersions();
}

window.addEventListener("pywebviewready", initApp);
if (document.readyState === "complete") {
  setTimeout(() => { if (!api()) initApp(); }, 120);
}
