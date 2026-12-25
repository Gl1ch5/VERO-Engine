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

