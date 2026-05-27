#include "web_service.h"

namespace app {
namespace {

const char kIndexHtml[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CaveLink</title>
<style>
:root{color-scheme:dark;font-family:system-ui,-apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif;background:#090b0c;color:#f5f7fa}
*{box-sizing:border-box}
body{margin:0;background:#090b0c}
header{padding:18px 16px;background:#12343b;border-bottom:1px solid #29484f}
h1{margin:0;font-size:24px;font-weight:750}
.sub{margin-top:4px;color:#b8c5ca;font-size:14px}
main{padding:14px;max-width:760px;margin:0 auto}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:10px}
.card{background:#141819;border:1px solid #2b3335;border-radius:8px;padding:12px;min-height:78px}
.chart{background:#101415;border:1px solid #2b3335;border-radius:8px;padding:10px;margin-bottom:10px}
.chartTop{display:flex;align-items:center;justify-content:space-between;color:#95a4aa;font-size:12px;text-transform:uppercase;letter-spacing:.04em;margin-bottom:6px}
#rssiNow{font-size:14px;color:#f5f7fa;text-transform:none;letter-spacing:0}
canvas{display:block;width:100%;height:112px}
.label{color:#95a4aa;font-size:12px;text-transform:uppercase;letter-spacing:.04em}
.value{font-size:24px;font-weight:750;margin-top:5px;overflow-wrap:anywhere}
.wide{grid-column:1/-1}
.bar{height:16px;border:1px solid #465358;background:#0c0f10;margin-top:8px}
.fill{height:100%;width:0;background:#2e9afe}
.controls{display:grid;grid-template-columns:1fr;gap:8px;margin-top:8px}
.buttons{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
select,button{width:100%;border:1px solid #465358;background:#0c0f10;color:#f5f7fa;border-radius:6px;padding:10px;font:inherit}
button{background:#1b3c44;font-weight:750}
button.stop{background:#4a241f}
table{width:100%;border-collapse:collapse;margin-top:6px}
td{padding:8px 0;border-bottom:1px solid #252b2d}
td:last-child{text-align:right;font-weight:650}
.ok{color:#35d07f}.warn{color:#f0c94a}.bad{color:#ff6961}
th{color:#95a4aa;text-align:left;font-size:12px;text-transform:uppercase;padding:7px 0;border-bottom:1px solid #384145}
th:last-child,td:last-child{text-align:right}
</style>
</head>
<body>
<header><h1 id="title">CaveLink</h1><div class="sub" id="subtitle">Connecting...</div></header>
<main>
<section class="chart">
<div class="chartTop"><span>RSSI history</span><span id="rssiNow">--</span></div>
<canvas id="rssiChart" width="700" height="112"></canvas>
</section>
<section class="grid">
<div class="card"><div class="label">Link</div><div class="value" id="link">--</div></div>
<div class="card"><div class="label">Test</div><div class="value" id="test">--</div></div>
<div class="card"><div class="label">Progress</div><div class="value"><span id="progressText">0</span>%</div><div class="bar"><div class="fill" id="progress"></div></div></div>
<div class="card"><div class="label">Profile</div><div class="value" id="profile">--</div></div>
<div class="card"><div class="label">PDR</div><div class="value" id="pdr">--</div></div>
<div class="card"><div class="label">RSSI</div><div class="value" id="rssi">--</div></div>
<div class="card"><div class="label">SNR</div><div class="value" id="snr">--</div></div>
<div class="card"><div class="label">Missed</div><div class="value" id="missed">--</div></div>
<div class="card wide">
<div class="label">Walking Profile</div>
<div class="controls">
<select id="profileSelect"></select>
<div class="buttons">
<button id="applyProfile">Apply</button>
<button id="runRange">Range Test</button>
<button class="stop" id="stopTest">Stop</button>
</div>
<div class="sub" id="rangeInfo">Range idle</div>
</div>
</div>
<div class="card wide">
<div class="label">Details</div>
<table>
<tr><td>Peer</td><td id="peer">--</td></tr>
<tr><td>TX / RX</td><td id="txrx">--</td></tr>
<tr><td>RTT</td><td id="rtt">--</td></tr>
<tr><td>Battery</td><td id="battery">--</td></tr>
<tr><td>Clients</td><td id="clients">--</td></tr>
</table>
</div>
<div class="card wide">
<div class="label">Recent Results</div>
<table>
<thead><tr><th>Age</th><th>Profile</th><th>Local</th><th>Peer</th><th>PDR</th></tr></thead>
<tbody id="results"><tr><td colspan="5">No results yet</td></tr></tbody>
</table>
</div>
</section>
</main>
<script>
const cls=v=>v==="PASS"||v==="STABLE"||v==="TWO-WAY"?"ok":v==="FAIL"||v==="LOST"||v==="RADIO ERR"?"bad":"warn";
const rssiMin=-130,rssiMax=-20,rssiSamples=[];
function set(id,v){document.getElementById(id).textContent=v}
function profileLabel(p){return `P${p.id} ${Number(p.bandwidth).toFixed(1)}k SF${p.sf} ${p.tx_power}dBm`}
function populateProfiles(s){
 const select=document.getElementById("profileSelect");
 if(!s.profiles||!s.profiles.length)return;
 const current=String(s.walking_profile_id||s.profile_id);
 if(select.dataset.count!==String(s.profiles.length)){
  select.innerHTML=s.profiles.map(p=>`<option value="${p.id}">${profileLabel(p)}</option>`).join("");
  select.dataset.count=String(s.profiles.length);
 }
 if(document.activeElement!==select)select.value=current;
}
async function call(path){
 try{await fetch(path,{cache:"no-store"});setTimeout(refresh,250)}catch(e){}
}
function drawRssiChart(){
 const canvas=document.getElementById("rssiChart");
 const ctx=canvas.getContext("2d");
 const w=canvas.width,h=canvas.height,pad=26;
 ctx.clearRect(0,0,w,h);
 ctx.fillStyle="#0c0f10";
 ctx.fillRect(0,0,w,h);
 ctx.strokeStyle="#263034";
 ctx.lineWidth=1;
 ctx.font="11px system-ui,sans-serif";
 ctx.fillStyle="#95a4aa";
 for(const yv of [-120,-100,-80,-60,-40,-20]){
  const y=pad+((rssiMax-yv)/(rssiMax-rssiMin))*(h-pad*1.35);
  ctx.beginPath();ctx.moveTo(pad,y);ctx.lineTo(w-6,y);ctx.stroke();
  ctx.fillText(`${yv}`,3,y+4);
 }
 ctx.fillText("60s",pad,h-4);
 ctx.fillText("now",w-28,h-4);
 if(!rssiSamples.length){
  ctx.fillStyle="#65747a";
  ctx.fillText("No RSSI samples yet",pad+8,52);
  return;
 }
 const plotW=w-pad-8,plotH=h-pad*1.35;
 ctx.strokeStyle="#35d07f";
 ctx.lineWidth=2;
 ctx.beginPath();
 rssiSamples.forEach((v,i)=>{
  const x=pad+(plotW*(i/Math.max(59,1)));
  const clamped=Math.max(rssiMin,Math.min(rssiMax,v));
  const y=pad+((rssiMax-clamped)/(rssiMax-rssiMin))*plotH;
  if(i===0)ctx.moveTo(x,y);else ctx.lineTo(x,y);
 });
 ctx.stroke();
}
async function refreshStatus(){
 try{
  const r=await fetch("/api/status",{cache:"no-store"});
  const s=await r.json();
  set("title",`${s.role} ${s.node}`);
  set("subtitle",`${s.ssid}  ${s.ip}`);
  set("link",s.link);
  document.getElementById("link").className=`value ${cls(s.link)}`;
  set("test",s.test);
  document.getElementById("test").className=`value ${cls(s.test)}`;
  const p=Math.max(0,Math.min(100,Number(s.progress)||0));
  set("progressText",p.toFixed(0));
  document.getElementById("progress").style.width=`${p}%`;
  set("profile",`P${s.profile_id} ${Number(s.bandwidth).toFixed(1)}k SF${s.sf} ${s.tx_power} dBm`);
  populateProfiles(s);
  const rangeState=s.range_active?"running":(s.range_done?"done":"idle");
  const best=s.range_best_profile_id?`best P${s.range_best_profile_id} ${s.range_best_profile_name}`:"best --";
  set("rangeInfo",`Range ${rangeState} ${s.range_index}/${s.range_count} ${best}`);
  set("pdr",`${Number(s.pdr).toFixed(1)}%`);
  const hasRssi=s.rx>0&&Number.isFinite(Number(s.rssi));
  set("rssi",hasRssi?`${Number(s.rssi).toFixed(0)} dBm`:"--");
  set("rssiNow",hasRssi?`${Number(s.rssi).toFixed(0)} dBm`:"--");
  if(hasRssi){
    rssiSamples.push(Number(s.rssi));
    while(rssiSamples.length>60)rssiSamples.shift();
  }
  drawRssiChart();
  set("snr",s.rx>0?`${Number(s.snr).toFixed(1)} dB`:"--");
  set("missed",s.missed);
  set("peer",s.peer);
  set("txrx",`${s.tx} / ${s.rx}`);
  set("rtt",`${s.rtt_ms} ms`);
  set("battery",s.battery_mv>0?`${(s.battery_mv/1000).toFixed(2)} V`:"--");
  set("clients",s.clients);
 }catch(e){set("subtitle","Waiting for device...");drawRssiChart()}
}
async function refreshResults(){
 try{
  const r=await fetch("/api/results",{cache:"no-store"});
  const data=await r.json();
  const body=document.getElementById("results");
  if(!data.results||!data.results.length){
    body.innerHTML='<tr><td colspan="5">No results yet</td></tr>';
    return;
  }
  body.innerHTML=data.results.map(x=>{
    const peer=x.peer_known?(x.peer_passed?"PASS":"FAIL"):"--";
    const local=x.local_known?(x.local_passed?"PASS":"FAIL"):"--";
    const prof=`P${x.profile_id} ${Number(x.bandwidth).toFixed(1)}k SF${x.sf} ${x.tx_power}dBm`;
    return `<tr><td>${x.age_s}s</td><td>${prof}</td><td class="${cls(local)}">${local}</td><td class="${cls(peer)}">${peer}</td><td>${Number(x.pdr).toFixed(1)}%</td></tr>`;
  }).join("");
 }catch(e){}
}
function refresh(){refreshStatus();refreshResults()}
document.getElementById("applyProfile").addEventListener("click",()=>call(`/api/profile?id=${document.getElementById("profileSelect").value}`));
document.getElementById("runRange").addEventListener("click",()=>call("/api/range-test"));
document.getElementById("stopTest").addEventListener("click",()=>call("/api/stop"));
refresh();
setInterval(refresh,1000);
window.addEventListener("resize",drawRssiChart);
</script>
</body>
</html>
)rawliteral";

}  // namespace

bool WebService::begin(const char *ssid,
                       const char *password,
                       JsonProvider statusProvider,
                       JsonProvider testProvider,
                       JsonProvider resultsProvider,
                       ActionHandler actionHandler) {
  statusProvider_ = statusProvider;
  testProvider_ = testProvider;
  resultsProvider_ = resultsProvider;
  actionHandler_ = actionHandler;
  strlcpy(ssid_, ssid, sizeof(ssid_));
  strlcpy(password_, password, sizeof(password_));

  if (running_) {
    return true;
  }

  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);

  const bool ok = WiFi.softAP(ssid_, password_);
  if (!ok) {
    WiFi.mode(WIFI_OFF);
    return false;
  }

  if (!routesConfigured_) {
    configureRoutes();
    routesConfigured_ = true;
  }
  server_.begin();
  running_ = true;
  return true;
}

void WebService::stop() {
  if (running_) {
    server_.stop();
  }

  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  running_ = false;
}

void WebService::update() {
  if (running_) {
    server_.handleClient();
  }
}

uint8_t WebService::clientCount() const {
  return running_ ? static_cast<uint8_t>(WiFi.softAPgetStationNum()) : 0;
}

const char *WebService::ipText() const {
  if (!running_) {
    strlcpy(ipText_, "0.0.0.0", sizeof(ipText_));
    return ipText_;
  }

  const IPAddress ip = WiFi.softAPIP();
  snprintf(ipText_, sizeof(ipText_), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  return ipText_;
}

const char *WebService::statusText() const {
  return running_ ? "WEB READY" : "AP OFF";
}

void WebService::configureRoutes() {
  server_.on("/", HTTP_GET, [this]() { handleRoot(); });
  server_.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
  server_.on("/api/test", HTTP_GET, [this]() { handleStatus(); });
  server_.on("/api/results", HTTP_GET, [this]() { handleStatus(); });
  server_.on("/api/profile", HTTP_GET, [this]() { handleAction("profile", "id"); });
  server_.on("/api/range-test", HTTP_GET, [this]() { handleAction("range-test", "window"); });
  server_.on("/api/stop", HTTP_GET, [this]() { handleAction("stop", ""); });
  server_.onNotFound([this]() { handleNotFound(); });
}

void WebService::handleRoot() {
  server_.sendHeader("Cache-Control", "no-store");
  server_.send_P(200, "text/html", kIndexHtml);
}

void WebService::handleStatus() {
  server_.sendHeader("Cache-Control", "no-store");
  server_.sendHeader("Access-Control-Allow-Origin", "*");
  JsonProvider provider = statusProvider_;
  if (server_.uri() == "/api/test" && testProvider_ != nullptr) {
    provider = testProvider_;
  } else if (server_.uri() == "/api/results" && resultsProvider_ != nullptr) {
    provider = resultsProvider_;
  }
  server_.send(200, "application/json", provider ? provider() : "{}");
}

void WebService::handleAction(const char *action, const char *argName) {
  server_.sendHeader("Cache-Control", "no-store");
  server_.sendHeader("Access-Control-Allow-Origin", "*");
  int value = 0;
  if (argName[0] != '\0' && server_.hasArg(argName)) {
    value = server_.arg(argName).toInt();
  }
  server_.send(200, "application/json", actionHandler_ ? actionHandler_(action, value) : "{\"ok\":false}");
}

void WebService::handleNotFound() {
  server_.send(404, "text/plain", "not found");
}

}  // namespace app
