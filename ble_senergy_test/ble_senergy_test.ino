#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEClient.h>

// ===== CẤU HÌNH WI-FI & SENERGY BLE =====
const char* WIFI_SSID = "TEN_WIFI_CUA_BAN";
const char* WIFI_PASS = "MAT_KHAU_WIFI";

static BLEUUID SERVICE_UUID("0000ff10-0000-1000-8000-00805f9b34fb");
static BLEUUID WRITE_UUID  ("0000ff11-0000-1000-8000-00805f9b34fb");
static BLEUUID NOTIFY_UUID ("0000ff12-0000-1000-8000-00805f9b34fb");
static const char* TARGET_MAC_STR = "1c:c3:ab:2d:0a:92";

// Thay đúng khung lệnh HEX mà app gửi vào 0xFF11 nếu inverter yêu cầu hỏi
static const uint8_t POLL_CMD[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x10};
static const size_t  POLL_CMD_LEN = sizeof(POLL_CMD);
static const bool    SEND_POLL_CMD = false; // Đổi thành true nếu cần gửi lệnh vào 0xFF11

WebServer server(80);

// ===== TRẠNG THÁI & DỮ LIỆU HIỂN THỊ =====
volatile bool bleConnected = false;
volatile bool bleNeedConnect = false;
String bleStatusText = "Dang khoi tao BLE...";
String lastRawHex = "--";
unsigned long lastNotifyMs = 0;
unsigned long lastPollMs = 0;

bool hasGridPower = false;
int32_t gridPowerW = 0;   // + nhập lưới, - xuất lưới (tùy quy ước sau khi đối chiếu)
bool hasPvPower = false;
int32_t pvPowerW = 0;

static BLEClient* pClient = nullptr;
static BLERemoteCharacteristic* pWriteChar = nullptr;
static BLERemoteCharacteristic* pNotifyChar = nullptr;
static BLEAddress targetAddr(TARGET_MAC_STR);

// ===== HÀM CHUYỂN BYTE SANG HEX =====
String bytesToHex(const uint8_t* data, size_t len) {
  String out = "";
  out.reserve(len * 3);
  for (size_t i = 0; i < len; i++) {
    char buf[4];
    snprintf(buf, sizeof(buf), "%02X%s", data[i], (i + 1 < len) ? " " : "");
    out += buf;
  }
  return out;
}

// ===== HÀM GIẢI MÃ KHUNG HEX TỪ 0xFF12 (CHỈNH LẠI OFFSET BYTE KHI CÓ HEX THỰC TẾ) =====
void parseSenergyHex(const uint8_t* data, size_t len) {
  // Ví dụ tạm thời: chỉ phân tích khi đủ độ dài khung tin.
  // Khi thấy chuỗi HEX trên web, đối chiếu số Lưới & PV trên app rồi cập nhật offset byte tại đây.
  hasGridPower = false;
  hasPvPower = false;

  if (len < 6) {
    return;
  }

  // Mẫu tham khảo uint16 big-endian (bật thử nếu đúng cấu trúc khung):
  // uint16_t rawGrid = ((uint16_t)data[2] << 8) | data[3];
  // uint16_t rawPv   = ((uint16_t)data[4] << 8) | data[5];
  // gridPowerW = (int16_t)rawGrid;
  // pvPowerW   = (int32_t)rawPv;
  // hasGridPower = true;
  // hasPvPower   = true;
}

// ===== CALLBACK KHI NHẬN NOTIFY TỪ 0xFF12 =====
static void notifyCallback(BLERemoteCharacteristic* pBLERemoteCharacteristic,
                           uint8_t* pData, size_t length, bool isNotify) {
  (void)pBLERemoteCharacteristic;
  (void)isNotify;
  if (pData == nullptr || length == 0) return;

  lastRawHex = bytesToHex(pData, length);
  lastNotifyMs = millis();
  bleStatusText = "Da nhan du lieu FF12";
  parseSenergyHex(pData, length);

  Serial.printf("[FF12_RX %uB] %s\n", (unsigned)length, lastRawHex.c_str());
}

class ClientCallbacks : public BLEClientCallbacks {
  void onConnect(BLEClient* client) override {
    (void)client;
    bleConnected = true;
    bleStatusText = "Da ket noi BLE Senergy";
    Serial.println("[BLE] Connected");
  }
  void onDisconnect(BLEClient* client) override {
    (void)client;
    bleConnected = false;
    pWriteChar = nullptr;
    pNotifyChar = nullptr;
    bleNeedConnect = true;
    bleStatusText = "Mat ket noi BLE, dang thu lai...";
    Serial.println("[BLE] Disconnected");
  }
};

bool connectToSenergyBle() {
  if (bleConnected && pClient != nullptr && pClient->isConnected()) {
    return true;
  }

  bleConnected = false;
  bleStatusText = "Dang ket noi 1C:C3:AB:2D:0A:92...";

  if (pClient == nullptr) {
    pClient = BLEDevice::createClient();
    pClient->setClientCallbacks(new ClientCallbacks());
  }

  if (!pClient->connect(targetAddr)) {
    bleStatusText = "Ket noi BLE that bai";
    return false;
  }

  BLERemoteService* pService = pClient->getService(SERVICE_UUID);
  if (pService == nullptr) {
    bleStatusText = "Khong thay Service 0xFF10";
    pClient->disconnect();
    return false;
  }

  pWriteChar = pService->getCharacteristic(WRITE_UUID);
  pNotifyChar = pService->getCharacteristic(NOTIFY_UUID);

  if (pNotifyChar == nullptr) {
    bleStatusText = "Khong thay Notify 0xFF12";
    pClient->disconnect();
    return false;
  }

  if (pNotifyChar->canNotify()) {
    pNotifyChar->registerForNotify(notifyCallback);
  }

  bleConnected = true;
  bleNeedConnect = false;
  bleStatusText = "San sang nhan FF12";
  return true;
}

void sendPollIfNeeded() {
  if (!SEND_POLL_CMD || !bleConnected || pWriteChar == nullptr) return;
  if (millis() - lastPollMs < 3000) return;
  lastPollMs = millis();

  if (pWriteChar->canWriteNoResponse()) {
    pWriteChar->writeValue((uint8_t*)POLL_CMD, POLL_CMD_LEN, false);
  } else if (pWriteChar->canWrite()) {
    pWriteChar->writeValue((uint8_t*)POLL_CMD, POLL_CMD_LEN, true);
  }
}

// ===== GIAO DIỆN WEB & OTA =====
String buildDashboardHtml() {
  String ipStr = WiFi.localIP().toString();
  String gridStr = hasGridPower ? (String(gridPowerW) + " W") : String("-- (cho parse)");
  String pvStr   = hasPvPower   ? (String(pvPowerW)
