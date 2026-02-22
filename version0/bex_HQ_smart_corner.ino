// SmartHome_DHT11_Wemos_D1Mini_AP_DS3231_SSD1306_SetTime.ino
// AP-only: ESP8266 (Wemos D1 Mini) - DS3231, SSD1306, DHT11, LED modes (Normal/Breathing/Dim)
// Adds web "Sync Time" that sends browser local time to device and writes to DS3231
//
// Required libraries:
// - ESP8266WiFi
// - ESP8266WebServer
// - DHT sensor library
// - Wire
// - RTClib (Adafruit RTClib)
// - Adafruit_GFX
// - Adafruit_SSD1306
//
// Wiring summary:
// - DHT11 DATA -> D6 (GPIO12). VCC -> 3.3V, GND -> GND. Pull-up ~4.7k if module lacks one.
// - LED (with resistor/driver) -> D5 (GPIO14), GND common.
// - SSD1306 SDA -> D2, SCL -> D1 (I2C). DS3231 SDA -> D2, SCL -> D1.
// - A0 remains ADC (unused).
//
// Serial monitor: 115200 baud.
// Connect to AP SSID: BEX Mini-TechLab
// Open: http://192.168.4.1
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
const char* AP_PASS = "yourpassid";   // >=8 chars

// OLED config (128x32)
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 32
#define OLED_RESET    -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// DHT
#define DHTPIN D6        // MUST be a digital GPIO. D6 = GPIO12 on Wemos D1 Mini
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

// RTC
RTC_DS3231 rtc;

// Web server
ESP8266WebServer server(80);

// LED / PWM
#define LED_PIN D5
#define PWM_FREQ 1000
#define PWM_RANGE 255

// ===== STATE =====
volatile bool ledManualState = false; // manual on/off
enum Mode {MODE_NORMAL=0, MODE_BREATHING=1, MODE_DIM=2};
Mode ledMode = MODE_NORMAL;
bool autoScheduleEnabled = true;

// Breathing
unsigned long lastBreathUpdate = 0;
int breathVal = 25;
int breathDir = 1;
const int BREATH_MIN = 25;
const int BREATH_MAX = 255;
const int BREATH_STEP = 2;
const unsigned long BREATH_INTERVAL = 35; // ms per step ~8s full cycle

// DHT
unsigned long lastDHTread = 0;
const unsigned long DHT_INTERVAL = 5000;
float lastTemp = NAN;
float lastHum = NAN;

// OLED cycling
unsigned long lastOledSwitch = 0;
int oledState = 0; // 0=time,1=temp,2=hum
const unsigned long OLED_TIME_MS = 4000;
const unsigned long OLED_TEMP_MS = 3000;
const unsigned long OLED_HUM_MS  = 3000;

// Brightness for DIM mode (0..100 percent)
int brightnessPercent = 100;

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

// HTML dashboard (monochrome, center aligned) — added Sync Time button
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
    <div class="small">LED Control</div>
    <div class="btn-row" style="margin-top:10px;">
      <button id="btnNormal" class="btn" onclick="setMode('normal')">Normal</button>
      <button id="btnBreath" class="btn" onclick="setMode('breathing')">Breathing</button>
      <button id="btnDim" class="btn" onclick="setMode('dim')">Control Brightness</button>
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

  <div class="card small center">
    <div>Access endpoints: /status /mode /led /brightness /autoschedule /settime</div>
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
  document.getElementById('btnDim').classList.remove('active');
  document.getElementById('dimWrap').style.display='none';
  if(m==='normal') document.getElementById('btnNormal').classList.add('active');
  else if(m==='breathing') document.getElementById('btnBreath').classList.add('active');
  else if(m==='dim'){ document.getElementById('btnDim').classList.add('active'); document.getElementById('dimWrap').style.display='block'; }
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
    document.getElementById('statusText').innerText = 'Mode: ' + j.mode + (j.led? ' — LED ON':' — LED OFF');
  }).catch(e=>{
    document.getElementById('netBadge').innerText = 'Offline';
  });
}

function toggleLED(){ fetch('/led?toggle=1').then(fetchStatus); }
function setMode(m){ fetch('/mode?set='+m).then(fetchStatus); }
function setBrightness(v){ document.getElementById('bval').innerText = v; fetch('/brightness?set='+v).then(fetchStatus); }
function toggleAuto(){ fetch('/autoschedule?set=' + (document.getElementById('btnAuto').innerText.indexOf('ON')>=0 ? 0 : 1)).then(fetchStatus); }

function syncTime(){
  // send local device time components to /settime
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
  // prefill with current local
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

void handleStatus(){
  String payload = "{";
  payload += "\"temp\":";
  payload += isnan(lastTemp) ? "null" : String(lastTemp,1);
  payload += ",\"hum\":";
  payload += isnan(lastHum) ? "null" : String(lastHum,1);
  payload += ",\"led\":";
  payload += ledManualState ? "true" : "false";
  payload += ",\"mode\":\"";
  payload += (ledMode==MODE_NORMAL?"normal":ledMode==MODE_BREATHING?"breathing":"dim");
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
  payload += autoScheduleEnabled ? "true" : "false";
  payload += "}";
  server.send(200,"application/json",payload);
}

void handleLed(){
  if(server.hasArg("toggle")) ledManualState = !ledManualState;
  server.send(200,"text/plain","OK");
}

void handleMode(){
  if(server.hasArg("set")){
    String m = server.arg("set");
    if(m=="normal") ledMode = MODE_NORMAL;
    else if(m=="breathing") ledMode = MODE_BREATHING;
    else if(m=="dim") ledMode = MODE_DIM;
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
    autoScheduleEnabled = (v!=0);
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
  server.on("/settime", HTTP_GET, handleSetTime); // new endpoint
  server.onNotFound(notFound);
  server.begin();
}

// map percent (0..100) to PWM (0..255)
int pwmFromPercent(int p){
  return map(p, 0, 100, 0, 255);
}

// auto-schedule: returns true if schedule requests LED ON (between 18:00 and 06:00)
bool scheduleRequestsOn(){
  if(!autoScheduleEnabled) return false;
  DateTime now = rtc.now();
  int h = now.hour();
  if(h >= 18 || h < 6) return true;
  return false;
}

void updateOLED(){
  unsigned long now = millis();
  unsigned long curDur = (oledState==0)?OLED_TIME_MS: (oledState==1)?OLED_TEMP_MS:OLED_HUM_MS;
  if(now - lastOledSwitch > curDur){
    lastOledSwitch = now;
    oledState = (oledState + 1) % 3;
    display.clearDisplay();
  }

  display.setTextColor(SSD1306_WHITE);
  display.clearDisplay();

  if(oledState == 0){
    String t = timeHHMM();
    display.setTextSize(3);
    int16_t x1,y1; uint16_t w,h;
    display.getTextBounds(t, 0,0, &x1,&y1,&w,&h);
    int x = max(0, (SCREEN_WIDTH - (int)w)/2);
    int y = max(0, (SCREEN_HEIGHT - (int)h)/2);
    display.setCursor(x,y);
    display.print(t);
  } else if(oledState == 1){
    display.setTextSize(3);
    String s = isnan(lastTemp) ? String("-") : String(lastTemp,1);
    String t = s + " C";
    int16_t x1,y1; uint16_t w,h;
    display.getTextBounds(t, 0,0, &x1,&y1,&w,&h);
    display.setCursor(max(0,(SCREEN_WIDTH - (int)w)/2), max(0,(SCREEN_HEIGHT - (int)h)/2));
    display.print(t);
  } else {
    display.setTextSize(3);
    String s = isnan(lastHum) ? String("-") : String(lastHum,1);
    String t = s + " %";
    int16_t x1,y1; uint16_t w,h;
    display.getTextBounds(t, 0,0, &x1,&y1,&w,&h);
    display.setCursor(max(0,(SCREEN_WIDTH - (int)w)/2), max(0,(SCREEN_HEIGHT - (int)h)/2));
    display.print(t);
  }
  display.display();
}

void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println("\n\n=== SmartHome init (AP-only) ===");

  pinMode(LED_PIN, OUTPUT);
  analogWriteFreq(PWM_FREQ);
  analogWriteRange(PWM_RANGE);
  analogWrite(LED_PIN, 0);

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

  // DHT readings
  if (millis() - lastDHTread > DHT_INTERVAL) {
    lastDHTread = millis();
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if(!isnan(t) && !isnan(h)){
      lastTemp = t;
      lastHum = h;
    } else {
      Serial.println("DHT read failed (NaN). Check sensor/data pin wiring (DHT -> D6).");
    }
  }

  // schedule enforcement
  if(scheduleRequestsOn()){
    ledManualState = true;
  }

  // LED behavior
  if (!ledManualState) {
    analogWrite(LED_PIN, 0);
  } else {
    if (ledMode == MODE_BREATHING) {
      if (millis() - lastBreathUpdate > BREATH_INTERVAL) {
        lastBreathUpdate = millis();
        breathVal += breathDir * BREATH_STEP;
        if (breathVal >= BREATH_MAX) { breathVal = BREATH_MAX; breathDir = -1; }
        else if (breathVal <= BREATH_MIN) { breathVal = BREATH_MIN; breathDir = 1; }
        analogWrite(LED_PIN, breathVal);
      }
    } else if (ledMode == MODE_DIM) {
      analogWrite(LED_PIN, pwmFromPercent(brightnessPercent));
    } else {
      analogWrite(LED_PIN, 255);
    }
  }

  updateOLED();

  delay(2);
}
