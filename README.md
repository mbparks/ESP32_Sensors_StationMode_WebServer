# ESP32 Onboard Sensor Web Server

A small Arduino sketch for the **AITRIP ESP-WROOM-32** (and other ESP32 dev boards) that reads the chip's internal **hall effect sensor** and **die temperature sensor**, then serves the readings as a self-refreshing web page. Two flavors are included:

- **AP mode** — the ESP32 broadcasts its own WiFi network. No router required.
- **Station mode** — the ESP32 scans for nearby networks, prompts you over Serial to pick one and enter the password, then joins your existing WiFi.

The station-mode build also logs every HTTP request to Serial along with the live sensor values at the moment of the request.

---

## Hardware

- AITRIP ESP-WROOM-32 (or any ESP-WROOM-32 / ESP32-DevKitC-style board)
- USB cable for power + serial

No external sensors or wiring — both readings come from inside the SoC.

---

## Software requirements

| Item                  | Version                                       |
| --------------------- | --------------------------------------------- |
| Arduino IDE           | 1.8.x or 2.x                                  |
| Arduino-ESP32 core    | **2.0.17** (see warning below)                |
| Board selection       | "ESP32 Dev Module" (or your specific variant) |
| Upload speed          | 921600 (or whatever your board tolerates)     |
| Serial Monitor baud   | 115200                                        |
| Serial Monitor ending | **Newline** or **Both NL & CR**               |

> ⚠️ **Pin to core 2.x.** The `hallRead()` and `temperatureRead()` Arduino helpers were **removed in Arduino-ESP32 3.x**. If your Boards Manager has 3.x installed, downgrade to **2.0.17** or this sketch will not compile. Tools → Board → Boards Manager → search "esp32" → pick 2.0.17.

No external libraries needed. `WiFi.h` and `WebServer.h` ship with the ESP32 core.

---

## Files

| File                      | Description                                                                |
| ------------------------- | -------------------------------------------------------------------------- |
| `esp32_sensor_ap.ino`     | AP-mode build. ESP32 broadcasts its own network.                           |
| `esp32_sensor_sta.ino`    | Station-mode build with serial provisioning and per-request logging.       |

Each `.ino` file must live in a folder of the same name (Arduino IDE convention).

---

## Build A — AP mode (`esp32_sensor_ap.ino`)

The ESP32 creates its own WiFi access point. Connect your phone or laptop to it and browse to a fixed IP.

### Configuration

At the top of the sketch:

```cpp
const char* AP_SSID     = "ESP32-Sensors";
const char* AP_PASSWORD = "tradigital";   // must be >= 8 chars
```

Change as desired before flashing.

### Use

1. Flash the sketch.
2. Open Serial Monitor at 115200 baud — you should see the AP come up with its IP.
3. On a phone or laptop, join the WiFi network `ESP32-Sensors`.
4. Browse to **http://192.168.4.1**.

The page auto-refreshes once per second.

---

## Build B — Station mode (`esp32_sensor_sta.ino`)

The ESP32 connects to your existing WiFi. SSID and password are entered interactively over Serial on every boot (not persisted — see "Limitations" below).

### Use

1. Flash the sketch.
2. Open Serial Monitor at **115200** baud, and set line ending to **Newline** or **Both NL & CR**. ("No line ending" will hang the prompts.)
3. The ESP32 scans and prints a numbered list:

   ```
   Found 6 network(s):

       #   RSSI   SEC   SSID
     ----  -----  ----  --------------------------------
       1    -42    wpa   HomeWiFi
       2    -58    wpa   HomeWiFi-Guest
       3    -71    wpa   NETGEAR42
       4    -77   open   xfinitywifi
       ...
   ```

4. Enter the number of the network you want (or `0` to rescan).
5. Enter the password when prompted (skipped automatically for open networks).
6. On success you'll see something like:

   ```
   =========================================
     Connected:  HomeWiFi
     IP address: 192.168.1.87
     Gateway:    192.168.1.1
     Signal:     -45 dBm
   =========================================
   ```

7. Browse to that IP in any device on the same network.

### Request log

Once the server is up, every HTTP request is logged to Serial:

```
Request log:
------------
[    12.847s]  192.168.1.42     GET    /                 hall=  -8   temp=112.6F
[    12.961s]  192.168.1.42     GET    /data             hall=  -7   temp=112.6F
[    13.962s]  192.168.1.42     GET    /data             hall=  -9   temp=112.7F
```

Format: `[uptime] client-IP method URI hall=value temp=valueF`. Sensor values are sampled at the moment of the request.

> The page polls `/data` every second per open browser, so the log will fill quickly. If you only care about real page loads, comment out the `logRequest()` call inside `handleData()`.

---

## Web interface

Both builds serve the same page:

- Two cards: **Hall Effect** (raw signed integer) and **Internal Temperature** (degrees Fahrenheit).
- Refreshes once per second via `fetch('/data')`.
- Cards visibly dim when the connection drops.
- Dark theme, mobile-friendly.

### Endpoints

| Path     | Method | Returns                                                |
| -------- | ------ | ------------------------------------------------------ |
| `/`      | GET    | HTML page (single-file, embedded in flash)             |
| `/data`  | GET    | JSON: `{"hall": -8, "temp": 112.64}`                   |

---

## Notes on the onboard sensors

Neither sensor is precision-grade — they exist for diagnostic and rough-cut purposes:

- **Hall effect sensor** — reads as a small signed integer, typically **±10 to ±100** at idle with significant noise. Bringing a magnet near the chip will shift the value tens to hundreds of counts in one direction. Useful for "is a magnet present" detection; not useful for absolute field measurement.
- **Internal temperature sensor** — measures **die temperature**, not ambient air temperature. Expect readings **10–20 °F above ambient** even when the chip is mostly idle, and significantly higher under WiFi load. `temperatureRead()` returns °F on the ESP32.

For real measurements, wire up an external sensor (DS18B20, MLX90614, A1302, etc.) on a GPIO.

---

## Limitations & known gotchas

- **Core 2.x only.** Both `hallRead()` and `temperatureRead()` are absent from Arduino-ESP32 3.x. The hall sensor in particular is gone for good — its ADC2 channel was reclaimed by the framework. Stay on 2.0.17.
- **Serial line ending matters.** The station-mode prompts use `readStringUntil('\n')`. With "No line ending" selected in Serial Monitor, every prompt will hang for the full 10-minute timeout.
- **Credentials aren't saved.** Station mode re-prompts on every boot. To persist, swap in `Preferences.h` (NVS) and store SSID/password keyed under a namespace.
- **Hidden SSIDs aren't supported** by the scan-and-pick UX. They won't show up in the list.
- **Password is plain-text on the serial line.** Fine on a private bench; be mindful during screen-shares or recordings.
- **Logging is per HTTP request, not per TCP connection.** The Arduino `WebServer` library doesn't expose a hook on raw accept. In practice this is what you want anyway since you also get the URI and method. True connection-level logging would require dropping down to `WiFiServer` and writing a custom HTTP parser.

---

## License

GPL-3.0 license — do whatever you like, no warranty.
