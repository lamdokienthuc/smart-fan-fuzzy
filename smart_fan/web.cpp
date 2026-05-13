#include "web.h"
#include "config.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>

static WebServer server(WEB_PORT);

// ── Shared state (updated by main loop via webUpdateState) ─────────────────
static struct {
    float temp, hum, hi, dist;
    int   pwm, pct;
    bool  person, manual, valid;
    char  hl[12], huml[12], fl[12];
} state = {};

// ── Pending control command (set by /control handler) ─────────────────────
static WebCtrlCmd pendingCtrl = {};

// ── HTML dashboard (served once; browser polls /data every 2s) ────────────
static const char HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Fan</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{background:#0d1117;color:#c9d1d9;font-family:'Segoe UI',system-ui,sans-serif;min-height:100vh}
.hdr{background:linear-gradient(135deg,#161b22,#21262d);padding:14px 20px;display:flex;align-items:center;justify-content:space-between;border-bottom:1px solid #30363d;flex-wrap:wrap;gap:8px}
.hdr h1{font-size:1.25rem;color:#58a6ff;font-weight:700}
.hdr-sub{font-size:.7rem;color:#8b949e;margin-top:2px}
.dot{width:9px;height:9px;border-radius:50%;background:#f85149;display:inline-block;margin-right:5px;animation:pulse 2s infinite}
.dot.on{background:#3fb950;animation:none}
@keyframes pulse{0%,100%{opacity:1}50%{opacity:.3}}
.grid{max-width:980px;margin:18px auto;padding:0 14px;display:grid;grid-template-columns:repeat(auto-fit,minmax(268px,1fr));gap:14px}
.card{background:#161b22;border:1px solid #30363d;border-radius:10px;padding:18px}
.ct{font-size:.7rem;font-weight:700;color:#8b949e;text-transform:uppercase;letter-spacing:.08em;margin-bottom:14px}
.big{font-size:2rem;font-weight:700;color:#e6edf3}
.unit{font-size:.88rem;color:#8b949e}
.mrow{display:flex;justify-content:space-between;align-items:flex-end;margin-bottom:10px}
.lbl{font-size:.7rem;color:#8b949e;margin-bottom:3px}
.hi-box{background:#0d1117;border-radius:8px;padding:12px;margin:10px 0}
.hi-val{font-size:1.9rem;font-weight:700;color:#ffa657}
.bar-bg{background:#0d1117;border-radius:6px;height:14px;overflow:hidden;margin:10px 0}
.bar{height:100%;border-radius:6px;transition:width .5s ease;background:linear-gradient(90deg,#1f6feb,#58a6ff)}
.chip{display:inline-block;background:#21262d;border:1px solid #30363d;border-radius:12px;padding:3px 10px;font-size:.7rem;color:#8b949e;margin:2px}
.chip.on{background:#1f6feb22;border-color:#58a6ff;color:#58a6ff}
.pres{display:flex;align-items:center;gap:10px;background:#0d1117;border-radius:8px;padding:12px;margin-bottom:14px}
.pres-ico{font-size:2rem}
.pres-txt{font-size:.95rem;font-weight:600}
.pyes .pres-txt{color:#3fb950}
.pno .pres-txt{color:#f85149}
.ir{display:flex;justify-content:space-between;font-size:.76rem;color:#8b949e;padding:5px 0;border-bottom:1px solid #21262d}
.ir:last-child{border:none}
.iv{color:#c9d1d9;font-weight:500}
.mbadge{display:inline-block;padding:3px 11px;border-radius:10px;font-size:.72rem;font-weight:700;margin-left:5px}
.m-a{background:#1a4a1f;color:#3fb950;border:1px solid #238636}
.m-m{background:#3a1a6e;color:#d2a8ff;border:1px solid #6e40c9}
.btn{border:none;border-radius:7px;padding:8px 16px;font-size:.82rem;font-weight:600;cursor:pointer;transition:all .15s}
.ba{background:#1a4a1f;color:#3fb950;border:1px solid #238636}
.ba:hover{background:#238636}
.ba.act{box-shadow:0 0 0 2px #3fb950}
.bm{background:#1a1a4e;color:#79c0ff;border:1px solid #1f6feb}
.bm:hover{background:#1f6feb22}
.bm.act{box-shadow:0 0 0 2px #79c0ff}
.bp{background:#0d1117;color:#8b949e;border:1px solid #30363d;padding:7px 13px}
.bp:hover{border-color:#58a6ff;color:#58a6ff}
.bp.act{background:#1f6feb18;border-color:#58a6ff;color:#58a6ff}
.brow{display:flex;gap:7px;flex-wrap:wrap;margin-bottom:8px}
.sl{width:100%;height:5px;-webkit-appearance:none;background:#21262d;border-radius:3px;outline:none;cursor:pointer}
.sl::-webkit-slider-thumb{-webkit-appearance:none;width:16px;height:16px;border-radius:50%;background:#58a6ff;cursor:pointer}
.sl-v{font-size:.78rem;color:#58a6ff;text-align:right;margin-top:4px;font-weight:600}
.sbtn{width:100%;margin-top:10px;background:#1f6feb;color:#fff;padding:9px;border-radius:7px;border:none;font-size:.84rem;font-weight:600;cursor:pointer;transition:background .15s}
.sbtn:hover{background:#388bfd}
.cl{font-size:.7rem;color:#8b949e;margin-bottom:6px}
.fb{margin-top:10px;font-size:.78rem;display:none}
.full{grid-column:1/-1}
.fan{display:inline-block}
.spin{animation:rot .8s linear infinite}
@keyframes rot{to{transform:rotate(360deg)}}
@media(max-width:580px){.grid{grid-template-columns:1fr}.full{grid-column:1}}
</style>
</head>
<body>

<div class="hdr">
  <div>
    <h1>🌀 Smart Fan Dashboard</h1>
    <div class="hdr-sub">ESP32 · Mamdani 3 đầu vào · REST API</div>
  </div>
  <div style="text-align:right">
    <div><span class="dot" id="dot"></span><span style="font-size:.78rem;color:#8b949e" id="connTxt">Đang kết nối…</span></div>
    <div style="font-size:.66rem;color:#484f58;margin-top:3px" id="lastUpd">Chưa nhận dữ liệu</div>
  </div>
</div>

<div class="grid">

  <div class="card">
    <div class="ct">🌡 Cảm biến môi trường</div>
    <div class="mrow">
      <div><div class="lbl">Nhiệt độ (DHT22)</div><span class="big" id="temp">–</span><span class="unit"> °C</span></div>
      <div style="text-align:right"><div class="lbl">Độ ẩm (DHT22)</div><span class="big" id="hum">–</span><span class="unit"> %</span></div>
    </div>
    <div class="hi-box">
      <div class="lbl" style="margin-bottom:4px">Heat Index · cảm giác nhiệt (Steadman)</div>
      <span class="hi-val" id="hi">–</span><span class="unit" style="font-size:.95rem"> °C</span>
    </div>
    <div><div class="lbl">Khoảng cách (HC-SR04)</div><span class="big" style="font-size:1.5rem" id="dist">–</span><span class="unit"> cm</span></div>
  </div>

  <div class="card">
    <div class="ct"><span class="fan" id="fanIco">🌀</span>&nbsp;Tốc độ quạt</div>
    <div style="text-align:center;padding:6px 0">
      <span class="big" style="font-size:2.6rem" id="pct">–</span><span class="unit" style="font-size:1.05rem">%</span>
      <span style="font-size:.72rem;color:#484f58;margin-left:8px">PWM <span id="pwm">–</span>/255</span>
    </div>
    <div class="bar-bg"><div class="bar" id="bar" style="width:0"></div></div>
    <div style="margin-top:14px">
      <div class="cl">Nhãn Fuzzy (dominant)</div>
      <div style="margin-top:6px">
        <span class="chip" id="cHeat">–</span>
        <span class="chip" id="cHum">–</span>
        <span class="chip" id="cFan">–</span>
        <span class="mbadge m-a" id="modeBadge" style="display:none">AUTO</span>
      </div>
    </div>
  </div>

  <div class="card">
    <div class="ct">👤 Hiện diện &amp; Trạng thái</div>
    <div class="pres pno" id="presBox">
      <div class="pres-ico" id="presIco">🚫</div>
      <div>
        <div class="pres-txt" id="presTxt">Không có người</div>
        <div style="font-size:.68rem;color:#8b949e">PIR · Siêu âm · Grace 60s</div>
      </div>
    </div>
    <div class="ir"><span>Chế độ</span><span class="iv" id="sMode">–</span></div>
    <div class="ir"><span>WiFi RSSI</span><span class="iv" id="rssi">–</span></div>
    <div class="ir"><span>Uptime</span><span class="iv" id="uptime">–</span></div>
    <div class="ir"><span>Cảm biến</span><span class="iv" id="valid">–</span></div>
  </div>

  <div class="card full">
    <div class="ct">🎛 Điều khiển trực tiếp (HTTP → ESP32)</div>
    <div style="display:flex;gap:22px;flex-wrap:wrap;align-items:flex-start">

      <div style="flex:0 0 auto">
        <div class="cl">Chế độ hoạt động</div>
        <div class="brow">
          <button class="btn ba act" id="bAuto" onclick="doAuto()">⚙ AUTO</button>
          <button class="btn bm" id="bMan" onclick="enterManual()">🔧 MANUAL</button>
        </div>
        <div style="font-size:.68rem;color:#484f58;line-height:1.6">
          AUTO: Fuzzy logic tự điều chỉnh theo cảm biến<br>
          MANUAL: Đặt tốc độ cố định, bỏ qua cảm biến
        </div>
      </div>

      <div style="flex:1;min-width:250px" id="manPanel">
        <div class="cl">Preset tốc độ</div>
        <div class="brow">
          <button class="btn bp" id="pL" onclick="setP(70,'pL')">LOW</button>
          <button class="btn bp" id="pM" onclick="setP(130,'pM')">MED</button>
          <button class="btn bp" id="pH" onclick="setP(190,'pH')">HIGH</button>
          <button class="btn bp" id="pX" onclick="setP(255,'pX')">MAX</button>
        </div>
        <div style="margin-top:12px">
          <div class="cl">PWM tùy chỉnh (0 – 255)</div>
          <input type="range" class="sl" id="sl" min="0" max="255" value="130" oninput="onSl(this.value)">
          <div class="sl-v">PWM: <span id="slV">130</span> / 255 &nbsp;·&nbsp; <span id="slP">51</span>%</div>
        </div>
        <button class="sbtn" onclick="sendMan()">▶ Gửi lệnh MANUAL</button>
      </div>

    </div>
    <div class="fb" id="fb"></div>
  </div>

</div>

<script>
let curPWM = 130;

function poll() {
  fetch('/data')
    .then(r => { if (!r.ok) throw 0; return r.json(); })
    .then(d => { dot(1); upd(d); })
    .catch(() => dot(0));
  setTimeout(poll, 2000);
}

function dot(on) {
  g('dot').className = 'dot' + (on ? ' on' : '');
  g('connTxt').textContent = on ? 'ESP32 Đã kết nối' : 'Mất kết nối ESP32…';
}

function upd(d) {
  s('temp',  d.temp  != null ? (+d.temp).toFixed(1)  : '–');
  s('hum',   d.hum   != null ? Math.round(d.hum)     : '–');
  s('hi',    d.hi    != null ? (+d.hi).toFixed(1)    : '–');
  s('dist',  d.dist  != null ? Math.round(d.dist)    : '–');
  s('pct',   d.pct   != null ? d.pct  : '–');
  s('pwm',   d.pwm   != null ? d.pwm  : '–');
  g('bar').style.width = (d.pct || 0) + '%';
  const man = d.manual === true;
  const prs = d.person === true;
  d.pct > 0 ? g('fanIco').classList.add('spin') : g('fanIco').classList.remove('spin');
  g('presBox').className = 'pres ' + (prs ? 'pyes' : 'pno');
  s('presIco', prs ? '🧑' : '🚫');
  s('presTxt', prs ? 'Có người' : 'Không có người');
  s('sMode',  man ? 'MANUAL' : 'AUTO');
  s('rssi',   d.rssi  != null ? d.rssi + ' dBm' : '–');
  s('uptime', d.up    != null ? fmtUp(d.up)     : '–');
  s('valid',  d.valid === false ? '⚠ Lỗi cảm biến' : '✓ OK');
  chip('cHeat', d.hl);
  chip('cHum',  d.huml);
  chip('cFan',  d.fl);
  const mb = g('modeBadge');
  mb.style.display = 'inline-block';
  mb.textContent   = man ? 'MANUAL' : 'AUTO';
  mb.className     = 'mbadge ' + (man ? 'm-m' : 'm-a');
  syncBtns(man);
  g('lastUpd').textContent = 'Cập nhật: ' + new Date().toLocaleTimeString('vi-VN');
}

function g(id)      { return document.getElementById(id); }
function s(id, v)   { const e = g(id); if (e) e.textContent = v; }
function chip(id,v) { const e = g(id); if(!e) return; e.textContent=v||'–'; e.className='chip'+(v&&v!=='–'?' on':''); }
function fmtUp(sec) { const h=Math.floor(sec/3600),m=Math.floor(sec%3600/60),s=sec%60; return h?h+'h '+m+'m':m?m+'m '+s+'s':s+'s'; }

function post(obj) {
  fetch('/control', { method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(obj) })
    .then(r => fb(r.ok ? '✓ Lệnh đã gửi tới ESP32' : '⚠ ESP32 trả lỗi', r.ok ? '#3fb950' : '#f85149'))
    .catch(() => fb('⚠ Không kết nối được ESP32', '#f85149'));
}

function doAuto()   { post({mode:'AUTO'}); syncBtns(false); }
function enterManual() { syncBtns(true); }
function setP(pwm, bid) {
  curPWM = pwm; g('sl').value = pwm; onSl(pwm);
  ['pL','pM','pH','pX'].forEach(id => g(id).classList.remove('act'));
  g(bid).classList.add('act');
  syncBtns(true);
}
function onSl(v) {
  curPWM = +v; s('slV', v); s('slP', Math.round(v/255*100));
  ['pL','pM','pH','pX'].forEach(id => g(id).classList.remove('act'));
}
function sendMan() { post({mode:'MANUAL', pwm: curPWM}); }

function syncBtns(man) {
  g('bAuto').className = 'btn ba' + (man ? '' : ' act');
  g('bMan').className  = 'btn bm' + (man ? ' act' : '');
  g('manPanel').style.opacity       = man ? '1' : '.4';
  g('manPanel').style.pointerEvents = man ? 'auto' : 'none';
}

function fb(msg, color) {
  const e = g('fb'); e.textContent = msg; e.style.color = color; e.style.display = 'block';
  setTimeout(() => e.style.display = 'none', 3000);
}

syncBtns(false);
poll();
</script>
</body>
</html>
)rawliteral";

// ── /data handler ──────────────────────────────────────────────────────────
static void handleData() {
    StaticJsonDocument<256> doc;
    doc["temp"]  = round(state.temp  * 10) / 10.0;
    doc["hum"]   = round(state.hum   * 10) / 10.0;
    doc["hi"]    = round(state.hi    * 10) / 10.0;
    doc["dist"]  = (int)round(state.dist);
    doc["pwm"]   = state.pwm;
    doc["pct"]   = state.pct;
    doc["person"]= state.person;
    doc["manual"]= state.manual;
    doc["valid"] = state.valid;
    doc["hl"]    = state.hl;
    doc["huml"]  = state.huml;
    doc["fl"]    = state.fl;
    doc["rssi"]  = WiFi.RSSI();
    doc["up"]    = (unsigned long)(millis() / 1000UL);

    char buf[256];
    serializeJson(doc, buf);
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", buf);
}

// ── /control handler ───────────────────────────────────────────────────────
static void handleControl() {
    if (!server.hasArg("plain")) { server.send(400, "text/plain", "Bad Request"); return; }

    StaticJsonDocument<128> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "JSON Error"); return; }

    const char* mode = doc["mode"];
    if (!mode) { server.send(400, "text/plain", "Missing mode"); return; }

    if (strcmp(mode, "MANUAL") == 0) {
        pendingCtrl.manual  = true;
        pendingCtrl.pwm     = constrain((int)(doc["pwm"] | 0), 0, 255);
    } else {
        pendingCtrl.manual  = false;
        pendingCtrl.pwm     = 0;
    }
    pendingCtrl.updated = true;

    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", "{\"ok\":true}");
}

static void handleRoot() {
    server.send_P(200, "text/html", HTML);
}

static void handleNotFound() {
    server.send(404, "text/plain", "Not Found");
}

// ── Public API ─────────────────────────────────────────────────────────────
void webInit() {
    server.on("/",        HTTP_GET,  handleRoot);
    server.on("/data",    HTTP_GET,  handleData);
    server.on("/control", HTTP_POST, handleControl);
    server.onNotFound(handleNotFound);
    server.begin();
    Serial.printf("[WEB] Dashboard: http://%s/\n", WiFi.localIP().toString().c_str());
}

void webLoop() {
    server.handleClient();
}

void webUpdateState(float temp, float hum, float hi, float dist,
                    int pwm, bool person, bool manual, bool valid,
                    const char* heatLbl, const char* humLbl, const char* fanLbl) {
    state.temp   = temp;
    state.hum    = hum;
    state.hi     = hi;
    state.dist   = dist;
    state.pwm    = pwm;
    state.pct    = (int)round(pwm / 255.0f * 100);
    state.person = person;
    state.manual = manual;
    state.valid  = valid;
    strncpy(state.hl,   heatLbl, sizeof(state.hl)  - 1);
    strncpy(state.huml, humLbl,  sizeof(state.huml) - 1);
    strncpy(state.fl,   fanLbl,  sizeof(state.fl)  - 1);
}

WebCtrlCmd webGetControl() {
    WebCtrlCmd cmd = pendingCtrl;
    pendingCtrl.updated = false;
    return cmd;
}
