"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");

class FakeEngine {
  constructor() { this.listeners = new Map(); this.nativeTriggers = []; }
  on(name, callback) {
    if (!this.listeners.has(name)) this.listeners.set(name, new Set());
    this.listeners.get(name).add(callback);
  }
  off(name, callback) {
    const set = this.listeners.get(name);
    if (set) set.delete(callback);
  }
  trigger(name, ...args) {
    this.nativeTriggers.push({ name, args });
    const set = this.listeners.get(name);
    if (set) for (const callback of Array.from(set)) callback(...args);
  }
}

function loadPayload() {
  const engine = new FakeEngine();
  const window = {
    engine,
    console: { info() {} },
    location: { pathname: "/" },
    setTimeout(callback) { if (typeof callback === "function") callback(); return 1; },
    setInterval() { return 1; }
  };
  const document = {
    readyState: "complete",
    head: {},
    body: {},
    querySelectorAll() { return []; },
    createElement() { throw new Error("DOM node creation not expected for the root Settings route"); },
    addEventListener() {}
  };
  window.document = document;
  const source = fs.readFileSync(path.join(__dirname, "osmium_videoopts.js"), "utf8");
assert.ok(source.includes('const NAV_ITEM_SELECTOR = ".c564453585834147ee4f"'));
assert.ok(source.includes('const SETTINGS_CONTENT_SELECTOR = ".d338e4afd1aa1a084129"'));
assert.ok(!source.includes("data-gamepad-alias"), "must not rely on Cypress-only gamepad aliases");
  vm.runInNewContext(source, { window, document, MutationObserver: undefined, console: window.console });
  return { engine, window };
}

const { engine, window } = loadPayload();
const atlas = JSON.parse(fs.readFileSync(path.join(__dirname, "atlas_official.json"), "utf8"));
const fox = atlas[0].coordinates["hbui/assets/osmium-fox.png"];
assert.equal(JSON.stringify(fox), JSON.stringify({ x: 156, y: 558, width: 24, height: 24 }));
assert.equal(typeof window.__osmiumInstallSettingsCatalogAdapter, "function");
assert.equal(engine.__osmiumSettingsCatalogAdapter, true);
assert.equal(window.__osmiumVideoOpts, true);
assert.equal(window.__osmiumInstallSettingsCatalogAdapter(engine).duplicate, true, "adapter must be idempotent");

// The normal Settings root query is preserved and receives one additional group.
let rootResponse;
engine.on("query:subscribed/root-query", data => { rootResponse = data; });
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery", "root-query", "settings-tabs-groups");
const nativeRoot = { settings: [{ id: "video", type: 6 }, { id: "audio", type: 6 }] };
engine.trigger("query:subscribed/root-query", nativeRoot);
assert.deepEqual(rootResponse.settings.map(x => x.id), ["video", "audio", "osmium-settings"]);
assert.deepEqual(nativeRoot.settings.map(x => x.id), ["video", "audio"], "native response must not be mutated");
engine.trigger("query:updated/root-query", rootResponse);
assert.equal(rootResponse.settings.filter(x => x.id === "osmium-settings").length, 1);

// Synthetic query data creates the Osmium section and one selectable Settings tab.
let sectionInfo, tabInfo, rootGroup, tabGroup;
engine.on("query:subscribed/info-root", data => { sectionInfo = data; });
engine.on("query:subscribed/info-tab", data => { tabInfo = data; });
engine.on("query:subscribed/group-root", data => { rootGroup = data; });
engine.on("query:subscribed/group-tab", data => { tabGroup = data; });
const before = engine.nativeTriggers.filter(x => x.name.startsWith("query:subscribe/")).length;
engine.trigger("query:subscribe/vanilla.menus.settingsGroupInfoQuery", "info-root", "osmium-settings");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupInfoQuery", "info-tab", "osmium-video-options");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery", "group-root", "osmium-settings");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery", "group-tab", "osmium-video-options");
assert.equal(engine.nativeTriggers.filter(x => x.name.startsWith("query:subscribe/")).length, before, "synthetic queries must not reach vanilla native handler");
assert.equal(JSON.stringify(sectionInfo), JSON.stringify({ name: "Osmium", description: "Osmium settings", state: 0 }));
assert.equal(JSON.stringify(tabInfo), JSON.stringify({ name: "Osmium Video Options", description: "Osmium video and rendering options.", state: 0 }));
assert.equal(JSON.stringify(rootGroup.settings), JSON.stringify([{ id: "osmium-video-options", type: 6 }]));
assert.equal(tabGroup.settings.length, 0);

// The three supported controls emit only registered, fixed-name native events.
assert.equal(window.__osmiumSendOption("renderScale", 75), true);
assert.equal(window.__osmiumSendOption("entityShadows", 0), true);
assert.equal(window.__osmiumSendOption("fastLeaves", 1), true);
assert.equal(window.__osmiumSendOption("renderScale", 88), false);
assert.deepEqual(engine.nativeTriggers.slice(-3).map(x => x.name), [
  "osmium:set:renderScale:75",
  "osmium:set:entityShadows:0",
  "osmium:set:fastLeaves:1"
]);

// Unrelated native Settings queries are forwarded untouched.
let unrelated;
engine.on("query:subscribed/other-query", data => { unrelated = data; });
engine.trigger("query:subscribe/vanilla.menus.settingsNumberQuery", "other-query", "video.renderDistance");
const otherPayload = { value: 12, min: 5, max: 32 };
engine.trigger("query:subscribed/other-query", otherPayload);
assert.equal(unrelated, otherPayload);

console.log("Osmium Settings catalog and native event dispatch: 6 test groups passed");
