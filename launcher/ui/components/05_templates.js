function renderModalTemplatePicker() {
  const grid = document.getElementById("modal-template-grid");
  const sel = document.getElementById("tpl-select");
  if (!grid) return;
  grid.innerHTML = "";
  templatesCatalog.forEach(t => {
    const card = document.createElement("button");
    card.type = "button";
    card.className = "tpl-option" + (t.id === selectedCreateTemplate ? " selected" : "");
    card.innerHTML = `
      <div class="tpl-option-head">
        <span class="tpl-option-name">${escapeHtml(t.name)}</span>
        <span class="badge ${t.installed ? "badge-installed" : ""}">${t.installed ? "Ready" : escapeHtml(t.tag)}</span>
      </div>
      <span class="tpl-option-desc">${escapeHtml(t.description)}</span>
    `;
    card.onclick = () => {
      const prevTpl = templatesCatalog.find(x => x.id === selectedCreateTemplate);
      selectedCreateTemplate = t.id;
      if (sel) sel.value = t.id;
      const nameInput = document.getElementById("new-proj-name");
      if (nameInput && (!nameInput.value.trim() || (prevTpl && nameInput.value.trim() === prevTpl.name))) {
        nameInput.value = t.name;
      }
      renderModalTemplatePicker();
    };
    grid.appendChild(card);
  });
  if (sel) sel.value = selectedCreateTemplate;
}

async function openCreateModal(preselectTemplate) {
  if (preselectTemplate) {
    selectedCreateTemplate = preselectTemplate;
  }
  // Refresh template installed status quietly
  try {
    const res = await callNative("list_templates");
    if (res && res.ok && Array.isArray(res.templates) && res.templates.length > 0) {
      templatesCatalog = res.templates;
    }
  } catch (_) {}

  renderModalTemplatePicker();

  const engSel = document.getElementById("new-proj-engine");
  if (engSel) {
    engSel.innerHTML = buildVersionOptionsHtml(getEffectiveDefaultVersion());
  }

  const dirInput = document.getElementById("new-proj-dir");
  if (dirInput && !dirInput.value.trim()) {
    dirInput.value = (state.settings && state.settings.projectsDir) || state.defaultProjectsDir || "";
  }

  const modal = document.getElementById("modal-create");
  if (modal) modal.hidden = false;
}

async function loadTemplatesCatalog() {
  const grid = document.getElementById("templates-grid");
  if (!grid) return;
  grid.innerHTML = `<div class="card"><p class="muted">Loading template catalog...</p></div>`;
  const res = await callNative("list_templates");
  if (res && res.ok && Array.isArray(res.templates) && res.templates.length > 0) {
    templatesCatalog = res.templates;
  }
  grid.innerHTML = "";
  templatesCatalog.forEach(t => {
    const card = document.createElement("div");
    card.className = "card template-card-view";
    card.innerHTML = `
      <div class="card-row">
        <h3>${escapeHtml(t.name)}</h3>
        <span class="badge">${escapeHtml(t.tag)}</span>
      </div>
      <p class="muted">${escapeHtml(t.description)}</p>
      <div class="card-row" style="margin-top:auto;padding-top:8px;">
        <span class="badge ${t.installed ? "badge-installed" : ""}">${t.installed ? "Installed locally" : "Available online"}</span>
        <div class="card-actions">
          ${t.downloadUrl ? `<button class="btn-secondary btn-sm" data-act="dl">${t.installed ? "Re-download" : "Download"}</button>` : ""}
          <button class="btn-primary btn-sm" data-act="use">Use template</button>
        </div>
      </div>
    `;
    const dlBtn = card.querySelector('[data-act="dl"]');
    if (dlBtn) {
      dlBtn.onclick = async () => {
        dlBtn.disabled = true;
        dlBtn.textContent = "Downloading...";
        const dl = await callNative("download_template", { id: t.id, url: t.downloadUrl });
        dlBtn.disabled = false;
        if (dl && dl.ok) {
          showToast(`Template "${t.name}" downloaded`);
          await loadTemplatesCatalog();
        } else {
          dlBtn.textContent = "Retry";
          showToast((dl && dl.error) || "Template download failed");
        }
      };
    }
    card.querySelector('[data-act="use"]').onclick = () => {
      openCreateModal(t.id);
    };
    grid.appendChild(card);
  });
}

function useVeroTemplate(id) {
  openCreateModal(id);
}

