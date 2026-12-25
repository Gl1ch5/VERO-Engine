const VERO_SYSTEMS = [
  { id: "water_pool",      name: "Water Pool",       sub: "Refractive Pool + Basin",   accent: "#38bdf8", icon: "water" },
  { id: "ocean_plane",     name: "Ocean Surface",    sub: "40x40m Deep Water",         accent: "#0ea5e9", icon: "water" },
  { id: "day_night_cycle", name: "Day / Night",      sub: "Dynamic Sun Controller",    accent: "#fbbf24", icon: "sun" },
  { id: "weather_rain",    name: "Rain & Weather",   sub: "Atmospheric Storm Zone",    accent: "#94a3b8", icon: "cloud" },
  { id: "trigger_zone",    name: "Trigger Volume",   sub: "Interactive Event Sensor",  accent: "#22d3ee", icon: "box" },
  { id: "door_system",     name: "Hinged Door",      sub: "Frame + Door + Handle",     accent: "#f59e0b", icon: "door" },
  { id: "moving_platform", name: "Elevator Lift",    sub: "Moving Steel Platform",     accent: "#38bdf8", icon: "lift" },
  { id: "jump_pad",        name: "Jump Pad",         sub: "Kinetic Launch Booster",    accent: "#34d399", icon: "up" },
  { id: "teleporter_pair", name: "Teleporter Pair",  sub: "Linked Portal A <-> B",     accent: "#c084fc", icon: "portal" },
  { id: "checkpoint_pad",  name: "Checkpoint Pad",   sub: "Respawn Beacon Volume",     accent: "#f472b6", icon: "flag" },
  { id: "audio_zone",      name: "3D Audio Zone",    sub: "Spatial Steam Audio",       accent: "#60a5fa", icon: "audio" },
  { id: "cloth_banner",    name: "Cloth Banner",     sub: "XPBD Wind Banner Rig",      accent: "#fb923c", icon: "flag" },
];

function systemIconSvg(kind, col) {
  if (kind === "water") return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><path d="M2 12c2.5-2 4.5-2 7 0s4.5 2 7 0 4.5-2 6 0"/><path d="M2 17c2.5-2 4.5-2 7 0s4.5 2 7 0 4.5-2 6 0"/><path d="M12 3l3 4a3 3 0 1 1-6 0l3-4z"/></svg>`;
  if (kind === "sun")   return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><circle cx="12" cy="12" r="4"/><path d="M12 2v3M12 19v3M4.9 4.9l2.1 2.1M17 17l2.1 2.1M2 12h3M19 12h3M4.9 19.1L7 17M17 7l2.1-2.1"/></svg>`;
  if (kind === "cloud") return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><path d="M6 15h11a4 4 0 0 0 .5-7.97A5.5 5.5 0 0 0 6.8 6.3 3.5 3.5 0 0 0 6 15z"/><path d="M8 18l-1 3M12 18l-1 3M16 18l-1 3"/></svg>`;
  if (kind === "door")  return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><rect x="5" y="3" width="14" height="18" rx="1.5"/><circle cx="15.5" cy="12" r="1.2" fill="${col}"/></svg>`;
  if (kind === "lift")  return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><rect x="3" y="15" width="18" height="4" rx="1"/><path d="M12 4v8M8.5 7.5L12 4l3.5 3.5"/></svg>`;
  if (kind === "up")    return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><path d="M12 19V5M6 11l6-6 6 6"/><ellipse cx="12" cy="20" rx="7" ry="2"/></svg>`;
  if (kind === "portal")return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><ellipse cx="8" cy="12" rx="4" ry="8"/><ellipse cx="16" cy="12" rx="4" ry="8"/></svg>`;
  if (kind === "audio") return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><path d="M11 5L6 9H3v6h3l5 4V5z"/><path d="M15.5 8.5a5 5 0 0 1 0 7M18.5 6a8.5 8.5 0 0 1 0 12"/></svg>`;
  if (kind === "flag")  return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><path d="M5 3v18M5 4h12l-2.5 4.5L17 13H5"/></svg>`;
  return `<svg viewBox="0 0 24 24" width="26" height="26" fill="none" stroke="${col}" stroke-width="1.7"><rect x="4" y="4" width="16" height="16" rx="2" stroke-dasharray="3 2"/><circle cx="12" cy="12" r="2.5"/></svg>`;
}

function renderContentBrowser() {
  const grid = document.getElementById("cb-grid");
  const folderBar = document.getElementById("cb-folder-bar");
  if (!grid) return;
  const q = (studio.cbFilter || "").toLowerCase();

  // Material Folder Bar (only when viewing Materials)
  if (folderBar) {
    if (studio.cbCategory === "vmat") {
      const mats = studio.assets.filter(a => a.type === "vmat");
      const counts = { All: mats.length };
      mats.forEach(m => {
        const fl = m.folder || "Grid";
        counts[fl] = (counts[fl] || 0) + 1;
      });
      const order = ["All", "Grid", "Metals", "Glass & Liquids", "Architecture", "Emissive & FX"];
      const folders = order.filter(f => counts[f] > 0);
      Object.keys(counts).forEach(k => { if (!folders.includes(k)) folders.push(k); });
      if (!counts[studio.cbMatFolder]) studio.cbMatFolder = "All";

      folderBar.innerHTML = "";
      folderBar.classList.remove("hidden");
      folders.forEach(fl => {
        const btn = document.createElement("button");
        btn.className = "cb-folder-pill" + (studio.cbMatFolder === fl ? " active" : "");
        btn.textContent = `${fl} (${counts[fl]})`;
        btn.onclick = () => {
          studio.cbMatFolder = fl;
          renderContentBrowser();
        };
        folderBar.appendChild(btn);
      });
    } else {
      folderBar.classList.add("hidden");
    }
  }

  grid.innerHTML = "";

  // Systems Category (12 drop-in Gameplay & World Systems)
  if (studio.cbCategory === "systems") {
    const sysList = VERO_SYSTEMS.filter(s => !q || s.name.toLowerCase().includes(q) || s.sub.toLowerCase().includes(q));
    if (sysList.length === 0) {
      grid.innerHTML = `<span class="scene-badge" style="grid-column:1/-1;">No matching systems found.</span>`;
      return;
    }
    sysList.forEach(sys => {
      const card = document.createElement("div");
      card.className = "asset-card";
      card.draggable = false;
      card.title = `Drag into 3D Viewport (3D preview) or click to spawn ${sys.name}`;
      card.innerHTML = `
        <div class="system-thumb">${systemIconSvg(sys.icon, sys.accent)}</div>
        <div class="asset-name">${esc(sys.name)}</div>
        <div class="asset-sub">${esc(sys.sub)}</div>
      `;
      card.onmousedown = (ev) => {
        if (ev.button !== 0) return;
        ev.preventDefault();
        const startX = ev.clientX, startY = ev.clientY;
        let dragging = false;
        const ghost = document.getElementById("drag-ghost");
        const onMove = (mv) => {
          if (!dragging && Math.hypot(mv.clientX - startX, mv.clientY - startY) > 4) {
            dragging = true;
            card._wasDragged = true;
            rpc("begin_prefab_drag", { uri: "system://" + sys.id });
            if (ghost) {
              ghost.innerHTML = `<span class="drag-ghost-dot" style="background:${sys.accent};"></span><span>Place ${esc(sys.name)}</span>`;
              ghost.classList.remove("hidden");
            }
          }
          if (dragging && ghost) {
            ghost.style.left = `${mv.clientX + 14}px`;
            ghost.style.top  = `${mv.clientY + 14}px`;
          }
        };
        const onUp = () => {
          window.removeEventListener("mousemove", onMove);
          window.removeEventListener("mouseup", onUp);
          if (ghost) ghost.classList.add("hidden");
          setTimeout(() => { card._wasDragged = false; }, 120);
        };
        window.addEventListener("mousemove", onMove);
        window.addEventListener("mouseup", onUp);
      };
      card.onclick = async () => {
        if (card._wasDragged) return;
        const res = await rpc("spawn_system", { id: sys.id });
        if (res.ok) {
          if (res.id) studio.selectedId = res.id;
          await refreshState();
          showToast(`Spawned System: ${sys.name}`);
        } else {
          showToast(res.error || "Spawn system failed");
        }
      };
      grid.appendChild(card);
    });
    return;
  }

  const items = studio.assets.filter(a => {
    if (studio.cbCategory !== "all" && a.type !== studio.cbCategory) return false;
    if (studio.cbCategory === "vmat" && studio.cbMatFolder !== "All" && (a.folder || "Grid") !== studio.cbMatFolder) return false;
    if (q && !(a.name || "").toLowerCase().includes(q) && !(a.folder || "").toLowerCase().includes(q)) return false;
    return true;
  });

  if (items.length === 0) {
    grid.innerHTML = `<span class="scene-badge" style="grid-column:1/-1;">No matching assets found.</span>`;
    return;
  }

  items.forEach(a => {
    const card = document.createElement("div");
    card.className = "asset-card";
    card.draggable = false;

    if (a.type === "vmat") {
      const col = rgbToHex(a.albedo || [0.7, 0.7, 0.7]);
      const spec = Math.max(0.14, Math.min(0.92, 1.0 - (a.roughness ?? 0.4) * 0.75 + (a.metallic ?? 0) * 0.25));
      const isGlass = (a.transmission || 0) > 0.15;
      const bgStyle = a.previewUrl
        ? `background-image:url('${esc(a.previewUrl)}');background-color:${col};--spec:${spec.toFixed(2)};`
        : (isGlass
            ? `background:radial-gradient(circle at 35% 30%, rgba(255,255,255,0.75), ${col} 55%, rgba(10,20,30,0.65));--spec:${spec.toFixed(2)};`
            : `background-color:${col};--spec:${spec.toFixed(2)};`);
      const glow = (a.emissiveStrength || 0) > 0.1
        ? `box-shadow:0 0 14px ${rgbToHex(a.emissive || [1,1,1])}, inset 0 0 10px ${rgbToHex(a.emissive || [1,1,1])};`
        : "";
      card.innerHTML = `
        <div class="mat-sphere${isGlass ? " glass-sphere" : ""}" style="${bgStyle}${glow}"></div>
        <div class="asset-name">${esc(a.name)}</div>
        <div class="asset-sub">${esc(a.folder || a.role || "Material")}</div>
      `;
      card.title = "Drag onto any 3D object to paint (live preview) or click to apply to selected";
      card.onmousedown = (ev) => {
        if (ev.button !== 0) return;
        ev.preventDefault();
        const sx = ev.clientX, sy = ev.clientY;
        let started = false;
        const ghost = document.getElementById("drag-ghost");
        const onMove = (me) => {
          if (!started && Math.hypot(me.clientX - sx, me.clientY - sy) > 4) {
            started = true;
            card._wasDragged = true;
            rpc("begin_material_drag", { uri: a.uri });
            if (ghost) {
              ghost.innerHTML = `<span class="drag-ghost-dot" style="background:${col}"></span><span>Paint ${esc(a.name)}</span>`;
              ghost.classList.remove("hidden");
            }
          }
          if (started && ghost) {
            ghost.style.left = (me.clientX + 14) + "px";
            ghost.style.top = (me.clientY + 14) + "px";
          }
        };
        const onUp = () => {
          window.removeEventListener("mousemove", onMove);
          window.removeEventListener("mouseup", onUp);
          if (ghost) ghost.classList.add("hidden");
          setTimeout(() => { card._wasDragged = false; }, 120);
        };
        window.addEventListener("mousemove", onMove);
        window.addEventListener("mouseup", onUp);
      };
      card.onclick = async () => {
        if (card._wasDragged) return;
        if (!studio.selectedId) {
          showToast("Select an entity or drag material onto any 3D object");
          return;
        }
        const res = await rpc("apply_material", { id: studio.selectedId, path: a.uri });
        if (res.ok) {
          await refreshState();
          showToast(`Applied ${a.name}`);
        } else {
          showToast(res.error || "Failed to apply material");
        }
      };
    } else if (a.type === "vprefab") {
      const nm = (a.name || "").toLowerCase();
      let pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke="currentColor" stroke-width="1.6"><path d="M24 8L9 16.5V33.5L24 42L39 33.5V16.5L24 8Z" fill="rgba(255,159,67,0.18)" stroke="#ff9f43"/><path d="M24 24L39 16.5M24 24L9 16.5M24 24V42" stroke="#ff9f43"/></svg>`;
      if (nm.includes("door")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.6"><rect x="11" y="6" width="26" height="36" rx="2" fill="rgba(120,130,145,0.18)" stroke="#9aa4b2"/><rect x="16" y="10" width="16" height="31" rx="1" fill="rgba(240,140,50,0.32)" stroke="#f08c32"/><circle cx="29" cy="26" r="1.8" fill="#f08c32"/></svg>`;
      } else if (nm.includes("window") || nm.includes("pavilion")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.6"><rect x="7" y="10" width="34" height="28" rx="2" fill="rgba(120,130,145,0.2)" stroke="#9aa4b2"/><rect x="11" y="14" width="26" height="20" fill="rgba(90,180,255,0.26)" stroke="#5ab4ff"/><line x1="15" y1="30" x2="27" y2="18" stroke="rgba(255,255,255,0.45)"/></svg>`;
      } else if (nm.includes("lamp")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.6"><rect x="7" y="18" width="34" height="10" rx="2" fill="rgba(255,245,210,0.85)" stroke="#fff4d2"/><path d="M12 28L6 40H42L36 28" fill="rgba(255,245,210,0.14)" stroke="none"/></svg>`;
      } else if (nm.includes("pillar") || nm.includes("barrel") || nm.includes("pedestal")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.6"><rect x="16" y="8" width="16" height="32" rx="3" fill="rgba(130,140,155,0.28)" stroke="#a3b1c2"/><ellipse cx="24" cy="10" rx="8" ry="2.5" fill="rgba(255,255,255,0.15)" stroke="#a3b1c2"/></svg>`;
      } else if (nm.includes("table") || nm.includes("bench") || nm.includes("chair")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.7"><rect x="8" y="16" width="32" height="6" rx="1.5" fill="rgba(210,160,105,0.32)" stroke="#d2a069"/><path d="M12 22v16M36 22v16" stroke="#9aa4b2"/></svg>`;
      } else if (nm.includes("stair") || nm.includes("ramp")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.7"><path d="M8 38h32V14h-8v8h-8v8H8v8z" fill="rgba(148,163,184,0.24)" stroke="#94a3b8"/></svg>`;
      } else if (nm.includes("arch") || nm.includes("wall") || nm.includes("barrier") || nm.includes("rack")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.6"><rect x="6" y="10" width="36" height="28" rx="2" fill="rgba(180,190,205,0.2)" stroke="#b4becd"/><rect x="18" y="18" width="12" height="20" fill="#121418" stroke="#b4becd"/></svg>`;
      }
      card.innerHTML = `
        <div class="prefab-thumb">${pSvg}
          <span class="asset-sub">${a.childCount || 1} part${(a.childCount || 1) > 1 ? "s" : ""}</span>
        </div>
        <div class="asset-name">${esc(a.name)}</div>
        <div class="asset-sub">Drag to Scene / Click</div>
      `;
      card.onmousedown = (ev) => {
        if (ev.button !== 0) return;
        ev.preventDefault();
        const startX = ev.clientX, startY = ev.clientY;
        let dragging = false;
        const ghost = document.getElementById("drag-ghost");
        const onMove = (mv) => {
          if (!dragging && Math.hypot(mv.clientX - startX, mv.clientY - startY) > 4) {
            dragging = true;
            card._wasDragged = true;
            rpc("begin_prefab_drag", { uri: a.uri });
            if (ghost) {
              ghost.innerHTML = `<span class="drag-ghost-dot" style="background:#38bdf8;"></span><span>Place ${esc(a.name)}</span>`;
              ghost.classList.remove("hidden");
            }
          }
          if (dragging && ghost) {
            ghost.style.left = `${mv.clientX + 14}px`;
            ghost.style.top  = `${mv.clientY + 14}px`;
          }
        };
        const onUp = () => {
          window.removeEventListener("mousemove", onMove);
          window.removeEventListener("mouseup", onUp);
          if (ghost) ghost.classList.add("hidden");
          setTimeout(() => { card._wasDragged = false; }, 120);
        };
        window.addEventListener("mousemove", onMove);
        window.addEventListener("mouseup", onUp);
      };
      card.onclick = async () => {
        if (card._wasDragged) return;
        const res = await rpc("spawn_prefab", { path: a.uri });
        if (res.ok) {
          if (res.id) studio.selectedId = res.id;
          await refreshState();
          showToast(`Spawned ${a.name}`);
        } else {
          showToast(res.error || "Spawn failed");
        }
      };
    } else if (a.type === "vscene") {
      card.innerHTML = `
        <div class="prefab-thumb">
          <svg viewBox="0 0 24 24" width="22" height="22" fill="none" stroke="currentColor" stroke-width="1.6">
            <rect x="3" y="4" width="18" height="16" rx="2"/>
            <circle cx="9" cy="10" r="2"/>
            <path d="M21 16L15 11L5 20"/>
          </svg>
        </div>
        <div class="asset-name">${esc(a.name)}</div>
        <div class="asset-sub">Open Scene</div>
      `;
      card.onclick = async () => {
        await rpc("open_scene", { path: a.uri });
        await refreshState();
        showToast(`Opened ${a.name}`);
      };
    } else {
      card.innerHTML = `
        <div class="prefab-thumb">
          <span style="font-family:var(--font-mono);font-size:13px;font-weight:600;">JS</span>
        </div>
        <div class="asset-name">${esc(a.name)}</div>
        <div class="asset-sub">Script</div>
      `;
      card.onclick = () => showToast(`Script: ${a.uri}`);
    }

    card.oncontextmenu = (ev) => {
      ev.preventDefault();
      ev.stopPropagation();
      if (window.__openAssetContextMenu) window.__openAssetContextMenu(ev.clientX, ev.clientY, a);
    };
    grid.appendChild(card);
  });
}
