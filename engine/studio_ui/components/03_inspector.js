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

