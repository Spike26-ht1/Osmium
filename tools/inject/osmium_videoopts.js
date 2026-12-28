/*
 * Osmium Options for Minecraft Bedrock 26.71.
 * Uses the real HBUI SettingsGroupInfo/SettingsGroupQuery and typed setting queries.
 * No separately injected settings panel or pathname-based navigation.
 */
(function () {
  "use strict";

  const ROOT = "osmium-options-group";
  const TAB = "osmium-options";
  const GROUP_QUERY = "vanilla.menus.settingsGroupQuery";
  const INFO_QUERY = "vanilla.menus.settingsGroupInfoQuery";
  const NUMBER_QUERY = "vanilla.menus.settingsNumberQuery";
  const BOOLEAN_QUERY = "vanilla.menus.settingsBooleanQuery";
  const OPTION_QUERY = "vanilla.menus.settingsOptionQuery";
  const TEXT_QUERY = "vanilla.menus.settingsTextQuery";
  const SETTINGS_ROOT_QUERY = "settings-tabs-groups";
  const GROUP_INFO = 6;
  const BOOLEAN = 1;
  const OPTION = 3;
  const TEXT = 5;
  const BUILD_VERSION = "1.2";
  const BUILD_CHANNEL = "Alpha";
  const COMMAND_GROUP = "vanilla_menus_update_settings";

  if (window.__osmiumOreUiStarted) return;
  window.__osmiumOreUiStarted = true;

  const log = message => {
    try {
      if (window.console && typeof window.console.info === "function")
        window.console.info("[Osmium UI] " + message);
    } catch (_) {}
  };

  const definitions = {
    vsync: { id:"osmium.vsync", key:"vsync", type:OPTION, command:"updateOption", event:"vsync",
      name:"VSync", description:"Native VSync override.", options:[[-1,"Native"],[0,"Off"],[1,"On"]], capability:"vsync" },
    showFps: { id:"osmium.showFps", key:"showFps", type:BOOLEAN, command:"updateBoolean", event:"showFps",
      name:"Show FPS", description:"Display the Osmium FPS counter." },
    entityShadows: { id:"osmium.entityShadows", key:"entityShadows", type:BOOLEAN, command:"updateBoolean", event:"entityShadows",
      name:"Entity Shadows", description:"Enable or disable entity shadows." },
    fpsCorner: { id:"osmium.fpsCorner", key:"fpsCorner", type:OPTION, command:"updateOption", event:"fpsCorner",
      name:"FPS Position", description:"Position of the Osmium FPS counter.",
      options:[[0,"Top left"],[1,"Top right"],[2,"Bottom left"],[3,"Bottom right"]] },
    fpsCap: { id:"osmium.fpsCap", key:"fpsCap", type:OPTION, command:"updateOption", event:"fpsCap",
      name:"FPS Limit", description:"Frame-rate limit for the Osmium counter and pacing.",
      options:[[0,"Native"],[30,"30 FPS"],[45,"45 FPS"],[60,"60 FPS"],[90,"90 FPS"],[120,"120 FPS"]] },
    guiScale: { id:"osmium.guiScale", key:"guiScale", type:OPTION, command:"updateOption", event:"guiScale",
      name:"GUI Scale", description:"Scale of the Osmium overlay interface.",
      options:[[85,"85%"],[100,"100%"],[115,"115%"],[130,"130%"]] },
    anisotropy: { id:"osmium.anisotropy", key:"anisotropy", type:OPTION, command:"updateOption", event:"anisotropy",
      name:"Anisotropy Cap", description:"Texture anisotropic filtering cap.", capability:"quality",
      options:[[0,"Native"],[1,"1x"],[2,"2x"],[4,"4x"],[8,"8x"],[16,"16x"]] },
    lighterMipmap: { id:"osmium.lighterMipmap", key:"lighterMipmap", type:BOOLEAN, command:"updateBoolean", event:"lighterMipmap",
      name:"Lighter Mipmap Filter", description:"Use the lighter mipmap filtering path.", capability:"quality" },
    renderScale: { id:"osmium.renderScale", key:"renderScale", type:OPTION, command:"updateOption", event:"renderScale",
      name:"Render Scale", description:"Internal render resolution. Changes require a compatible render surface.", capability:"renderScale",
      options:[[0,"100% (Native)"],[75,"75%"],[66,"66%"],[55,"55%"],[50,"50%"],[45,"45%"]] },
    pauseCap: { id:"osmium.pauseCap", key:"pauseCap", type:OPTION, command:"updateOption", event:"pauseCap",
      name:"Dynamic FPS (Pause)", description:"Frame-rate cap while the game is paused.",
      options:[[0,"Native"],[15,"15 FPS"],[30,"30 FPS"],[45,"45 FPS"]] },
    entityDistance: { id:"osmium.entityDistance", key:"entityDistance", type:OPTION, command:"updateOption", event:"entityDistance",
      name:"Entity View Distance", description:"Osmium entity and block-entity distance override.", capability:"entityDistance",
      options:[[0,"Vanilla"],[48,"48 blocks"],[24,"24 blocks"]] },
    entityOcclusion: { id:"osmium.entityOcclusion", key:"entityOcclusion", type:BOOLEAN, command:"updateBoolean", event:"entityOcclusion",
      name:"Entity Culling", description:"Enable the entity-occlusion policy." },
    fastLeaves: { id:"osmium.fastLeaves", key:"fastLeaves", type:BOOLEAN, command:"updateBoolean", event:"fastLeaves",
      name:"Fast Leaves", description:"Use the experimental fast-leaves chunk path." },
    caveCulling: { id:"osmium.caveCulling", key:"caveCulling", type:BOOLEAN, command:"updateBoolean", event:"caveCulling",
      name:"Cave Culling", description:"Experimental occlusion-only cave culling. Protected camera modes remain unchanged.", capability:"caveCulling" },
    beaconRadius: { id:"osmium.beaconRadius", key:"beaconRadius", type:OPTION, command:"updateOption", event:"beaconRadius",
      name:"Beacon Beam Distance", description:"Maximum distance for beacon beam rendering.", capability:"beaconRadius",
      options:[[0,"Vanilla"],[16,"16 blocks"],[32,"32 blocks"],[48,"48 blocks"]] }
  };

  const groups = [
    { id:"osmium-general", name:"General", description:"Core Osmium settings.", settings:["vsync","showFps","entityShadows","fpsCorner","fpsCap","guiScale"] },
    { id:"osmium-quality", name:"Quality", description:"Image quality and render resolution.", settings:["anisotropy","lighterMipmap","renderScale"] },
    { id:"osmium-performance", name:"Performance", description:"Performance-oriented rendering controls.", settings:["pauseCap","entityDistance","entityOcclusion","fastLeaves","caveCulling"] },
    { id:"osmium-advanced", name:"Advanced", description:"Advanced and capability-gated settings.", settings:["beaconRadius"] },
    { id:"osmium-about", name:"About", description:"Osmium build information, credits and community links.", settings:["aboutCard"] }
  ];
  const ABOUT_TITLE = "Osmium " + BUILD_VERSION + " · " + BUILD_CHANNEL;
  const about = {
    aboutCard:{id:"osmium.about.card",name:ABOUT_TITLE,description:"Minecraft Bedrock 26.71 · Android ARM64 · MIT License · Developed by Spike26."}
  };
  const settingById = Object.create(null);
  for (const key of Object.keys(definitions)) settingById[definitions[key].id] = definitions[key];
  const aboutById = Object.create(null);
  for (const key of Object.keys(about)) aboutById[about[key].id] = about[key];

  const values = {
    vsync:-1, showFps:0, entityShadows:1, fpsCorner:0, fpsCap:0, guiScale:100,
    anisotropy:0, lighterMipmap:0, renderScale:0, pauseCap:0, entityDistance:0,
    entityOcclusion:1, fastLeaves:0, caveCulling:0, beaconRadius:0
  };
  let stateReady = false;
  let nativeBridgeReady = false;
  let capabilities = {
    vsync:false, quality:false, renderScale:false, entityDistance:false,
    caveCulling:false, beaconRadius:false
  };
  let commandProxyInstalled = false;

  const subscriptions = new Map();
  const wrappedCallbacks = new WeakMap();
  const proxiedRegistries = new WeakMap();
  const proxiedGroups = new WeakMap();
  const proxiedEntries = new WeakMap();
  const wrappedMethods = new WeakMap();
  const subscribePrefix = "query:subscribe/";
  const subscribedPrefix = "query:subscribed/";
  const updatedPrefix = "query:updated/";
  const idOf = (event, prefix) =>
    typeof event === "string" && event.indexOf(prefix) === 0
      ? event.slice(prefix.length) : null;
  const keyOf = value => String(value);

  function installCommandProxy() {
    const descriptor = Object.getOwnPropertyDescriptor(window, "__commands__");
    if (descriptor && descriptor.configurable === false) {
      log("command registry property is non-configurable; native settings commands cannot be intercepted safely");
      return false;
    }

    let backing = descriptor
      ? (typeof descriptor.get === "function" ? descriptor.get.call(window) : descriptor.value)
      : undefined;
    const originalGet = descriptor && descriptor.get;
    const originalSet = descriptor && descriptor.set;

    Object.defineProperty(window, "__commands__", {
      configurable: true,
      enumerable: descriptor ? descriptor.enumerable : true,
      get() {
        const current = typeof originalGet === "function" ? originalGet.call(window) : backing;
        return proxyRegistry(current);
      },
      set(value) {
        if (typeof originalSet === "function") originalSet.call(window, value);
        else backing = value;
      }
    });
    commandProxyInstalled = true;
    log("native Settings command registry interception installed");
    return true;
  }

  function wrapCommand(entry, method) {
    if (!entry || typeof entry !== "object") return entry;
    let methods = wrappedMethods.get(entry);
    if (!methods) { methods = new Map(); wrappedMethods.set(entry, methods); }
    const original = entry.callable;
    if (typeof original !== "function") return entry;
    if (methods.has(original)) return methods.get(original);

    const wrapped = function (id, value) {
      const definition = settingById[String(id)];
      if (!definition || definition.command !== method)
        return original.apply(this, arguments);
      if (!stateReady || !nativeBridgeReady) {
        log("setting command rejected before native bridge readiness: " + id);
        return undefined;
      }
      const accepted = dispatchNative(definition, value);
      if (accepted) {
        values[definition.key] = normalizeValue(definition, value);
        publishSetting(definition.id);
      }
      return undefined;
    };
    wrapped.__osmiumNativeSettingWrapper = true;
    methods.set(original, wrapped);
    return wrapped;
  }

  function proxyEntry(entry, method) {
    if (!entry || typeof entry !== "object") return entry;
    let byMethod = proxiedEntries.get(entry);
    if (!byMethod) { byMethod = new Map(); proxiedEntries.set(entry, byMethod); }
    if (byMethod.has(method)) return byMethod.get(method);
    const proxy = new Proxy(entry, {
      get(target, property, receiver) {
        if (property === "callable") return wrapCommand(target, method);
        return Reflect.get(target, property, receiver);
      }
    });
    byMethod.set(method, proxy);
    return proxy;
  }

  function proxyGroup(group) {
    if (!group || typeof group !== "object") return group;
    if (proxiedGroups.has(group)) return proxiedGroups.get(group);
    const proxy = new Proxy(group, {
      get(target, property, receiver) {
        const entry = Reflect.get(target, property, receiver);
        if (property === "updateBoolean" || property === "updateOption" || property === "updateNumber")
          return proxyEntry(entry, String(property));
        return entry;
      }
    });
    proxiedGroups.set(group, proxy);
    return proxy;
  }

  function proxyRegistry(registry) {
    if (!registry || typeof registry !== "object") return registry;
    if (proxiedRegistries.has(registry)) return proxiedRegistries.get(registry);
    const proxy = new Proxy(registry, {
      get(target, property, receiver) {
        const group = Reflect.get(target, property, receiver);
        return property === COMMAND_GROUP ? proxyGroup(group) : group;
      }
    });
    proxiedRegistries.set(registry, proxy);
    return proxy;
  }

  function commandBridgeReady() {
    if (!commandProxyInstalled) return false;
    const group = window.__commands__ && window.__commands__[COMMAND_GROUP];
    if (!group) return false;
    const booleanCallable = group.updateBoolean && group.updateBoolean.callable;
    const optionCallable = group.updateOption && group.updateOption.callable;
    return typeof booleanCallable === "function" && booleanCallable.__osmiumNativeSettingWrapper === true &&
      typeof optionCallable === "function" && optionCallable.__osmiumNativeSettingWrapper === true;
  }

  function normalizeValue(definition, value) {
    if (definition.type === BOOLEAN) {
      if (value === true || value === 1) return 1;
      if (value === false || value === 0) return 0;
      return NaN;
    }
    const numeric = Number(value);
    return definition.options.some(item => item[0] === numeric) ? numeric : NaN;
  }

  function dispatchNative(definition, value) {
    const numeric = normalizeValue(definition, value);
    if (!Number.isFinite(numeric)) return false;
    const engine = window.engine;
    if (!engine || typeof engine.trigger !== "function") return false;
    try {
      engine.trigger("osmium:set:" + definition.event + ":" + numeric);
      log("native option event dispatched: " + definition.id + "=" + numeric);
      return true;
    } catch (error) {
      log("native option dispatch failed for " + definition.id + ": " +
        (error && error.message ? error.message : String(error)));
      return false;
    }
  }

  function isCapabilityAvailable(definition) {
    return !definition.capability || capabilities[definition.capability] === true;
  }

  function settingData(definition) {
    const ready = stateReady && nativeBridgeReady && commandBridgeReady();
    const value = values[definition.key];
    if (definition.type === BOOLEAN) {
      return {
        name:definition.name, description:definition.description,
        hidden:false, disabled:!ready || !isCapabilityAvailable(definition),
        value:value === 1, confirmationRequests:[]
      };
    }
    return {
      name:definition.name, description:definition.description,
      visible:true, state:0,
      disabled:!ready || !isCapabilityAvailable(definition),
      value:value, options:definition.options.map(item => ({label:item[1],value:item[0]})),
      confirmationRequests:[]
    };
  }

  function publishSetting(settingId) {
    const def = settingById[settingId];
    if (!def) return;
    for (const [subscriptionId, subscription] of subscriptions) {
      if (subscription.args[0] === settingId &&
          ((def.type === BOOLEAN && subscription.name === BOOLEAN_QUERY) ||
           (def.type === OPTION && subscription.name === OPTION_QUERY))) {
        originalTrigger(updatedPrefix + subscriptionId, settingData(def));
      }
    }
  }

  function publishAllSettings() {
    for (const id of Object.keys(settingById)) publishSetting(id);
  }

  window.__osmiumApplyState = function (snapshot) {
    if (!snapshot || typeof snapshot !== "object") return false;
    for (const key of Object.keys(values)) {
      if (Object.prototype.hasOwnProperty.call(snapshot, key))
        values[key] = Number(snapshot[key]);
    }
    if (snapshot.capabilities && typeof snapshot.capabilities === "object")
      capabilities = Object.assign({}, capabilities, snapshot.capabilities);
    stateReady = true;
    nativeBridgeReady = snapshot.nativeBridgeReady === true;
    publishAllSettings();
    log("native Settings state received; bridge_ready=" + nativeBridgeReady);
    if (engine && typeof engine.trigger === "function") {
      try { engine.trigger("osmium:state:ack"); }
      catch (error) { log("native state acknowledgement failed: " + (error && error.message ? error.message : String(error))); }
    }
    return true;
  };

  function groupInfo(id) {
    if (id === ROOT) return {name:"",description:"",state:0};
    if (id === TAB) return {name:"Osmium Options | " + BUILD_VERSION + " " + BUILD_CHANNEL,description:"Osmium mod settings.",state:0};
    const group = groups.find(item => item.id === id);
    if (group) return {name:group.name,description:group.description,state:0};
    return null;
  }

  function groupData(id) {
    if (id === ROOT) return {settings:[{id:TAB,type:GROUP_INFO}]};
    if (id === TAB) return {settings:groups.map(item => ({id:item.id,type:GROUP_INFO}))};
    const group = groups.find(item => item.id === id);
    if (!group) return null;
    return {
      settings:group.settings.map(settingKey => {
        if (definitions[settingKey])
          return {id:definitions[settingKey].id,type:definitions[settingKey].type};
        return {id:about[settingKey].id,type:TEXT};
      })
    };
  }

  function queryData(name, args) {
    const id = args.length ? String(args[0]) : "";
    if (name === INFO_QUERY) return groupInfo(id);
    if (name === GROUP_QUERY) return groupData(id);
    if (name === BOOLEAN_QUERY) {
      const def = settingById[id];
      return def && def.type === BOOLEAN ? settingData(def) : null;
    }
    if (name === OPTION_QUERY) {
      const def = settingById[id];
      return def && def.type === OPTION ? settingData(def) : null;
    }
    if (name === TEXT_QUERY) {
      const item = aboutById[id];
      return item ? {name:item.name,description:item.description,hidden:false} : null;
    }
    if (name === NUMBER_QUERY) {
      const def = settingById[id];
      return def && def.type === 0 ? {name:def.name,description:def.description,disabled:true,hidden:false,value:0,step:1,min:0,max:0} : null;
    }
    return null;
  }

  let engine = null;
  let originalOn = null, originalOff = null, originalTriggerFn = null;

  function installCatalog() {
    engine = window.engine;
    if (!engine || typeof engine.on !== "function" ||
        typeof engine.off !== "function" || typeof engine.trigger !== "function")
      return {installed:false,reason:"engine event API unavailable"};
    if (engine.__osmiumSettingsCatalogAdapter) return {installed:true,duplicate:true};
    originalOn = engine.on;
    originalOff = engine.off;
    originalTriggerFn = engine.trigger;
    const idKey = String;

    function wrappedCallback(eventName, callback) {
      const subscriptionId = idOf(eventName, subscribedPrefix) !== null
        ? idOf(eventName, subscribedPrefix) : idOf(eventName, updatedPrefix);
      if (subscriptionId === null || typeof callback !== "function")
        return originalOn.apply(this, arguments);
      let byEvent = wrappedCallbacks.get(callback);
      if (!byEvent) { byEvent = new Map(); wrappedCallbacks.set(callback, byEvent); }
      let wrapped = byEvent.get(eventName);
      if (!wrapped) {
        wrapped = function () {
          const args = Array.prototype.slice.call(arguments);
          const subscription = subscriptions.get(idKey(subscriptionId));
          if (subscription && subscription.name === GROUP_QUERY &&
              subscription.args[0] === SETTINGS_ROOT_QUERY && args[0] &&
              Array.isArray(args[0].settings)) {
            const items = args[0].settings.slice();
            const existing = items.findIndex(item => item && item.id === ROOT);
            if (existing >= 0) items.splice(existing, 1);
            const videoIndex = items.findIndex(item => item && item.id === "video");
            items.splice(videoIndex >= 0 ? videoIndex + 1 : items.length, 0,
              {id:ROOT,type:GROUP_INFO});
            args[0] = Object.assign({}, args[0], {settings:items});
          }
          return callback.apply(this, args);
        };
        byEvent.set(eventName, wrapped);
      }
      return originalOn.call(this, eventName, wrapped);
    }

    engine.on = wrappedCallback;
    engine.off = function (eventName, callback) {
      const byEvent = typeof callback === "function" ? wrappedCallbacks.get(callback) : null;
      const wrapped = byEvent && byEvent.get(eventName);
      if (wrapped) {
        byEvent.delete(eventName);
        return originalOff.call(this, eventName, wrapped);
      }
      return originalOff.apply(this, arguments);
    };
    engine.trigger = function (eventName) {
      const args = Array.prototype.slice.call(arguments, 1);
      if (typeof eventName === "string" && eventName.indexOf(subscribePrefix) === 0 && args.length) {
        const queryName = eventName.slice(subscribePrefix.length);
        const subscriptionId = idKey(args[0]);
        const queryArgs = args.slice(1);
        subscriptions.set(subscriptionId,{name:queryName,args:queryArgs});
        const data = queryData(queryName,queryArgs);
        if (data !== null) {
          originalTriggerFn.call(this,subscribedPrefix + subscriptionId,data);
          return undefined;
        }
      } else if (eventName === "query:unsubscribe" && args.length) {
        subscriptions.delete(idKey(args[0]));
      }
      return originalTriggerFn.apply(this,[eventName].concat(args));
    };
    Object.defineProperty(engine,"__osmiumSettingsCatalogAdapter",{value:true});
    return {installed:true};
  }

  function originalTrigger(eventName, payload) {
    if (!engine || typeof originalTriggerFn !== "function") return;
    originalTriggerFn.call(engine,eventName,payload);
  }

  function nodeText(node) {
    const parts = [];
    try { if (node.textContent) parts.push(node.textContent); } catch (_) {}
    try { if (node.text) parts.push(node.text); } catch (_) {}
    try {
      const attribute = node.getAttribute && node.getAttribute("text");
      if (attribute) parts.push(attribute);
    } catch (_) {}
    try {
      const children = node.querySelectorAll ? node.querySelectorAll("fast-text") : [];
      for (const child of children) {
        if (child.text) parts.push(child.text);
        const attribute = child.getAttribute && child.getAttribute("text");
        if (attribute) parts.push(attribute);
        if (child.textContent) parts.push(child.textContent);
      }
    } catch (_) {}
    return parts.join(" ").replace(/\s+/g," ").trim();
  }

  function navigationItem() {
    // Selector verified against the Bedrock 26.71 HBUI SideMenu.ListItem.
    const items = document.querySelectorAll(".ad386353cd5071c72c3a");
    for (const item of items) {
      if (item && nodeText(item).indexOf("Osmium Options") !== -1) return item;
    }
    return null;
  }

  function applyFoxIcon() {
    const item = navigationItem();
    if (!item || typeof item.querySelector !== "function") return false;

    const host = item.querySelector(".e17f6a4a953c3cf5fe2b");
    if (!host || typeof host.querySelector !== "function") return false;

    // This is the actual HBUI 26.71 fast-img node. Replace its source instead
    // of painting a CSS overlay over the vanilla screwdriver texture.
    const source = window.__OSMIUM_FOX_IMAGE__;
    if (typeof source !== "string" || source.indexOf("data:image/") !== 0) {
      log("fox texture unavailable: embedded __OSMIUM_FOX_IMAGE__ is missing");
      return false;
    }

    const image = host.querySelector("fast-img") ||
      host.querySelector("img") ||
      host.querySelector(".c8b8c7d65f091f5cec54");
    if (!image || typeof image.setAttribute !== "function") {
      log("fox texture target not found: HBUI fast-img node is missing");
      return false;
    }

    const previous = image.getAttribute("src");
    if (previous !== source) {
      image.setAttribute("src", source);
      try { image.src = source; } catch (_) {}
      image.style.visibility = "visible";
      image.style.opacity = "1";
      image.style.imageRendering = "pixelated";
      image.setAttribute("data-osmium-texture", "osmium-fox.png");
      item.setAttribute("data-osmium-fox-installed", "true");
      log("26.71 Settings fast-img source replaced with embedded osmium-fox.png");
    }

    // Remove any overlay left by an older injected payload.
    const staleOverlay = host.querySelector("#osmium-fox-sprite");
    if (staleOverlay && staleOverlay.parentNode) {
      staleOverlay.parentNode.removeChild(staleOverlay);
    }
    return true;
  }

  function atlasSprite(name, width, height) {
    const atlas = window.__OSMIUM_ATLAS__;
    const sprites = window.__OSMIUM_SPRITES__;
    const source = sprites && sprites[name];
    if (typeof atlas !== "string" || !source ||
        !Number.isFinite(source.x) || !Number.isFinite(source.y) ||
        !Number.isFinite(source.width) || !Number.isFinite(source.height) ||
        source.width <= 0 || source.height <= 0 ||
        !Number.isFinite(width) || !Number.isFinite(height) ||
        width <= 0 || height <= 0) return null;

    const sx = width / source.width;
    const sy = height / source.height;
    const element = document.createElement("span");
    element.setAttribute("aria-hidden", "true");
    element.style.cssText =
      "display:block;flex:0 0 " + width + "px;width:" + width + "px;height:" + height + "px;" +
      "background-image:url('" + atlas + "');background-repeat:no-repeat;" +
      "background-size:" + (608 * sx) + "px " + (582 * sy) + "px;" +
      "background-position:" + (-source.x * sx) + "px " + (-source.y * sy) + "px;" +
      "image-rendering:pixelated;pointer-events:none;";
    element.setAttribute("data-sprite", name);
    return element;
  }

  function makeAboutLink(label, detail, spriteName, url, provider) {
    const anchor = document.createElement("a");
    anchor.href = url;
    anchor.target = "_blank";
    anchor.rel = "noopener noreferrer";
    anchor.setAttribute("data-osmium-link", provider);
    anchor.setAttribute("aria-label", label + " · " + detail);
    anchor.style.cssText =
      "display:flex;align-items:center;gap:10px;flex:1 1 180px;min-width:0;box-sizing:border-box;" +
      "padding:10px 12px;background:rgba(255,255,255,.06);border:1px solid rgba(255,255,255,.14);" +
      "border-radius:4px;color:inherit;text-decoration:none;cursor:pointer;";

    const icon = atlasSprite(spriteName, 36, 36);
    if (icon) {
      icon.setAttribute("data-osmium-about-icon", provider);
      icon.style.flex = "0 0 36px";
      anchor.appendChild(icon);
    } else {
      log("About atlas sprite unavailable: " + spriteName);
    }

    const text = document.createElement("div");
    text.style.cssText = "display:flex;flex-direction:column;gap:3px;min-width:0;";
    const title = document.createElement("strong");
    title.textContent = label;
    title.style.cssText = "font-weight:700;";
    const caption = document.createElement("span");
    caption.textContent = detail;
    caption.style.cssText = "font-size:12px;opacity:.8;";
    text.appendChild(title);
    text.appendChild(caption);
    anchor.appendChild(text);

    anchor.addEventListener("click", event => {
      if (event && typeof event.stopPropagation === "function") event.stopPropagation();
      try {
        if (typeof window.open === "function") {
          const opened = window.open(url, "_blank");
          if (opened && event && typeof event.preventDefault === "function")
            event.preventDefault();
        }
      } catch (error) {
        log("About link open failed: " +
          (error && error.message ? error.message : String(error)));
      }
    });
    return anchor;
  }

  function aboutLinkIsValid(container, provider, url, spriteName) {
    if (!container || typeof container.querySelectorAll !== "function") return false;
    const anchors = container.querySelectorAll("a");
    if (!anchors || anchors.length !== 2) return false;

    let matchingAnchor = null;
    for (const anchor of anchors) {
      if (anchor && anchor.getAttribute("data-osmium-link") === provider) {
        matchingAnchor = anchor;
        break;
      }
    }
    if (!matchingAnchor) return false;
    const href = matchingAnchor.getAttribute("href") || matchingAnchor.href;
    if (href !== url) return false;

    const icon = matchingAnchor.querySelector
      ? matchingAnchor.querySelector('[data-osmium-about-icon="' + provider + '"]') : null;
    return !!icon && icon.getAttribute("data-sprite") === spriteName;
  }

  function applyAboutCard() {
    // Search the actual compact OreUI panel first. The Text title is rendered
    // through Rg/fast-span/fast-text, so relying on one exact tag is fragile.
    const panels = document.querySelectorAll(".b9a5bc43d761ce775811");
    let panel = null;
    for (const candidate of panels) {
      if (candidate && nodeText(candidate).indexOf(ABOUT_TITLE) !== -1) {
        panel = candidate;
        break;
      }
    }

    // Fallback for HBUI builds where the title node is exposed outside the
    // panel query result but still retains its native parent chain.
    if (!panel) {
      const headings = document.querySelectorAll("fast-text, fast-span");
      for (const candidate of headings) {
        if (!candidate || nodeText(candidate).indexOf(ABOUT_TITLE) === -1 ||
            typeof candidate.closest !== "function") continue;
        panel = candidate.closest(".b9a5bc43d761ce775811");
        if (panel) break;
      }
    }
    if (!panel || typeof panel.appendChild !== "function") return false;

    const tiktokSprite = "multiplayer-2a7ba73cd7e4b7dc1663.png";
    const discordSprite = "chest-67b965a3181be3553287.png";
    if (typeof window.__OSMIUM_ATLAS__ !== "string" || !window.__OSMIUM_SPRITES__) {
      log("About card atlas payload is incomplete");
      return false;
    }

    let links = panel.querySelector
      ? panel.querySelector("#osmium-about-links") : null;
    const valid = links &&
      aboutLinkIsValid(links, "tiktok",
        "https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s", tiktokSprite) &&
      aboutLinkIsValid(links, "discord",
        "https://discord.gg/rMgdpTFFVg", discordSprite);
    if (valid) return true;

    // If React/OreUI retained the injected container but reconciled away its
    // children, replace the incomplete block rather than treating it as done.
    if (links && links.parentNode) links.parentNode.removeChild(links);

    links = document.createElement("div");
    links.id = "osmium-about-links";
    links.setAttribute("data-osmium-about-block", "true");
    links.style.cssText =
      "display:flex;flex-direction:row;flex-wrap:wrap;gap:12px;width:100%;" +
      "box-sizing:border-box;margin-top:12px;";

    links.appendChild(makeAboutLink(
      "TikTok", "Nefer_Pitou · @brspike26",
      tiktokSprite,
      "https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s",
      "tiktok"
    ));
    links.appendChild(makeAboutLink(
      "Discord", "QYCottage · Osmium community",
      discordSprite,
      "https://discord.gg/rMgdpTFFVg",
      "discord"
    ));

    panel.appendChild(links);
    log("single OreUI About panel populated with TikTok and Discord image links");
    return true;
  }

  let retryCount = 0;
  let started = false;
  function start() {
    if (started) return;
    if (!document.body || !document.head || !window.engine) {
      if (++retryCount < 600) window.setTimeout(start,50);
      else log("startup timeout waiting for HBUI document and engine");
      return;
    }

    const catalog = installCatalog();
    if (!catalog.installed) {
      if (++retryCount < 600) window.setTimeout(start,50);
      else log("Settings query adapter unavailable: " + catalog.reason);
      return;
    }

    started = true;
    applyFoxIcon();
    applyAboutCard();
    if (typeof MutationObserver === "function") {
      new MutationObserver(() => { applyFoxIcon(); applyAboutCard(); }).observe(document.body,{
        childList:true,subtree:true,attributes:true,attributeFilter:["text","class"]
      });
    }
    window.setInterval(() => { applyFoxIcon(); applyAboutCard(); },500);
    log("native OreUI Settings query adapter initialized");
  }

  try {
    installCommandProxy();
  } catch (error) {
    log("command registry interception failed: " + (error && error.message ? error.message : String(error)));
  }
  window.setInterval(() => {
    if (commandBridgeReady()) return;
    if (window.__commands__ && window.__commands__[COMMAND_GROUP])
      log("waiting for native updateOption/updateBoolean command wrappers");
  },2000);

  if (document.readyState === "loading")
    document.addEventListener("DOMContentLoaded",start,{once:true});
  window.setTimeout(start,0);
})();
