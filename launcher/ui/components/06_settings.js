function populateSettingsForm() {
  const s = state.settings || {};
  const defEngSel = document.getElementById("set-default-engine");
  if (defEngSel) {
    defEngSel.innerHTML = buildVersionOptionsHtml(getEffectiveDefaultVersion());
  }
  const setVal = (id, val) => {
    const el = document.getElementById(id);
    if (el) el.value = val ?? "";
  };
  const setChk = (id, val) => {
    const el = document.getElementById(id);
    if (el) el.checked = !!val;
  };
  setVal("set-repo", state.repo || "Gl1ch5/VERO-Engine");
  setVal("set-versions-dir", state.versionsDir || "");
  setVal("set-projects-dir", s.projectsDir || state.defaultProjectsDir || "");
  setVal("set-launch-mode", s.defaultLaunchMode || "studio");
  setVal("set-rt-backend", s.rtBackend || "auto");
  setVal("set-resolution", s.windowResolution || "default");
  setVal("set-on-launch", s.onLaunchAction || "keep");
  setVal("set-extra-args", s.extraArgs || "");
  setChk("set-auto-check", s.autoCheckUpdates !== false);
  setChk("set-sl-verbose", !!s.slVerbose);
}


function loadRenderPrefsUi() {
  try {
    const p = JSON.parse(localStorage.getItem("vero_render_prefs") || "{}");
    const setVal = (id, v) => { const el = document.getElementById(id); if (el && v !== undefined) el.value = String(v); };
    setVal("set-pt-bounces", p.ptBounces ?? 2);
    setVal("set-pt-spp", p.ptSpp ?? 1);
    setVal("set-dlss-mode", p.dlssMode ?? 2);
    setVal("set-tonemapper", p.tonemapper ?? 0);
  } catch (_) {}
}
function saveRenderPrefsUi() {
  const getVal = (id, def) => { const el = document.getElementById(id); return el ? +el.value : def; };
  localStorage.setItem("vero_render_prefs", JSON.stringify({
    ptBounces: getVal("set-pt-bounces", 2),
    ptSpp: getVal("set-pt-spp", 1),
    dlssMode: getVal("set-dlss-mode", 2),
    tonemapper: getVal("set-tonemapper", 0)
  }));
}
