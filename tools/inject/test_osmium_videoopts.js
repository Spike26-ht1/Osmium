"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");

class FakeEngine {
  constructor() { this.listeners = new Map(); this.events = []; }
  on(name, callback) {
    if (!this.listeners.has(name)) this.listeners.set(name, new Set());
    this.listeners.get(name).add(callback);
  }
  off(name, callback) {
    const set = this.listeners.get(name);
    if (set) set.delete(callback);
  }
  trigger(name, ...args) {
    this.events.push({name,args});
    const set = this.listeners.get(name);
    if (set) for (const callback of Array.from(set)) callback(...args);
  }
}

class FakeNode {
  constructor(tag) {
    this.tagName=tag; this.children=[]; this.parentElement=null;
    this.style={cssText:""}; this.attributes={}; this.listeners={};
    this._text=""; this.text=""; this.id=""; this.value="";
  }
  appendChild(node) {
    node.parentElement=this; this.children.push(node); return node;
  }
  replaceChildren(...nodes) {
    this.children=[];
    for (const node of nodes) this.appendChild(node);
  }
  insertBefore(node,reference) {
    node.parentElement=this;
    const index=reference?this.children.indexOf(reference):-1;
    if(index<0)this.children.push(node);else this.children.splice(index,0,node);
    return node;
  }
  removeChild(node) {
    const index=this.children.indexOf(node);
    if(index>=0)this.children.splice(index,1);
    node.parentElement=null;
    return node;
  }
  addEventListener(name,callback) { this.listeners[name]=callback; }
  setAttribute(name,value) { this.attributes[name]=String(value); }
  getAttribute(name) { return this.attributes[name]||null; }
  get textContent() { return this._text+this.children.map(x=>x.textContent).join(""); }
  set textContent(value) { this._text=String(value); this.children=[]; }
  get firstElementChild() { return this.children[0]||null; }
  walk() { return [this,...this.children.flatMap(x=>x.walk())]; }
  querySelector(selector) {
    if(selector==="#osmium-fox-sprite") return this.walk().find(n=>n.id==="osmium-fox-sprite")||null;
    if(selector===".e17f6a4a953c3cf5fe2b") return this.iconHost||null;
    const value=String(selector);
    const prefix='[data-osmium-about-icon="';
    if(value.startsWith(prefix)&&value.endsWith('"]')) {
      const id=value.slice(prefix.length,-2);
      return this.walk().find(n=>n.attributes["data-osmium-about-icon"]===id)||null;
    }
    return null;
  }
  querySelectorAll(selector) {
    if(selector==="fast-text") return this.walk().filter(n=>n!==this&&n.tagName==="fast-text");
    if(selector==="img,fast-img") return this.walk().filter(n=>n!==this&&(n.tagName==="img"||n.tagName==="fast-img"));
    return [];
  }
  closest(selector) {
    const wanted=String(selector).toLowerCase();
    let node=this;
    while(node) {
      if(wanted.startsWith(".")&&String(node.className||"").split(" ").includes(wanted.slice(1))) return node;
      if(node.tagName===wanted) return node;
      node=node.parentElement;
    }
    return null;
  }
  getBoundingClientRect() { return {width:24,height:24}; }
}

function loadPayload() {
  const engine=new FakeEngine();
  const nativeCalls=[];
  const actionCalls=[];
  const openedUrls=[];
  const commands={
    vanilla_menus_update_settings:{
      updateBoolean:{id:11,callable:function(id,value){nativeCalls.push({method:"updateBoolean",id,value});}},
      updateOption:{id:12,callable:function(id,value){nativeCalls.push({method:"updateOption",id,value});}},
      updateNumber:{id:13,callable:function(id,value){nativeCalls.push({method:"updateNumber",id,value});}}
    },
    vanilla_menus_invoke_action_settings:{
      invokeAction:{id:21,callable:function(id){actionCalls.push(id);}}
    }
  };
  const window={
    engine,console:{info(){}},location:{pathname:"ui://./hbui/index.html"},
    __OSMIUM_ATLAS__:"data:image/png;base64,test",
    __OSMIUM_SPRITES__:{
      "osmium-fox.png":{x:156,y:558,width:24,height:24},
      "multiplayer-2a7ba73cd7e4b7dc1663.png":{x:182,y:558,width:24,height:24},
      "chest-67b965a3181be3553287.png":{x:558,y:260,width:24,height:24}
    },
    open(url){openedUrls.push(url);return {};},
    setTimeout(callback){if(typeof callback==="function")callback();return 1;},
    setInterval(){return 1;}
  };
  Object.defineProperty(window,"__commands__",{
    configurable:true,enumerable:true,writable:true,value:commands
  });
  const navItem=new FakeNode("fast-div");
  navItem.className="ad386353cd5071c72c3a";
  const label=new FakeNode("fast-text"); label.text="Osmium Options";
  navItem.appendChild(label);
  const iconHost=new FakeNode("div"); iconHost.className="e17f6a4a953c3cf5fe2b";
  const originalIcon=new FakeNode("fast-img");
  iconHost.appendChild(originalIcon); navItem.iconHost=iconHost;
  navItem.appendChild(iconHost);
  const aboutRoot=new FakeNode("fast-div");
  const aboutCards=[];
  for(const label of ["TikTok","Discord"]) {
    const card=new FakeNode("fast-div"); card.className="c8b6272ddf99d92bb0bf";
    const title=new FakeNode("fast-text"); title.text=label;
    card.appendChild(title); aboutRoot.appendChild(card); aboutCards.push(card);
  }
  const body=new FakeNode("body");
  body.appendChild(navItem);
  body.appendChild(aboutRoot);
  const document={
    readyState:"complete",head:{},body,
    querySelectorAll(selector){
      if(selector===".ad386353cd5071c72c3a")return [navItem];
      if(selector==="fast-text")return body.walk().filter(n=>n!==body&&n.tagName==="fast-text");
      return [];
    },
    getElementById(id){return body.walk().find(n=>n.id===id)||null;},
    createElement(tag){return new FakeNode(tag);},
    addEventListener(){}
  };
  window.document=document;
  const source=fs.readFileSync(path.join(__dirname,"osmium_videoopts.js"),"utf8");
  vm.runInNewContext(source,{window,document,MutationObserver:undefined,console:window.console});
  return {engine,window,nativeCalls,actionCalls,openedUrls,navItem,iconHost,originalIcon,aboutRoot};
}

const {engine,window,nativeCalls,actionCalls,openedUrls,navItem,iconHost,originalIcon,aboutRoot}=loadPayload();
assert.equal(window.__osmiumOreUiStarted,true);
assert.equal(engine.__osmiumSettingsCatalogAdapter,true);

// 26.71 uses the SideMenu.ListItem and eA icon wrapper classes from the pinned HBUI bundle.
const foxSprite=navItem.querySelector("#osmium-fox-sprite");
assert.ok(foxSprite,"the atlas fox sprite must replace the screwdriver icon");
assert.equal(foxSprite.getAttribute("data-sprite"),"osmium-fox.png");
assert.equal(originalIcon.style.visibility,"hidden");
assert.ok(foxSprite.style.cssText.includes("data:image/png;base64,test"));
for(const [id,card] of [["tiktok",aboutRoot.children[0]],["discord",aboutRoot.children[1]]]) {
  const icon=card.walk().find(n=>n.attributes["data-osmium-about-icon"]===id);
  assert.ok(icon,"About icon "+id+" must use the modified atlas");
}
assert.equal(aboutRoot.children[0].children[0].getAttribute("data-osmium-about-icon"),"tiktok");
assert.equal(aboutRoot.children[1].children[0].getAttribute("data-osmium-about-icon"),"discord");
assert.ok(window.__commands__.vanilla_menus_update_settings.updateOption.callable.__osmiumNativeSettingWrapper);
assert.ok(window.__commands__.vanilla_menus_update_settings.updateBoolean.callable.__osmiumNativeSettingWrapper);

// Root category is appended immediately after Video without mutating Mojang's response object.
let rootResponse;
engine.on("query:subscribed/root-tabs",data=>{rootResponse=data;});
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","root-tabs","settings-tabs-groups");
const vanillaRoot={settings:[{id:"worlds",type:6},{id:"video",type:6},{id:"audio",type:6},{id:"accessibility",type:6}]};
engine.trigger("query:subscribed/root-tabs",vanillaRoot);
assert.equal(JSON.stringify(rootResponse.settings.map(x=>x.id)),
  JSON.stringify(["worlds","video","osmium-options-group","audio","accessibility"]));
assert.equal(JSON.stringify(vanillaRoot.settings.map(x=>x.id)),
  JSON.stringify(["worlds","video","audio","accessibility"]));

// Root metadata and all five native OreUI groups are served through the real query event names.
let rootInfo,tabInfo,rootGroup,tabGroup;
for(const [event,assign] of [
  ["query:subscribed/info-root",v=>rootInfo=v],
  ["query:subscribed/info-tab",v=>tabInfo=v],
  ["query:subscribed/group-root",v=>rootGroup=v],
  ["query:subscribed/group-tab",v=>tabGroup=v]
]) engine.on(event,assign);
engine.trigger("query:subscribe/vanilla.menus.settingsGroupInfoQuery","info-root","osmium-options-group");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupInfoQuery","info-tab","osmium-options");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-root","osmium-options-group");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-tab","osmium-options");
assert.equal(JSON.stringify(rootInfo),JSON.stringify({name:"",description:"",state:0}));
assert.equal(JSON.stringify(tabInfo),JSON.stringify({name:"Osmium Options | 1.2 Alpha",description:"Osmium mod settings.",state:0}));
assert.equal(rootGroup.settings[0].id,"osmium-options");
assert.equal(tabGroup.settings.length,5);
assert.equal(JSON.stringify(tabGroup.settings.map(x=>x.id)),
  JSON.stringify(["osmium-general","osmium-quality","osmium-performance","osmium-advanced","osmium-about"]));

// General, Quality and Performance each enumerate their own native control types.
let general,quality,performance,advanced,about;
for(const [event,assign] of [
  ["query:subscribed/group-general",v=>general=v],
  ["query:subscribed/group-quality",v=>quality=v],
  ["query:subscribed/group-performance",v=>performance=v],
  ["query:subscribed/group-advanced",v=>advanced=v],
  ["query:subscribed/group-about",v=>about=v]
]) engine.on(event,assign);
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-general","osmium-general");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-quality","osmium-quality");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-performance","osmium-performance");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-advanced","osmium-advanced");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-about","osmium-about");
assert.equal(general.settings.length,6);
assert.equal(quality.settings.length,3);
assert.equal(performance.settings.length,5);
assert.equal(advanced.settings[0].id,"osmium.beaconRadius");
assert.equal(about.settings.length,3);
assert.deepEqual(about.settings.map(x=>x.type),[5,4,4]);
assert.deepEqual(about.settings.map(x=>x.id),[
  "osmium.about.intro","osmium.about.tiktok","osmium.about.discord"
]);
assert.ok(general.settings.every(x=>x.type===1||x.type===3));
assert.ok(quality.settings.every(x=>x.type===1||x.type===3));

// Typed queries return the schemas consumed by HBUI's Boolean, Option and Text components.
let fpsOption,showFps,aboutText,tiktokAction,discordAction,updatedFps;
engine.on("query:subscribed/fps-option",v=>fpsOption=v);
engine.on("query:updated/fps-option",v=>updatedFps=v);
engine.on("query:subscribed/fps-boolean",v=>showFps=v);
engine.on("query:updated/fps-boolean",v=>showFps=v);
engine.on("query:subscribed/about-intro",v=>aboutText=v);
engine.on("query:subscribed/about-tiktok",v=>tiktokAction=v);
engine.on("query:subscribed/about-discord",v=>discordAction=v);
engine.trigger("query:subscribe/vanilla.menus.settingsOptionQuery","fps-option","osmium.fpsCap");
engine.trigger("query:subscribe/vanilla.menus.settingsBooleanQuery","fps-boolean","osmium.showFps");
engine.trigger("query:subscribe/vanilla.menus.settingsTextQuery","about-intro","osmium.about.intro");
engine.trigger("query:subscribe/vanilla.menus.settingsActionQuery","about-tiktok","osmium.about.tiktok");
engine.trigger("query:subscribe/vanilla.menus.settingsActionQuery","about-discord","osmium.about.discord");
assert.equal(fpsOption.name,"FPS Limit");
assert.equal(fpsOption.disabled,true,"settings stay disabled until C++ state and event registration are acknowledged");
assert.equal(fpsOption.options.length,6);
assert.equal(showFps.name,"Show FPS");
assert.equal(showFps.hidden,false);
assert.equal(aboutText.name,"Osmium 1.2 · Alpha");
assert.equal(tiktokAction.actionType,0);
assert.equal(tiktokAction.actionLabel,"Open TikTok");
assert.equal(discordAction.actionLabel,"Join Discord");

// About entries use HBUI's native action command and open their exact external destinations.
const actionGroup=window.__commands__.vanilla_menus_invoke_action_settings;
actionGroup.invokeAction.callable.call(actionGroup.invokeAction,"osmium.about.tiktok");
actionGroup.invokeAction.callable.call(actionGroup.invokeAction,"osmium.about.discord");
assert.deepEqual(openedUrls,[
  "https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s",
  "https://discord.gg/rMgdpTFFVg"
]);
assert.equal(actionCalls.length,0,"Osmium About actions must not reach Mojang's action driver");

// Native state is not assumed: C++ provides the actual persisted values and capabilities.
let ack=0;
engine.on("osmium:state:ack",()=>ack++);
assert.equal(window.__osmiumApplyState({
  nativeBridgeReady:true,
  vsync:1,showFps:1,entityShadows:1,fpsCorner:2,fpsCap:60,guiScale:115,
  anisotropy:8,lighterMipmap:1,renderScale:75,pauseCap:30,entityDistance:48,
  entityOcclusion:1,fastLeaves:1,caveCulling:1,beaconRadius:32,
  capabilities:{vsync:true,quality:true,renderScale:true,entityDistance:true,caveCulling:true,beaconRadius:true}
}),true);
assert.equal(ack,1);
assert.equal(updatedFps.value,60);
assert.equal(updatedFps.disabled,false);
assert.equal(showFps.value,true);

// Native OreUI commands are intercepted only for Osmium IDs; vanilla settings remain untouched.
const commandGroup=window.__commands__.vanilla_menus_update_settings;
commandGroup.updateOption.callable.call(commandGroup.updateOption,"osmium.fpsCap",120);
commandGroup.updateBoolean.callable.call(commandGroup.updateBoolean,"osmium.showFps",false);
assert.ok(engine.events.some(e=>e.name==="osmium:set:fpsCap:120"));
assert.ok(engine.events.some(e=>e.name==="osmium:set:showFps:0"));
assert.equal(nativeCalls.length,0,"Osmium values must not leak into Mojang's settings command driver");
assert.equal(window.__osmiumApplyState({fpsCap:120,nativeBridgeReady:true}),true);
commandGroup.updateOption.callable.call(commandGroup.updateOption,"video.renderDistance",12);
assert.equal(nativeCalls.length,1,"unrelated vanilla command must retain its original callable");
assert.equal(nativeCalls[0].id,"video.renderDistance");
assert.equal(window.__osmiumSendOption,undefined,"the retired ad-hoc DOM panel API must not remain exposed");

console.log("Osmium OreUI native settings queries, atlas icons, native About actions, state acknowledgement and command interception: passed");
