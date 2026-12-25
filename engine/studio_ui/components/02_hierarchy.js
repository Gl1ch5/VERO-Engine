const _collapsedNodes = new Set();

function entityIconSvg(e) {
  const nm = (e.name || "").toLowerCase();
  if (nm.includes("worldenvironment") || nm.includes("env")) {
    return `<span class="hier-ico ico-env" title="Environment"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="9"/><line x1="3" y1="12" x2="21" y2="12"/><path d="M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18"/></svg></span>`;
  }
  if (nm.includes("player")) {
    return `<span class="hier-ico ico-player" title="Player"><svg viewBox="0 0 24 24"><circle cx="12" cy="7" r="4"/><path d="M5 21v-2a7 7 0 0 1 14 0v2"/></svg></span>`;
  }
  if (e.hasLight || nm.includes("light") || nm.includes("lamp")) {
    return `<span class="hier-ico ico-light" title="Light"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="4"/><line x1="12" y1="2" x2="12" y2="5"/><line x1="12" y1="19" x2="12" y2="22"/><line x1="4.2" y1="4.2" x2="6.3" y2="6.3"/><line x1="17.7" y1="17.7" x2="19.8" y2="19.8"/><line x1="2" y1="12" x2="5" y2="12"/><line x1="19" y1="12" x2="22" y2="12"/></svg></span>`;
  }
  if (e.hasCamera) {
    return `<span class="hier-ico ico-cam" title="Camera"><svg viewBox="0 0 24 24"><path d="M23 7l-7 5 7 5V7z"/><rect x="1" y="5" width="15" height="14" rx="2"/></svg></span>`;
  }
  if (e.hasRigidBody && e.motionType === "dynamic") {
    return `<span class="hier-ico ico-phys" title="Dynamic Physics"><svg viewBox="0 0 24 24"><path d="M21 16V8a2 2 0 0 0-1-1.73l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.73l7 4a2 2 0 0 0 2 0l7-4A2 2 0 0 0 21 16z"/></svg></span>`;
  }
  if (e.hasMesh && e.primitive === "sphere") {
    return `<span class="hier-ico" title="Sphere"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="9"/><ellipse cx="12" cy="12" rx="9" ry="3.5"/></svg></span>`;
  }
  if (e.hasMesh) {
    return `<span class="hier-ico" title="Mesh"><svg viewBox="0 0 24 24"><path d="M12 3L4 7.5V16.5L12 21L20 16.5V7.5L12 3Z"/><path d="M12 12L20 7.5M12 12L4 7.5M12 12V21"/></svg></span>`;
  }
  return `<span class="hier-ico" title="Node"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="4"/></svg></span>`;
}

function renderHierarchy() {
  const list = document.getElementById("hier-list");
  const count = document.getElementById("ent-count");
  if (!list) return;
  const q = (studio.hierarchyFilter || "").trim().toLowerCase();
  if (count) count.textContent = String(studio.entities.length);

  const byUid = new Map();
  studio.entities.forEach(e => { if (e.uid) byUid.set(e.uid, e); });
  const childrenMap = new Map();
  const roots = [];
  studio.entities.forEach(e => {
    const pUid = (e.parentUid && byUid.has(e.parentUid)) ? e.parentUid : "";
    if (!pUid) roots.push(e);
    else {
      if (!childrenMap.has(pUid)) childrenMap.set(pUid, []);
      childrenMap.get(pUid).push(e);
    }
  });

  const rows = [];
  if (q) {
    studio.entities.filter(e => (e.name || "").toLowerCase().includes(q)).forEach(e => rows.push({ e, depth: 0, hasKids: false }));
  } else {
    const walk = (node, depth) => {
      const kids = (node.uid && childrenMap.get(node.uid)) || [];
      rows.push({ e: node, depth, hasKids: kids.length > 0 });
      if (kids.length > 0 && !_collapsedNodes.has(node.uid)) {
        kids.forEach(k => walk(k, depth + 1));
      }
    };
    roots.forEach(r => walk(r, 0));
  }

  list.innerHTML = "";
  rows.forEach(({ e, depth, hasKids }) => {
    const row = document.createElement("div");
    row.className = "hier-item" + (e.id === studio.selectedId ? " selected" : "") + (!e.active ? " inactive" : "");
    row.style.paddingLeft = `${6 + depth * 14}px`;
    const collapsed = hasKids && _collapsedNodes.has(e.uid);
    const chev = hasKids ? `<span class="hier-chevron">${collapsed ? "▸" : "▾"}</span>` : `<span class="hier-chevron"></span>`;
    const eye = e.active
      ? `<svg viewBox="0 0 24 24"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"/><circle cx="12" cy="12" r="3"/></svg>`
      : `<svg viewBox="0 0 24 24"><path d="M17.94 17.94A10.07 10.07 0 0 1 12 20c-7 0-11-8-11-8a18.45 18.45 0 0 1 5.06-5.94"/><line x1="1" y1="1" x2="23" y2="23"/></svg>`;
    row.innerHTML = `${chev}${entityIconSvg(e)}<span class="hier-name">${esc(e.name)}</span><span class="hier-eye" title="Toggle Visibility">${eye}</span>`;

    if (hasKids) {
      row.querySelector(".hier-chevron").onclick = (ev) => {
        ev.stopPropagation();
        if (_collapsedNodes.has(e.uid)) _collapsedNodes.delete(e.uid);
        else _collapsedNodes.add(e.uid);
        renderHierarchy();
      };
    }
    row.onclick = () => {
      studio.selectedId = e.id;
      rpc("select_entity", { id: e.id });
      renderHierarchy();
      renderInspector();
    };
    row.ondblclick = () => rpc("focus_entity", { id: e.id });
    row.querySelector(".hier-eye").onclick = async (ev) => {
      ev.stopPropagation();
      await rpc("update_entity", { id: e.id, active: !e.active });
      await refreshState();
    };
    list.appendChild(row);
  });
}

