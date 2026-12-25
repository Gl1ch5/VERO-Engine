function renderContentBrowser() {
  const grid = document.getElementById("cb-grid");
  if (!grid) return;
  const q = studio.cbFilter.toLowerCase();
  const items = studio.assets.filter(a => {
    if (studio.cbCategory !== "all" && a.type !== studio.cbCategory) return false;
    if (q && !(a.name || "").toLowerCase().includes(q)) return false;
    return true;
  });

  grid.innerHTML = "";
  if (items.length === 0) {
    grid.innerHTML = `<span class="scene-badge" style="grid-column:1/-1;">No matching assets found.</span>`;
    return;
  }

  items.forEach(a => {
    const card = document.createElement("div");
    card.className = "asset-card";

    if (a.type === "vmat") {
      const col = rgbToHex(a.albedo || [0.7, 0.7, 0.7]);
      const spec = Math.max(0.12, Math.min(0.85, 1.0 - (a.roughness ?? 0.4) * 0.75 + (a.metallic ?? 0) * 0.25));
      const bgStyle = a.previewUrl
        ? `background-image:url('${esc(a.previewUrl)}');background-color:${col};--spec:${spec.toFixed(2)};`
        : `background-color:${col};--spec:${spec.toFixed(2)};`;
      const glow = (a.emissiveStrength || 0) > 0.1
        ? `box-shadow:0 0 14px ${rgbToHex(a.emissive || [1,1,1])}, inset 0 0 10px ${rgbToHex(a.emissive || [1,1,1])};`
        : "";
      card.innerHTML = `
        <div class="mat-sphere" style="${bgStyle}${glow}"></div>
        <div class="asset-name">${esc(a.name)}</div>
        <div class="asset-sub">${esc(a.role || "Material")}</div>
      `;
      card.title = "Drag onto any 3D object (live preview) or click to apply";
      card.onmousedown = (ev) => {
        if (ev.button !== 0) return;
        const sx = ev.clientX, sy = ev.clientY;
        let started = false;
        const ghost = document.getElementById("drag-ghost");
        const onMove = (me) => {
          if (!started && Math.hypot(me.clientX - sx, me.clientY - sy) > 6) {
            started = true;
            rpc("begin_material_drag", { uri: a.uri });
            if (ghost) {
              ghost.innerHTML = `<span class="drag-ghost-dot" style="background:${col}"></span><span>${esc(a.name)}</span>`;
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
        };
        window.addEventListener("mousemove", onMove);
        window.addEventListener("mouseup", onUp);
      };
      card.onclick = async () => {
        if (!studio.selectedId) {
          showToast("Select an entity first to apply material");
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
      } else if (nm.includes("window")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.6"><rect x="7" y="10" width="34" height="28" rx="2" fill="rgba(120,130,145,0.2)" stroke="#9aa4b2"/><rect x="11" y="14" width="26" height="20" fill="rgba(90,180,255,0.26)" stroke="#5ab4ff"/><line x1="15" y1="30" x2="27" y2="18" stroke="rgba(255,255,255,0.45)"/></svg>`;
      } else if (nm.includes("lamp")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.6"><rect x="7" y="18" width="34" height="10" rx="2" fill="rgba(255,245,210,0.85)" stroke="#fff4d2"/><path d="M12 28L6 40H42L36 28" fill="rgba(255,245,210,0.14)" stroke="none"/></svg>`;
      } else if (nm.includes("pillar")) {
        pSvg = `<svg viewBox="0 0 48 48" width="44" height="44" fill="none" stroke-width="1.6"><rect x="17" y="7" width="14" height="34" rx="3" fill="rgba(130,140,155,0.28)" stroke="#a3b1c2"/><ellipse cx="24" cy="9" rx="7" ry="2.5" fill="rgba(255,255,255,0.15)" stroke="#a3b1c2"/></svg>`;
      } else if (nm.includes("wall")) {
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
        const startX = ev.clientX, startY = ev.clientY;
        let dragging = false;
        const ghost = document.getElementById("drag-ghost");
        const onMove = (mv) => {
          if (!dragging && Math.hypot(mv.clientX - startX, mv.clientY - startY) > 6) {
            dragging = true;
            card._wasDragged = true;
            rpc("begin_prefab_drag", { uri: a.uri });
            if (ghost) {
              ghost.innerHTML = `<span class="drag-ghost-dot" style="background:#38bdf8;"></span><span>Spawn ${esc(a.name)}</span>`;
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

