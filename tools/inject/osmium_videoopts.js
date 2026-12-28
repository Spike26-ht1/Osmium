/* Bedrock 26.71: add Osmium as a native data-driven OreUI Settings group. */
(function () {
  "use strict";
  const ROOT = "osmium-settings";
  const TAB = "osmium-video-options";
  const GROUP = "vanilla.menus.settingsGroupQuery";
  const INFO = "vanilla.menus.settingsGroupInfoQuery";
  const ROOT_QUERY = "settings-tabs-groups";
  const GROUP_INFO = 6; // HBUI Settings enum: GroupInfo
  const NAV_ALIAS = "settings-side-menu-item-" + TAB;
  const CONTENT_ALIAS = "settings-" + TAB;
  const FOX = "osmium-fox.png";

  if (window.__osmiumVideoOptsBooting || window.__osmiumVideoOpts) return;
  window.__osmiumVideoOptsBooting = true;
  const log = message => {
    try { window.console && window.console.info && window.console.info("[Osmium UI] " + message); } catch (_) {}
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
              if (!settings.some(item => item && item.id === ROOT)) args[0] = Object.assign({}, args[0], { settings: settings.concat([{ id: ROOT, type: GROUP_INFO }]) });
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

  window.__osmiumInstallSettingsCatalogAdapter = installCatalog;
  const adapter = installCatalog(window.engine);
  log(adapter.installed ? "Settings catalog adapter installed" : "Settings catalog adapter unavailable: " + adapter.reason);

  function byAlias(alias) {
    const nodes = document.querySelectorAll("[data-gamepad-alias]");
    for (const node of nodes) if (node.getAttribute("data-gamepad-alias") === alias) return node;
    return null;
  }
  function foxSprite() {
    const atlas = window.__OSMIUM_ATLAS__ || "", coords = (window.__OSMIUM_SPRITES__ || {})[FOX];
    if (!atlas || !coords) return null;
    const node = document.createElement("span");
    node.id = "osmium-fox-sprite";
    node.setAttribute("aria-hidden", "true");
    node.style.cssText = "display:inline-block;flex:0 0 24px;width:24px;height:24px;background-image:url(" + atlas + ");background-repeat:no-repeat;background-position:-" + coords.x + "px -" + coords.y + "px;background-size:608px 582px;image-rendering:pixelated;";
    return node;
  }
  function applyIcon() {
    const item = byAlias(NAV_ALIAS);
    if (!item || item.querySelector("#osmium-fox-sprite")) return;
    const sprite = foxSprite();
    if (!sprite) return;
    const icon = item.querySelector("img,svg");
    if (icon && icon.parentElement) icon.parentElement.replaceChild(sprite, icon);
    else if (item.firstElementChild) item.firstElementChild.replaceChildren(sprite);
  }
  function makePanel() {
    const root = document.createElement("section");
    root.id = "osmium-videoopts-panel";
    root.style.cssText = "box-sizing:border-box;width:100%;padding:20px 24px;color:inherit;font-family:inherit;";
    const title = document.createElement("h2");
    title.textContent = "Osmium Video Options";
    title.style.cssText = "margin:0 0 12px;font-size:1.25rem;font-weight:600;";
    root.appendChild(title);
    const status = document.createElement("p");
    status.setAttribute("role", "status");
    status.style.cssText = "padding:12px 14px;border:1px solid rgba(255,255,255,.22);border-radius:4px;background:rgba(255,255,255,.06);line-height:1.45;";
    status.textContent = "The Settings catalog entry is active. Native option controls are not connected in this build; no setting changes are being simulated.";
    root.appendChild(status);
    return root;
  }
  let panel = null;
  function refresh() {
    try {
      applyIcon();
      const route = String(window.location && window.location.pathname || "");
      const active = route.indexOf("/oreui-settings/" + TAB) !== -1;
      const content = byAlias(CONTENT_ALIAS);
      if (active && content) {
        if (!panel) panel = makePanel();
        if (panel.parentElement !== content) content.appendChild(panel);
      } else if (panel && panel.parentElement) panel.parentElement.removeChild(panel);
    } catch (error) { log("view update failed: " + (error && error.message ? error.message : String(error))); }
  }
  function start() {
    if (!document.body || !document.head) return;
    try {
      refresh();
      if (typeof MutationObserver === "function") new MutationObserver(refresh).observe(document.body, {
        childList: true, subtree: true, attributes: true,
        attributeFilter: ["data-gamepad-alias", "aria-selected", "aria-current"]
      });
      window.setInterval(refresh, 500);
      window.__osmiumVideoOpts = true;
      window.__osmiumVideoOptsBooting = false;
      log("Settings catalog injection initialized; native option bridge remains pending");
    } catch (error) {
      window.__osmiumVideoOptsBooting = false;
      log("initialization failed: " + (error && error.message ? error.message : String(error)));
    }
  }
  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", start, { once: true });
    window.setTimeout(start, 100);
  } else start();
})();
