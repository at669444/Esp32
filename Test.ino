#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <DNSServer.h>
#include <SPIFFS.h>
#include <Preferences.h> // EEPROM / NVS használatához
#include <esp_wifi.h>    // MAC címek lekéréséhez

Preferences preferences;

String ssid;
String password;

const byte DNS_PORT = 53;
IPAddress apIP(192, 168, 4, 1);
DNSServer dnsServer;
WebServer server(80);

void handleRoot() {
  // SPIFFS adatok
  size_t totalBytes = SPIFFS.totalBytes();
  size_t usedBytes = SPIFFS.usedBytes();
  size_t freeBytes = totalBytes - usedBytes;
  int usedPercent = (totalBytes > 0) ? (usedBytes * 100) / totalBytes : 0;

  // Csatlakozott eszközök száma és MAC címek (ID) lekérése
  int clientCount = WiFi.softAPgetStationNum();
  String clientListHtml = "";
  
  wifi_sta_list_t stationList;
  esp_wifi_ap_get_sta_list(&stationList);

  for (int i = 0; i < stationList.num; i++) {
    char macStr[18];
    snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
             stationList.sta[i].mac[0], stationList.sta[i].mac[1],
             stationList.sta[i].mac[2], stationList.sta[i].mac[3],
             stationList.sta[i].mac[4], stationList.sta[i].mac[5]);
    clientListHtml += "<div class='client-item'>ID (MAC): <b>" + String(macStr) + "</b></div>";
  }

  if (stationList.num == 0) {
    clientListHtml = "<div class='no-client'>Nincs csatlakozott eszköz</div>";
  }

  String html = R"rawliteral(
<!DOCTYPE html>
<html lang="hu">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>ESP32 Control Portal</title>
  <style>
    * { box-sizing: border-box; margin: 0; padding: 0; font-family: 'Segoe UI', sans-serif; }
    body { background-color: #121212; color: #e0e0e0; display: flex; flex-direction: column; align-items: center; min-height: 100vh; padding: 20px; }
    .card { background-color: #1e1e1e; padding: 20px; border-radius: 16px; box-shadow: 0 8px 24px rgba(0,0,0,0.6); width: 100%; max-width: 380px; text-align: center; border: 1px solid #333; margin-bottom: 20px; }
    h2, h3 { color: #00e676; margin-bottom: 12px; }

    /* Analóg óra */
    .clock-container { position: relative; width: 100px; height: 100px; margin: 10px auto 15px auto; border-radius: 50%; background: #181818; border: 3px solid #00e676; box-shadow: 0 0 10px rgba(0, 230, 118, 0.2); }
    .clock-center { position: absolute; top: 50%; left: 50%; width: 6px; height: 6px; background: #00e676; border-radius: 50%; transform: translate(-50%, -50%); z-index: 10; }
    .hand { position: absolute; bottom: 50%; left: 50%; transform-origin: bottom center; background: #fff; border-radius: 4px; transform: translateX(-50%) rotate(0deg); }
    .hour { width: 3px; height: 22px; background: #fff; }
    .minute { width: 2px; height: 32px; background: #00e676; }
    .second { width: 1px; height: 40px; background: #ff1744; }
    .spinning .hour { animation: spin 2s linear infinite; }
    .spinning .minute { animation: spin 1s linear infinite; }
    .spinning .second { animation: spin 0.3s linear infinite; }
    @keyframes spin { 100% { transform: translateX(-50%) rotate(360deg); } }

    /* Form elemek */
    .file-label { display: block; background: #2a2a2a; border: 2px dashed #00e676; padding: 10px; border-radius: 8px; cursor: pointer; color: #00e676; font-weight: bold; margin-bottom: 10px; word-break: break-all; }
    input[type="file"] { display: none; }
    input[type="text"], input[type="password"] { width: 100%; padding: 10px; margin-bottom: 10px; background: #2a2a2a; border: 1px solid #444; border-radius: 8px; color: #fff; font-size: 14px; }
    .btn { background: #00e676; color: #121212; border: none; padding: 10px; width: 100%; border-radius: 8px; font-size: 14px; font-weight: bold; cursor: pointer; }
    .btn:disabled { background: #444; color: #888; cursor: not-allowed; }

    /* Csatlakozott kliensek stílusa */
    .client-item { background: #2a2a2a; padding: 8px; border-radius: 6px; margin-top: 5px; font-size: 12px; text-align: left; border-left: 3px solid #00e676; }
    .no-client { font-size: 12px; color: #888; margin-top: 5px; }

    /* Progress bar */
    .storage-section { margin-top: 15px; padding-top: 10px; border-top: 1px solid #333; text-align: left; }
    .storage-title { font-size: 12px; color: #a0a0a0; margin-bottom: 4px; display: flex; justify-content: space-between; }
    .progress-bar-bg { background-color: #2a2a2a; border-radius: 6px; height: 10px; width: 100%; overflow: hidden; border: 1px solid #444; }
    .progress-bar-fill { background: linear-gradient(90deg, #00e676, #b2ff59); height: 100%; border-radius: 6px; }
    .storage-details { font-size: 10px; color: #888; margin-top: 4px; text-align: right; }
  </style>
</head>
<body>

  <!-- 1. KÁRTYA: OTA FRISSÍTÉS -->
  <div class="card">
    <h2>ESP32 OTA Frissítés</h2>
    <div class="clock-container" id="clock">
      <div class="clock-center"></div>
      <div class="hand hour" id="hourHand"></div>
      <div class="hand minute" id="minuteHand"></div>
      <div class="hand second" id="secondHand"></div>
    </div>
    <form id="uploadForm" method="POST" action="/update" enctype="multipart/form-data" onsubmit="startUpload()">
      <label for="fileInput" class="file-label" id="fileLabel">📁 Fájl kiválasztása</label>
      <input type="file" id="fileInput" name="update" accept="*/*" onchange="updateFileName()">
      <button type="submit" id="submitBtn" class="btn" disabled>Feltöltés indítása</button>
    </form>
  </div>

  <!-- 2. KÁRTYA: HOTSPOT BEÁLLÍTÁSOK (NVS / EEPROM) -->
  <div class="card">
    <h3>Wi-Fi Beállítások</h3>
    <form method="POST" action="/save-wifi">
      <input type="text" name="ssid" value=")rawliteral" + ssid + R"rawliteral(" placeholder="SSID" required>
      <input type="password" name="password" value=")rawliteral" + password + R"rawliteral(" placeholder="Jelszó (min. 8 karakter)" minlength="8" required>
      <button type="submit" class="btn">Mentés és Újraindítás</button>
    </form>
  </div>

  <!-- 3. KÁRTYA: CSATLAKOZOTT ESZKÖZÖK & TÁRHELY -->
  <div class="card">
    <h3>Csatlakozott Eszközök ()rawliteral" + String(clientCount) + R"rawliteral()</h3>
    )rawliteral" + clientListHtml + R"rawliteral(

    <div class="storage-section">
      <div class="storage-title">
        <span>Tárhely (SPIFFS):</span>
        <span><b>)rawliteral" + String(usedPercent) + R"rawliteral(%)</b></span>
      </div>
      <div class="progress-bar-bg">
        <div class="progress-bar-fill" style="width: )rawliteral" + String(usedPercent) + R"rawliteral(%;"></div>
      </div>
      <div class="storage-details">
        Szabad: <b>)rawliteral" + String(freeBytes / 1024) + R"rawliteral( KB</b> / <b>)rawliteral" + String(totalBytes / 1024) + R"rawliteral( KB</b>
      </div>
    </div>
  </div>

  <script>
    let isUploading = false;
    function setClock() {
      if (isUploading) return;
      const now = new Date();
      const seconds = now.getSeconds() + now.getMilliseconds() / 1000;
      const minutes = now.getMinutes() + seconds / 60;
      const hours = (now.getHours() % 12) + minutes / 60;

      document.getElementById('secondHand').style.transform = `translateX(-50%) rotate(${seconds * 6}deg)`;
      document.getElementById('minuteHand').style.transform = `translateX(-50%) rotate(${minutes * 6}deg)`;
      document.getElementById('hourHand').style.transform = `translateX(-50%) rotate(${hours * 30}deg)`;
    }
    setInterval(setClock, 100);

    function updateFileName() {
      const input = document.getElementById('fileInput');
      const label = document.getElementById('fileLabel');
      const btn = document.getElementById('submitBtn');
      if (input.files.length > 0) {
        label.innerText = '📄 ' + input.files[0].name;
        btn.disabled = false;
      }
    }

    function startUpload() {
      isUploading = true;
      document.getElementById('submitBtn').disabled = true;
      document.getElementById('clock').classList.add('spinning');
    }
  </script>
</body>
</html>
)rawliteral";

  server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "text/html", html);
}

void handleSaveWifi() {
  if (server.hasArg("ssid") && server.hasArg("password")) {
    String newSsid = server.arg("ssid");
    String newPassword = server.arg("password");

    if (newPassword.length() >= 8) {
      preferences.begin("wifi-config", false);
      preferences.putString("ssid", newSsid);
      preferences.putString("password", newPassword);
      preferences.end();

      server.send(200, "text/html", "<body style='background:#121212;color:#00e676;font-family:sans-serif;text-align:center;padding-top:50px;'><h2>BEALLITASOK MENTVE!</h2><p style='color:#fff;'>Az ESP32 újraindul az új Wi-Fi adatokkal...</p></body>");
      delay(2000);
      ESP.restart();
      return;
    }
  }
  server.send(400, "text/plain", "Hibas jelszohossz (min 8 karakter)!");
}

void handleRedirect() {
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "");
}

void setup() {
  Serial.begin(115200);
  setCpuFrequencyMhz(80);

  // SPIFFS fájlrendszer indítása
  if (!SPIFFS.begin(true)) {
    Serial.println("SPIFFS hiba!");
  }

  // Wi-Fi adatok kiolvasása NVS-ből (EEPROM megfelelője)
  preferences.begin("wifi-config", true);
  ssid = preferences.getString("ssid", "hotspot");
  password = preferences.getString("password", "12345678");
  preferences.end();

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(ssid.c_str(), password.c_str());
  WiFi.setTxPower(WIFI_POWER_11dBm);

  dnsServer.start(DNS_PORT, "*", apIP);

  server.on("/", handleRoot);
  server.on("/save-wifi", HTTP_POST, handleSaveWifi);
  server.on("/connecttest.txt", handleRedirect);
  server.on("/generate_204", handleRedirect);
  server.on("/redirect", handleRedirect);
  server.onNotFound(handleRedirect);

  server.on("/update", HTTP_POST, []() {
    server.sendHeader("Connection", "close");
    server.send(200, "text/html", "<body style='background:#121212;color:#00e676;font-family:sans-serif;text-align:center;padding-top:50px;'><h2>SIKERES FRISSITES!</h2><p style='color:#fff;'>Újraindítás...</p></body>");
    delay(1000);
    ESP.restart();
  }, []() {
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
        Update.printError(Serial);
      }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
      if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
        Update.printError(Serial);
      }
    } else if (upload.status == UPLOAD_FILE_END) {
      if (!Update.end(true)) {
        Update.printError(Serial);
      }
    }
  });

  server.begin();
}

void loop() {
  dnsServer.processNextRequest();
  server.handleClient();
  delay(2);
}
