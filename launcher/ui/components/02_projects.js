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

