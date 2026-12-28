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
  off(name, callback) { const set=this.listeners.get(name); if(set)set.delete(callback); }
  trigger(name, ...args) {
    this.nativeTriggers.push({name,args});
    const set=this.listeners.get(name);
    if(set) for(const callback of Array.from(set)) callback(...args);
  }
}
class FakeNode {
  constructor(tag) { this.tagName=tag;this.children=[];this.parentElement=null;this.style={cssText:""};this.attributes={};this.listeners={};this._text="";this.id="";this.type="";this.value="";this.checked=false;this.options=[]; }
  appendChild(node) { node.parentElement=this;this.children.push(node);if(this.tagName==="select")this.options=this.children;return node; }
  replaceChildren(...nodes) { this.children=[];for(const node of nodes)this.appendChild(node); }
  replaceWith(node) { if(!this.parentElement)return;const p=this.parentElement,i=p.children.indexOf(this);if(i>=0){p.children[i]=node;node.parentElement=p;this.parentElement=null;} }
  addEventListener(name,callback){this.listeners[name]=callback;}
  setAttribute(name,value){this.attributes[name]=String(value);}
  getAttribute(name){return this.attributes[name]||null;}
  get firstElementChild(){return this.children[0]||null;}
  get textContent(){return this._text+this.children.map(x=>x.textContent).join("");}
  set textContent(value){this._text=String(value);this.children=[];}
  querySelector(selector){
    if(selector==="#osmium-fox-sprite")return this.walk().find(n=>n.id==="osmium-fox-sprite")||null;
    if(selector===".e17f6a4a953c3cf5fe2b")return this.iconHost||null;
    return null;
  }
  walk(){return [this,...this.children.flatMap(x=>x.walk())];}
}
function loadPayload(pathname) {
  const engine=new FakeEngine();
  const navItem=new FakeNode("button");navItem._text="Osmium Options";
  const iconHost=new FakeNode("div");iconHost.appendChild(new FakeNode("fast-img"));navItem.iconHost=iconHost;navItem.appendChild(iconHost);
  const content=new FakeNode("div");content._text="Osmium Options Osmium mod settings.";
  const window={
    engine,console:{info(){}},location:{pathname},
    __OSMIUM_ATLAS__:"data:image/png;base64,test",
    __OSMIUM_SPRITES__:{"osmium-fox.png":{x:156,y:558,width:24,height:24}},
    setTimeout(callback){if(typeof callback==="function")callback();return 1;},
    setInterval(){return 1;}
  };
  const document={
    readyState:"complete",head:{},body:{},
    querySelectorAll(selector){return selector===".c564453585834147ee4f"?[navItem]:[];},
    querySelector(selector){return selector===".d338e4afd1aa1a084129"?content:null;},
    createElement(tag){return new FakeNode(tag);},
    addEventListener(){}
  };
  window.document=document;
  const source=fs.readFileSync(path.join(__dirname,"osmium_videoopts.js"),"utf8");
  vm.runInNewContext(source,{window,document,MutationObserver:undefined,console:window.console});
  return {engine,window,navItem,iconHost,content};
}

const atlas=JSON.parse(fs.readFileSync(path.join(__dirname,"atlas_official.json"),"utf8"));
const fox=atlas[0].coordinates["hbui/assets/osmium-fox.png"];
assert.deepEqual(fox,{x:156,y:558,width:24,height:24});

const {engine,window,navItem,iconHost,content}=loadPayload("/hbui/index.html");
assert.equal(window.__osmiumInstallSettingsCatalogAdapter(engine).duplicate,true);
assert.equal(window.__osmiumVideoOpts,true);
assert.ok(navItem.querySelector("#osmium-fox-sprite"),"fox sprite must replace the generic category icon");
assert.equal(iconHost.firstElementChild.id,"osmium-fox-sprite","the HBUI custom-image host must contain the fox sprite");
assert.equal(content.children.length,1,"the selected Settings route must receive a panel");
const panel=content.children[0];
assert.equal(panel.id,"osmium-options-panel");
const groupNav=panel.children.find(n=>n.tagName==="div").children[0];
assert.deepEqual(groupNav.children.map(n=>n.textContent),["General","Quality","Performance","Advanced","About"]);
assert.ok(panel.walk().some(n=>n.textContent==="VSync"));
const generalToggles=panel.walk().filter(n=>n.tagName==="input");
assert.ok(generalToggles.length>=2 && generalToggles.every(n=>n.indeterminate===true),"General toggles must start unsynchronized");
groupNav.children[1].listeners.click();
assert.ok(panel.walk().some(n=>n.textContent==="Render Scale"),"Quality group must render its controls");
const qualitySelects=panel.walk().filter(n=>n.tagName==="select");
assert.ok(qualitySelects.length===2 && qualitySelects.every(n=>n.value===""),"Quality selects must not assume persisted values");
groupNav.children[2].listeners.click();
assert.ok(panel.walk().some(n=>n.textContent==="Fast Leaves"),"Performance group must render its controls");
const performanceToggles=panel.walk().filter(n=>n.tagName==="input");
assert.ok(performanceToggles.length>=2 && performanceToggles.every(n=>n.indeterminate===true),"Performance toggles must start unsynchronized");

// Root Settings query inserts the Osmium group immediately after Video and does not mutate vanilla data.
let rootResponse;
engine.on("query:subscribed/root-query",data=>{rootResponse=data;});
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","root-query","settings-tabs-groups");
const nativeRoot={settings:[{id:"video",type:6},{id:"audio",type:6},{id:"accessibility",type:6}]};
engine.trigger("query:subscribed/root-query",nativeRoot);
assert.equal(JSON.stringify(rootResponse.settings.map(x=>x.id)),JSON.stringify(["video","osmium-options-group","audio","accessibility"]));
assert.deepEqual(nativeRoot.settings.map(x=>x.id),["video","audio","accessibility"]);
engine.trigger("query:updated/root-query",rootResponse);
assert.equal(rootResponse.settings.filter(x=>x.id==="osmium-options-group").length,1);

// Synthetic group metadata and page data.
let rootInfo,tabInfo,rootGroup,tabGroup;
for(const [event,assign] of [
 ["query:subscribed/info-root",v=>rootInfo=v],["query:subscribed/info-tab",v=>tabInfo=v],
 ["query:subscribed/group-root",v=>rootGroup=v],["query:subscribed/group-tab",v=>tabGroup=v]
])engine.on(event,assign);
const before=engine.nativeTriggers.filter(x=>x.name.startsWith("query:subscribe/")).length;
engine.trigger("query:subscribe/vanilla.menus.settingsGroupInfoQuery","info-root","osmium-options-group");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupInfoQuery","info-tab","osmium-options");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-root","osmium-options-group");
engine.trigger("query:subscribe/vanilla.menus.settingsGroupQuery","group-tab","osmium-options");
assert.equal(engine.nativeTriggers.filter(x=>x.name.startsWith("query:subscribe/")).length,before);
assert.equal(JSON.stringify(rootInfo),JSON.stringify({name:"",description:"",state:0}));
assert.equal(JSON.stringify(tabInfo),JSON.stringify({name:"Osmium Options",description:"Osmium mod settings.",state:0}));
assert.equal(JSON.stringify(rootGroup.settings),JSON.stringify([{id:"osmium-options",type:6}]));
assert.equal(JSON.stringify(tabGroup.settings),JSON.stringify([]));

// All 15 grouped controls map to fixed, registered event names; invalid values are rejected.
const values={
 vsync:-1,showFps:1,entityShadows:0,fpsCorner:3,fpsCap:120,guiScale:115,
 anisotropy:16,lighterMipmap:1,renderScale:75,pauseCap:30,entityDistance:24,
 entityOcclusion:1,fastLeaves:1,caveCulling:1,beaconRadius:48
};
for(const [option,value] of Object.entries(values))assert.equal(window.__osmiumSendOption(option,value),true,option);
assert.equal(window.__osmiumSendOption("fpsCap",77),false);
assert.equal(window.__osmiumSendOption("renderScale",88),false);
const sent=engine.nativeTriggers.filter(x=>x.name.startsWith("osmium:set:")).map(x=>x.name);
assert.equal(sent.length,Object.keys(values).length);
for(const [option,value] of Object.entries(values))assert.ok(sent.includes("osmium:set:"+option+":"+value));

// Unrelated vanilla Settings queries continue through the original engine bus.
let unrelated;
engine.on("query:subscribed/other-query",data=>{unrelated=data;});
engine.trigger("query:subscribe/vanilla.menus.settingsNumberQuery","other-query","video.renderDistance");
const payload={value:12,min:5,max:32};
engine.trigger("query:subscribed/other-query",payload);
assert.equal(unrelated,payload);
console.log("Osmium Settings catalog, actual HBUI route activation, fox host selector, grouped panel and 15 native event families: passed");
