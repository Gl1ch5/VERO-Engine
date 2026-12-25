// === 01_rpc_state.js ===
// VERO Studio v0.6.2 — WebView2 Native Bridge + Obsidian Mono Editor UI
const _pending = new Map();
let _callId = 1;

window.__veroStudioResolve = function(id, payload) {
  const entry = _pending.get(id);
  if (!entry) return;
  _pending.delete(id);
  try {
    entry.resolve(typeof payload === "string" ? JSON.parse(payload) : payload);
  } catch (e) {
    entry.resolve({ ok: false, error: "Invalid JSON" });
  }
};

window.__veroStudioEvent = function(eventName, payload) {
  let data = payload;
  if (typeof payload === "string") {
    try { data = JSON.parse(payload); } catch (_) {}
  }
  if (eventName === "selection_changed") {
    studio.selectedId = data && data.id ? data.id : 0;
    renderHierarchy();
    renderInspector();
  } else if (eventName === "scene_changed") {
    refreshState();
  } else if (eventName === "play_state") {
    studio.playState = (data && data.state) || "Stopped";
    updatePlayButtons();
  } else if (eventName === "gizmo_mode") {
    const op = (data && typeof data.op === "number") ? data.op : 0;
    document.querySelectorAll("[data-gizmo]").forEach(b => b.classList.toggle("active", +b.dataset.gizmo === op));
  } else if (eventName === "fly_speed") {
    if (data && typeof data.speed === "number") {
      const sl = document.getElementById("vp-speed");
      const vl = document.getElementById("vp-speed-val");
      if (sl) sl.value = data.speed;
      if (vl) vl.textContent = data.speed.toFixed(1);
    }
  }
};

function rpc(method, params = {}) {
  if (window.chrome && window.chrome.webview) {
    return new Promise((resolve) => {
      const id = _callId++;
      _pending.set(id, { resolve });
      window.chrome.webview.postMessage(JSON.stringify({ id, method, params }));
    });
  }
  return Promise.resolve({ ok: false, error: "Bridge unavailable" });
}

const studio = {
  projectName: "VERO Studio",
  sceneName: "main.vscene",
  playState: "Stopped",
  selectedId: 0,
  entities: [],
  assets: [],
  env: {},
  stats: {},
  cbCategory: "all",
  cbMatFolder: "All",
  cbFilter: "",
  hierarchyFilter: "",
  activeDock: "content",
  activeRight: "inspector"
};

function esc(s) {
  return String(s ?? "").replace(/[&<>"']/g, c => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;", "'": "&#39;"
  }[c]));
}

function showToast(msg) {
  const el = document.getElementById("toast");
  if (!el) return;
  el.textContent = msg;
  el.hidden = false;
  clearTimeout(el._t);
  el._t = setTimeout(() => { el.hidden = true; }, 2800);
}

function rgbToHex(rgb) {
  const r = Math.max(0, Math.min(255, Math.round((rgb[0] ?? 1) * 255)));
  const g = Math.max(0, Math.min(255, Math.round((rgb[1] ?? 1) * 255)));
  const b = Math.max(0, Math.min(255, Math.round((rgb[2] ?? 1) * 255)));
  return "#" + [r, g, b].map(x => x.toString(16).padStart(2, "0")).join("");
}

function hexToRgb(hex) {
  const h = hex.replace("#", "");
  if (h.length !== 6) return [1, 1, 1];
  return [
    parseInt(h.slice(0, 2), 16) / 255,
    parseInt(h.slice(2, 4), 16) / 255,
    parseInt(h.slice(4, 6), 16) / 255
  ];
}

// Keep native Vulkan WS_CHILD HWND synced pixel-perfectly with #viewport-slot
let _lastRectKey = "";
function syncViewportRect() {
  const slot = document.getElementById("viewport-slot");
  if (!slot) return;
  const r = slot.getBoundingClientRect();
  const dpr = window.devicePixelRatio || 1;
  const x = Math.round(r.left * dpr);
  const y = Math.round(r.top * dpr);
  const w = Math.max(64, Math.round(r.width * dpr));
  const h = Math.max(64, Math.round(r.height * dpr));
  const key = `${x},${y},${w},${h}`;
  if (key !== _lastRectKey) {
    _lastRectKey = key;
    rpc("set_viewport_rect", { x, y, w, h });
  }
}

function updatePlayButtons() {
  const playBtn = document.getElementById("btn-play");
  if (playBtn) {
    playBtn.classList.toggle("play-active", studio.playState === "Playing");
    playBtn.classList.toggle("primary", studio.playState !== "Playing");
    playBtn.title = studio.playState === "Playing" ? "Playing (Esc to Stop)" : "Play (Esc to Stop)";
  }
}


// === 02_hierarchy.js ===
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


// === 03_inspector.js ===
function renderInspector() {
  const panel = document.getElementById("right-inspector");
  if (!panel) return;
  const ent = studio.entities.find(e => e.id === studio.selectedId);
  if (!ent) {
    panel.innerHTML = `
      <div class="insp-section">
        <p class="insp-title">No Entity Selected</p>
        <p style="margin:0;color:var(--text-2);line-height:1.5;font-size:12px;">
          Click any object in the 3D Viewport or Hierarchy to edit its Transform, Material, Physics, Light, or Script.
        </p>
      </div>
    `;
    return;
  }

  const vmatAssets = studio.assets.filter(a => a.type === "vmat");
  const vmatOpts = [`<option value="">(Custom material)</option>`]
    .concat(vmatAssets.map(a => `<option value="${esc(a.uri)}" ${ent.materialPath === a.uri ? "selected" : ""}>${esc(a.name)}</option>`))
    .join("");

  const p = ent.position || [0, 0, 0];
  const r = ent.rotation || [0, 0, 0];
  const s = ent.scale || [1, 1, 1];
  const alb = ent.albedo || [1, 1, 1];
  const em = ent.emissive || [0, 0, 0];

  panel.innerHTML = `
    <div class="insp-section">
      <div class="prop-row">
        <input type="text" class="prop-input" id="insp-name" value="${esc(ent.name)}" />
        <label style="display:flex;align-items:center;gap:4px;font-size:11.5px;color:var(--text-2);">
          <input type="checkbox" id="insp-active" ${ent.active ? "checked" : ""} /> Active
        </label>
      </div>
      <div class="tb-group" style="margin-top:8px;">
        <button class="tb-btn" style="flex:1;justify-content:center;" id="insp-focus">Focus (F)</button>
        <button class="tb-btn" style="flex:1;justify-content:center;" id="insp-dup">Duplicate</button>
        <button class="tb-btn stop-btn" style="flex:1;justify-content:center;" id="insp-del">Delete</button>
      </div>
    </div>

    <div class="insp-section">
      <p class="insp-title">Transform</p>
      <div class="vec3-row">
        <span class="vec3-label">Position</span>
        <div class="num-field"><span class="num-axis ax-x">X</span><input type="number" step="0.1" id="tr-px" value="${p[0].toFixed(3)}" /></div>
        <div class="num-field"><span class="num-axis ax-y">Y</span><input type="number" step="0.1" id="tr-py" value="${p[1].toFixed(3)}" /></div>
        <div class="num-field"><span class="num-axis ax-z">Z</span><input type="number" step="0.1" id="tr-pz" value="${p[2].toFixed(3)}" /></div>
      </div>
      <div class="vec3-row">
        <span class="vec3-label">Rotation</span>
        <div class="num-field"><span class="num-axis ax-x">X</span><input type="number" step="1" id="tr-rx" value="${r[0].toFixed(1)}" /></div>
        <div class="num-field"><span class="num-axis ax-y">Y</span><input type="number" step="1" id="tr-ry" value="${r[1].toFixed(1)}" /></div>
        <div class="num-field"><span class="num-axis ax-z">Z</span><input type="number" step="1" id="tr-rz" value="${r[2].toFixed(1)}" /></div>
      </div>
      <div class="vec3-row" style="margin-bottom:0;">
        <span class="vec3-label">Scale</span>
        <div class="num-field"><span class="num-axis ax-x">X</span><input type="number" step="0.1" id="tr-sx" value="${s[0].toFixed(3)}" /></div>
        <div class="num-field"><span class="num-axis ax-y">Y</span><input type="number" step="0.1" id="tr-sy" value="${s[1].toFixed(3)}" /></div>
        <div class="num-field"><span class="num-axis ax-z">Z</span><input type="number" step="0.1" id="tr-sz" value="${s[2].toFixed(3)}" /></div>
      </div>
    </div>

    ${ent.hasMesh ? `
    <div class="insp-section">
      <p class="insp-title">Mesh &amp; Material</p>
      <div class="prop-row">
        <span class="prop-label">Primitive</span>
        <select class="prop-select" id="insp-prim">
          ${["box","sphere","plane","cylinder","capsule","mesh"].map(pr =>
            `<option value="${pr}" ${ent.primitive === pr ? "selected" : ""}>${pr}</option>`).join("")}
        </select>
      </div>
      <div class="prop-row">
        <span class="prop-label">Material Preset</span>
        <select class="prop-select" id="insp-vmat">${vmatOpts}</select>
      </div>
      <div class="prop-row">
        <span class="prop-label">Albedo</span>
        <input type="color" id="insp-albedo" value="${rgbToHex(alb)}" />
        <span class="prop-val">${rgbToHex(alb)}</span>
      </div>
      <div class="prop-row">
        <span class="prop-label">Roughness</span>
        <div class="prop-range-wrap">
          <input type="range" id="insp-rough" min="0.02" max="1" step="0.01" value="${(ent.roughness ?? 0.4).toFixed(2)}" />
          <span class="prop-val" id="insp-rough-v">${(ent.roughness ?? 0.4).toFixed(2)}</span>
        </div>
      </div>
      <div class="prop-row">
        <span class="prop-label">Metallic</span>
        <div class="prop-range-wrap">
          <input type="range" id="insp-metal" min="0" max="1" step="0.01" value="${(ent.metallic ?? 0).toFixed(2)}" />
          <span class="prop-val" id="insp-metal-v">${(ent.metallic ?? 0).toFixed(2)}</span>
        </div>
      </div>
      <div class="prop-row">
        <span class="prop-label">Emissive</span>
        <input type="color" id="insp-emissive" value="${rgbToHex(em)}" />
        <div class="prop-range-wrap">
          <input type="range" id="insp-emstr" min="0" max="20" step="0.2" value="${(ent.emissiveStrength ?? 0).toFixed(1)}" />
          <span class="prop-val" id="insp-emstr-v">${(ent.emissiveStrength ?? 0).toFixed(1)}</span>
        </div>
      </div>
      <div class="prop-row">
        <label style="display:flex;align-items:center;gap:6px;font-size:12px;color:var(--text-2);">
          <input type="checkbox" id="insp-wuv" ${ent.worldUV ? "checked" : ""} /> World Triplanar UV
        </label>
      </div>
    </div>` : ""}

    ${ent.hasLight ? `
    <div class="insp-section">
      <p class="insp-title">Light</p>
      <div class="prop-row">
        <span class="prop-label">Color</span>
        <input type="color" id="insp-lcol" value="${rgbToHex(ent.lightColor || [1, 0.95, 0.85])}" />
      </div>
      <div class="prop-row">
        <span class="prop-label">Intensity</span>
        <div class="prop-range-wrap">
          <input type="range" id="insp-lint" min="0" max="40" step="0.5" value="${(ent.lightIntensity ?? 5).toFixed(1)}" />
          <span class="prop-val" id="insp-lint-v">${(ent.lightIntensity ?? 5).toFixed(1)}</span>
        </div>
      </div>
    </div>` : ""}

    ${ent.hasRigidBody || ent.hasCollider ? `
    <div class="insp-section">
      <p class="insp-title">Physics</p>
      <div class="prop-row">
        <span class="prop-label">Motion Type</span>
        <select class="prop-select" id="insp-motion">
          ${["static","kinematic","dynamic"].map(m =>
            `<option value="${m}" ${ent.motionType === m ? "selected" : ""}>${m}</option>`).join("")}
        </select>
      </div>
      <div class="prop-row">
        <span class="prop-label">Mass (kg)</span>
        <input type="number" step="0.5" class="prop-input" id="insp-mass" value="${(ent.mass ?? 1).toFixed(2)}" />
      </div>
    </div>` : ""}

    <div class="insp-section">
      <p class="insp-title">Add Component</p>
      <div class="tb-group" style="flex-wrap:wrap;">
        ${!ent.hasMesh ? `<button class="tb-btn" data-add-comp="mesh">+ Mesh</button>` : ""}
        ${!ent.hasLight ? `<button class="tb-btn" data-add-comp="light">+ Light</button>` : ""}
        ${!ent.hasRigidBody ? `<button class="tb-btn" data-add-comp="physics">+ RigidBody</button>` : ""}
      </div>
    </div>
  `;

  // Wire Inspector actions
  document.getElementById("insp-focus").onclick = () => rpc("focus_entity", { id: ent.id });
  document.getElementById("insp-dup").onclick = async () => {
    const res = await rpc("duplicate_entity", { id: ent.id });
    if (res.ok && res.id) studio.selectedId = res.id;
    await refreshState();
  };
  document.getElementById("insp-del").onclick = async () => {
    await rpc("delete_entity", { id: ent.id });
    studio.selectedId = 0;
    await refreshState();
  };

  document.getElementById("insp-name").onchange = async (ev) => {
    await rpc("update_entity", { id: ent.id, name: ev.target.value });
    await refreshState();
  };
  document.getElementById("insp-active").onchange = async (ev) => {
    await rpc("update_entity", { id: ent.id, active: ev.target.checked });
    await refreshState();
  };

  const pushTransform = () => {
    rpc("update_entity", {
      id: ent.id,
      position: [+document.getElementById("tr-px").value, +document.getElementById("tr-py").value, +document.getElementById("tr-pz").value],
      rotation: [+document.getElementById("tr-rx").value, +document.getElementById("tr-ry").value, +document.getElementById("tr-rz").value],
      scale:    [+document.getElementById("tr-sx").value, +document.getElementById("tr-sy").value, +document.getElementById("tr-sz").value]
    });
  };
  ["tr-px","tr-py","tr-pz","tr-rx","tr-ry","tr-rz","tr-sx","tr-sy","tr-sz"].forEach(id => {
    const el = document.getElementById(id);
    if (el) el.onchange = pushTransform;
  });

  if (ent.hasMesh) {
    document.getElementById("insp-prim").onchange = async (ev) => {
      await rpc("update_entity", { id: ent.id, primitive: ev.target.value });
      await refreshState();
    };
    document.getElementById("insp-vmat").onchange = async (ev) => {
      if (!ev.target.value) return;
      await rpc("apply_material", { id: ent.id, path: ev.target.value });
      await refreshState();
      showToast("Material applied");
    };
    document.getElementById("insp-albedo").oninput = (ev) => {
      rpc("update_entity", { id: ent.id, albedo: hexToRgb(ev.target.value) });
    };
    document.getElementById("insp-rough").oninput = (ev) => {
      document.getElementById("insp-rough-v").textContent = (+ev.target.value).toFixed(2);
      rpc("update_entity", { id: ent.id, roughness: +ev.target.value });
    };
    document.getElementById("insp-metal").oninput = (ev) => {
      document.getElementById("insp-metal-v").textContent = (+ev.target.value).toFixed(2);
      rpc("update_entity", { id: ent.id, metallic: +ev.target.value });
    };
    document.getElementById("insp-emissive").oninput = (ev) => {
      rpc("update_entity", { id: ent.id, emissive: hexToRgb(ev.target.value) });
    };
    document.getElementById("insp-emstr").oninput = (ev) => {
      document.getElementById("insp-emstr-v").textContent = (+ev.target.value).toFixed(1);
      rpc("update_entity", { id: ent.id, emissiveStrength: +ev.target.value });
    };
    document.getElementById("insp-wuv").onchange = (ev) => {
      rpc("update_entity", { id: ent.id, worldUV: ev.target.checked });
    };
  }

  if (ent.hasLight) {
    document.getElementById("insp-lcol").oninput = (ev) => {
      rpc("update_entity", { id: ent.id, lightColor: hexToRgb(ev.target.value) });
    };
    document.getElementById("insp-lint").oninput = (ev) => {
      document.getElementById("insp-lint-v").textContent = (+ev.target.value).toFixed(1);
      rpc("update_entity", { id: ent.id, lightIntensity: +ev.target.value });
    };
  }

  if (ent.hasRigidBody || ent.hasCollider) {
    document.getElementById("insp-motion").onchange = (ev) => {
      rpc("update_entity", { id: ent.id, motionType: ev.target.value });
    };
    document.getElementById("insp-mass").onchange = (ev) => {
      rpc("update_entity", { id: ent.id, mass: +ev.target.value });
    };
  }

  panel.querySelectorAll("[data-add-comp]").forEach(btn => {
    btn.onclick = async () => {
      await rpc("add_component", { id: ent.id, component: btn.dataset.addComp });
      await refreshState();
    };
  });
}


// === 04_environment.js ===
function renderEnvironment() {
  const panel = document.getElementById("right-environment");
  if (!panel) return;
  const e = studio.env || {};
  panel.innerHTML = `
    <div class="insp-section">
      <p class="insp-title">Sky &amp; Atmosphere</p>
      <div class="prop-row">
        <span class="prop-label">Sky Mode</span>
        <select class="prop-select" id="env-skymode">
          <option value="procedural" ${e.skyMode !== "hdri" ? "selected" : ""}>Procedural Nishita</option>
          <option value="hdri" ${e.skyMode === "hdri" ? "selected" : ""}>HDRI Skybox</option>
        </select>
      </div>
      <div class="prop-row">
        <span class="prop-label">Sun Elevation</span>
        <div class="prop-range-wrap">
          <input type="range" id="env-sunelev" min="2" max="88" step="1" value="${(e.sunElevation ?? 42).toFixed(0)}" />
          <span class="prop-val" id="env-sunelev-v">${(e.sunElevation ?? 42).toFixed(0)}&deg;</span>
        </div>
      </div>
      <div class="prop-row">
        <span class="prop-label">Sun Azimuth</span>
        <div class="prop-range-wrap">
          <input type="range" id="env-sunaz" min="0" max="360" step="1" value="${(e.sunAzimuth ?? 135).toFixed(0)}" />
          <span class="prop-val" id="env-sunaz-v">${(e.sunAzimuth ?? 135).toFixed(0)}&deg;</span>
        </div>
      </div>
      <div class="prop-row">
        <span class="prop-label">Sun Intensity</span>
        <div class="prop-range-wrap">
          <input type="range" id="env-sunint" min="0" max="12" step="0.1" value="${(e.sunIntensity ?? 3.4).toFixed(1)}" />
          <span class="prop-val" id="env-sunint-v">${(e.sunIntensity ?? 3.4).toFixed(1)}</span>
        </div>
      </div>
      <div class="prop-row">
        <span class="prop-label">Fog Density</span>
        <div class="prop-range-wrap">
          <input type="range" id="env-fog" min="0" max="0.08" step="0.002" value="${(e.fogDensity ?? 0).toFixed(3)}" />
          <span class="prop-val" id="env-fog-v">${(e.fogDensity ?? 0).toFixed(3)}</span>
        </div>
      </div>
    </div>

    <div class="insp-section">
      <p class="insp-title">Tone Mapping &amp; Exposure</p>
      <div class="prop-row">
        <span class="prop-label">Tonemapper</span>
        <select class="prop-select" id="env-tm">
          <option value="0" ${(e.tonemapper ?? 0) === 0 ? "selected" : ""}>AgX Filmic</option>
          <option value="1" ${e.tonemapper === 1 ? "selected" : ""}>ACES Filmic</option>
          <option value="2" ${e.tonemapper === 2 ? "selected" : ""}>Khronos PBR Neutral</option>
          <option value="3" ${e.tonemapper === 3 ? "selected" : ""}>Reinhard</option>
        </select>
      </div>
      <div class="prop-row">
        <span class="prop-label">Exposure</span>
        <div class="prop-range-wrap">
          <input type="range" id="env-exp" min="0.1" max="3.0" step="0.02" value="${(e.exposure ?? 0.92).toFixed(2)}" />
          <span class="prop-val" id="env-exp-v">${(e.exposure ?? 0.92).toFixed(2)}</span>
        </div>
      </div>
      <div class="prop-row">
        <label style="display:flex;align-items:center;gap:6px;font-size:12px;color:var(--text-2);">
          <input type="checkbox" id="env-autoexp" ${e.autoExposure ? "checked" : ""} /> Auto-Exposure
        </label>
      </div>
    </div>

    <div class="insp-section">
      <p class="insp-title">Path Tracing Quality</p>
      <div class="prop-row">
        <span class="prop-label">SPP</span>
        <select class="prop-select" id="env-spp">
          ${[1, 2, 4].map(v => `<option value="${v}" ${(e.spp ?? 1) === v ? "selected" : ""}>${v} SPP</option>`).join("")}
        </select>
      </div>
      <div class="prop-row">
        <span class="prop-label">Bounces</span>
        <select class="prop-select" id="env-bounces">
          ${[1, 2, 3, 4, 6].map(v => `<option value="${v}" ${(e.bounces ?? 2) === v ? "selected" : ""}>${v} Bounces</option>`).join("")}
        </select>
      </div>
    </div>
  `;

  const bindRange = (id, key, suffix = "") => {
    const el = document.getElementById(id);
    if (!el) return;
    el.oninput = () => {
      const v = +el.value;
      const lbl = document.getElementById(id + "-v");
      if (lbl) lbl.textContent = (key === "fogDensity" ? v.toFixed(3) : (key === "exposure" ? v.toFixed(2) : v.toFixed(1))) + suffix;
      rpc("update_env", { [key]: v });
    };
  };
  bindRange("env-sunelev", "sunElevation", "°");
  bindRange("env-sunaz", "sunAzimuth", "°");
  bindRange("env-sunint", "sunIntensity");
  bindRange("env-fog", "fogDensity");
  bindRange("env-exp", "exposure");

  document.getElementById("env-skymode").onchange = (ev) => rpc("update_env", { skyMode: ev.target.value });
  document.getElementById("env-tm").onchange = (ev) => rpc("update_env", { tonemapper: +ev.target.value });
  document.getElementById("env-autoexp").onchange = (ev) => rpc("update_env", { autoExposure: ev.target.checked });
  document.getElementById("env-spp").onchange = (ev) => rpc("update_env", { spp: +ev.target.value });
  document.getElementById("env-bounces").onchange = (ev) => rpc("update_env", { bounces: +ev.target.value });
}


// === 05_assets.js ===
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

// === 06_console_telemetry.js ===
async function refreshLogs() {
  if (studio.activeDock !== "console") return;
  const res = await rpc("get_logs");
  if (!res || !res.ok) return;
  const list = document.getElementById("console-list");
  if (!list) return;
  list.innerHTML = (res.logs || []).map(l => {
    const cls = l.level >= 3 ? "error" : (l.level === 2 ? "warn" : "");
    return `<div class="log-line ${cls}"><span class="log-time">${esc(l.time)}</span><span class="log-cat">[${esc(l.cat)}]</span><span class="log-msg">${esc(l.msg)}</span></div>`;
  }).join("");
  list.scrollTop = list.scrollHeight;
}

async function refreshState() {
  const res = await rpc("get_studio_state");
  if (!res || !res.ok) return;
  studio.projectName = res.projectName || "VERO Studio";
  studio.sceneName = res.sceneName || "main.vscene";
  studio.playState = res.playState || "Stopped";
  studio.entities = res.entities || [];
  studio.env = res.env || {};
  if (res.selectedId) studio.selectedId = res.selectedId;

  const sEl = document.getElementById("scene-name");
  if (sEl) sEl.textContent = `${studio.projectName} · ${studio.sceneName}`;
  const aov = document.getElementById("sel-aov");
  if (aov && res.env && res.env.debugMode !== undefined) aov.value = String(res.env.debugMode);
  const dlss = document.getElementById("sel-dlss");
  if (dlss && res.dlssMode !== undefined) dlss.value = String(res.dlssMode);

  updatePlayButtons();
  renderHierarchy();
  renderInspector();
  if (studio.activeRight === "environment") renderEnvironment();
}

async function refreshAssets() {
  const res = await rpc("list_assets");
  if (res && res.ok) {
    studio.assets = res.assets || [];
    renderContentBrowser();
    renderInspector();
  }
}

async function pollTelemetry() {
  const res = await rpc("get_telemetry");
  if (!res || !res.ok) return;
  const pill = document.getElementById("telemetry-pill");
  if (pill) {
    pill.textContent = `${Math.round(res.fps || 0)} FPS · ${(res.frameMs || 0).toFixed(1)} ms · ${res.rtBackend || "RT"}`;
  }
  if (studio.activeDock === "profiler") {
    const prof = document.getElementById("profiler-body");
    if (prof) {
      prof.innerHTML = `
        <p class="insp-title">Real-Time GPU Telemetry</p>
        <div class="prop-row"><span class="prop-label">GPU</span><span class="scene-badge">${esc(res.gpu || "")}</span></div>
        <div class="prop-row"><span class="prop-label">Resolution</span><span class="scene-badge">${res.renderW}x${res.renderH} &rarr; ${res.displayW}x${res.displayH}</span></div>
        <div class="prop-row"><span class="prop-label">Frame Time</span><span class="scene-badge">${(res.frameMs || 0).toFixed(2)} ms (${Math.round(res.fps || 0)} FPS)</span></div>
        <div class="prop-row"><span class="prop-label">Backend</span><span class="scene-badge">${esc(res.rtBackend || "")} &middot; ${esc(res.reconstruct || "")}</span></div>
      `;
    }
  }
}


// === 07_main.js ===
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
