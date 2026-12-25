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

