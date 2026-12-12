#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEClient.h>

// Cau hinh Wi-Fi cho OTA (doi dung thong tin mang nha ban)
static const char* WIFI_SSID = "TEN_WIFI_NHA_BAN";
static const char* WIFI_PASS = "MAT_KHAU_WIFI";

// Thong tin thiet bi BLE Senergy
static const char* TARGET_MAC = "1C:C3:AB:2D:0A:92";
static BLEUUID SVC_UUID((uint16_t)0xFF10);
static BLEUUID WR_UUID((uint16_t)0xFF11);
static BLEUUID NT_UUID((uint16_t)0xFF12);

// Khung lenh ghi thu vao FF11
static uint8_t QUERY_CMD[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x20, 0x44, 0x12};
static const unsigned long QUERY_INTERVAL_MS = 3000;
static const unsigned long RETRY_INTERVAL_MS = 3000;

static WebServer server(80);
static BLEClient* pClient = nullptr;
static BLERemoteCharacteristic* pWriteChar = nullptr;
static BLERemoteCharacteristic* pNotifyChar = nullptr;
static volatile bool bleConnected = false;

static void printHexLine(const char* prefix, const uint8_t* data, size_t len) {
  Serial.printf("[%s] (%u bytes): ", prefix, (unsigned int)len);
  for (size_t i = 0; i < len; i++) {
    Serial.printf("%02X ", data[i]);
  }
  Serial.println();
}

static void onBleNotify(BLERemoteCharacteristic* chr, uint8_t* data, size_t len, bool isNotify) {
  (void)chr;
  (void)isNotify;
  if (data && len > 0) {
    printHexLine("FF12_RX", data, len);
  }
}

class SenergyClientCallbacks : public BLEClientCallbacks {
  void onConnect(BLEClient* client) override {
    (void)client;
    bleConnected = true;
    Serial.println("[BLE] Connected to Senergy.");
  }

  void onDisconnect(BLEClient* client) override {
    (void)client;
    bleConnected = false;
    pWriteChar = nullptr;
    pNotifyChar = nullptr;
    Serial.println("[BLE] Disconnected.");
  }
};

static bool connectAndSubscribe() {
  if (bleConnected && pClient && pClient->isConnected() && pWriteChar) {
    return true;
  }

  if (!pClient) {
    pClient = BLEDevice::createClient();
    pClient->setClientCallbacks(new SenergyClientCallbacks());
  }

  Serial.printf("[BLE] Connecting %s...\n", TARGET_MAC);
  BLEAddress address(TARGET_MAC);
  if (!pClient->connect(address)) {
    Serial.println("[BLE] Connect failed.");
    return false;
  }

  BLERemoteService* service = pClient->getService(SVC_UUID);
  if (!service) {
    Serial.println("[BLE] Service 0xFF10 not found.");
    pClient->disconnect();
    return false;
  }

  pWriteChar = service->getCharacteristic(WR_UUID);
  pNotifyChar = service->getCharacteristic(NT_UUID);

  if (!pWriteChar || !pNotifyChar) {
    Serial.println("[BLE] Characteristic FF11 or FF12 not found.");
    pClient->disconnect();
    return false;
  }

  if (pNotifyChar->canNotify()) {
    pNotifyChar->registerForNotify(onBleNotify);
    Serial.println("[BLE] Subscribed to Notify 0xFF12.");
  } else {
    Serial.println("[BLE] Warning: FF12 does not advertise notify.");
  }

  bleConnected = true;
  return true;
}

static void sendQueryToFF11() {
  if (!bleConnected || !pClient || !pClient->isConnected() || !pWriteChar) {
    return;
  }

  bool withoutResponse = !pWriteChar->canWrite();
  pWriteChar->writeValue(QUERY_CMD, sizeof(QUERY_CMD), withoutResponse);
  printHexLine("FF11_TX", QUERY_CMD, sizeof(QUERY_CMD));
}

static void setupOtaServer() {
  server.on("/", HTTP_GET, []() {
    String html = "<h3>ESP32 BLE Test</h3>"
                  "<p>IP: " + WiFi.localIP().toString() + "</p>"
                  "<p><a href='/update'>Mo trang nap OTA (.bin)</a></p>";
    server.send(200, "text/html", html);
  });

  server.on("/update", HTTP_GET, []() {
    String html = "<h3>OTA Update (.bin)</h3>"
                  "<form method='POST' action='/update' enctype='multipart/form-data'>"
                  "<input type='file' name='update' accept='.bin' required>"
                  "<button type='submit'>Upload</button>"
                  "</form>";
    server.send(200, "text/html", html);
  });

  server.on(
    "/update", HTTP_POST,
    []() {
      bool ok = !Update.hasError();
      server.send(200, "text/plain", ok ? "OTA OK! Rebooting..." : "OTA Failed!");
      delay(500);
      if (ok) {
        ESP.restart();
      }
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
          Serial.printf("[OTA] Done: %u bytes\n", upload.totalSize);
        } else {
          Update.printError(Serial);
        }
      }
    }
  );

  server.begin();
  Serial.println("[OTA] Web server started at /update");
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("=== SENERGY BLE + OTA TEST ===");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("[WiFi] Connecting");
  unsigned long startWiFi = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - startWiFi < 10000)) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
    setupOtaServer();
  } else {
    Serial.println("[WiFi] Not connected yet, BLE still runs.");
  }

  BLEDevice::init("");
}

void loop() {
  server.handleClient();

  static unsigned long lastConnectAttempt = 0;
  static unsigned long lastQueryTime = 0;
  unsigned long now = millis();

  if (!bleConnected && (now - lastConnectAttempt >= RETRY_INTERVAL_MS)) {
    lastConnectAttempt = now;
    connectAndSubscribe();
  }

  if (bleConnected && (now - lastQueryTime >= QUERY_INTERVAL_MS)) {
    lastQueryTime = now;
    sendQueryToFF11();
  }

  delay(10);
}

