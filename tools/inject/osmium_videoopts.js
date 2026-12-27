/* Osmium Video Options - injetado na view hbui via cohtml (ViewImpl::AddInitialScript).
 * Status: lógica de painel validada por teste; seletores de DOM da sidebar NÃO validados no device.
 * Bridge: window.engine (cohtml). Canal nativo IEventHandler ainda não implementado (ver docs).
 */
(function () {
  "use strict";
  if (window.__osmiumVideoOpts) return;
  window.__osmiumVideoOpts = true;

  const TAB_LABEL = "Osmium Video Options";
  const ATLAS = window.__OSMIUM_ATLAS__ || ""; // data:image/png;base64,... injetado pelo build
  const SPRITES = window.__OSMIUM_SPRITES__ || {}; // coords do atlas oficial (atlas.json)

  // Estado local. Fonte da verdade = nativo (options.txt). Atualizado via engine.on.
  const state = { vsync: 0, renderScale: 100, entityShadows: true, fastLeaves: false };
  const OPTIONS = [
    { key: "renderScale", label: "Render Scale", type: "dropdown", values: [100, 75, 66, 55, 50, 45] },
    { key: "entityShadows", label: "Entity Shadows", type: "toggle" },
    { key: "fastLeaves", label: "Fast Leaves", type: "toggle" },
  ];

  function send(name, payload) {
    if (window.engine && typeof window.engine.trigger === "function") {
      window.engine.trigger(name, JSON.stringify(payload || {}));
    }
  }

  function spriteStyle(name, scale) {
    const s = SPRITES[name];
    if (!s || !ATLAS) return "";
    return `background-image:url(${ATLAS});background-position:-${s.x * scale}px -${s.y * scale}px;` +
      `width:${s.width * scale}px;height:${s.height * scale}px;`;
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

  // Estado vindo do nativo: JSON com as chaves acima.
  window.__osmiumApplyState = function (json) {
    try {
      const data = typeof json === "string" ? JSON.parse(json) : json;
      Object.keys(state).forEach(k => { if (k in data) state[k] = data[k]; });
    } catch (e) { /* ignorar payload inválido */ }
  };

  if (window.engine && typeof window.engine.on === "function") {
    window.engine.on("osmium:state", window.__osmiumApplyState);
    send("osmium:get");
  }

  // Inserção na sidebar: heurística NÃO validada. Procura um item de aba existente e clona.
  function findSidebarItem() {
    const candidates = document.querySelectorAll("button, [role='tab'], [role='option'], li, a");
    for (const el of candidates) {
      const t = (el.textContent || "").trim();
      if (t === "Video" || t === "Vídeo" || t === "Graphics" || t === "Gráficos") return el;
    }
    return null;
  }

  function injectTab() {
    if (document.getElementById("osm-tab")) return true;
    const base = findSidebarItem();
    if (!base || !base.parentElement) return false;
    const tab = base.cloneNode(true);
    tab.id = "osm-tab";
    tab.textContent = TAB_LABEL;
    tab.addEventListener("click", (ev) => {
      ev.stopPropagation();
      panel.style.display = "block";
    });
    base.parentElement.insertBefore(tab, base.nextSibling);
    return true;
  }

  const panel = buildPanel();
  const style = document.createElement("style");
  style.textContent = ".osm-row{display:flex;justify-content:space-between;align-items:center;margin:8px 0;}" +
    ".osm-toggle{min-width:48px;}";
  document.head.appendChild(style);
  document.body.appendChild(panel);

  // Reinjeta a aba quando a sidebar re-renderiza (o jogo recria o DOM ao navegar).
  const obs = new MutationObserver(() => { injectTab(); });
  obs.observe(document.body, { childList: true, subtree: true });
  injectTab();
})();
