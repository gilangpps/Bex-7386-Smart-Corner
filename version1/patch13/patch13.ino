// SmartHome_DHT11_Wemos_D1Mini_AP_DS3231_SSD1306_SetTime_Combined_Full.ino
// Features:
// - AP-only Wemos D1 Mini web dashboard
// - DS3231 RTC time sync (/settime) and Sync Time button
// - DHT11 (D7) temperature/humidity with retry logic
// - SSD1306 (I2C SDA=D2, SCL=D1) OLED 128x32 with bitmaps/icons and sequence
// - LED main on D6 with modes: normal (PWM), breathing, fireplace (random flicker)
// - LED_ward on D8 default schedule 18:00-06:00 (can be toggled/overridden)
// - ALERT: LED_PIN blinks rapidly when temp > 27°C AND humidity < 60%
// - Web endpoints: /, /status, /led, /mode, /brightness, /autoschedule, /settime, /ward
// - UI: mode selection, brightness slider, toggles, ward controls
//
// Required libraries:
// - ESP8266WiFi
// - ESP8266WebServer
// - DHT
// - Wire
// - RTClib
// - Adafruit_GFX
// - Adafruit_SSD1306
//
// Wiring summary:
// - DHT11 DATA -> D7 (GPIO13). VCC -> 3.3V, GND -> GND. (10kΩ pull-up on DATA recommended)
// - LED (main) -> D6 (GPIO12)
// - LED_ward -> D8 (GPIO15)
// - SSD1306 SDA -> D2, SCL -> D1 (I2C). DS3231 SDA -> D2, SCL -> D1.
// - A0 used for randomSeed
//
// Serial monitor: 115200 baud.
// AP SSID: BEX Mini-TechLab, password: yourpassid
//

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DHT.h>
#include <Wire.h>
#include <RTClib.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ===== USER CONFIG =====
const char* AP_SSID = "BEX Mini-TechLab";
const char* AP_PASS = "04012025";   // >=8 chars

// OLED config (128x32)
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 32
#define OLED_RESET    -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// DHT
#define DHTPIN D5        // Use D7 for DHT (GPIO13) - changed from D5 to avoid conflicts
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

// RTC
RTC_DS3231 rtc;

// Web server
ESP8266WebServer server(80);

// LED / PWM
#define LED_PIN D6       // main controllable LED
#define LED_WARD_PIN D8  // ward LED
#define PWM_FREQ 1000
#define PWM_RANGE 255

// ===== STATE =====
// D5 (main) states
bool ledUserOverride = false;       // if true, user explicitly toggled main LED
bool ledManualState = false;        // desired state when user overrides (true=on)
enum Mode {MODE_NORMAL=0, MODE_BREATHING=1, MODE_FIREPLACE=2};
Mode ledMode = MODE_NORMAL;
int brightnessPercent = 100;        // for MODE_NORMAL (0..100)

// D8 (ward) states
bool ledWardUserOverride = false;   // if true, user explicitly set ward
bool ledWardManualState = false;    // desired ward state when user overrides (true=on)
bool ledWardDefaultAuto = true;     // default: follow schedule

// breathing
unsigned long lastBreathUpdate = 0;
int breathVal = 25;
int breathDir = 1;
const int BREATH_MIN = 25;
const int BREATH_MAX = 255;
const int BREATH_STEP = 2;
const unsigned long BREATH_INTERVAL = 35; // ms per step ~8s full cycle

// fireplace
unsigned long lastFireUpdate = 0;
unsigned long nextFireInterval = 80; // will be randomized
int firePwm = 200;

// DHT
unsigned long lastDHTread = 0;
const unsigned long DHT_INTERVAL = 3000;  // read every 3s for more responsive updates
float lastTemp = NAN;
float lastHum = NAN;
int dhtFailCount = 0;                     // track consecutive failures
const int DHT_MAX_RETRIES = 3;            // retry up to 3 times per read cycle

// Alert blink state (temp > 27°C AND humidity < 60%)
bool alertBlinkActive = false;
unsigned long lastAlertBlink = 0;
const unsigned long ALERT_BLINK_INTERVAL = 100; // 100ms on/off = rapid blink
bool alertBlinkState = false;

// OLED cycling
unsigned long lastOledSwitch = 0;
int oledState = 0; // 0: logo+IP, 1: clock+time, 2: temp icon+temp, 3: hum icon+hum
const unsigned long OLED_LOGO_MS = 3000;
const unsigned long OLED_TIME_MS = 3000;
const unsigned long OLED_TEMP_MS = 3000;
const unsigned long OLED_HUM_MS  = 3000;

// AP IP (always)
IPAddress apIP(192,168,4,1);
IPAddress apGW(192,168,4,1);
IPAddress apSN(255,255,255,0);

// helper: hh:mm string
String timeHHMM(){
  DateTime now = rtc.now();
  char buf[6];
  snprintf(buf, sizeof(buf), "%02d:%02d", now.hour(), now.minute());
  return String(buf);
}

// -----------------------------------------------------------------------------
// Bitmaps

// REPLACED MAIN LOGO (user-supplied pattern) - 32x32
static const unsigned char PROGMEM image__002_main_logo_bits[] = {
  0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
  0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
  0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xfc,0xf3,0xdf,0x7f,
  0xf8,0xe3,0x8e,0x3f,0xf8,0x61,0x8e,0x3f,0xf8,0x61,0x86,0x93,0xf8,0x69,0x24,0x93,
  0xe2,0x49,0x24,0x93,0xed,0x0d,0x24,0x93,0xde,0x0c,0x30,0xd3,0xed,0x0c,0x30,0xc7,
  0xe3,0x9c,0x71,0xc7,0xff,0x9e,0x79,0xef,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
  0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
  0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff
};

// Clock icon (re-using previous pattern) - 16x16
static const unsigned char PROGMEM image_clock_bits[] = {
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x0c,0x20,0x80,
  0x07,0x1c,0x71,0xc0,0x07,0x9e,0x71,0xc0,0x07,0x9e,0x79,0x6c,0x07,0x96,0xdb,0x6c,
  0x1d,0xb6,0xdb,0x6c,0x12,0xf2,0xdb,0x6c,0x21,0xf3,0xcf,0x2c,0x12,0xf3,0xcf,0x38,
  0x1c,0x63,0x8e,0x38,0x00,0x61,0x86,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};

// Humidity icon (11x16)
static const unsigned char PROGMEM image_weather_humidity_bits[] = {
  0x04,0x00,0x04,0x00,0x0c,0x00,0x0e,0x00,0x1e,0x00,0x1f,0x00,0x3f,0x80,0x3f,0x80,
  0x7e,0xc0,0x7f,0x40,0xff,0x60,0xff,0xe0,0x7f,0xc0,0x7f,0xc0,0x3f,0x80,0x0f,0x00
};

// Temperature icon (16x16)
static const unsigned char PROGMEM image_weather_temperature_bits[] = {
  0x1c,0x00,0x22,0x02,0x2b,0x05,0x2a,0x02,0x2b,0x38,0x2a,0x60,0x2b,0x40,0x2a,0x40,
  0x2a,0x60,0x49,0x38,0x9c,0x80,0xae,0x80,0xbe,0x80,0x9c,0x80,0x41,0x00,0x3e,0x00
};

// -----------------------------------------------------------------------------
// HTML dashboard (monochrome, center aligned) — updated with mode 'fireplace' and LED_ward control
String htmlPage(){
  String s = R"=====( 
<!doctype html>
<html>
<head>
<meta charset="utf-8"/>
<meta name="viewport" content="width=device-width,initial-scale=1"/>
<title>Wemos SmartHome</title>
<style>
:root{ --bg:#070707; --card:#0f0f0f; --light:#e6e6e6; --muted:#8a8a8a; }
*{box-sizing:border-box}
body{margin:0; font-family:system-ui,Segoe UI,Roboto,Arial; background:var(--bg); color:var(--light); display:flex; align-items:center; justify-content:center; height:100vh;}
.container{ width:95%; max-width:720px; text-align:center; }
.card{ background:var(--card); padding:18px; border-radius:12px; box-shadow: 0 6px 18px rgba(0,0,0,0.6); margin-bottom:12px; }
.h1{ font-size:1.25rem; margin-bottom:8px; color:var(--light); }
.small{ color:var(--muted); font-size:.85rem; margin-bottom:8px; }
.grid{ display:flex; flex-direction:column; gap:12px; align-items:center; justify-content:center; }
.value{ font-size:1.8rem; font-weight:600; margin-top:6px; }
.btn-row{ display:flex; gap:8px; justify-content:center; width:100%; }
.btn{ flex:1; padding:12px 8px; border-radius:10px; border:none; background:#222; color:var(--light); font-weight:700; cursor:pointer; }
.btn.active{ background:#fff; color:#111; }
.secondary{ background:transparent; color:var(--muted); font-weight:600; border:1px solid rgba(255,255,255,0.06); }
.status{ font-size:.9rem; color:var(--muted); margin-top:6px; }
.sliderWrap{ width:100%; max-width:400px; margin-top:10px; display:none; }
input[type=range]{ width:100%; }
.ip{ font-size:.9rem; color:var(--muted); margin-top:4px; }
.center{ display:flex; align-items:center; justify-content:center; flex-direction:column; }
.smallBadge{ font-size:.75rem; padding:6px 10px; border-radius:999px; background:transparent; color:var(--muted); border:1px solid rgba(255,255,255,0.04); margin-top:6px; }
.row{ display:flex; gap:8px; justify-content:center; align-items:center; }
.smallBtn{ padding:8px 10px; border-radius:8px; background:#333; border:none; color:var(--light); cursor:pointer; font-weight:700;}
</style>
</head>
<body>
<div class="container">
  <div class="card center">
    <div class="h1">Wemos SmartHome</div>
    <div class="small" id="time">--:--</div>
    <div class="ip" id="ip">IP: -</div>
    <div class="smallBadge" id="netBadge">AP Mode</div>
  </div>

  <div class="card grid">
    <div class="small">Temperature</div>
    <div class="value" id="temp">- °C</div>
    <div class="small">Humidity</div>
    <div class="value" id="hum">- %</div>
  </div>

  <div class="card">
    <div class="small">LED D5 Control</div>
    <div class="btn-row" style="margin-top:10px;">
      <button id="btnNormal" class="btn" onclick="setMode('normal')">Normal</button>
      <button id="btnBreath" class="btn" onclick="setMode('breathing')">Breathing</button>
      <button id="btnFire" class="btn" onclick="setMode('fireplace')">Fireplace</button>
    </div>

    <div class="sliderWrap center" id="dimWrap">
      <div class="small" style="margin-bottom:6px;">Brightness: <span id="bval">100</span>%</div>
      <input id="dimSlider" type="range" min="0" max="100" step="1" value="100" oninput="setBrightness(this.value)" />
    </div>

    <div style="display:flex; gap:8px; margin-top:10px;">
      <button id="btnToggle" class="btn secondary" onclick="toggleLED()">Toggle On/Off</button>
      <button id="btnAuto" class="btn secondary" onclick="toggleAuto()">AutoSchedule</button>
    </div>

    <div class="status" id="statusText">Status: -</div>

    <div style="margin-top:12px;" class="row">
      <button class="smallBtn" onclick="syncTime()">Sync Time (from this device)</button>
      <button class="smallBtn" onclick="openSetTime()">Set Time Manually</button>
    </div>

  </div>

  <div class="card">
    <div class="small">LED Ward (D8)</div>
    <div class="row" style="margin-top:8px;">
      <button id="btnWardToggle" class="btn" onclick="toggleWard()">Toggle Ward</button>
      <button id="btnWardAuto" class="btn secondary" onclick="toggleWardAuto()">AutoSchedule</button>
    </div>
    <div class="small" style="margin-top:8px; color:var(--muted);">Ward LED follows schedule 18:00-06:00 by default</div>
  </div>

  <div class="card small center">
    <div>Access endpoints: /status /mode /led /brightness /autoschedule /settime /ward</div>
  </div>
</div>

<!-- simple prompt UI for manual set -->
<div id="prompt" style="display:none; position:fixed; inset:0; background:rgba(0,0,0,0.6); align-items:center; justify-content:center;">
  <div style="background:#0f0f0f; padding:16px; border-radius:8px; width:320px; text-align:center;">
    <div style="margin-bottom:8px; color:#ccc;">Manual Time (local)</div>
    <input id="tyear" placeholder="YYYY" style="width:70px; margin:4px;">
    <input id="tmon" placeholder="MM" style="width:45px; margin:4px;">
    <input id="tday" placeholder="DD" style="width:45px; margin:4px;"><br>
    <input id="thour" placeholder="HH" style="width:55px; margin:4px;">
    <input id="tmin" placeholder="MM" style="width:55px; margin:4px;">
    <input id="tsec" placeholder="SS" style="width:55px; margin:4px;"><br>
    <div style="margin-top:8px;">
      <button class="smallBtn" onclick="sendManualTime()">Set</button>
      <button class="smallBtn" onclick="closePrompt()">Cancel</button>
    </div>
  </div>
</div>

<script>
function applyModeUI(m, brightness, ledOn, auto){
  document.getElementById('btnNormal').classList.remove('active');
  document.getElementById('btnBreath').classList.remove('active');
  document.getElementById('btnFire').classList.remove('active');
  document.getElementById('dimWrap').style.display='none';
  if(m==='normal') { document.getElementById('btnNormal').classList.add('active'); document.getElementById('dimWrap').style.display='block'; }
  else if(m==='breathing') document.getElementById('btnBreath').classList.add('active');
  else if(m==='fireplace') document.getElementById('btnFire').classList.add('active');
  document.getElementById('bval').innerText = brightness;
  document.getElementById('dimSlider').value = brightness;
  document.getElementById('btnToggle').innerText = ledOn ? 'Turn Off' : 'Turn On';
  document.getElementById('btnAuto').innerText = auto ? 'Auto ON' : 'Auto OFF';
}

function fetchStatus(){
  fetch('/status').then(r=>r.json()).then(j=>{
    document.getElementById('temp').innerText = (j.temp===null||j.temp===undefined)?'- °C': j.temp + ' °C';
    document.getElementById('hum').innerText  = (j.hum===null||j.hum===undefined)?'- %': j.hum + ' %';
    document.getElementById('ip').innerText = 'IP: ' + j.ip;
    document.getElementById('time').innerText = j.time ?? '-';
    document.getElementById('netBadge').innerText = 'AP Mode';
    applyModeUI(j.mode, j.brightness, j.led, j.autoSchedule);
    // Ward UI
    document.getElementById('btnWardToggle').innerText = j.ledWard ? 'Ward: ON' : 'Ward: OFF';
    document.getElementById('btnWardAuto').innerText = j.ledWardAuto ? 'Auto ON' : 'Auto OFF';
    document.getElementById('statusText').innerText = 'Mode: ' + j.mode + (j.led? ' — LED ON':' — LED OFF');
  }).catch(e=>{
    document.getElementById('netBadge').innerText = 'Offline';
  });
}

function toggleLED(){ fetch('/led?toggle=1').then(fetchStatus); }
function setMode(m){ fetch('/mode?set='+m).then(fetchStatus); }
function setBrightness(v){ document.getElementById('bval').innerText = v; fetch('/brightness?set='+v).then(fetchStatus); }
function toggleAuto(){ fetch('/autoschedule?set=' + (document.getElementById('btnAuto').innerText.indexOf('ON')>=0 ? 0 : 1)).then(fetchStatus); }

// Ward controls
function toggleWard(){ fetch('/ward?toggle=1').then(fetchStatus); }
function toggleWardAuto(){ fetch('/ward?auto=' + (document.getElementById('btnWardAuto').innerText.indexOf('ON')>=0 ? 0 : 1)).then(fetchStatus); }

function syncTime(){
  const now = new Date();
  const y = now.getFullYear();
  const mo = now.getMonth()+1;
  const d = now.getDate();
  const h = now.getHours();
  const mi = now.getMinutes();
  const s = now.getSeconds();
  fetch('/settime?y='+y+'&mo='+mo+'&d='+d+'&h='+h+'&mi='+mi+'&s='+s)
    .then(()=>{ setTimeout(fetchStatus,700); alert('RTC updated to local device time.'); })
    .catch(()=>alert('Failed to set time'));
}

function openSetTime(){
  document.getElementById('prompt').style.display='flex';
  const now = new Date();
  document.getElementById('tyear').value = now.getFullYear();
  document.getElementById('tmon').value = now.getMonth()+1;
  document.getElementById('tday').value = now.getDate();
  document.getElementById('thour').value = now.getHours();
  document.getElementById('tmin').value = now.getMinutes();
  document.getElementById('tsec').value = now.getSeconds();
}

function closePrompt(){ document.getElementById('prompt').style.display='none'; }

function sendManualTime(){
  const y = document.getElementById('tyear').value;
  const mo = document.getElementById('tmon').value;
  const d = document.getElementById('tday').value;
  const h = document.getElementById('thour').value;
  const mi = document.getElementById('tmin').value;
  const s = document.getElementById('tsec').value;
  fetch('/settime?y='+y+'&mo='+mo+'&d='+d+'&h='+h+'&mi='+mi+'&s='+s)
    .then(()=>{ closePrompt(); setTimeout(fetchStatus,700); alert('RTC updated.'); })
    .catch(()=>alert('Failed to set time'));
}

setInterval(fetchStatus,1500);
window.onload = fetchStatus;
</script>
</body>
</html>
)=====";
  return s;
}

// send 404
void notFound(){
  server.send(404, "text/plain", "Not found");
}

// Helper: whether schedule (18:00..05:59) requests LED ON
bool scheduleRequestsOn(){
  DateTime now = rtc.now();
  int h = now.hour();
  // ON if hour >= 18 or hour < 6
  return (h >= 18 || h < 6);
}

// compute desired main LED (D5) on/off based on user override vs schedule
bool desiredMainLedState() {
  if(ledUserOverride) return ledManualState;
  return scheduleRequestsOn();
}

// compute desired ward LED state
bool desiredWardState() {
  if(ledWardUserOverride) return ledWardManualState;
  return ledWardDefaultAuto ? scheduleRequestsOn() : false;
}

// ---------- Web handlers ----------
void handleStatus(){
  String payload = "{";
  payload += "\"temp\":";
  payload += isnan(lastTemp) ? "null" : String(lastTemp,1);
  payload += ",\"hum\":";
  payload += isnan(lastHum) ? "null" : String(lastHum,1);
  payload += ",\"led\":";
  payload += desiredMainLedState() ? "true" : "false";
  payload += ",\"mode\":\"";
  payload += (ledMode==MODE_NORMAL?"normal":ledMode==MODE_BREATHING?"breathing":"fireplace");
  payload += "\",\"brightness\":";
  payload += String(brightnessPercent);
  payload += ",\"ip\":\"";
  payload += WiFi.softAPIP().toString();
  payload += "\",\"ssid\":\"";
  payload += AP_SSID;
  payload += "\",\"connected\":true";
  payload += ",\"time\":\"";
  payload += timeHHMM();
  payload += "\",\"autoSchedule\":";
  payload += (ledUserOverride ? "false" : "true");
  payload += ",\"ledWard\":";
  payload += desiredWardState() ? "true" : "false";
  payload += ",\"ledWardAuto\":";
  payload += (ledWardUserOverride ? "false" : (ledWardDefaultAuto? "true":"false"));
  payload += "}";
  server.send(200,"application/json",payload);
}

void handleLed(){
  // toggle user override for main LED
  if(server.hasArg("toggle")){
    ledUserOverride = true;
    ledManualState = !ledManualState;
    Serial.printf("Main LED user toggle -> %d\n", ledManualState);
  } else if(server.hasArg("set")){
    int v = server.arg("set").toInt();
    ledUserOverride = true;
    ledManualState = (v != 0);
  } else if(server.hasArg("clearoverride")){
    ledUserOverride = false;
  }
  server.send(200,"text/plain","OK");
}

void handleMode(){
  if(server.hasArg("set")){
    String m = server.arg("set");
    if(m=="normal") ledMode = MODE_NORMAL;
    else if(m=="breathing") ledMode = MODE_BREATHING;
    else if(m=="fireplace") ledMode = MODE_FIREPLACE;
  }
  server.send(200,"text/plain","OK");
}

void handleBrightness(){
  if(server.hasArg("set")){
    int v = server.arg("set").toInt();
    v = constrain(v, 0, 100);
    brightnessPercent = v;
  }
  server.send(200,"text/plain","OK");
}

void handleAuto(){
  if(server.hasArg("set")){
    int v = server.arg("set").toInt();
    // If user sets autoschedule on/off for main LED: clearing override if enabling auto
    if(v == 0){
      // disable autoschedule -> user override to current state (turn off rules)
      ledUserOverride = true;
      // leave ledManualState as-is
    } else {
      // enable schedule behaviour -> clear override
      ledUserOverride = false;
    }
  }
  server.send(200,"text/plain","OK");
}

// Ward handler: toggle, set explicit, or set auto
void handleWard(){
  if(server.hasArg("toggle")){
    ledWardUserOverride = true;
    ledWardManualState = !ledWardManualState;
    Serial.printf("Ward LED user toggle -> %d\n", ledWardManualState);
  } else if(server.hasArg("set")){
    int v = server.arg("set").toInt();
    ledWardUserOverride = true;
    ledWardManualState = (v != 0);
  } else if(server.hasArg("auto")){
    int v = server.arg("auto").toInt();
    if(v == 0){
      // disable auto -> set user override to current state
      ledWardUserOverride = true;
    } else {
      // enable auto -> clear user override, use default auto
      ledWardUserOverride = false;
      ledWardDefaultAuto = true;
    }
  } else if(server.hasArg("clearoverride")){
    ledWardUserOverride = false;
  }
  server.send(200,"text/plain","OK");
}

// NEW: settime endpoint: expects y,mo,d,h,mi,s (all integers). Sets DS3231 to that local time.
void handleSetTime(){
  if(server.hasArg("y") && server.hasArg("mo") && server.hasArg("d") && server.hasArg("h") && server.hasArg("mi") && server.hasArg("s")){
    int y = server.arg("y").toInt();
    int mo = server.arg("mo").toInt();
    int d = server.arg("d").toInt();
    int h = server.arg("h").toInt();
    int mi = server.arg("mi").toInt();
    int s = server.arg("s").toInt();
    // basic validation
    if(y < 2000 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59){
      server.send(400, "text/plain", "Invalid time");
      return;
    }
    DateTime newt(y, mo, d, h, mi, s);
    rtc.adjust(newt);
    Serial.printf("RTC set to %04d-%02d-%02d %02d:%02d:%02d\n", y, mo, d, h, mi, s);
    server.send(200, "text/plain", "OK");
  } else {
    server.send(400, "text/plain", "Missing params; expected y,mo,d,h,mi,s");
  }
}

void setupWebHandlers(){
  server.on("/", HTTP_GET, [](){ server.send(200, "text/html", htmlPage()); });
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/led", HTTP_GET, handleLed);
  server.on("/mode", HTTP_GET, handleMode);
  server.on("/brightness", HTTP_GET, handleBrightness);
  server.on("/autoschedule", HTTP_GET, handleAuto);
  server.on("/settime", HTTP_GET, handleSetTime);
  server.on("/ward", HTTP_GET, handleWard);
  server.onNotFound(notFound);
  server.begin();
}

// map percent (0..100) to PWM (0..255)
int pwmFromPercent(int p){
  return map(p, 0, 100, 0, 255);
}

// OLED update
void updateOLED(){
  unsigned long now = millis();
  unsigned long curDur;
  switch(oledState){
    case 0: curDur = OLED_LOGO_MS; break;
    case 1: curDur = OLED_TIME_MS; break;
    case 2: curDur = OLED_TEMP_MS; break;
    case 3: curDur = OLED_HUM_MS; break;
    default: curDur = OLED_TIME_MS; break;
  }
  if(now - lastOledSwitch > curDur){
    lastOledSwitch = now;
    oledState = (oledState + 1) % 4;
    display.clearDisplay();
  }

  display.setTextColor(SSD1306_WHITE);
  display.clearDisplay();

  if(oledState == 0){
    // NEW: use replaced main logo, position (77,0), size 32x32
    display.drawBitmap(77, 0, image__002_main_logo_bits, 32, 32, 1);
    // Layer 2: print ".Bex"
    display.setTextColor(1);
    display.setTextSize(2);
    display.setTextWrap(false);
    display.setCursor(15, 9);
    display.print(".Bex");
    display.display();
  } else if(oledState == 1){
    // clock icon + time
    display.drawBitmap(2, 4, image_clock_bits, 16, 16, 1);
    display.setTextSize(3);
    String t = timeHHMM();
    int16_t x1,y1; uint16_t w,h;
    display.getTextBounds(t, 0,0, &x1,&y1,&w,&h);
    int x = max(20, (SCREEN_WIDTH - (int)w)/2);
    int y = max(0, (SCREEN_HEIGHT - (int)h)/2);
    display.setCursor(x,y);
    display.print(t);
    display.display();
  } else if(oledState == 2){
    // temp icon + temp text
    display.setTextSize(2);
    display.setTextColor(1);
    String t = isnan(lastTemp) ? String("-") : String(lastTemp,1) + " C";
    display.setCursor(42, 9);
    display.print(t);
    display.drawBitmap(16, 7, image_weather_temperature_bits, 16, 16, 1);
    display.display();
  } else {
    // humidity icon + hum text
    display.setTextSize(2);
    display.setTextColor(1);
    String h = isnan(lastHum) ? String("-") : String(lastHum,1) + "%";
    display.setCursor(46, 9);
    display.print(h);
    display.drawBitmap(18, 8, image_weather_humidity_bits, 11, 16, 1);
    display.display();
  }
}

// ---------- Setup / Loop ----------
void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println("\n\n=== SmartHome init (AP-only) ===");

  pinMode(LED_PIN, OUTPUT);
  pinMode(LED_WARD_PIN, OUTPUT);
  analogWriteFreq(PWM_FREQ);
  analogWriteRange(PWM_RANGE);
  analogWrite(LED_PIN, 0);
  analogWrite(LED_WARD_PIN, 0);

  // Explicit I2C pins for Wemos D1 mini (SDA=D2, SCL=D1)
  Wire.begin(D2, D1);

  // RTC
  if(!rtc.begin()){
    Serial.println("RTC not found!");
  } else {
    if(rtc.lostPower()){
      Serial.println("RTC lost power, setting to compile time.");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
  }

  // OLED init
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)){
    Serial.println("SSD1306 init failed");
  } else {
    display.clearDisplay();
    display.setTextSize(2);
    display.setTextColor(SSD1306_WHITE);
    display.display();
  }

  // DHT init
  dht.begin();
  delay(2000);  // DHT11 needs ~1-2s to stabilize after power-on
  Serial.println("DHT11 initialized, waiting for sensor stabilization...");

  // Do an initial read attempt (with retries)
  for (int i = 0; i < 5; i++) {
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      lastTemp = t;
      lastHum = h;
      Serial.printf("DHT initial read OK: Temp=%.1f C, Hum=%.1f%%\n", t, h);
      break;
    }
    Serial.printf("DHT init attempt %d failed, retrying...\n", i + 1);
    delay(2000);  // DHT11 minimum sampling period is ~1s
  }

  // random seed for fireplace
  randomSeed(analogRead(A0));

  // Start WiFi (AP only)
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(apIP, apGW, apSN);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.print("SoftAP started. AP IP: "); Serial.println(WiFi.softAPIP());

  // Start web server handlers
  setupWebHandlers();

  Serial.println("Server ready. End of setup.");
  Serial.print("AP IP: "); Serial.println(WiFi.softAPIP());
}

void loop() {
  server.handleClient();

  // DHT readings with retry logic
  if (millis() - lastDHTread > DHT_INTERVAL) {
    lastDHTread = millis();
    bool readSuccess = false;
    
    for (int attempt = 0; attempt < DHT_MAX_RETRIES; attempt++) {
      float t = dht.readTemperature();
      float h = dht.readHumidity();
      if (!isnan(t) && !isnan(h)) {
        lastTemp = t;
        lastHum = h;
        dhtFailCount = 0;
        readSuccess = true;
        Serial.printf("DHT: Temp=%.1f C, Hum=%.1f%%\n", lastTemp, lastHum);
        break;
      }
      if (attempt < DHT_MAX_RETRIES - 1) {
        delay(100);  // short delay between retries
      }
    }
    
    if (!readSuccess) {
      dhtFailCount++;
      Serial.printf("DHT read failed (%d consecutive). Check wiring: DATA->D7, 10k pull-up, VCC=3.3V\n", dhtFailCount);
      // After many consecutive failures, reset the sensor values to show error on dashboard
      if (dhtFailCount > 10) {
        lastTemp = NAN;
        lastHum = NAN;
      }
    }
    
    // Update alert blink state: temp > 27°C AND humidity < 60%
    if (!isnan(lastTemp) && !isnan(lastHum) && lastTemp > 27.0 && lastHum < 60.0) {
      if (!alertBlinkActive) {
        Serial.println("ALERT: Temp > 27C & Humidity < 60% — LED blinking!");
      }
      alertBlinkActive = true;
    } else {
      if (alertBlinkActive) {
        Serial.println("Alert condition cleared.");
      }
      alertBlinkActive = false;
    }
  }

  // LED_ward enforcement: ward follows schedule unless user overrides
  bool wardDesired = desiredWardState();
  analogWrite(LED_WARD_PIN, wardDesired ? 255 : 0);

  // ===== ALERT BLINK: overrides all other LED behavior when active =====
  if (alertBlinkActive) {
    unsigned long now = millis();
    if (now - lastAlertBlink > ALERT_BLINK_INTERVAL) {
      lastAlertBlink = now;
      alertBlinkState = !alertBlinkState;
      analogWrite(LED_PIN, alertBlinkState ? 255 : 0);
    }
  } else {
    // Normal LED behavior decision: decide whether LED should be considered "active" based on schedule/override
    bool mainShouldBeOn = desiredMainLedState();

    if (!mainShouldBeOn) {
      // If the overall policy says LED should be off, drive 0
      analogWrite(LED_PIN, 0);
    } else {
      // When policy says ON, apply mode behaviour (normal, breathing, fireplace)
      if (ledMode == MODE_BREATHING) {
        if (millis() - lastBreathUpdate > BREATH_INTERVAL) {
          lastBreathUpdate = millis();
          breathVal += breathDir * BREATH_STEP;
          if (breathVal >= BREATH_MAX) { breathVal = BREATH_MAX; breathDir = -1; }
          else if (breathVal <= BREATH_MIN) { breathVal = BREATH_MIN; breathDir = 1; }
          analogWrite(LED_PIN, breathVal);
        }
      } else if (ledMode == MODE_FIREPLACE) {
        // random flicker in range 50..255
        unsigned long now = millis();
        if(now - lastFireUpdate > nextFireInterval){
          lastFireUpdate = now;
          firePwm = random(50, 256);
          // next interval between 40 and 220 ms
          nextFireInterval = random(40, 220);
          analogWrite(LED_PIN, firePwm);
        }
      } else {
        // normal: steady brightness based on brightnessPercent
        analogWrite(LED_PIN, pwmFromPercent(brightnessPercent));
      }
    }
  }

  updateOLED();

  delay(2);
}
