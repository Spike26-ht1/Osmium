"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");
class FakeEngine {
  constructor() { this.listeners = new Map(); this.nativeTriggers = []; }
  on(name, callback) { if (!this.listeners.has(name)) this.listeners.set(name, new Set()); this.listeners.get(name).add(callback); }
  off(name, callback) { const set = this.listeners.get(name); if (set) set.delete(callback); }
  trigger(name, ...args) { this.nativeTriggers.push({ name, args }); const set = this.listeners.get(name); if (set) for (const fn of Array.from(set)) fn(...args); }
}
const engine = new FakeEngine();
const window = { engine, console: { info() {} }, location: { pathname: "/" }, setTimeout() { return 1; }, setInterval() { return 1; } };
const document = { readyState: "loading", addEventListener() {}, head: null, body: null };
window.document = document;
vm.runInNewContext(fs.readFileSync(path.join(__dirname, "osmium_videoopts.js"), "utf8"), { window, document, console: window.console });
assert.equal(engine.__osmiumSettingsCatalogAdapter, true);
assert.equal(window.__osmiumInstallSettingsCatalogAdapter(engine).duplicate, true);
const atlas = JSON.parse(fs.readFileSync(path.join(__dirname, "atlas_official.json"), "utf8"));
assert.equal(JSON.stringify(atlas[0].coordinates["hbui/assets/osmium-fox.png"]), JSON.stringify({ x: 156, y: 558, width: 24, height: 24 }));

// Preserve the native Settings root and append the Osmium group exactly once.
let rootResponse;
engine.on("query:subscribed/root", data => { rootResponse = data; });
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery", "root", "settings-tabs-groups");
const nativeRoot = { settings: [{ id: "video", type: 6 }, { id: "audio", type: 6 }] };
engine.trigger("query:subscribed/root", nativeRoot);
assert.equal(rootResponse.settings.map(x => x.id).join(","), "video,audio,osmium-settings");
assert.equal(nativeRoot.settings.length, 2);
engine.trigger("query:updated/root", rootResponse);
assert.equal(rootResponse.settings.filter(x => x.id === "osmium-settings").length, 1);

// Serve synthetic group metadata and the custom tab contents without native lookup.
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
assert.equal(engine.nativeTriggers.filter(x => x.name.startsWith("query:subscribe/")).length, before);
assert.equal(JSON.stringify(sectionInfo), JSON.stringify({ name: "Osmium", description: "Osmium settings", state: 0 }));
assert.equal(JSON.stringify(tabInfo), JSON.stringify({ name: "Osmium Video Options", description: "Osmium video and rendering options.", state: 0 }));
assert.equal(JSON.stringify(rootGroup.settings), JSON.stringify([{ id: "osmium-video-options", type: 6 }]));
assert.equal(tabGroup.settings.length, 0);

// Unrelated queries remain native and unchanged.
let unrelated;
engine.on("query:subscribed/other", data => { unrelated = data; });
engine.trigger("query:subscribe/vanilla.menus.settingsNumberQuery", "other", "video.renderDistance");
const nativeSetting = { value: 12, min: 5, max: 32 };
engine.trigger("query:subscribed/other", nativeSetting);
assert.equal(unrelated, nativeSetting);
console.log("Osmium OreUI Settings catalog: all 5 validation groups passed");
