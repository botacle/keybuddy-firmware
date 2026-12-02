// The setup page Buddy hosts itself (hold BOOT 3 s, or no known Wi-Fi for
// a minute): Buddy becomes the password-protected Wi-Fi network "Buddy-Setup"; join it
// with a phone, tablet or laptop and the page opens by itself (captive
// portal: every web address leads to it), or go to http://192.168.4.1.
//
//   1. Wi-Fi   the networks Buddy has saved (home, work...; forget them),
//              the ones around (tap one, type the password, Connect), or
//              "Save for later" for one not in range now
//   2. Account the pair code from botacle.com, once Buddy is online
// Everything else (character, voice, plan) is set on botacle.com.
//
// The page is one HTML file with a little JavaScript: it reads /state and
// posts small forms; it works in Safari, Chrome, Firefox and the "sign in
// to network" windows of iOS, Android and macOS.
#pragma once

#include <WebServer.h>
#include <DNSServer.h>
#include <ArduinoJson.h>
#include "config.h"
#include "net.h"

namespace portal {

// Buddy's settings as the setup page edits them (the server has the same
// ones; whichever changed last wins: page changes are sent at the next
// check-in, voice changes come back with it).
struct Custom {
  String character = "buddy", mode = "budget", name, persona, search = "on";
  bool dirty = false;  // changed here, not sent yet
};
Custom custom;
Preferences store;

void loadCustom() {
  store.begin("custom");
  custom.character = store.getString("char", "buddy");
  custom.mode = store.getString("mode", "budget");
  custom.name = store.getString("name", "");
  custom.persona = store.getString("persona", "");
  custom.search = store.getString("search", "on");
  custom.dirty = store.getBool("dirty", false);
}

void saveCustom() {
  store.putString("char", custom.character);
  store.putString("mode", custom.mode);
  store.putString("name", custom.name);
  store.putString("persona", custom.persona);
  store.putString("search", custom.search);
  store.putBool("dirty", custom.dirty);
}

// What the rest of the firmware gives the page (set in AiBuddy.ino).
struct Hooks {
  int (*volume)() = nullptr;             // 0 min, 1 mid, 2 max
  void (*setVolume)(int level) = nullptr;
  void (*checkNow)() = nullptr;          // check in with the server now
  void (*prefsChanged)() = nullptr;      // send them at the next check-in
  String (*plan)() = nullptr;            // the website package's name, or "" (none)
  // Linking to a website account: the pair code from botacle.com.
  void (*pairCode)(const String& code) = nullptr;  // sent once Buddy is online
  String (*linkStatus)() = nullptr;      // "", "waiting", "linking", "ok", "error"
  String (*linkMessage)() = nullptr;     // said with it
  String (*linkAccess)() = nullptr;      // from the server: "open", "unpaired", "unpaid", "ok" ("" unknown)
};
Hooks hooks;

char hotspotPassword[13] = {};
WebServer* web = nullptr;
DNSServer* dns = nullptr;
uint32_t openedMs = 0, lastUseMs = 0;
bool openedByHand = false;
bool everVisited = false;     // a phone has loaded the page
bool closeAsked = false;      // Done tapped: the main loop closes it
// Joining a network chosen on the page:
String joinSsid, joinPass, joinResult;  // result: "", "joining", "ok", "failed", "saved"
uint32_t joinStartMs = 0;
bool checking = false;

bool isOpen() { return web != nullptr; }

const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang=en><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Buddy setup</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--ink:#16181d;--mute:#6b7280;--line:#e3e5ea;--acc:#2563eb;--ok:#15803d;--bad:#b91c1c}
@media (prefers-color-scheme:dark){:root{--bg:#0f1115;--card:#181b21;--ink:#eceef2;--mute:#9aa1ad;--line:#2a2f38;--acc:#6ea0ff;--ok:#4ade80;--bad:#f87171}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.45 -apple-system,system-ui,Segoe UI,Roboto,sans-serif}
main{max-width:560px;margin:0 auto;padding:16px 16px 40px}
h1{font-size:22px;margin:4px 0 2px}h2{font-size:17px;margin:0 0 10px}
.sub{color:var(--mute);margin:0 0 14px;font-size:14px}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:14px 16px;margin:12px 0}
.row{display:flex;align-items:center;gap:10px;padding:10px 0;border-top:1px solid var(--line)}.row:first-of-type{border-top:0}
.row .grow{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.mute{color:var(--mute);font-size:14px}.ok{color:var(--ok)}.bad{color:var(--bad)}
button{font:inherit;border:1px solid var(--line);background:var(--card);color:var(--ink);border-radius:10px;padding:9px 14px;cursor:pointer;min-height:42px}
button.pri{background:var(--acc);border-color:var(--acc);color:#fff}button:disabled{opacity:.5}
label{display:block;margin:10px 0 4px;font-size:14px;color:var(--mute)}
input,select,textarea{width:100%;font:inherit;padding:10px 12px;border:1px solid var(--line);border-radius:10px;background:var(--bg);color:var(--ink)}
textarea{min-height:70px;resize:vertical}
.net{width:100%;text-align:left;display:flex;gap:10px;align-items:center;border:0;border-top:1px solid var(--line);border-radius:0;padding:10px 2px;background:none}
.net:first-child{border-top:0}.bars{font-size:13px;color:var(--mute)}
.pw{display:flex;gap:8px}.pw input{flex:1}
.seg{display:flex;gap:6px}.seg button{flex:1}.seg button.on{background:var(--acc);border-color:var(--acc);color:#fff}
.msg{margin-top:10px;min-height:1.4em}
</style></head><body><main>
<h1>Buddy setup</h1><p class=sub id=top>Loading…</p>

<section class=card><h2>1. Wi-Fi</h2>
<div id=now class=mute></div>
<h3 class=mute style="font-size:14px;margin:14px 0 4px">Saved networks <span style="font-weight:400">(Buddy joins whichever is in range: home, work…)</span></h3><div id=saved></div>
<h3 class=mute style="font-size:14px;margin:14px 0 4px">Networks nearby <button id=rescan style="float:right;min-height:30px;padding:3px 10px">Scan again</button></h3>
<div id=seen></div>
<form id=join style="margin-top:8px">
<label for=ssid>Network name</label><input id=ssid autocomplete=off autocapitalize=none spellcheck=false placeholder="tap one above, or type it">
<label for=pass>Password</label><div class=pw><input id=pass type=password autocomplete=off autocapitalize=none spellcheck=false placeholder="leave empty if open"><button type=button id=show>Show</button></div>
<p class=pw style="margin:12px 0 0"><button class=pri style="flex:2">Connect</button><button type=button id=later style="flex:1">Save for later</button></p>
<p class=mute style="margin:6px 0 0">Save for later: a network that is not here now (work, a friend). Buddy joins it by itself when it is in range.</p>
<div class=msg id=joinmsg></div></form></section>

<section class=card id=paircard><h2>2. Link to your account</h2>
<div id=acct class=mute></div>
<form id=pairf>
<label for=code>Pair code from botacle.com</label><input id=code autocomplete=off autocapitalize=characters spellcheck=false maxlength=8 style="font-size:22px;letter-spacing:3px;text-transform:uppercase">
<p class=mute id=pairhint style="margin:6px 0 0"></p>
<p style="margin:12px 0 0"><button class=pri id=pairbtn style="width:100%">Link Buddy</button></p>
<div class=msg id=pairmsg></div></form></section>

<p><button id=done style="width:100%">Done – close setup</button></p>
<p class=mute style="text-align:center">Buddy's screen shows the same steps. Tap BOOT on Buddy to close setup.</p>
</main>
<script>
const $=id=>document.getElementById(id);let S={};
const post=(p,d)=>fetch(p,{method:"POST",headers:{"X-Buddy-Setup":"1","Content-Type":"application/x-www-form-urlencoded"},body:new URLSearchParams(d||{})}).then(r=>r.json()).catch(()=>({}));
const esc=s=>String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;","\"":"&quot;"}[c]));
// Pair codes: 6 of these (no 0/O, 1/I/L), as on the server.
const AL="ABCDEFGHJKMNPQRSTUVWXYZ23456789";
function okCode(t){const c=String(t).toUpperCase().replace(/[^A-Z0-9]/g,"");return c.length===6&&[...c].every(x=>AL.includes(x))?c:null;}
const bars=r=>r>-55?"▂▄▆█":r>-67?"▂▄▆":r>-78?"▂▄":"▂";
function draw(s){if(!s||s.saved===undefined)return;S=s;
 $("top").textContent=s.online?"Buddy is online ("+s.ssid+"). Now link it to your account.":"Buddy is offline: choose your Wi-Fi first.";
 $("now").innerHTML=s.online?"<span class=ok>●</span> Connected to <b>"+esc(s.ssid)+"</b> · "+esc(s.ip):"<span class=bad>●</span> Not connected";
 $("saved").innerHTML=s.saved.length?s.saved.map(n=>"<div class=row><span class=grow>"+esc(n.ssid)+(n.ssid===s.ssid?" <span class=ok>(connected)</span>":"")+(n.builtin?" <span class=mute>· built in</span>":"")+"</span>"+(n.builtin?"":"<button data-f=\""+esc(n.ssid)+"\">Forget</button>")+"</div>").join(""):"<p class=mute>None yet.</p>";
 $("seen").innerHTML=s.seen.length?s.seen.map(n=>"<button class=net data-s=\""+esc(n.ssid)+"\"><span class=grow>"+esc(n.ssid)+(n.saved?" <span class=mute>· saved</span>":"")+"</span><span class=bars>"+(n.open?"open ":"🔒 ")+bars(n.rssi)+"</span></button>").join(""):"<p class=mute>No networks found. Scan again.</p>";
 const j=s.join;$("joinmsg").innerHTML=j.result==="full"?"Could not save. If all eight slots are used, forget one network first.":j.result==="joining"?"Joining "+esc(j.ssid)+"… (up to 20 s; if this page stops, join Buddy-Setup again)":j.result==="ok"?"<span class=ok>Connected to "+esc(j.ssid)+". Saved.</span>":j.result==="failed"?"<span class=bad>Could not join "+esc(j.ssid)+". Check the name and password.</span>":j.result==="saved"?"<span class=ok>Saved "+esc(j.ssid)+". Buddy joins it when it is in range.</span>":"";
 // Step 2 only once Buddy is online: the code goes straight to the server.
 const on=!!s.online,a=s.link.access,l=s.link;
 $("paircard").style.opacity=on?"1":".55";$("code").disabled=!on;$("pairbtn").disabled=!on||l.status==="linking";
 $("pairhint").innerHTML=on?"Sign in at botacle.com, tap <b>Add a buddy</b> and type the 6-character code here.":"Connect Buddy to Wi-Fi first (step 1).";
 $("acct").innerHTML=(a==="ok"?"<span class=ok>●</span> Linked to your account. Your plan is active.":a==="unpaid"?"<span class=ok>●</span> Linked. Choose a plan at botacle.com to start talking.":a==="unpaired"?"<span class=bad>●</span> Not linked to an account yet.":"")+"<br>This Buddy's ID: "+esc(s.id);
 $("pairmsg").innerHTML=l.status==="waiting"||l.status==="linking"?"Linking…":l.status==="ok"?"<span class=ok>"+esc(l.message)+"</span>":l.status==="error"?"<span class=bad>"+esc(l.message)+"</span>":"";
 if(l.status==="ok")$("code").value="";
}
const load=()=>fetch("/state",{cache:"no-store"}).then(r=>r.json()).then(draw).catch(()=>{});
document.addEventListener("click",e=>{const t=e.target.closest("button");if(!t)return;
 if(t.dataset.s!==undefined){$("ssid").value=t.dataset.s;$("pass").value="";$("pass").focus();}
 if(t.dataset.f!==undefined&&confirm("Forget "+t.dataset.f+"?"))post("/forget",{ssid:t.dataset.f}).then(draw);});
$("show").onclick=()=>{const p=$("pass");p.type=p.type==="password"?"text":"password";$("show").textContent=p.type==="password"?"Show":"Hide";};
$("rescan").onclick=()=>{$("seen").innerHTML="<p class=mute>Scanning…</p>";post("/scan").then(draw);};
const ssidOk=()=>{const v=$("ssid").value.trim();if(!v)$("joinmsg").textContent="Pick or type a network name.";return v;};
$("join").onsubmit=e=>{e.preventDefault();const ssid=ssidOk();if(ssid)post("/join",{ssid,pass:$("pass").value}).then(draw);};
$("later").onclick=()=>{const ssid=ssidOk();if(ssid)post("/save",{ssid,pass:$("pass").value}).then(s=>{$("pass").value="";draw(s);});};
$("pairf").onsubmit=e=>{e.preventDefault();if(!S.online)return;const code=okCode($("code").value);
 if(!code){$("pairmsg").innerHTML="<span class=bad>That is not a pair code. It has 6 letters and numbers (no 0, O, 1, I or L). Check for a typo.</span>";return;}
 post("/pair",{code}).then(draw);};
let isClosed=false;
function closed(why){isClosed=true;document.body.innerHTML="<main><h1>All set</h1><p class=sub>"+why+" You can leave the Buddy-Setup network. To open setup again, hold BOOT on Buddy for 3 seconds.</p></main>";}
$("done").onclick=()=>post("/done").then(()=>closed("Setup is closed."));
// Closed on Buddy (BOOT, or 10 minutes unused): this page says so too.
let fails=0;
setInterval(()=>{if(document.hidden||isClosed)return;fetch("/state",{cache:"no-store"}).then(r=>r.json()).then(s=>{fails=0;draw(s);}).catch(()=>{if(++fails>=2)closed("Setup was closed on Buddy.");});},2500);
load();
</script></body></html>)HTML";

void sendState() {
  JsonDocument d;
  const bool online = WiFi.status() == WL_CONNECTED;
  d["online"] = online;
  d["ssid"] = online ? WiFi.SSID() : "";
  d["ip"] = online ? WiFi.localIP().toString() : "";
  // Networks Buddy remembers: saved here (can be forgotten) and the one
  // built into the firmware (secrets.h).
  JsonArray saved = d["saved"].to<JsonArray>();
  net::Network list[net::MAX_SAVED];
  int n;
  net::loadSaved(list, n);
  bool builtinListed = false;
  for (int i = 0; i < n; i++) {
    JsonObject o = saved.add<JsonObject>();
    o["ssid"] = list[i].ssid;
    builtinListed |= list[i].ssid == WIFI_SSID;
  }
  if (!builtinListed && strlen(WIFI_SSID)) {
    JsonObject o = saved.add<JsonObject>();
    o["ssid"] = WIFI_SSID;
    o["builtin"] = true;
  }
  JsonArray seen = d["seen"].to<JsonArray>();
  for (int i = 0; i < net::seenCount; i++) {
    String pass;
    JsonObject o = seen.add<JsonObject>();
    o["ssid"] = net::seen[i].ssid;
    o["rssi"] = net::seen[i].rssi;
    o["open"] = net::seen[i].open;
    o["saved"] = net::known(net::seen[i].ssid, pass);
  }
  JsonObject join = d["join"].to<JsonObject>();
  join["ssid"] = joinSsid;
  join["result"] = joinResult;
  d["id"] = net::deviceId();
  JsonObject link = d["link"].to<JsonObject>();
  link["status"] = hooks.linkStatus ? hooks.linkStatus() : "";
  link["message"] = hooks.linkMessage ? hooks.linkMessage() : "";
  link["access"] = hooks.linkAccess ? hooks.linkAccess() : "";
  String json;
  serializeJson(d, json);
  web->sendHeader("Cache-Control", "no-store");
  web->send(200, "application/json", json);
}

void touched() {
  lastUseMs = millis();
  everVisited = true;
}

void open(bool byHand) {
  if (web) return;
  openedMs = lastUseMs = millis();
  openedByHand = byHand;
  everVisited = closeAsked = false;
  joinResult = "";
  WiFi.mode(WIFI_AP_STA);
  // Offline, the Wi-Fi keeps hunting for its old network, which moves the
  // setup network's channel and drops the phone: stop that while open.
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false);
  }
  String savedPassword = store.getString("setupPass", "");
  if (savedPassword.length() == 12) {
    savedPassword.toCharArray(hotspotPassword, sizeof(hotspotPassword));
  } else {
    uint8_t randomBytes[6];
    esp_fill_random(randomBytes, sizeof(randomBytes));
    for (size_t i = 0; i < sizeof(randomBytes); ++i) {
      snprintf(hotspotPassword + 2 * i, 3, "%02x", randomBytes[i]);
    }
    store.putString("setupPass", hotspotPassword);
  }
  if (!WiFi.softAP(WIFI_SETUP_AP, hotspotPassword)) {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    return;
  }
  net::scan();
  dns = new DNSServer();
  dns->setErrorReplyCode(DNSReplyCode::NoError);
  dns->start(53, "*", WiFi.softAPIP());
  web = new WebServer(WiFi.softAPIP(), 80);
  static const char* headers[] = {"X-Buddy-Setup"};
  web->collectHeaders(headers, 1);
  web->addMiddleware([](WebServer& server, Middleware::Callback next) {
    if (server.method() == HTTP_POST && server.header("X-Buddy-Setup") != "1") {
      server.send(403, "text/plain", "Open the setup page on Buddy.");
      return true;
    }
    return next();
  });

  web->on("/", HTTP_GET, [] {
    touched();
    web->sendHeader("Cache-Control", "no-store");
    web->send_P(200, "text/html", PAGE);
  });
  web->on("/state", HTTP_GET, [] { touched(); sendState(); });
  web->on("/scan", HTTP_POST, [] {
    touched();
    net::scan();
    sendState();
  });
  web->on("/join", HTTP_POST, [] {
    touched();
    joinSsid = web->arg("ssid");
    joinSsid.trim();
    joinPass = web->arg("pass");
    if (joinSsid.length() && joinSsid.length() <= 32 && joinPass.length() <= 64) {
      joinResult = "joining";
      joinStartMs = millis();
      WiFi.disconnect(false);
      delay(100);
      WiFi.begin(joinSsid.c_str(), joinPass.c_str());
    }
    sendState();
  });
  web->on("/forget", HTTP_POST, [] {
    touched();
    net::forgetNetwork(web->arg("ssid"));
    sendState();
  });
  // A network that is not here now (work...): Buddy joins it when in range.
  web->on("/save", HTTP_POST, [] {
    touched();
    String ssid = web->arg("ssid");
    ssid.trim();
    if (ssid.length() && ssid.length() <= 32 && web->arg("pass").length() <= 64) {
      bool saved = net::saveNetwork(ssid, web->arg("pass"));
      joinSsid = ssid;
      joinResult = saved ? "saved" : "full";
    }
    sendState();
  });
  web->on("/pair", HTTP_POST, [] {
    touched();
    if (hooks.pairCode) hooks.pairCode(web->arg("code"));
    sendState();
  });
  web->on("/done", HTTP_POST, [] {
    closeAsked = true;
    web->send(200, "application/json", "{\"ok\":true}");
  });
  // Phones, tablets and laptops test for a captive portal with these: any
  // answer but the expected one makes them open the page by themselves.
  web->onNotFound([] {
    web->sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    web->send(302, "text/plain", "");
  });
  web->begin();
}

void close() {
  if (!web) return;
  web->stop();
  dns->stop();
  delete web;
  delete dns;
  web = nullptr;
  dns = nullptr;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (WiFi.status() != WL_CONNECTED) net::joinBest();
}

// Call often from the main loop. Tracks a join started on the page.
void service() {
  if (!web) return;
  dns->processNextRequest();
  web->handleClient();
  if (joinResult == "joining") {
    if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == joinSsid) {
      joinResult = net::saveNetwork(joinSsid, joinPass) ? "ok" : "full";
      joinPass = "";
    } else if (millis() - joinStartMs > 20000) {
      joinResult = "failed";
      joinPass = "";
      WiFi.disconnect(false);  // stop trying the wrong one
      delay(100);
      net::joinBest();  // back to a network Buddy knows, if any
    }
  }
}

// Stations (phones...) on the setup network now.
int visitors() { return web ? WiFi.softAPgetStationNum() : 0; }

}  // namespace portal
