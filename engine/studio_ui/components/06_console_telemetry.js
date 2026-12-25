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

