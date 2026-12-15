#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <HardwareSerial.h>

const char* WIFI_SSID = "TUAN BIEN";
const char* WIFI_PASS = "76767676";
const char* AP_SSID   = "SENERGY_485";
const char* AP_PASS   = "12345678";

#define RS485_RX_PIN 27
#define RS485_TX_PIN 26

HardwareSerial RS485(1);
WebServer server(80);

uint32_t txCount = 0, okCount = 0;
String scanLog = "Chua quet", lastDiag = "";
int scanIdx = 0x1000;
bool scanning = false;
uint8_t activeId = 1;
uint32_t activeBaud = 9600;
volatile bool otaBusy = false;

float pvW = 0, pv1W = 0, pv2W = 0, gridW = 0, loadW = 0, batW = 0, batV = 0;

uint16_t crc16(const uint8_t* p, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= p[i];
    for (int b = 0; b < 8; b++) crc = (crc & 1) ? ((crc >> 1) ^ 0xA001) : (crc >> 1);
  }
  return crc;
}

bool readRegs(uint8_t id, uint8_t fc, uint16_t reg, uint16_t cnt, uint16_t* out, String& diag) {
  while (RS485.available()) RS485.read();
  txCount++;
  uint8_t req[8] = {id, fc, (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF),
                    (uint8_t)(cnt >> 8), (uint8_t)(cnt & 0xFF), 0, 0};
  uint16_t c = crc16(req, 6);
  req[6] = c & 0xFF; req[7] = c >> 8;
  RS485.write(req, 8); RS485.flush(); delay(25);

  uint8_t resp[160]; size_t idx = 0;
  unsigned long t0 = millis();
  while (idx < sizeof(resp) && (millis() - t0) < 500) {
    while (RS485.available() && idx < sizeof(resp)) { resp[idx++] = RS485.read(); t0 = millis(); }
    yield();
  }
  if (idx == 0) { diag = "RX=0B"; return false; }
  size_t need = 5 + cnt * 2;
  if (idx < need) { diag = "Ngan(" + String(idx) + "B)"; return false; }
  uint16_t rc = (resp[idx - 1] << 8) | resp[idx - 2];
  if (crc16(resp, need - 2) != rc) { diag = "SaiCRC"; return false; }
  for (uint16_t i = 0; i < cnt; i++) out[i] = (resp[3 + i * 2] << 8) | resp[4 + i * 2];
  okCount++;
  return true;
}

uint32_t rU32(uint16_t h, uint16_t l) { return ((uint32_t)h << 16) | l; }
int32_t rS32(uint16_t h, uint16_t l) { return (int32_t)rU32(h, l); }

bool pollData() {
  uint16_t p[2] = {0}; String d; bool ok = false;
  if (readRegs(activeId, 0x03, 0x100A, 2, p, d)) { pvW = rU32(p[0], p[1]); ok = true; }
  if (readRegs(activeId, 0x03, 0x1004, 2, p, d)) { pv1W = rU32(p[0], p[1]); ok = true; }
  if (readRegs(activeId, 0x03, 0x1008, 2, p, d)) { pv2W = rU32(p[0], p[1]); ok = true; }
  if (readRegs(activeId, 0x03, 0x1036, 2, p, d)) { gridW = rS32(p[0], p[1]); ok = true; }
  if (readRegs(activeId, 0x03, 0x103C, 2, p, d)) { loadW = rU32(p[0], p[1]); ok = true; }
  if (readRegs(activeId, 0x03, 0x1022, 2, p, d)) { batW = rS32(p[0], p[1]); ok = true; }
  if (readRegs(activeId, 0x03, 0x1024, 2, p, d)) { batV = rU32(p[0], p[1]) * 0.1f; ok = true; }
  lastDiag = d;
  return ok;
}

void handleRoot() {
  String h = "<!doctype html><html><head><meta charset='utf-8'>";
  h += "<meta name='viewport' content='width=device-width,initial-scale=1'><title>Test 485 Senergy</title><style>";
  h += "body{font-family:sans-serif;background:#0b1220;color:#e2e8f0;padding:12px}";
  h += ".grid{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:10px}";
  h += ".c{background:#111c33;border:1px solid #263c66;border-radius:10px;padding:10px}";
  h += ".c b{font-size:20px;display:block;color:#38bdf8;margin-top:4px}";
  h += ".box{background:#111c33;border:1px solid #263c66;border-radius:10px;padding:10px;margin-bottom:10px}";
  h += "input,select{width:92px;padding:6px;background:#0b1220;color:#fff;border:1px solid #3b4d70;border-radius:6px}";
  h += "button{padding:10px;background:#0284c7;color:#fff;border:0;border-radius:8px;font-weight:700;width:100%;margin-top:8px}";
  h += "pre{background:#070c17;padding:8px;border-radius:6px;font-size:12px;white-space:pre-wrap;word-break:break-all}";
  h += "</style></head><body><h3>Test RS485 Senergy 4K</h3><div class='grid'>";
  h += "<div class='c'>MẶT TRỜI<b>" + String(pvW, 0) + " W</b><small>PV1:" + String(pv1W, 0) + " PV2:" + String(pv2W, 0) + "</small></div>";
  h += "<div class='c'>LƯỚI<b>" + String(gridW, 0) + " W</b></div>";
  h += "<div class='c'>TẢI<b>" + String(loadW, 0) + " W</b></div>";
  h += "<div class='c'>PIN<b>" + String(batW, 0) + " W</b><small>" + String(batV, 1) + "V</small></div></div>";
  h += "<div class='box'>Gui: " + String(txCount) + " | OK: " + String(okCount) + " | " + lastDiag + "<br>";
  h += "Baud: <select id='b'>";
  uint32_t bauds[] = {9600, 19200, 38400, 115200};
  for (uint32_t b : bauds) h += "<option value='" + String(b) + "'" + (b == activeBaud ? " selected" : "") + ">" + String(b) + "</option>";
  h += "</select> ID: <input id='id' type='number' value='" + String(activeId) + "' style='width:60px'>";
  h += "<button onclick='setCfg()'>Lưu Baud/ID & Đọc lại</button>";
  h += "<button onclick='scanAll()'>Quét 0x1000-0x1040</button></div>";
  h += "<div class='box'><b>Kết quả quét:</b><pre id='log'>" + scanLog + "</pre></div>";
  h += "<div class='box'><b>OTA (.bin)</b><form method='POST' action='/update' enctype='multipart/form-data'>";
  h += "<input type='file' name='update' accept='.bin' style='width:100%;margin-top:6px'>";
  h += "<button type='submit'>Nạp Firmware</button></form></div>";
  h += "<script>";
  h += "async function setCfg(){let b=document.getElementById('b').value,id=document.getElementById('id').value;";
  h += "await fetch('/setcfg?b='+b+'&id='+id);location.reload();}";
  h += "async function scanAll(){let b=document.getElementById('b').value,id=document.getElementById('id').value;";
  h += "await fetch('/scan?b='+b+'&id='+id);let t=setInterval(async()=>{let r=await fetch('/scanlog');let d=await r.json();";
  h += "document.getElementById('log').textContent=d.log;if(!d.running)clearInterval(t);},1000);}";
  h += "</script></body></html>";
  server.send(200, "text/html; charset=utf-8", h);
}

void handleSetCfg() {
  activeBaud = server.arg("b").toInt();
  activeId = server.arg("id").toInt();
  RS485.end(); RS485.begin(activeBaud, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN); delay(50);
  pollData();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleScanStart() {
  activeBaud = server.arg("b").toInt(); activeId = server.arg("id").toInt();
  RS485.end(); RS485.begin(activeBaud, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN); delay(50);
  scanIdx = 0x1000; scanLog = ""; scanning = true;
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleScanLog() {
  String esc = scanLog; esc.replace("\n", "\\n");
  server.send(200, "application/json", "{\"running\":" + String(scanning ? "true" : "false") + ",\"log\":\"" + esc + "\"}");
}

void processScan() {
  if (!scanning || otaBusy) return;
  uint16_t v[2] = {0}; String d;
  if (readRegs(activeId, 0x03, scanIdx, 2, v, d))
    scanLog += "0x" + String(scanIdx, HEX) + ": " + String(v[0]) + ", " + String(v[1]) + "\n";
  scanIdx += 2;
  if (scanIdx >= 0x1040) { scanning = false; scanLog += "QUET XONG."; }
}

void setup() {
  Serial.begin(115200);
  RS485.begin(activeBaud, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  delay(3000);

  server.on("/", handleRoot);
  server.on("/setcfg", HTTP_GET, handleSetCfg);
  server.on("/scan", HTTP_POST, handleScanStart);
  server.on("/scanlog", HTTP_GET, handleScanLog);
  server.on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError();
    server.send(200, "text/plain; charset=utf-8", ok ? "OTA OK" : "OTA LOI");
    delay(800); if (ok) ESP.restart();
  }, []() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) { otaBusy = true; Update.begin(UPDATE_SIZE_UNKNOWN); }
    else if (up.status == UPLOAD_FILE_WRITE) Update.write(up.buf, up.currentSize);
    else if (up.status == UPLOAD_FILE_END) { Update.end(true); otaBusy = false; }
    else if (up.status == UPLOAD_FILE_ABORTED) { Update.abort(); otaBusy = false; }
  });
  server.begin();
  pollData();
}

void loop() {
  server.handleClient();
  if (!otaBusy && !scanning) {
    static unsigned long last = 0;
    if (millis() - last > 2500) { last = millis(); pollData(); }
  }
  processScan();
  delay(5);
}
