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
  document.getElementById("btn-pause").onclick = () => rpc("pause");
  document.getElementById("btn-step").onclick = () => rpc("step");
  document.getElementById("btn-stop").onclick = async () => { await rpc("stop"); await refreshState(); };

  document.getElementById("sel-aov").onchange = (ev) => rpc("set_aov", { mode: +ev.target.value });
  document.getElementById("sel-dlss").onchange = (ev) => rpc("set_dlss", { mode: +ev.target.value });

  // Add entity dropdown
  const addMenu = document.getElementById("add-menu");
  document.getElementById("btn-add-menu").onclick = (ev) => {
    ev.stopPropagation();
    addMenu.hidden = !addMenu.hidden;
  };
  window.addEventListener("click", () => { addMenu.hidden = true; });
  addMenu.querySelectorAll("[data-spawn]").forEach(btn => {
    btn.onclick = async () => {
      addMenu.hidden = true;
      const res = await rpc("create_entity", { kind: btn.dataset.spawn });
      if (res.ok && res.id) studio.selectedId = res.id;
      await refreshState();
      showToast(`Created ${btn.textContent}`);
    };
  });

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
