# Bex 7386 Mini-Techlab — Smart Corner

> AP-mode Wemos D1 Mini smart home dashboard (DHT11, DS3231, SSD1306, LED modes, Dynamic OLED Scrolling)

Single-file firmware for a Wemos D1 Mini that runs as an access-point web dashboard and manages: temperature/humidity sensing, RTC time sync, a 128×32 OLED, a main LED with multiple effects, and a scheduled “ward” LED. This version features a premium glassmorphism tech-savvy UI, and OLED text scrolling capabilities!

---

## Contents
- `version1/patch12/main14/main14.ino` — the latest main sketch
- `README.md` — this file
- `circuit_image.png` — schematic image

---

## Key features
- **AP-only Wemos D1 Mini web dashboard** (SSID: `BEX Mini-TechLab`)
- **Premium Glassmorphic UI**: Dynamic responsive dashboard with gradients and modern web-app styling.
- **Show Me ^^ OLED Engine**: Custom dynamic text overlay modes (`/fact` and `/texme`) with smooth vertical pixel-by-pixel scrolling for long strings.
- **DS3231 RTC** with `/settime` endpoint and browser "Sync Time" button
- **DHT11** temperature + humidity sensor
- **SSD1306 OLED (I2C)**: Cycles through `Logo`, `IP Address`, `Clock`, `Temperature` & `Humidity` pages.
- **Main LED (D6) modes**: `normal` (dim), `breathing`, `fireplace` (random flicker)
- **Ward LED (D8)**: Scheduled 18:00–06:00, overrideable via web
- **Web endpoints**: `/`, `/status`, `/led`, `/mode`, `/brightness`, `/autoschedule`, `/settime`, `/ward`, `/fact`, `/texme`

---

## Wiring summary
- **DHT11 DATA** -> `D5` (GPIO14) or D7 depending on conflicts. VCC -> `3.3V`, GND -> `GND`.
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
                                          DHT11 (DATA -> D5/D7)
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

The repository includes a schematic image file named **`circuit_image.png`**.

![Circuit schematic](circuit_image.png)

---

## Required libraries
Install via Arduino Library Manager or PlatformIO:
- `ESP8266WiFi`
- `ESP8266WebServer`
- `ESP8266HTTPClient` and `WiFiClientSecure` (builtin for secure API requests)
- `DHT`
- `Wire` (builtin)
- `RTClib` (Adafruit)
- `Adafruit_GFX`
- `Adafruit_SSD1306`

---

## Configuration (edit in sketch)
Open the `main14.ino` file and edit the top-level config:

```cpp
const char* AP_SSID = "BEX Mini-TechLab";
const char* AP_PASS = "yourpassid"; // >= 8 chars
```

Adjust brightness defaults or schedule logic in the sketch if desired.

---

## Endpoints & usage examples
From a device connected to the AP (`192.168.4.1`):

- **Toggle main LED (user override)**:
```bash
curl "http://192.168.4.1/led?toggle=1"
```
- **Set LED mode**:
```bash
curl "http://192.168.4.1/mode?set=breathing"
# options: normal, breathing, fireplace
```
- **Set brightness (0..100)**:
```bash
curl "http://192.168.4.1/brightness?set=75"
```
- **Set RTC time (y,mo,d,h,mi,s)**:
```bash
curl "http://192.168.4.1/settime?y=2026&mo=02&d=22&h=21&mi=13&s=00"
```
- **Display Matrix Effect commands**:
```bash
curl "http://192.168.4.1/fact"   # Fetches Useless Fact API (fails in AP-only without bridge)
curl "http://192.168.4.1/texme"  # Overrides OLED with a random dev phrase
```

---

## OLED behavior
OLED cycles through these pages (defaults 3s each):
1. Logo
2. AP IP Address
3. Clock + time
4. Temperature
5. Humidity

If a Custom Effect (`/texme` or `/fact`) is triggered, the cycle pauses. The text will appear and seamlessly scroll vertically if it's too long to fit in 4 lines, lasting 15 seconds before resuming rotation.

---

## Troubleshooting
- `DHT read failed (NaN)`: check DHT wiring. DHT11 is sensitive to long cables and poor power supply.
- `RTC not found!`: verify DS3231 wiring & I2C lines (D1/D2).
- `SSD1306 init failed`: verify address, wiring (SDA->D2, SCL->D1) and supply voltage.
- `Web UI unreachable`: connect your client to the AP `BEX Mini-TechLab` and open `http://192.168.4.1/`.
- `Useless Fact Failed`: Remember that `AP Mode` means the ESP8266 hosts its own isolated network. Unless you bridge it to WAN, it cannot reach out to external servers like `uselessfacts.jsph.pl`.

---

## License
MIT — do what you want with it. Attribution appreciated but not mandatory.

---

## Credits
Bex 7386 Mini-Techlab Smart Corner Platform. ASCII schematic generated for README.
