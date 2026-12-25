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
    playBtn.textContent = studio.playState === "Playing" ? "Playing" : "Play";
  }
}

function renderHierarchy() {
  const list = document.getElementById("hierarchy-list");
  const cnt = document.getElementById("entity-count");
  if (!list) return;
  const q = studio.hierarchyFilter.toLowerCase();
  const filtered = studio.entities.filter(e => !q || (e.name || "").toLowerCase().includes(q));
  if (cnt) cnt.textContent = String(studio.entities.length);
  list.innerHTML = "";

  filtered.forEach(e => {
    const row = document.createElement("div");
    row.className = "ent-row" + (e.id === studio.selectedId ? " selected" : "");
    let tag = "ENT";
    if (e.hasCamera) tag = "CAM";
    else if (e.hasLight) tag = "LGT";
    else if (e.hasMesh) tag = "MSH";
    else if (e.hasCollider) tag = "COL";

    row.innerHTML = `
      <span class="ent-tag">${tag}</span>
      <span class="ent-name">${esc(e.name)}</span>
      <button class="ent-vis" title="Toggle visibility">${e.active ? "ON" : "OFF"}</button>
    `;
    row.onclick = (ev) => {
      if (ev.target.classList.contains("ent-vis")) return;
      studio.selectedId = e.id;
      rpc("select_entity", { id: e.id });
      renderHierarchy();
      renderInspector();
    };
    row.ondblclick = () => {
      studio.selectedId = e.id;
      rpc("focus_entity", { id: e.id });
    };
    row.querySelector(".ent-vis").onclick = async () => {
      await rpc("update_entity", { id: e.id, active: !e.active });
      await refreshState();
    };
    list.appendChild(row);
  });
}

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
      card.title = "Click to apply material to selected entity";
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
      card.innerHTML = `
        <div class="prefab-thumb">
          <svg viewBox="0 0 24 24" width="24" height="24" fill="none" stroke="currentColor" stroke-width="1.6">
            <path d="M12 3L4 7.5V16.5L12 21L20 16.5V7.5L12 3Z" fill="currentColor" fill-opacity="0.12"/>
            <path d="M12 12L20 7.5M12 12L4 7.5M12 12V21"/>
          </svg>
          <span class="asset-sub">${a.childCount || 1} part${(a.childCount || 1) > 1 ? "s" : ""}</span>
        </div>
        <div class="asset-name">${esc(a.name)}</div>
        <div class="asset-sub">Click to Spawn</div>
      `;
      card.onclick = async () => {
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

    grid.appendChild(card);
  });
}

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
