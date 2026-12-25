function renderMarkdown(md) {
  const lines = String(md || "").replace(/\r\n/g, "\n").split("\n");
  let html = "";
  let inList = false;
  const fmtInline = (s) => escapeHtml(s)
    .replace(/`([^`]+)`/g, "<code>$1</code>")
    .replace(/\*\*([^*]+)\*\*/g, "<strong>$1</strong>")
    .replace(/\[([^\]]+)\]\((https?:\/\/[^)]+)\)/g, '<a href="$2" target="_blank" rel="noopener">$1</a>');
  for (const raw of lines) {
    const line = raw.trim();
    if (!line) {
      if (inList) { html += "</ul>"; inList = false; }
      continue;
    }
    if (line.startsWith("### ")) {
      if (inList) { html += "</ul>"; inList = false; }
      html += `<h4>${fmtInline(line.slice(4))}</h4>`;
    } else if (line.startsWith("## ") || line.startsWith("# ")) {
      if (inList) { html += "</ul>"; inList = false; }
      html += `<h3>${fmtInline(line.replace(/^#+\s+/, ""))}</h3>`;
    } else if (line.startsWith("- ") || line.startsWith("* ")) {
      if (!inList) { html += "<ul>"; inList = true; }
      html += `<li>${fmtInline(line.slice(2))}</li>`;
    } else {
      if (inList) { html += "</ul>"; inList = false; }
      html += `<p>${fmtInline(line)}</p>`;
    }
  }
  if (inList) html += "</ul>";
  return html;
}

async function loadChangelogs() {
  const list = document.getElementById("changelog-list");
  if (!list) return;
  list.innerHTML = `<div class="card"><p class="muted">Loading release notes...</p></div>`;
  const res = await callNative("fetch_changelogs");
  list.innerHTML = "";
  if (!res || !res.releases || res.releases.length === 0) {
    list.innerHTML = `<div class="card"><p class="muted">No releases found or offline.</p></div>`;
    return;
  }
  res.releases.forEach(rel => {
    const el = document.createElement("article");
    el.className = "changelog-entry";
    el.innerHTML = `
      <div class="changelog-head">
        <h2>${escapeHtml(rel.title || rel.tag)}</h2>
        <span class="mono-meta">${escapeHtml(rel.tag)} · ${escapeHtml(rel.date || "")}</span>
      </div>
      <div class="changelog-md">${renderMarkdown(rel.body || "")}</div>
    `;
    list.appendChild(el);
  });
}

