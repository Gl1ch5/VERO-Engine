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

