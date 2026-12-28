/* Bedrock 26.71: add Osmium as a native data-driven OreUI Settings group. */
(function () {
  "use strict";
  const ROOT = "osmium-options-group";
  const TAB = "osmium-options";
  const GROUP = "vanilla.menus.settingsGroupQuery";
  const INFO = "vanilla.menus.settingsGroupInfoQuery";
  const ROOT_QUERY = "settings-tabs-groups";
  const GROUP_INFO = 6;
  const FOX = "osmium-fox.png";
  const OPTION_VALUES = {
    vsync: [-1, 0, 1], showFps: [0, 1], entityShadows: [0, 1], fpsCorner: [0, 1, 2, 3],
    fpsCap: [0, 30, 45, 60, 90, 120], guiScale: [85, 100, 115, 130],
    anisotropy: [0, 1, 2, 4, 8, 16], lighterMipmap: [0, 1],
    renderScale: [0, 75, 66, 55, 50, 45], pauseCap: [0, 15, 30, 45],
    entityDistance: [0, 48, 24], entityShadows: [0, 1], entityOcclusion: [0, 1],
    fastLeaves: [0, 1], caveCulling: [0, 1], beaconRadius: [0, 16, 32, 48]
  };

  if (window.__osmiumVideoOptsBooting || window.__osmiumVideoOpts) return;
  window.__osmiumVideoOptsBooting = true;
  const log = message => {
    try { if (window.console && typeof window.console.info === "function") window.console.info("[Osmium UI] " + message); } catch (_) {}
  };

  function installCatalog(engine) {
    if (!engine || typeof engine.on !== "function" || typeof engine.off !== "function" || typeof engine.trigger !== "function")
      return { installed: false, reason: "engine event API unavailable" };
    if (engine.__osmiumSettingsCatalogAdapter) return { installed: true, duplicate: true };
    const on = engine.on, off = engine.off, trigger = engine.trigger;
    const subscriptions = new Map(), wrappers = new WeakMap();
    const sub = "query:subscribe/", ready = "query:subscribed/", update = "query:updated/";
    const idOf = (event, prefix) => typeof event === "string" && event.indexOf(prefix) === 0 ? event.slice(prefix.length) : null;
    const key = String;

    function fake(query, args) {
      const id = args.length ? key(args[0]) : "";
      if (query === INFO && id === ROOT) return { name: "", description: "", state: 0 };
      if (query === INFO && id === TAB) return { name: "Osmium Options", description: "Osmium mod settings.", state: 0 };
      if (query === GROUP && id === ROOT) return { settings: [{ id: TAB, type: GROUP_INFO }] };
      if (query === GROUP && id === TAB) return { settings: [] };
      return null;
    }

    try {
      engine.on = function (event, callback) {
        const id = idOf(event, ready) !== null ? idOf(event, ready) : idOf(event, update);
        if (id === null || typeof callback !== "function") return on.apply(this, arguments);
        let byEvent = wrappers.get(callback);
        if (!byEvent) { byEvent = new Map(); wrappers.set(callback, byEvent); }
        let wrapped = byEvent.get(event);
        if (!wrapped) {
          wrapped = function () {
            const args = Array.prototype.slice.call(arguments), query = subscriptions.get(key(id));
            if (query && query.name === GROUP && query.args[0] === ROOT_QUERY && args[0] && Array.isArray(args[0].settings)) {
              const settings = args[0].settings;
              if (!settings.some(item => item && item.id === ROOT)) {
                const ordered = settings.slice();
                const videoIndex = ordered.findIndex(item => item && item.id === "video");
                ordered.splice(videoIndex >= 0 ? videoIndex + 1 : ordered.length, 0, { id: ROOT, type: GROUP_INFO });
                args[0] = Object.assign({}, args[0], { settings: ordered });
              }
            }
            return callback.apply(this, args);
          };
          byEvent.set(event, wrapped);
        }
        return on.call(this, event, wrapped);
      };
      engine.off = function (event, callback) {
        const byEvent = typeof callback === "function" ? wrappers.get(callback) : null;
        const wrapped = byEvent && byEvent.get(event);
        if (wrapped) { byEvent.delete(event); return off.call(this, event, wrapped); }
        return off.apply(this, arguments);
      };
      engine.trigger = function (event) {
        const args = Array.prototype.slice.call(arguments, 1);
        if (typeof event === "string" && event.indexOf(sub) === 0 && args.length) {
          const name = event.slice(sub.length), id = key(args[0]), queryArgs = args.slice(1);
          subscriptions.set(id, { name, args: queryArgs });
          const data = fake(name, queryArgs);
          if (data !== null) { trigger.call(this, ready + id, data); return undefined; }
        } else if (event === "query:unsubscribe" && args.length) subscriptions.delete(key(args[0]));
        return trigger.apply(this, [event].concat(args));
      };
      Object.defineProperty(engine, "__osmiumSettingsCatalogAdapter", { value: true });
      return { installed: true };
    } catch (error) {
      try { engine.on = on; engine.off = off; engine.trigger = trigger; } catch (_) {}
      return { installed: false, reason: error && error.message ? error.message : String(error) };
    }
  }

  function sendNativeOption(option, value) {
    const allowed = OPTION_VALUES[option];
    const numeric = Number(value);
    const engine = window.engine;
    if (!allowed || allowed.indexOf(numeric) === -1 || !engine || typeof engine.trigger !== "function") return false;
    try {
      engine.trigger("osmium:set:" + option + ":" + numeric);
      return true;
    } catch (error) {
      log("native option dispatch failed: " + (error && error.message ? error.message : String(error)));
      return false;
    }
  }
  window.__osmiumInstallSettingsCatalogAdapter = installCatalog;
  window.__osmiumSendOption = sendNativeOption;

  // Selectors verified against the Bedrock 26.71 HBUI bundle:
  // Im/ListItem root in the Settings sidebar and Qpe's content root.
  const NAV_ITEM_SELECTOR = ".c564453585834147ee4f";
  const SETTINGS_CONTENT_SELECTOR = ".d338e4afd1aa1a084129";
  function navigationItem() {
    const nodes = document.querySelectorAll(NAV_ITEM_SELECTOR);
    for (const node of nodes) {
      const label = String(node.textContent || "").replace(/\s+/g, " ").trim();
      if (label === "Osmium Options") return node;
    }
    return null;
  }
  function settingsContent() {
    return document.querySelector(SETTINGS_CONTENT_SELECTOR);
  }
  function foxSprite() {
    const atlas = window.__OSMIUM_ATLAS__ || "", coords = (window.__OSMIUM_SPRITES__ || {})[FOX];
    if (!atlas || !coords || coords.width !== 24 || coords.height !== 24) return null;
    const node = document.createElement("span");
    node.id = "osmium-fox-sprite";
    node.setAttribute("aria-hidden", "true");
    node.style.cssText = "display:inline-block;flex:0 0 24px;width:24px;height:24px;background-image:url(" + atlas + ");background-repeat:no-repeat;background-position:-" + coords.x + "px -" + coords.y + "px;background-size:608px 582px;image-rendering:pixelated;";
    return node;
  }
  function applyIcon() {
    const item = navigationItem();
    if (!item || item.querySelector("#osmium-fox-sprite")) return false;
    const sprite = foxSprite();
    if (!sprite) return false;
    // HBUI 26.71 renders category art through a custom image component, not img/svg.
    const host = item.querySelector(".e17f6a4a953c3cf5fe2b");
    const image = host && host.firstElementChild;
    if (!host || !image) return false;
    image.replaceWith(sprite);
    host.style.display = "flex";
    host.style.alignItems = "center";
    host.style.justifyContent = "center";
    log("fox sprite applied to Osmium Options navigation item");
    return true;
  }

  let statusNode = null;
  let activeGroup = "General";
  function request(option, value, label) {
    const ok = sendNativeOption(option, value);
    if (statusNode) statusNode.textContent = ok
      ? "Alteração enviada: " + label + ". A disponibilidade depende dos recursos ativos nesta build."
      : "Falha ao enviar " + label + ". Consulte osmium.log.";
  }
  function row(root, labelText, control) {
    const line = document.createElement("div");
    line.style.cssText = "display:flex;gap:12px;align-items:center;justify-content:space-between;padding:12px 0;border-bottom:1px solid rgba(255,255,255,.12);";
    const label = document.createElement("span");
    label.textContent = labelText;
    label.style.cssText = "font-weight:600;flex:1;min-width:0;";
    line.appendChild(label);
    line.appendChild(control);
    root.appendChild(line);
  }
  function selectControl(option, values, current, label) {
    const select = document.createElement("select");
    select.style.cssText = "min-width:150px;max-width:48%;min-height:38px;padding:4px 8px;background:rgba(90,90,90,.22);color:inherit;";
    const placeholder = document.createElement("option");
    placeholder.value = "";
    placeholder.textContent = "Select...";
    placeholder.selected = true;
    select.appendChild(placeholder);
    values.forEach(([value, text]) => {
      const item = document.createElement("option");
      item.value = String(value);
      item.textContent = text;
       select.appendChild(item);
    });
    select.addEventListener("change", () => {
      if (select.value !== "") request(option, Number(select.value), label + ": " + select.options[select.selectedIndex].text);
    });
    return select;
  }
  function toggleControl(option, label) {
    const wrap = document.createElement("label");
    wrap.style.cssText = "display:flex;align-items:center;gap:8px;min-height:38px;";
    const input = document.createElement("input");
    input.type = "checkbox";
    input.indeterminate = true;
    input.addEventListener("change", () => {
      input.indeterminate = false;
      state.textContent = input.checked ? "On" : "Off";
      request(option, input.checked ? 1 : 0, label + (input.checked ? ": enabled" : ": disabled"));
    });
    const state = document.createElement("span");
    state.textContent = "Not loaded";
    wrap.appendChild(input);
    wrap.appendChild(state);
    return wrap;
  }
  function addSelect(root, title, option, values, current) { row(root, title, selectControl(option, values, current, title)); }
  function addToggle(root, title, option) { row(root, title, toggleControl(option, title)); }
  function makeGroupContent(name) {
    const body = document.createElement("div");
    body.style.cssText = "padding:4px 0 16px;min-width:0;";
    if (name === "General") {
      addSelect(body, "VSync", "vsync", [[-1,"Native"],[0,"Off"],[1,"On"]], -1);
      addToggle(body, "Show FPS", "showFps");
      addToggle(body, "Entity Shadows", "entityShadows");
      addSelect(body, "FPS Position", "fpsCorner", [[0,"Top left"],[1,"Top right"],[2,"Bottom left"],[3,"Bottom right"]], 0);
      addSelect(body, "FPS Limit", "fpsCap", [[0,"Native"],[30,"30"],[45,"45"],[60,"60"],[90,"90"],[120,"120"]], 0);
      addSelect(body, "GUI Scale", "guiScale", [[85,"85%"],[100,"100%"],[115,"115%"],[130,"130%"]], 100);
    } else if (name === "Quality") {
      addSelect(body, "Anisotropy Cap", "anisotropy", [[0,"Native"],[1,"1x"],[2,"2x"],[4,"4x"],[8,"8x"],[16,"16x"]], 0);
      addToggle(body, "Lighter Mipmap Filter", "lighterMipmap");
      addSelect(body, "Render Scale", "renderScale", [[0,"Native"],[75,"75%"],[66,"66%"],[55,"55%"],[50,"50%"],[45,"45%"]], 0);
    } else if (name === "Performance") {
      addSelect(body, "Dynamic FPS (Pause)", "pauseCap", [[0,"Native"],[15,"15"],[30,"30"],[45,"45"]], 0);
      addSelect(body, "Entity View Distance", "entityDistance", [[0,"Vanilla"],[48,"48 blocks"],[24,"24 blocks"]], 0);
      addToggle(body, "Entity Culling", "entityOcclusion");
      addToggle(body, "Fast Leaves", "fastLeaves");
      addToggle(body, "Cave Culling (Experimental)", "caveCulling");
    } else if (name === "Advanced") {
      addSelect(body, "Beacon Beam Distance", "beaconRadius", [[0,"Vanilla"],[16,"16 blocks"],[32,"32 blocks"],[48,"48 blocks"]], 0);
      const note = document.createElement("p");
      note.textContent = "Experimental and diagnostic features remain subject to the native compatibility gates. Release diagnostics are disabled.";
      note.style.cssText = "line-height:1.5;opacity:.78;padding:12px 0;";
      body.appendChild(note);
    } else {
      const about = document.createElement("div");
      about.style.cssText = "padding:16px 0;line-height:1.7;";
      about.textContent = "Osmium 1.1.0\nMinecraft Bedrock 26.71\nAndroid ARM64";
      body.appendChild(about);
    }
    return body;
  }
  function makePanel() {
    const root = document.createElement("section");
    root.id = "osmium-options-panel";
    root.style.cssText = "position:relative;z-index:2;box-sizing:border-box;width:100%;min-height:420px;margin-top:12px;padding:20px 24px;color:inherit;font-family:inherit;overflow:auto;background:rgba(30,30,30,.96);";
    const title = document.createElement("h2");
    title.textContent = "Osmium Options";
    title.style.cssText = "margin:0 0 8px;font-size:1.35rem;font-weight:700;";
    root.appendChild(title);
    const intro = document.createElement("p");
    intro.textContent = "Configure as opções do Osmium por categoria. Os valores salvos ainda não são sincronizados; escolha explicitamente cada controle.";
    intro.style.cssText = "margin:0 0 16px;line-height:1.45;opacity:.82;";
    root.appendChild(intro);
    const layout = document.createElement("div");
    layout.style.cssText = "display:flex;gap:18px;align-items:flex-start;min-width:0;";
    const nav = document.createElement("nav");
    nav.setAttribute("aria-label", "Osmium option groups");
    nav.style.cssText = "display:flex;flex-direction:column;gap:6px;flex:0 0 160px;max-width:34%;";
    const content = document.createElement("div");
    content.id = "osmium-options-group-content";
    content.style.cssText = "flex:1;min-width:0;";
    const names = ["General","Quality","Performance","Advanced","About"];
    function showGroup(name) {
      activeGroup = name;
      content.replaceChildren(makeGroupContent(name));
      Array.from(nav.children).forEach(button => {
        const selected = button.textContent === name;
        button.setAttribute("aria-pressed", selected ? "true" : "false");
        button.style.cssText = "min-height:42px;padding:8px 12px;text-align:left;border:1px solid rgba(255,255,255,.18);border-radius:4px;background:" + (selected ? "rgba(80,150,210,.32)" : "rgba(255,255,255,.06)") + ";color:inherit;";
      });
    }
    names.forEach(name => {
      const button = document.createElement("button");
      button.type = "button";
      button.textContent = name;
      button.addEventListener("click", () => showGroup(name));
      nav.appendChild(button);
    });
    layout.appendChild(nav);
    layout.appendChild(content);
    root.appendChild(layout);
    statusNode = document.createElement("p");
    statusNode.id = "osmium-options-status";
    statusNode.setAttribute("role", "status");
    statusNode.style.cssText = "margin:16px 0 0;padding:10px 12px;border:1px solid rgba(255,255,255,.18);border-radius:4px;background:rgba(255,255,255,.05);line-height:1.45;";
    statusNode.textContent = "Escolha uma opção para enviar a alteração ao Osmium.";
    root.appendChild(statusNode);
    showGroup(activeGroup);
    return root;
  }
  let panel = null;
  function refresh() {
    try {
      applyIcon();
      // HBUI owns navigation through its internal router; window.location remains
      // ui://./hbui/index.html and therefore cannot identify the selected Settings tab.
      const content = settingsContent();
      const contentText = content ? String(content.textContent || "").replace(/\\s+/g, " ").trim() : "";
      const active = contentText.indexOf("Osmium Options") !== -1 &&
        contentText.indexOf("Osmium mod settings.") !== -1;
      if (active && content) {
        if (!panel) panel = makePanel();
        if (panel.parentElement !== content) content.appendChild(panel);
        if (panel.style.display !== "block") panel.style.display = "block";
      } else if (panel && panel.parentElement) {
        panel.parentElement.removeChild(panel);
        statusNode = null;
      }
    } catch (error) { log("view update failed: " + (error && error.message ? error.message : String(error))); }
  }

  let retries = 0, started = false;
  function startWhenReady() {
    if (started) return;
    if (!document.body || !document.head || !window.engine) {
      if (++retries <= 600) window.setTimeout(startWhenReady, 50);
      else {
        window.__osmiumVideoOptsBooting = false;
        log("startup timed out waiting for document or engine bindings");
      }
      return;
    }
    const adapter = installCatalog(window.engine);
    if (!adapter.installed) {
      if (++retries <= 600) window.setTimeout(startWhenReady, 50);
      else {
        window.__osmiumVideoOptsBooting = false;
        log("catalog adapter unavailable: " + adapter.reason);
      }
      return;
    }
    started = true;
    try {
      refresh();
      if (typeof MutationObserver === "function") new MutationObserver(refresh).observe(document.body, {
        childList: true, subtree: true, attributes: true,
        attributeFilter: ["aria-selected", "aria-current"]
      });
      window.setInterval(refresh, 500);
      window.__osmiumVideoOpts = true;
      window.__osmiumVideoOptsBooting = false;
      log("Settings catalog and native option controls initialized");
    } catch (error) {
      window.__osmiumVideoOptsBooting = false;
      log("initialization failed: " + (error && error.message ? error.message : String(error)));
    }
  }
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", startWhenReady, { once: true });
  window.setTimeout(startWhenReady, 0);
})();
