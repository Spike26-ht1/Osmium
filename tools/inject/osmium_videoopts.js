/* Osmium Video Options - diagnostic UI placement for Bedrock 26.71.
 * Target: Settings > General, immediately after the Video Options entry.
 * Native JS <-> C++ event bridge is not implemented yet; controls are preview-only.
 */
(function () {
  "use strict";
  if (window.__osmiumVideoOptsBooting || window.__osmiumVideoOpts) return;
  window.__osmiumVideoOptsBooting = true;

  const TAB_LABEL = "Osmium";
  const state = { vsync: 0, renderScale: 100, entityShadows: true, fastLeaves: false };
  const OPTIONS = [
    { key: "renderScale", label: "Render Scale", type: "dropdown", values: [100, 75, 66, 55, 50, 45] },
    { key: "entityShadows", label: "Entity Shadows", type: "toggle" },
    { key: "fastLeaves", label: "Fast Leaves", type: "toggle" },
  ];

  function normalize(value) {
    return String(value || "").replace(/\s+/g, " ").trim().toLocaleLowerCase();
  }

  function diag(message) {
    try { if (window.console && typeof window.console.info === "function") window.console.info("[Osmium UI] " + message); } catch (_) {}
  }

  function send(name, payload) {
    // Deliberately do not pretend this reaches native code. The Cohtml event bridge
    // must be implemented and verified before these controls can change game settings.
    diag("native bridge unavailable; ignored event " + name);
    return false;
  }

  function buildRow(opt) {
    const row = document.createElement("div");
    row.className = "osm-row";
    const label = document.createElement("span");
    label.textContent = opt.label;
    row.appendChild(label);
    if (opt.type === "toggle") {
      const b = document.createElement("button");
      b.className = "osm-toggle";
      b.type = "button";
      b.textContent = state[opt.key] ? "On" : "Off";
      b.disabled = true;
      row.appendChild(b);
    } else if (opt.type === "dropdown") {
      const sel = document.createElement("select");
      sel.className = "osm-dropdown";
      sel.disabled = true;
      opt.values.forEach(v => {
        const o = document.createElement("option");
        o.value = v; o.textContent = v + "%";
        if (state[opt.key] === v) o.selected = true;
        sel.appendChild(o);
      });
      row.appendChild(sel);
    }
    return row;
  }

  function buildPanel() {
    const panel = document.createElement("section");
    panel.id = "osm-videoopts";
    panel.setAttribute("aria-label", "Osmium Video Options");
    panel.style.cssText = "display:none;box-sizing:border-box;width:100%;padding:16px;margin-top:8px;";
    const title = document.createElement("h2");
    title.textContent = "Osmium Video Options";
    panel.appendChild(title);
    const notice = document.createElement("p");
    notice.textContent = "UI placement test. Native settings bridge is not connected yet.";
    notice.className = "osm-notice";
    panel.appendChild(notice);
    OPTIONS.forEach(o => panel.appendChild(buildRow(o)));
    return panel;
  }

  function findVideoOptionsAnchor() {
    const labels = new Set([
      "video options",
      "opções de vídeo",
      "opcoes de video"
    ]);
    const nodes = document.querySelectorAll("button,[role='button'],[role='menuitem'],[role='option'],a,li,label,div,span");
    let best = null;
    let bestLength = Infinity;
    for (const el of nodes) {
      const text = normalize(el.textContent);
      if (!labels.has(text) || text.length >= bestLength) continue;
      best = el;
      bestLength = text.length;
    }
    if (!best) return null;
    return best.closest("button,[role='button'],[role='menuitem'],[role='option'],a,li") || best;
  }

  function injectAfterVideoOptions(panel) {
    const existing = document.getElementById("osm-entry");
    if (existing) return true;
    const anchor = findVideoOptionsAnchor();
    if (!anchor || !anchor.parentElement) return false;

    const entry = document.createElement("button");
    entry.id = "osm-entry";
    entry.type = "button";
    entry.textContent = TAB_LABEL;
    entry.setAttribute("aria-controls", "osm-videoopts");
    entry.style.cssText = "display:block;box-sizing:border-box;width:100%;text-align:inherit;margin:6px 0;padding:10px 12px;cursor:pointer;";
    entry.addEventListener("click", function (event) {
      event.preventDefault();
      event.stopPropagation();
      panel.style.display = panel.style.display === "none" ? "block" : "none";
      diag("Osmium entry activated");
    });

    const host = anchor.parentElement;
    host.insertBefore(entry, anchor.nextSibling);
    host.insertBefore(panel, entry.nextSibling);
    diag("entry inserted immediately after Video Options");
    return true;
  }

  function start() {
    if (!document.body || !document.documentElement) {
      setTimeout(start, 50);
      return;
    }
    try {
      const panel = buildPanel();
      const style = document.createElement("style");
      style.textContent =
        "#osm-entry{font:inherit;color:inherit;background:transparent;border:1px solid rgba(128,128,128,.45);border-radius:4px}" +
        "#osm-entry:focus{outline:2px solid currentColor;outline-offset:2px}" +
        "#osm-videoopts{border:1px solid rgba(128,128,128,.35);border-radius:6px}" +
        ".osm-row{display:flex;justify-content:space-between;align-items:center;gap:12px;margin:8px 0}" +
        ".osm-notice{opacity:.8;font-size:.9em}";
      (document.head || document.documentElement).appendChild(style);

      const attempt = () => injectAfterVideoOptions(panel);
      if (attempt()) {
        window.__osmiumVideoOpts = true;
        window.__osmiumVideoOptsBooting = false;
      }
      const observer = new MutationObserver(() => {
        if (attempt()) {
          window.__osmiumVideoOpts = true;
          window.__osmiumVideoOptsBooting = false;
        }
      });
      observer.observe(document.body, { childList: true, subtree: true });
      let retries = 0;
      const retry = setInterval(() => {
        if (attempt() || ++retries >= 120) {
          clearInterval(retry);
          if (retries >= 120) {
            window.__osmiumVideoOptsBooting = false;
            diag("Video Options anchor not found after 30 seconds");
          } else {
            window.__osmiumVideoOpts = true;
            window.__osmiumVideoOptsBooting = false;
          }
        }
      }, 250);
      diag("script initialized; waiting for Settings > General > Video Options");
    } catch (e) {
      window.__osmiumVideoOptsBooting = false;
      diag("initialization failed: " + (e && e.message ? e.message : String(e)));
    }
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", start, { once: true });
    setTimeout(start, 100);
  } else {
    start();
  }
})();