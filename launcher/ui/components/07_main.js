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


