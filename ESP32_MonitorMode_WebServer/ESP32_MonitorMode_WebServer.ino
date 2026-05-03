/*
 * ESP-WROOM-32 Sensor Web Server (STA mode w/ Serial provisioning)
 * --------------------------------------------------------------------
 * On boot:
 *   1. Scan for nearby WiFi networks
 *   2. Print numbered list over Serial
 *   3. Prompt user to pick one and enter the WPA password
 *   4. Connect, then print the assigned IP address
 * Then serves the same hall + temperature web page at that IP.
 *
 * Every HTTP request is logged to Serial along with the hall and
 * temperature readings captured at the moment of the request.
 *
 * NOTE: hallRead() / temperatureRead() require Arduino-ESP32 core 2.x.
 */

#include <WiFi.h>
#include <WebServer.h>

WebServer server(80);

// ---- HTML page ----
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>ESP32 Onboard Sensors</title>
  <style>
    :root { color-scheme: dark; }
    body {
      font-family: system-ui, -apple-system, sans-serif;
      background: #111; color: #eee;
      margin: 0; padding: 2rem;
      display: flex; flex-direction: column; align-items: center;
    }
    h1 { color: #5ad; font-weight: 500; margin-bottom: 1.5rem; }
    .card {
      background: #1e1e1e; border: 1px solid #2a2a2a;
      border-radius: 10px; padding: 1.25rem 1.75rem;
      margin: 0.5rem; width: 260px; text-align: center;
    }
    .label { color: #888; font-size: 0.85rem; text-transform: uppercase; letter-spacing: 0.05em; }
    .value { font-size: 2.4rem; font-weight: 600; color: #5ad; margin-top: 0.25rem; }
    .unit  { font-size: 1rem; color: #888; margin-left: 0.25rem; }
    .stale { color: #555 !important; }
    footer { margin-top: 1.5rem; color: #555; font-size: 0.8rem; }
  </style>
</head>
<body>
  <h1>ESP32 Onboard Sensors</h1>

  <div class="card">
    <div class="label">Hall Effect</div>
    <div class="value"><span id="hall">--</span><span class="unit">raw</span></div>
  </div>

  <div class="card">
    <div class="label">Internal Temperature</div>
    <div class="value"><span id="temp">--</span><span class="unit">&deg;F</span></div>
  </div>

  <footer id="status">connecting...</footer>

  <script>
    const hallEl = document.getElementById('hall');
    const tempEl = document.getElementById('temp');
    const statusEl = document.getElementById('status');

    async function update() {
      try {
        const r = await fetch('/data', { cache: 'no-store' });
        if (!r.ok) throw new Error(r.status);
        const j = await r.json();
        hallEl.textContent = j.hall;
        tempEl.textContent = j.temp.toFixed(1);
        hallEl.classList.remove('stale');
        tempEl.classList.remove('stale');
        statusEl.textContent = 'updated ' + new Date().toLocaleTimeString();
      } catch (e) {
        hallEl.classList.add('stale');
        tempEl.classList.add('stale');
        statusEl.textContent = 'connection lost';
      }
    }

    update();
    setInterval(update, 1000);
  </script>
</body>
</html>
)rawliteral";

// ---- Serial input helper ----
String prompt(const char* label) {
  while (Serial.available()) Serial.read();
  Serial.print(label);
  Serial.setTimeout(600000UL);
  String s = Serial.readStringUntil('\n');
  s.trim();
  Serial.println(s);
  return s;
}

// ---- WiFi provisioning over Serial ----
void provisionWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);
  delay(200);

  while (true) {
    Serial.println("\nScanning for networks...");
    int n = WiFi.scanNetworks();

    if (n <= 0) {
      Serial.println("No networks found. Rescanning in 3s...");
      delay(3000);
      continue;
    }

    Serial.printf("\nFound %d network(s):\n\n", n);
    Serial.println("    #   RSSI   SEC   SSID");
    Serial.println("  ----  -----  ----  --------------------------------");
    for (int i = 0; i < n; i++) {
      bool open = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
      Serial.printf("  %3d   %4d   %4s   %s\n",
                    i + 1,
                    WiFi.RSSI(i),
                    open ? "open" : " wpa",
                    WiFi.SSID(i).c_str());
    }
    Serial.println();

    int idx = -1;
    while (idx < 0 || idx > n) {
      String s = prompt("Select network # (0 to rescan): ");
      idx = s.toInt();
      if (idx < 0 || idx > n) Serial.println("Invalid selection.");
    }
    if (idx == 0) {
      WiFi.scanDelete();
      continue;
    }

    String ssid = WiFi.SSID(idx - 1);
    bool   open = (WiFi.encryptionType(idx - 1) == WIFI_AUTH_OPEN);
    String pass = open ? String("") : prompt("Password: ");

    WiFi.scanDelete();

    Serial.printf("\nConnecting to \"%s\"", ssid.c_str());
    WiFi.begin(ssid.c_str(), pass.c_str());

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 30000) {
      delay(500);
      Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\n=========================================");
      Serial.printf ("  Connected:  %s\n", ssid.c_str());
      Serial.print  ("  IP address: "); Serial.println(WiFi.localIP());
      Serial.print  ("  Gateway:    "); Serial.println(WiFi.gatewayIP());
      Serial.printf ("  Signal:     %d dBm\n", WiFi.RSSI());
      Serial.println("=========================================");
      Serial.println("Open the IP address above in a browser.\n");
      return;
    }

    Serial.println("Connection failed -- rescanning.");
    WiFi.disconnect(true);
    delay(500);
  }
}

// ---- Request logger ----
// Prints a single line per HTTP request, e.g.:
// [   12.847s]  192.168.1.42   GET /data        hall=  -8   temp=112.6F
void logRequest(int hall, float tempF) {
  // Method-name lookup (WebServer's HTTPMethod enum)
  const char* methodName;
  switch (server.method()) {
    case HTTP_GET:    methodName = "GET";    break;
    case HTTP_POST:   methodName = "POST";   break;
    case HTTP_PUT:    methodName = "PUT";    break;
    case HTTP_DELETE: methodName = "DELETE"; break;
    case HTTP_PATCH:  methodName = "PATCH";  break;
    case HTTP_HEAD:   methodName = "HEAD";   break;
    default:          methodName = "???";    break;
  }

  IPAddress ip = server.client().remoteIP();
  String ipStr = ip.toString();

  // Format: uptime in seconds with 3 decimals
  unsigned long ms = millis();
  Serial.printf("[%6lu.%03lus]  %-15s  %-6s %-16s  hall=%4d   temp=%5.1fF\n",
                ms / 1000UL,
                ms % 1000UL,
                ipStr.c_str(),
                methodName,
                server.uri().c_str(),
                hall,
                tempF);
}

// ---- Route handlers ----
void handleRoot() {
  int   hall  = hallRead();
  float tempF = temperatureRead();
  logRequest(hall, tempF);
  server.send_P(200, "text/html", INDEX_HTML);
}

void handleData() {
  int   hall  = hallRead();
  float tempF = temperatureRead();
  logRequest(hall, tempF);

  String json = "{\"hall\":";
  json += hall;
  json += ",\"temp\":";
  json += String(tempF, 2);
  json += "}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

void handleNotFound() {
  int   hall  = hallRead();
  float tempF = temperatureRead();
  logRequest(hall, tempF);
  server.send(404, "text/plain", "Not found");
}

// ---- Setup / loop ----
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n\nESP32 Sensor Server starting...");

  provisionWiFi();

  server.on("/",     HTTP_GET, handleRoot);
  server.on("/data", HTTP_GET, handleData);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("HTTP server started on port 80.\n");
  Serial.println("Request log:");
  Serial.println("------------");
}

void loop() {
  server.handleClient();
  delay(2);
}