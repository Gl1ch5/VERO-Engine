let state = {
  launcherVersion: "0.6.2.6",
  repo: "Gl1ch5/VERO-Engine",
  versionsDir: "",
  defaultProjectsDir: "",
  projects: [],
  installedVersions: [],
  settings: {
    defaultEngineVersion: "",
    projectsDir: "",
    defaultLaunchMode: "studio",
    rtBackend: "auto",
    windowResolution: "default",
    onLaunchAction: "keep",
    autoCheckUpdates: true,
    slVerbose: false,
    extraArgs: ""
  }
};

let templatesCatalog = [
  {
    id: "welcome_gym",
    name: "Welcome Gym",
    description: "6-zone VERO Studio showcase: Path Tracing, HDRI, CSG, Jolt physics & audio.",
    tag: "Recommended",
    installed: false,
    downloadUrl: ""
  },
  {
    id: "first_person",
    name: "First-Person Arena",
    description: "VERO Grid arena with Jolt physics, XPBD rope, trigger zone & QuickJS FPS controller.",
    tag: "3D / FPS",
    installed: false,
    downloadUrl: ""
  },
  {
    id: "basic_sky",
    name: "Basic Sky Starter",
    description: "Clean 1.0M VERO Grid floor, reference cube & physical Nishita procedural skybox.",
    tag: "Starter",
    installed: false,
    downloadUrl: ""
  },
  {
    id: "default",
    name: "Empty Project",
    description: "Minimal blank project with procedural skybox and main camera.",
    tag: "Minimal",
    installed: true,
    downloadUrl: ""
  }
];

let selectedCreateTemplate = "welcome_gym";

// Native C++ WebView2 RPC bridge
const _pendingCalls = new Map();
let _nextCallId = 1;

window.__veroNativeResolve = function(id, jsonPayload) {
  const entry = _pendingCalls.get(id);
  if (!entry) return;
  _pendingCalls.delete(id);
  try {
    entry.resolve(typeof jsonPayload === "string" ? JSON.parse(jsonPayload) : jsonPayload);
  } catch (e) {
    entry.resolve({ ok: false, error: "Invalid bridge JSON" });
  }
};

function callNative(method, params = {}) {
  if (window.chrome && window.chrome.webview) {
    return new Promise((resolve) => {
      const id = _nextCallId++;
      _pendingCalls.set(id, { resolve });
      window.chrome.webview.postMessage(JSON.stringify({ id, method, params }));
    });
  }
  return Promise.resolve({ ok: false, error: "Native bridge unavailable" });
}

async function veroRpc(method, params) {
  return await callNative(method, params || {});
}

function escapeHtml(s) {
  return String(s || "").replace(/[&<>"']/g, c => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;", "'": "&#39;"
  }[c]));
}

function showToast(msg) {
  const el = document.getElementById("toast");
  if (!el) return;
  el.textContent = msg;
  el.hidden = false;
  clearTimeout(el._timer);
  el._timer = setTimeout(() => { el.hidden = true; }, 3800);
}

function getEffectiveDefaultVersion() {
  const def = state.settings && state.settings.defaultEngineVersion;
  const vers = state.installedVersions || [];
  if (def && vers.some(v => v.version === def)) return def;
  return vers.length > 0 ? vers[0].version : state.launcherVersion;
}

function switchTab(tabName) {
  document.querySelectorAll(".nav-item").forEach(btn => {
    btn.classList.toggle("active", btn.dataset.tab === tabName);
  });
  document.querySelectorAll(".tab-panel").forEach(p => {
    p.classList.toggle("active", p.id === `tab-${tabName}`);
  });
  if (tabName === "changelogs") loadChangelogs();
  if (tabName === "engine") checkLatestRelease();
  if (tabName === "templates") loadTemplatesCatalog();
  if (tabName === "settings") populateSettingsForm();
  if (tabName === "agent") renderAgentTab();
}

function buildVersionOptionsHtml(selectedVer) {
  const vers = state.installedVersions || [];
  const opts = [];
  let matched = false;
  vers.forEach(v => {
    const isSel = v.version === selectedVer;
    if (isSel) matched = true;
    const isDef = v.version === getEffectiveDefaultVersion();
    opts.push(`<option value="${escapeHtml(v.version)}" ${isSel ? "selected" : ""}>v${escapeHtml(v.version)}${isDef ? " (default)" : ""}</option>`);
  });
  if (selectedVer && !matched) {
    opts.unshift(`<option value="${escapeHtml(selectedVer)}" selected>v${escapeHtml(selectedVer)} (not installed)</option>`);
  }
  if (opts.length === 0) {
    opts.push(`<option value="">No engine installed</option>`);
  }
  return opts.join("");
}

