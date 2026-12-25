function initStudio() {
  // Viewport ResizeObserver -> keeps native Vulkan HWND aligned pixel-perfectly
  const slot = document.getElementById("viewport-slot");
  if (slot && typeof ResizeObserver !== "undefined") {
    const ro = new ResizeObserver(() => syncViewportRect());
    ro.observe(slot);
  }
  window.addEventListener("resize", syncViewportRect);
  setTimeout(syncViewportRect, 60);
  setTimeout(syncViewportRect, 250);

  // Drag resizer for bottom dock
  const resizer = document.getElementById("dock-resizer");
  const centerCol = document.getElementById("center-col");
  if (resizer && centerCol) {
    let dragging = false;
    resizer.onmousedown = () => { dragging = true; };
    window.addEventListener("mousemove", (ev) => {
      if (!dragging) return;
      const h = Math.max(120, Math.min(window.innerHeight - 240, window.innerHeight - ev.clientY));
      centerCol.style.gridTemplateRows = `32px minmax(160px, 1fr) 5px ${h}px`;
      syncViewportRect();
    });
    window.addEventListener("mouseup", () => { dragging = false; });
  }

  // Toolbar actions
  document.getElementById("btn-save").onclick = async () => {
    const r = await rpc("save_scene");
    showToast(r.ok ? "Scene saved" : (r.error || "Save failed"));
  };
  document.getElementById("btn-undo").onclick = async () => { await rpc("undo"); await refreshState(); };
  document.getElementById("btn-redo").onclick = async () => { await rpc("redo"); await refreshState(); };
  document.getElementById("btn-play").onclick = () => rpc("play");
  const btnPlayHere = document.getElementById("btn-play-here");
  if (btnPlayHere) btnPlayHere.onclick = () => rpc("play_here");
  document.getElementById("btn-pause").onclick = () => rpc("pause");
  document.getElementById("btn-step").onclick = () => rpc("step");
  document.getElementById("btn-stop").onclick = async () => { await rpc("stop"); await refreshState(); };

  document.getElementById("sel-aov").onchange = (ev) => rpc("set_aov", { mode: +ev.target.value });
  document.getElementById("sel-dlss").onchange = (ev) => rpc("set_dlss", { mode: +ev.target.value });

  // Add entity popover (anchored inside left panel, zero viewport overlap)
  const addMenu = document.getElementById("add-menu");
  document.getElementById("btn-add-menu").onclick = (ev) => {
    ev.stopPropagation();
    addMenu.hidden = !addMenu.hidden;
  };
  const closeAdd = document.getElementById("btn-close-add");
  if (closeAdd) closeAdd.onclick = () => { addMenu.hidden = true; };
  window.addEventListener("click", (ev) => {
    if (!addMenu.contains(ev.target) && ev.target.id !== "btn-add-menu") addMenu.hidden = true;
    const ctxM = document.getElementById("asset-ctx-menu");
    if (ctxM && !ctxM.contains(ev.target)) ctxM.hidden = true;
  });
  addMenu.querySelectorAll("[data-spawn]").forEach(btn => {
    btn.onclick = async () => {
      addMenu.hidden = true;
      const res = await rpc("create_entity", { kind: btn.dataset.spawn });
      if (res.ok && res.id) studio.selectedId = res.id;
      await refreshState();
      showToast(`Created ${btn.textContent}`);
    };
  });

  // Project & Render Settings + Portable Addons modal (temporarily hides Vulkan HWND while open)
  const settingsModal = document.getElementById("settings-modal");
  const paneRender = document.getElementById("settings-pane-render");
  const paneAddons = document.getElementById("settings-pane-addons");
  const renderAddonsList = async () => {
    const listEl = document.getElementById("addons-list");
    if (!listEl) return;
    const res = await rpc("list_addons");
    const items = (res && res.addons) ? res.addons : [];
    if (!items.length) {
      listEl.innerHTML = `<div class="addon-desc">No modules registered yet.</div>`;
      return;
    }
    listEl.innerHTML = items.map(a => `
      <div class="addon-row">
        <div class="addon-info">
          <div class="addon-head">
            <span class="addon-name">${esc(a.name)}</span>
            <span class="addon-badge">${esc(a.category || "Module")}</span>
            <span class="addon-badge ${a.embedded ? "embedded" : ""}">${a.embedded ? "Embedded in Project" : "Built-in"}</span>
          </div>
          <div class="addon-desc">${esc(a.description || a.id)} (${esc(a.id)} v${esc(a.version || "1.0.0")})</div>
        </div>
        <div class="addon-actions">
          ${a.embedded ? "" : `<button class="tb-btn" data-embed-id="${esc(a.id)}" data-embed-name="${esc(a.name)}" data-embed-cat="${esc(a.category || "Module")}" data-embed-desc="${esc(a.description || "")}">Embed</button>`}
          <input type="checkbox" data-addon-toggle="${esc(a.id)}" ${a.enabled ? "checked" : ""} title="Enable / Disable Addon" />
        </div>
      </div>
    `).join("");
    listEl.querySelectorAll("[data-addon-toggle]").forEach(cb => {
      cb.onchange = async () => {
        const r = await rpc("toggle_addon", { id: cb.dataset.addonToggle, enabled: cb.checked });
        showToast(r.ok ? `Addon ${cb.dataset.addonToggle} ${cb.checked ? "enabled" : "disabled"}` : (r.error || "Failed"));
      };
    });
    listEl.querySelectorAll("[data-embed-id]").forEach(btn => {
      btn.onclick = async () => {
        const r = await rpc("embed_addon", {
          id: btn.dataset.embedId,
          name: btn.dataset.embedName,
          category: btn.dataset.embedCat,
          description: btn.dataset.embedDesc,
        });
        showToast(r.ok ? `Embedded ${btn.dataset.embedName} into project/addons/` : (r.error || "Embed failed"));
        await renderAddonsList();
      };
    });
  };
  document.querySelectorAll(".settings-tab").forEach(tab => {
    tab.onclick = () => {
      const which = tab.dataset.stab;
      document.querySelectorAll(".settings-tab").forEach(t => t.classList.toggle("active", t === tab));
      if (paneRender) paneRender.hidden = (which !== "render");
      if (paneAddons) paneAddons.hidden = (which !== "addons");
      if (which === "addons") renderAddonsList();
    };
  });
  const btnCreateAddon = document.getElementById("btn-create-addon");
  if (btnCreateAddon) {
    btnCreateAddon.onclick = async () => {
      const id = (document.getElementById("na-id")?.value || "").trim().toLowerCase().replace(/[^a-z0-9_-]/g, "_");
      const name = (document.getElementById("na-name")?.value || "").trim();
      const category = (document.getElementById("na-cat")?.value || "Custom").trim();
      const description = (document.getElementById("na-desc")?.value || "").trim();
      if (!id) { showToast("Enter an addon ID (e.g. vehicle_physics_pro)"); return; }
      const r = await rpc("embed_addon", { id, name: name || id, category, description });
      if (r && r.ok) {
        document.getElementById("na-id").value = "";
        document.getElementById("na-name").value = "";
        document.getElementById("na-cat").value = "";
        document.getElementById("na-desc").value = "";
        showToast(`Created portable addon: addons/${id}/`);
        await renderAddonsList();
      } else {
        showToast(r?.error || "Failed to create addon");
      }
    };
  }
  const openSettings = async () => {
    addMenu.hidden = true;
    await rpc("set_viewport_visible", { visible: false });
    const res = await rpc("get_project_settings");
    if (res && res.ok && res.settings) {
      const s = res.settings;
      document.getElementById("ps-bounces").value = s.bounces ?? 2;
      document.getElementById("ps-spp").value = s.spp ?? 1;
      document.getElementById("ps-dlss").value = String(s.dlssMode ?? 2);
      document.getElementById("ps-tm").value = String(s.tonemapper ?? 0);
      document.getElementById("ps-exp").value = (s.exposure ?? 0.92).toFixed(2);
      document.getElementById("ps-hexp").value = (s.hdriExposure ?? 0.95).toFixed(2);
      document.getElementById("ps-sun").value = (s.sunIntensity ?? 2.8).toFixed(1);
      document.getElementById("ps-autoexp").checked = !!s.autoExposure;
      document.getElementById("ps-fov").value = Math.round(s.fovDeg ?? 74);
      document.getElementById("ps-fly").value = (s.flySpeed ?? 7.0).toFixed(1);
      document.getElementById("ps-snap").checked = !!s.snapEnabled;
      document.getElementById("ps-snappos").value = (s.snapPos ?? 0.5).toFixed(2);
      document.getElementById("ps-snapang").value = Math.round(s.snapAngle ?? 15);
      document.getElementById("ps-local").checked = !!s.gizmoLocal;
    }
    settingsModal.hidden = false;
  };
  const closeSettings = async () => {
    settingsModal.hidden = true;
    await rpc("set_viewport_visible", { visible: true });
    requestAnimationFrame(syncViewportRect);
  };
  document.getElementById("btn-project-settings").onclick = openSettings;
  document.getElementById("btn-close-settings").onclick = closeSettings;
  document.getElementById("btn-cancel-settings").onclick = closeSettings;
  document.getElementById("btn-apply-settings").onclick = async () => {
    const payload = {
      bounces: +document.getElementById("ps-bounces").value,
      spp: +document.getElementById("ps-spp").value,
      dlssMode: +document.getElementById("ps-dlss").value,
      tonemapper: +document.getElementById("ps-tm").value,
      exposure: +document.getElementById("ps-exp").value,
      hdriExposure: +document.getElementById("ps-hexp").value,
      sunIntensity: +document.getElementById("ps-sun").value,
      autoExposure: document.getElementById("ps-autoexp").checked,
      fovDeg: +document.getElementById("ps-fov").value,
      flySpeed: +document.getElementById("ps-fly").value,
      snapEnabled: document.getElementById("ps-snap").checked,
      snapPos: +document.getElementById("ps-snappos").value,
      snapAngle: +document.getElementById("ps-snapang").value,
      gizmoLocal: document.getElementById("ps-local").checked,
    };
    await rpc("update_project_settings", payload);
    studio.snapEnabled = payload.snapEnabled;
    studio.snapPos = payload.snapPos;
    studio.gizmoLocal = payload.gizmoLocal;
    document.getElementById("btn-snap").classList.toggle("active", studio.snapEnabled);
    document.getElementById("btn-gizmo-space").textContent = studio.gizmoLocal ? "L" : "W";
    await closeSettings();
    await refreshState();
    showToast("Project Settings applied");
  };

  // Grid Snap & Local/World Space
  studio.snapEnabled = false;
  studio.snapPos = 0.5;
  studio.gizmoLocal = false;
  const pushSnap = () => rpc("set_snap", { enabled: studio.snapEnabled, pos: studio.snapPos, angle: 15, local: studio.gizmoLocal });
  document.getElementById("btn-snap").onclick = () => {
    studio.snapEnabled = !studio.snapEnabled;
    document.getElementById("btn-snap").classList.toggle("active", studio.snapEnabled);
    pushSnap();
    showToast(`Grid Snap ${studio.snapEnabled ? `ON (${studio.snapPos}m)` : "OFF"}`);
  };
  document.getElementById("sel-snap-pos").onchange = (ev) => {
    studio.snapPos = +ev.target.value;
    if (!studio.snapEnabled) {
      studio.snapEnabled = true;
      document.getElementById("btn-snap").classList.add("active");
    }
    pushSnap();
    showToast(`Snap step: ${studio.snapPos}m`);
  };
  document.getElementById("btn-gizmo-space").onclick = () => {
    studio.gizmoLocal = !studio.gizmoLocal;
    document.getElementById("btn-gizmo-space").textContent = studio.gizmoLocal ? "L" : "W";
    document.getElementById("btn-gizmo-space").classList.toggle("active", studio.gizmoLocal);
    pushSnap();
    showToast(`Gizmo Space: ${studio.gizmoLocal ? "Local" : "World"}`);
  };

  // Bottom dock collapse/expand toggle
  let dockCollapsed = false;
  const dockEl = document.getElementById("bottom-dock");
  const toggleDockBtn = document.getElementById("btn-toggle-dock");
  toggleDockBtn.onclick = () => {
    dockCollapsed = !dockCollapsed;
    dockEl.classList.toggle("dock-collapsed", dockCollapsed);
    centerCol.style.gridTemplateRows = dockCollapsed ? "30px 1fr 0px 34px" : "30px 1fr 5px 220px";
    toggleDockBtn.innerHTML = dockCollapsed
      ? `<svg viewBox="0 0 24 24"><polyline points="18 15 12 9 6 15"/></svg>`
      : `<svg viewBox="0 0 24 24"><polyline points="6 9 12 15 18 9"/></svg>`;
    requestAnimationFrame(syncViewportRect);
    setTimeout(syncViewportRect, 60);
  };

  // Quick New Scene button + Assets Right-Click Context Menu
  const createNamedScene = async () => {
    const nm = `scene_${Math.floor(Date.now() / 1000) % 10000}`;
    const res = await rpc("create_scene", { name: nm, open: true });
    if (res && res.ok) {
      await refreshAssets();
      await refreshState();
      showToast(`Created & opened ${nm}.vscene`);
    }
  };
  document.getElementById("btn-new-scene").onclick = createNamedScene;

  let ctxTargetAsset = null;
  const ctxMenu = document.getElementById("asset-ctx-menu");
  window.__openAssetContextMenu = (x, y, asset) => {
    ctxTargetAsset = asset || null;
    const delBtn = document.getElementById("ctx-del-asset");
    if (delBtn) delBtn.style.display = (asset && asset.uri && !asset.uri.startsWith("engine://")) ? "block" : "none";
    ctxMenu.hidden = false;
    const mw = 175, mh = 155;
    ctxMenu.style.left = `${Math.min(x, window.innerWidth - mw - 8)}px`;
    ctxMenu.style.top  = `${Math.min(y, window.innerHeight - mh - 8)}px`;
  };
  document.getElementById("dock-content").oncontextmenu = (ev) => {
    ev.preventDefault();
    window.__openAssetContextMenu(ev.clientX, ev.clientY, null);
  };
  ctxMenu.querySelectorAll("[data-ctx]").forEach(btn => {
    btn.onclick = async () => {
      ctxMenu.hidden = true;
      const act = btn.dataset.ctx;
      if (act === "new_scene") {
        await createNamedScene();
      } else if (act === "new_mat") {
        const nm = `mat_${Math.floor(Date.now() / 1000) % 10000}`;
        await rpc("create_material", { name: nm });
        await refreshAssets();
        showToast(`Created ${nm}.vmat`);
      } else if (act === "new_script") {
        const nm = `script_${Math.floor(Date.now() / 1000) % 10000}`;
        await rpc("create_script", { name: nm });
        await refreshAssets();
        showToast(`Created ${nm}.js`);
      } else if (act === "refresh") {
        await refreshAssets();
        showToast("Assets refreshed");
      } else if (act === "delete" && ctxTargetAsset) {
        const r = await rpc("delete_asset", { uri: ctxTargetAsset.uri });
        if (r && r.ok) { await refreshAssets(); showToast(`Deleted ${ctxTargetAsset.name}`); }
      }
    };
  });
  setInterval(() => { if (studio.activeDock === "console") refreshLogs(); }, 1500);

  // Hierarchy footer
  document.getElementById("btn-dup-ent").onclick = async () => {
    if (!studio.selectedId) return;
    const res = await rpc("duplicate_entity", { id: studio.selectedId });
    if (res.ok && res.id) studio.selectedId = res.id;
    await refreshState();
  };
  document.getElementById("btn-del-ent").onclick = async () => {
    if (!studio.selectedId) return;
    await rpc("delete_entity", { id: studio.selectedId });
    studio.selectedId = 0;
    await refreshState();
  };
  document.getElementById("hierarchy-search").oninput = (ev) => {
    studio.hierarchyFilter = ev.target.value;
    renderHierarchy();
  };

  // Viewport bar
  const speedSl = document.getElementById("vp-speed");
  speedSl.oninput = () => {
    const v = +speedSl.value;
    document.getElementById("vp-speed-val").textContent = v.toFixed(1);
    rpc("set_fly_speed", { speed: v });
  };
  document.getElementById("btn-reset-cam").onclick = () => rpc("reset_camera");
  document.querySelectorAll("[data-gizmo]").forEach(btn => {
    btn.onclick = () => {
      const op = +btn.dataset.gizmo;
      document.querySelectorAll("[data-gizmo]").forEach(b => b.classList.toggle("active", +b.dataset.gizmo === op));
      rpc("set_gizmo_op", { op });
    };
  });

  // Right panel tabs
  document.querySelectorAll("[data-right]").forEach(btn => {
    btn.onclick = () => {
      studio.activeRight = btn.dataset.right;
      document.querySelectorAll("[data-right]").forEach(b => b.classList.toggle("active", b === btn));
      document.getElementById("right-inspector").style.display = studio.activeRight === "inspector" ? "block" : "none";
      document.getElementById("right-environment").style.display = studio.activeRight === "environment" ? "block" : "none";
      if (studio.activeRight === "environment") renderEnvironment();
    };
  });

  // Bottom dock tabs
  document.querySelectorAll("[data-dock]").forEach(btn => {
    btn.onclick = () => {
      studio.activeDock = btn.dataset.dock;
      document.querySelectorAll("[data-dock]").forEach(b => b.classList.toggle("active", b === btn));
      document.getElementById("dock-content").style.display = studio.activeDock === "content" ? "grid" : "none";
      document.getElementById("dock-console").style.display = studio.activeDock === "console" ? "flex" : "none";
      document.getElementById("dock-profiler").style.display = studio.activeDock === "profiler" ? "block" : "none";
      if (studio.activeDock === "console") refreshLogs();
    };
  });

  // Content browser categories & search
  document.querySelectorAll("[data-cat]").forEach(btn => {
    btn.onclick = () => {
      studio.cbCategory = btn.dataset.cat;
      document.querySelectorAll("[data-cat]").forEach(b => b.classList.toggle("active", b === btn));
      renderContentBrowser();
    };
  });
  document.getElementById("cb-search").oninput = (ev) => {
    studio.cbFilter = ev.target.value;
    renderContentBrowser();
  };
  document.getElementById("btn-refresh-assets").onclick = refreshAssets;

  // Initial load & periodic telemetry
  refreshState();
  refreshAssets();
  setInterval(pollTelemetry, 450);
  setInterval(refreshLogs, 1200);
}

window.addEventListener("DOMContentLoaded", initStudio);
