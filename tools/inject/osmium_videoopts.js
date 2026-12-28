/* Bedrock 26.71: add Osmium as a native data-driven OreUI Settings group. */
(function () {
  "use strict";
  const ROOT = "osmium-settings";
  const TAB = "osmium-video-options";
  const GROUP = "vanilla.menus.settingsGroupQuery";
  const INFO = "vanilla.menus.settingsGroupInfoQuery";
  const ROOT_QUERY = "settings-tabs-groups";
  const GROUP_INFO = 6;
  const FOX = "osmium-fox.png";
  const OPTION_VALUES = {
    renderScale: [0, 75, 66, 55, 50, 45],
    entityShadows: [0, 1],
    fastLeaves: [0, 1]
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
      if (query === INFO && id === ROOT) return { name: "Osmium", description: "Osmium settings", state: 0 };
      if (query === INFO && id === TAB) return { name: "Osmium Video Options", description: "Osmium video and rendering options.", state: 0 };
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
                args[0] = Object.assign({}, args[0], { settings: settings.concat([{ id: ROOT, type: GROUP_INFO }]) });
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
      if (label === "Osmium Video Options") return node;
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
    if (!item || item.querySelector("#osmium-fox-sprite")) return;
    const sprite = foxSprite();
    if (!sprite) return;
    const icon = item.querySelector("img,svg");
    if (icon && icon.parentElement) icon.parentElement.replaceChild(sprite, icon);
    else if (item.firstElementChild) item.firstElementChild.replaceChildren(sprite);
  }

  let statusNode = null;
  function request(option, value, label) {
    const ok = sendNativeOption(option, value);
    if (statusNode) statusNode.textContent = ok
      ? "Comando enviado para " + label + ". O efeito depende da disponibilidade do recurso nesta build."
      : "Não foi possível enviar o comando nativo. Verifique o log do Osmium.";
  }
  function row(root, labelText, control) {
    const line = document.createElement("div");
    line.style.cssText = "display:flex;gap:12px;align-items:center;justify-content:space-between;padding:12px 0;border-bottom:1px solid rgba(255,255,255,.12);";
    const label = document.createElement("span");
    label.textContent = labelText;
    label.style.cssText = "font-weight:600;";
    line.appendChild(label);
    line.appendChild(control);
    root.appendChild(line);
  }
  function actionButton(label, onClick) {
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = label;
    button.style.cssText = "min-height:38px;padding:6px 12px;margin-left:6px;";
    button.addEventListener("click", onClick);
    return button;
  }
  function makePanel() {
    const root = document.createElement("section");
    root.id = "osmium-videoopts-panel";
    root.style.cssText = "box-sizing:border-box;width:100%;padding:20px 24px;color:inherit;font-family:inherit;";
    const title = document.createElement("h2");
    title.textContent = "Osmium Video Options";
    title.style.cssText = "margin:0 0 12px;font-size:1.25rem;font-weight:600;";
    root.appendChild(title);
    const intro = document.createElement("p");
    intro.textContent = "Controles nativos do Osmium. Cada ação é enviada ao módulo; a aplicação depende das verificações de compatibilidade da build.";
    intro.style.cssText = "margin:0 0 14px;line-height:1.45;opacity:.82;";
    root.appendChild(intro);

    const scale = document.createElement("select");
    scale.style.cssText = "min-width:145px;min-height:38px;padding:4px 8px;";
    const placeholder = document.createElement("option");
    placeholder.value = "";
    placeholder.textContent = "Selecionar escala";
    placeholder.selected = true;
    scale.appendChild(placeholder);
    [[0, "Native"], [75, "75%"], [66, "66%"], [55, "55%"], [50, "50%"], [45, "45%"]].forEach(([value, label]) => {
      const option = document.createElement("option");
      option.value = String(value);
      option.textContent = label;
      scale.appendChild(option);
    });
    scale.addEventListener("change", () => {
      if (scale.value !== "") request("renderScale", Number(scale.value), "Render Scale " + scale.options[scale.selectedIndex].text);
      scale.value = "";
    });
    row(root, "Render Scale", scale);

    const shadows = document.createElement("div");
    shadows.appendChild(actionButton("Enable", () => request("entityShadows", 1, "Entity Shadows: enabled")));
    shadows.appendChild(actionButton("Disable", () => request("entityShadows", 0, "Entity Shadows: disabled")));
    row(root, "Entity Shadows", shadows);

    const leaves = document.createElement("div");
    leaves.appendChild(actionButton("Enable", () => request("fastLeaves", 1, "Fast Leaves: enabled")));
    leaves.appendChild(actionButton("Disable", () => request("fastLeaves", 0, "Fast Leaves: disabled")));
    row(root, "Fast Leaves", leaves);

    statusNode = document.createElement("p");
    statusNode.id = "osmium-videoopts-status";
    statusNode.setAttribute("role", "status");
    statusNode.style.cssText = "margin:16px 0 0;padding:12px 14px;border:1px solid rgba(255,255,255,.22);border-radius:4px;background:rgba(255,255,255,.06);line-height:1.45;";
    statusNode.textContent = "Estado atual não sincronizado. Escolha uma ação explícita; o Osmium não presume os valores salvos.";
    root.appendChild(statusNode);
    return root;
  }

  let panel = null;
  function refresh() {
    try {
      applyIcon();
      const route = String(window.location && window.location.pathname || "");
      const active = route.indexOf("/oreui-settings/" + TAB) !== -1;
      const content = settingsContent();
      if (active && content) {
        if (!panel) panel = makePanel();
        if (panel.parentElement !== content) content.appendChild(panel);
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
