/* Osmium Video Options - injetado na view hbui via cohtml (ViewImpl::AddInitialScript).
 * Status: lógica de painel validada por teste; seletores de DOM da sidebar NÃO validados no device.
 * Bridge: window.engine (cohtml). Canal nativo IEventHandler ainda não implementado (ver docs).
 */
(function () {
  "use strict";
  if (window.__osmiumVideoOptsBooting || window.__osmiumVideoOpts) return;
  window.__osmiumVideoOptsBooting = true;

  const TAB_LABEL = "Osmium Video Options";
  const ATLAS = window.__OSMIUM_ATLAS__ || "";
  const SPRITES = window.__OSMIUM_SPRITES__ || {};

  const state = { vsync: 0, renderScale: 100, entityShadows: true, fastLeaves: false };
  const OPTIONS = [
    { key: "renderScale", label: "Render Scale", type: "dropdown", values: [100, 75, 66, 55, 50, 45] },
    { key: "entityShadows", label: "Entity Shadows", type: "toggle" },
    { key: "fastLeaves", label: "Fast Leaves", type: "toggle" },
  ];

  function diag(message) {
    try { if (window.console && console.info) console.info("[Osmium UI] " + message); } catch (_) {}
  }

  function send(name, payload) {
    if (window.engine && typeof window.engine.trigger === "function") {
      window.engine.trigger(name, JSON.stringify(payload || {}));
    }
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
      b.textContent = state[opt.key] ? "I" : "O";
      b.onclick = () => {
        state[opt.key] = !state[opt.key];
        b.textContent = state[opt.key] ? "I" : "O";
        send("osmium:set", { key: opt.key, value: state[opt.key] });
      };
      row.appendChild(b);
    } else if (opt.type === "dropdown") {
      const sel = document.createElement("select");
      sel.className = "osm-dropdown";
      opt.values.forEach(v => {
        const o = document.createElement("option");
        o.value = v; o.textContent = v + "%";
        if (state[opt.key] === v) o.selected = true;
        sel.appendChild(o);
      });
      sel.onchange = () => {
        state[opt.key] = Number(sel.value);
        send("osmium:set", { key: opt.key, value: state[opt.key] });
      };
      row.appendChild(sel);
    }
    return row;
  }

  function buildPanel() {
    const panel = document.createElement("div");
    panel.id = "osm-videoopts";
    panel.style.cssText = "display:none;padding:16px;";
    const title = document.createElement("h2");
    title.textContent = TAB_LABEL;
    panel.appendChild(title);
    OPTIONS.forEach(o => panel.appendChild(buildRow(o)));
    return panel;
  }

  function findSidebarItem() {
    const candidates = document.querySelectorAll("button,[role='tab'],[role='option'],[role='button'],li,a");
    for (const el of candidates) {
      const t = (el.textContent || "").replace(/\\s+/g, " ").trim().toLocaleLowerCase();
      if (t === "video" || t === "vídeo" || t === "graphics" || t === "gráficos") return el;
    }
    return null;
  }

  function injectTab(panel) {
    if (document.getElementById("osm-tab")) return true;
    const base = findSidebarItem();
    if (!base || !base.parentElement) return false;
    const tab = base.cloneNode(true);
    tab.id = "osm-tab";
    tab.textContent = TAB_LABEL;
    tab.addEventListener("click", ev => {
      ev.preventDefault();
      ev.stopPropagation();
      document.querySelectorAll("#osm-videoopts").forEach(node => { node.style.display = "block"; });
      panel.style.display = "block";
      diag("tab click handled");
    });
    base.parentElement.insertBefore(tab, base.nextSibling);
    diag("tab inserted beside Video/Graphics navigation item");
    return true;
  }

  function start() {
    if (!document.head || !document.body) {
      setTimeout(start, 50);
      return;
    }
    try {
      const panel = buildPanel();
      const style = document.createElement("style");
      style.textContent =
        ".osm-row{display:flex;justify-content:space-between;align-items:center;margin:8px 0;}" +
        ".osm-toggle{min-width:48px;}";
      document.head.appendChild(style);
      document.body.appendChild(panel);

      window.__osmiumApplyState = function (json) {
        try {
          const data = typeof json === "string" ? JSON.parse(json) : json;
          Object.keys(state).forEach(k => { if (k in data) state[k] = data[k]; });
        } catch (e) { diag("invalid state payload"); }
      };
      if (window.engine && typeof window.engine.on === "function") {
        window.engine.on("osmium:state", window.__osmiumApplyState);
        send("osmium:get");
      }

      const attempt = () => injectTab(panel);
      attempt();
      const observer = new MutationObserver(attempt);
      observer.observe(document.body, { childList: true, subtree: true });
      let retries = 0;
      const retry = setInterval(() => {
        if (attempt() || ++retries >= 80) {
          clearInterval(retry);
          if (retries >= 80) diag("navigation item not found after 20 seconds");
        }
      }, 250);

      window.__osmiumVideoOpts = true;
      window.__osmiumVideoOptsBooting = false;
      diag("script initialized; DOM ready");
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
