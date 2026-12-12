#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEClient.h>
#include <BLERemoteCharacteristic.h>

// ===== CẤU HÌNH WI-FI =====
const char* WIFI_SSID = "TEN_WIFI_24GHZ";
const char* WIFI_PASS = "MAT_KHAU_WIFI";

// ===== CẤU HÌNH BLE SENERGY =====
static const char* TARGET_MAC = "1C:C3:AB:2D:0A:92";
static BLEUUID SERVICE_UUID((uint16_t)0xFF10);
static BLEUUID WRITE_UUID((uint16_t)0xFF11);
static BLEUUID NOTIFY_UUID((uint16_t)0xFF12);

WebServer server(80);

static BLEClient* pClient = nullptr;
static BLERemoteCharacteristic* pWriteChar = nullptr;
static BLERemoteCharacteristic* pNotifyChar = nullptr;

volatile bool bleConnected = false;
volatile bool doConnectBle = false;
String bleStatus = "Dang khoi tao";
String lastRxHex = "--";
String lastTxHex = "--";
String lastActionMsg = "San sang";

// Gia tri PV & Luoi (cho map byte thuc te tu FF12)
int pvPowerW = -1;     // -1 nghia la "--"
int gridPowerW = -1;   // -1 nghia la "--"

String bytesToHex(uint8_t* data, size_t len) {
  String out = "";
  char buf[4];
  for (size_t i = 0; i < len; i++) {
    snprintf(buf, sizeof(buf), "%02X", data[i]);
    out += buf;
    if (i + 1 < len) out += " ";
  }
  return out;
}

bool parseHexString(const String& input, uint8_t* outBuf, size_t maxLen, size_t& outLen) {
  outLen = 0;
  String clean = "";
  for (size_t i = 0; i < input.length(); i++) {
    char c = input.charAt(i);
    if (isxdigit((unsigned char)c)) {
      clean += c;
    }
  }
  if (clean.length() == 0 || (clean.length() % 2) != 0) return false;
  size_t count = clean.length() / 2;
  if (count > maxLen) return false;

  for (size_t i = 0; i < count; i++) {
    String byteStr = clean.substring(i * 2, i * 2 + 2);
    outBuf[i] = (uint8_t)strtol(byteStr.c_str(), nullptr, 16);
  }
  outLen = count;
  return true;
}

// Gan ham parse khi xac nhan dung byte PV & Luoi trong goi FF12
void parseSenergyFrame(uint8_t* data, size_t len) {
  // Vi du: khi co khung chuan, cap nhat pvPowerW va gridPowerW tai day
  (void)data;
  (void)len;
}

static void notifyCallback(
  BLERemoteCharacteristic* pChar,
  uint8_t* pData,
  size_t length,
  bool isNotify
) {
  (void)pChar;
  (void)isNotify;
  if (pData == nullptr || length == 0) return;

  lastRxHex = bytesToHex(pData, length);
  parseSenergyFrame(pData, length);
  Serial.printf("[FF12_RX] (%u bytes): %s\n", (unsigned)length, lastRxHex.c_str());
}

class ClientCallbacks : public BLEClientCallbacks {
  void onConnect(BLEClient* client) override {
    (void)client;
    bleConnected = true;
    bleStatus = "Da ket noi BLE";
    Serial.println("[BLE] Connected to Senergy");
  }

  void onDisconnect(BLEClient* client) override {
    (void)client;
    bleConnected = false;
    pWriteChar = nullptr;
    pNotifyChar = nullptr;
    bleStatus = "Mat ket noi BLE - se thu lai";
    Serial.println("[BLE] Disconnected from Senergy");
  }
};

bool sendHexToFF11(const String& hexInput, const String& tag) {
  if (!bleConnected || pWriteChar == nullptr) {
    lastActionMsg = "Chua ket noi BLE FF11";
    return false;
  }
  uint8_t buf[64];
  size_t len = 0;
  if (!parseHexString(hexInput, buf, sizeof(buf), len)) {
    lastActionMsg = "Chuoi HEX khong hop le";
    return false;
  }

  bool ok = false;
  if (pWriteChar->canWriteNoResponse()) {
    pWriteChar->writeValue(buf, len, false);
    ok = true;
  } else if (pWriteChar->canWrite()) {
    pWriteChar->writeValue(buf, len, true);
    ok = true;
  } else {
    pWriteChar->writeValue(buf, len, false);
    ok = true;
  }

  lastTxHex = bytesToHex(buf, len);
  lastActionMsg = ok ? (tag + ": " + lastTxHex) : ("Loi ghi " + tag);
  Serial.printf("[FF11_TX] %s -> %s\n", tag.c_str(), lastTxHex.c_str());
  return ok;
}

bool connectToSenergy() {
  bleStatus = "Dang ket noi 1C:C3:AB:2D:0A:92...";
  BLEAddress targetAddr(TARGET_MAC);

  if (pClient == nullptr) {
    pClient = BLEDevice::createClient();
    pClient->setClientCallbacks(new ClientCallbacks());
  }

  if (pClient->isConnected()) {
    pClient->disconnect();
    delay(200);
  }

  if (!pClient->connect(targetAddr)) {
    bleConnected = false;
    bleStatus = "Connect failed";
    return false;
  }

  BLERemoteService* pSvc = pClient->getService(SERVICE_UUID);
  if (pSvc == nullptr) {
    bleStatus = "Khong thay Service 0xFF10";
    pClient->disconnect();
    return false;
  }

  pWriteChar = pSvc->getCharacteristic(WRITE_UUID);
  pNotifyChar = pSvc->getCharacteristic(NOTIFY_UUID);

  if (pNotifyChar != nullptr && pNotifyChar->canNotify()) {
    pNotifyChar->registerForNotify(notifyCallback);
    BLERemoteDescriptor* pCccd = pNotifyChar->getDescriptor(BLEUUID((uint16_t)0x2902));
    if (pCccd != nullptr) {
      uint8_t onVal[2] = {0x01, 0x00};
      pCccd->writeValue(onVal, 2, true);
    }
  }

  bleConnected = true;
  bleStatus = "San sang (FF10/FF11/FF12)";
  return true;
}

String buildDashboardHtml() {
  String pvText = (pvPowerW >= 0) ? (String(pvPowerW) + " W") : "--";
  String gridText = (gridPowerW >= 0) ? (String(gridPowerW) + " W") : "--";

  String html = "<!DOCTYPE html><html><head><meta charset='utf-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<title>ESP32 BLE Test</title>";
  html += "<style>body{font-family:sans-serif;max-width:560px;margin:20px auto;padding:0 14px}";
  html += ".box{border:1px solid #ccc;border-radius:8px;padding:12px;margin-bottom:12px}";
  html += "code{background:#f2f2f2;padding:2px 6px;border-radius:4px;word-break:break-all}";
  html += "input,button{padding:8px;margin-top:6px;font-size:15px}</style></head><body>";

  html += "<h2>ESP32 BLE Test</h2>";
  html += "<p>IP: " + WiFi.localIP().toString() + "</p>";
  html += "<p><a href='/update'>Mo trang nap OTA (.bin)</a></p>";

  html += "<div class='box'>";
  html += "<div><b>Trang thai BLE:</b> " + bleStatus + "</div>";
  html += "<div><b>PV:</b> " + pvText + " | <b>Luoi:</b> " + gridText + "</div>";
  html += "<div><b>FF12_RX:</b> <code>" + lastRxHex + "</code></div>";
  html += "<div><b>FF11_TX:</b> <code>" + lastTxHex + "</code></div>";
  html += "<div><b>Trang thai lenh:</b> " + lastActionMsg + "</div>";
  html += "</div>";

  html += "<div class='box'>";
  html += "<form action='/send_hex' method='GET'>";
  html += "<label><b>Gui lenh HEX vao 0xFF11 (test/chinh luoi):</b></label><br>";
  html += "<input type='text' name='hex' placeholder='VD: 01 03 ...' style='width:95%'><br>";
  html += "<button type='submit'>Gui FF11</button>";
  html += "</form>";
  html += "</div>";

  html += "<p><a href='/'>Tai lai trang</a></p>";
  html += "</body></html>";
  return html;
}

String buildUpdateHtml() {
  String html = "<!DOCTYPE html><html><head><meta charset='utf-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<title>OTA Update</title></head><body>";
  html += "<h2>Nap firmware OTA (.bin)</h2>";
  html += "<form method='POST' action='/update' enctype='multipart/form-data'>";
  html += "<input type='file' name='update' accept='.bin' required><br><br>";
  html += "<input type='submit' value='Cap nhat .bin'>";
  html += "</form><br><a href='/'>Ve trang chinh</a></body></html>";
  return html;
}

void setupRoutes() {
  server.on("/", HTTP_GET, []() {
    server.send(200, "text/html", buildDashboardHtml());
  });

  server.on("/send_hex", HTTP_GET, []() {
    if (server.hasArg("hex")) {
      sendHexToFF11(server.arg("hex"), "WEB_FF11");
    }
    server.sendHeader("Location", "/");
    server.send(302, "text/plain", "");
  });

  server.on("/update", HTTP_GET, []() {
    server.send(200, "text/html", buildUpdateHtml());
  });

  server.on(
    "/update",
    HTTP_POST,
    []() {
      bool ok = !Update.hasError();
      server.send(200, "text/plain", ok ? "OTA OK - Dang khoi dong lai..." : "OTA FAILED");
      delay(500);
      if (ok) ESP.restart();
    },
    []() {
      HTTPUpload& upload = server.upload();
      if (upload.status == UPLOAD_FILE_START) {
        Serial.printf("[OTA] Start: %s\n", upload.filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
          Update.printError(Serial);
        }
      } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
          Update.printError(Serial);
        }
      } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {
          Serial.printf("[OTA] Success: %u bytes\n", (unsigned)upload.totalSize);
        } else {
          Update.printError(Serial);
        }
      }
    }
  );
}

void setup() {
  Serial.begin(115200);
  delay(200);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("[WiFi] Connecting");
  uint32_t startMs = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startMs < 15000) {
    delay(400);
    Serial.print(".");
  }
  Serial.println();
  Serial.printf("[WiFi] IP: %s\n", WiFi.localIP().toString().c_str());

  setupRoutes();
  server.begin();

  BLEDevice::init("ESP32_Senergy_Test");
  doConnectBle = true;
}

void loop() {
  server.handleClient();

  static uint32_t lastBleAttempt = 0;
  if (!bleConnected && (doConnectBle || millis() - lastBleAttempt > 5000)) {
    lastBleAttempt = millis();
    doConnectBle = false;
    connectToSenergy();
  }

  delay(5);
}
