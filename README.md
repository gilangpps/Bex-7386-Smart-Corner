# Bex 7386 — Smart Corner

> AP-mode Wemos D1 Mini smart home dashboard (DHT11, DS3231, SSD1306, LED modes)

Single-file firmware for a Wemos D1 Mini that runs as an access-point web dashboard and manages: temperature/humidity sensing, RTC time sync, a 128×32 OLED, a main LED with multiple effects, and a scheduled “ward” LED.

---

## Contents
- `SmartHome_DHT11_Wemos_D1Mini_AP_DS3231_SSD1306_SetTime_Combined_Full.ino` — main sketch
- `README.md` — this file
- `circuit_image.png` — schematic image (place this image in the repo root)

---

## Key features
- AP-only Wemos D1 Mini web dashboard (SSID: `BEX Mini-TechLab`)
- DS3231 RTC with `/settime` endpoint and browser "Sync Time" button
- DHT11 temperature + humidity sensor
- SSD1306 OLED (I2C) with logo, clock, temperature & humidity pages
- Main LED (D6) modes: `normal` (dim), `breathing`, `fireplace` (random flicker)
- Ward LED (D8) scheduled 18:00–06:00, overrideable via web
- Web endpoints: `/`, `/status`, `/led`, `/mode`, `/brightness`, `/autoschedule`, `/settime`, `/ward`

---

## Wiring summary
- **DHT11 DATA** -> `D5` (GPIO14). VCC -> `3.3V`, GND -> `GND`.
- **Main LED** -> `D6` (GPIO12) — PWM controlled.
- **Ward LED** -> `D8` (GPIO15) — on/off.
- **SSD1306 (I2C)**: `SDA` -> `D2`, `SCL` -> `D1` (address `0x3C`).
- **DS3231 (I2C)**: `SDA` -> `D2`, `SCL` -> `D1`.
- **A0** used for `randomSeed()` (fireplace effect).

> Note: sketch uses `Wire.begin(D2, D1);` to explicitly set I2C pins for Wemos D1 mini.

---

## ASCII schematic (quick)

```
                    +-----------------------------+
                    |        WEMOS D1 MINI        |
                    |  (ESP8266, 3.3V device)     |
                    |                             |
                    |  D0      D1(SCL)    D2(SDA) |
                    |  D3      D4         D5(DHT) |
                    |  D6(LED) D7         D8(WARD)|
                    |             A0 (analog)     |
                    +----+----+----+----+----+----+
                         |    |    |    |    |    |
                         |    |    |    |    |    |
                         |    |    |    |    |    |
              SSD1306 ---+    |    |    |    |    +--- A0 (randomSeed via analogRead)
             (SCL D1) --------+    |    |    |    |
             (SDA D2) ------------+    |    |    |    
                                       |    |    |
                                        \   |   /
                                         \  |  /
                                          \ | /
                                          DHT11 (DATA -> D5)
                                          VCC -> 3.3V
                                          GND -> GND

  Main LED (with resistor) -> D6  ---|>|--- GND
  Ward LED (with resistor) -> D8  ---|>|--- GND

  DS3231 (I2C RTC) SDA -> D2
                 SCL -> D1
                 VCC -> 3.3V
                 GND -> GND

  Note: use appropriate current-limiting resistors for LEDs (e.g. 220Ω)
```

---

## Schematic image

The repository include a schematic image file named **`circuit_image.png`**.

```md
![Circuit schematic](https://raw.githubusercontent.com/gilangpps/Bex-7386-Smart-Corner/main/circuit_image.png)
```



---

## Required libraries
Install via Arduino Library Manager or PlatformIO:
- `ESP8266WiFi`
- `ESP8266WebServer`
- `DHT`
- `Wire` (builtin)
- `RTClib` (Adafruit)
- `Adafruit_GFX`
- `Adafruit_SSD1306`

---

## Configuration (edit in sketch)
Open `SmartHome_DHT11_Wemos_D1Mini_AP_DS3231_SSD1306_SetTime_Combined_Full.ino` and edit the top-level config:

```cpp
const char* AP_SSID = "BEX Mini-TechLab";
const char* AP_PASS = "yourpassid"; // >= 8 chars
```

Adjust brightness defaults or schedule logic in the sketch if desired.

---

## Endpoints & usage examples
From a device connected to the AP (`192.168.4.1`):

- Toggle main LED (user override):
```bash
curl "http://192.168.4.1/led?toggle=1"
```
- Set LED mode:
```bash
curl "http://192.168.4.1/mode?set=breathing"
# options: normal, breathing, fireplace
```
- Set brightness (0..100):
```bash
curl "http://192.168.4.1/brightness?set=75"
```
- Ward controls:
```bash
curl "http://192.168.4.1/ward?toggle=1"
curl "http://192.168.4.1/ward?auto=1"
```
- Set RTC time (y,mo,d,h,mi,s):
```bash
curl "http://192.168.4.1/settime?y=2026&mo=02&d=22&h=21&mi=13&s=00"
```

---

## OLED behavior
OLED cycles through these pages (defaults 3s each):
1. Logo + IP
2. Clock + time
3. Temperature
4. Humidity

---

## Troubleshooting
- `DHT read failed (NaN)`: check DHT wiring to D5. DHT11 is sensitive to long cables and poor power supply.
- `RTC not found!`: verify DS3231 wiring & I2C lines (D1/D2). Check `Wire.begin(D2, D1);` in the sketch.
- `SSD1306 init failed`: verify address, wiring (SDA->D2, SCL->D1) and supply voltage.
- `Web UI unreachable`: connect your client to the AP `BEX Mini-TechLab` and open `http://192.168.4.1/`.

---

## License
MIT — do what you want with it. Attribution appreciated but not mandatory.

---

## Credits
Original single-file sketch and UI by the project author. ASCII schematic generated for README.

---
