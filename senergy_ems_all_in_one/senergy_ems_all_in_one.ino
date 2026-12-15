#include <WiFi.h>
#include <WebServer.h>
#include <HardwareSerial.h>

const char* WIFI_SSID = "TUAN BIEN";
const char* WIFI_PASS = "76767676";
const char* AP_SSID   = "SENERGY_485";
const char* AP_PASS   = "12345678";

#define RS485_RX_PIN 27
#define RS485_TX_PIN 26
#define RS485_BAUD   9600

HardwareSerial RS485(1);
WebServer server(80);

uint32_t txCount = 0, okCount = 0;
String scanLog = "Chua quet";
int scanIdx = 0;
bool scanning = false;
uint8_t testId = 1;
uint16_t testReg = 0x100A;
uint32_t testBaud = 9600;

uint16_t crc16(const uint8_t* p, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= p[i];
    for (int b = 0; b < 8; b++) crc = (crc & 1) ? ((crc >> 1) ^ 0xA001) : (crc >> 1);
  }
  return crc;
}

String toHex(const uint8_t* p, size_t len) {
  String s = "";
  for (size_t i = 0; i < len; i++) {
    char b[4]; snprintf(b, sizeof(b), "%02X ", p[i]); s += b;
  }
  return s;
}

bool readRegs(uint8_t id, uint8_t fc, uint16_t reg, uint16_t cnt, uint16_t* out, String& diag) {
  while (RS485.available()) RS485.read();
  txCount++;

  uint8_t req[8] = {id, fc, (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF),
                    (uint8_t)(cnt >> 8), (uint8_t)(cnt & 0xFF), 0, 0};
  uint16_t c = crc16(req, 6);
  req[6] = c & 0xFF; req[7] = c >> 8;

  RS485.write(req, 8);
  RS485.flush();
  delay(25);

  uint8_t resp[128]; size_t idx = 0;
  unsigned long t0 = millis();
  while (idx < sizeof(resp) && (millis() - t0) < 500) {
    while (RS485.available() && idx < sizeof(resp)) {
      resp[idx++] = RS485.read();
      t0 = millis();
    }
    yield();
  }
  if (idx == 0) { diag = "TX: " + toHex(req, 8) + " | RX: 0B"; return false; }
  diag = "RX(" + String(idx) + "B): " + toHex(resp, idx);

  size_t need = 5 + cnt * 2;
  if (idx < need) return false;
  uint16_t rc = (resp[idx - 1] << 8) | resp[idx - 2];
  if (crc16(resp, need - 2) != rc) { diag += " | CRC SAI"; return false; }
  for (uint16_t i = 0; i < cnt; i++) out[i] = (resp[3 + i * 2] << 8) | resp[4 + i * 2];
  okCount++;
  return true;
}

void handleRoot() {
  String h = "<!doctype html><html><head><meta charset='utf-8'>";
  h += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  h += "<title>Doc RS485 Senergy 4K</title><style>";
  h += "body{font-family:sans-serif;background:#0b1220;color:#e2e8f0;padding:12px}";
  h += ".box{background:#111c33;border:1px solid #263c66;border-radius:10px;padding:12px;margin-bottom:10px}";
  h += "input,select{width:100px;padding:6px;background:#0b1220;color:#fff;border:1px solid #3b4d70;border-radius:6px}";
  h += "button{padding:10px;background:#0284c7;color:#fff;border:0;border-radius:8px;font-weight:700;width:100%;margin-top:8px}";
  h += "pre{background:#070c17;padding:8px;border-radius:6px;font-size:12px;white-space:pre-wrap;word-break:break-all}";
  h += "</style></head><body>";
  h += "<h3>Doc RS485 Senergy 4K (GPIO26/27)</h3>";
  h += "<div class='box'>Gui: " + String(txCount) + " | OK: " + String(okCount) + "<br>";
  h += "Baud: <select id='b'>";
  uint32_t bauds[] = {9600, 19200, 38400, 115200};
  for (uint32_t b : bauds) h += "<option value='" + String(b) + "'" + (b == testBaud ? " selected" : "") + ">" + String(b) + "</option>";
  h += "</select> ID: <input id='id' type='number' value='" + String(testId) + "' style='width:60px'>";
  h += " Reg: <input id='reg' type='text' value='0x" + String(testReg, HEX) + "' style='width:80px'>";
  h += "<button onclick='readOnce()'>Doc thu 1 thanh ghi</button>";
  h += "<button onclick='scanAll()'>Quet tu 0x0000 den 0x0400</button>";
  h += "</div><div class='box'><b>Ket qua:</b><pre id='log'>" + scanLog + "</pre></div>";
  h += "<script>";
  h += "async function readOnce(){";
  h += "let b=document.getElementById('b').value,id=document.getElementById('id').value,reg=document.getElementById('reg').value;";
  h += "let r=await fetch('/read?b='+b+'&id='+id+'&reg='+reg);document.getElementById('log').textContent=await r.text();}";
  h += "async function scanAll(){";
  h += "let b=document.getElementById('b').value,id=document.getElementById('id').value;";
  h += "await fetch('/scan?b='+b+'&id='+id);";
  h += "let t=setInterval(async()=>{let r=await fetch('/scanlog');let d=await r.json();";
  h += "document.getElementById('log').textContent=d.log;if(!d.running)clearInterval(t);},1000);}";
  h += "</script></body></html>";
  server.send(200, "text/html; charset=utf-8", h);
}

void handleRead() {
  testBaud = server.arg("b").toInt(); testId = server.arg("id").toInt();
  testReg = strtol(server.arg("reg").c_str(), nullptr, 0);
  RS485.end();
  RS485.begin(testBaud, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);
  delay(50);
  uint16_t v[2] = {0}; String diag;
  bool ok = readRegs(testId, 0x03, testReg, 2, v, diag);
  String res = "Baud=" + String(testBaud) + " ID=" + String(testId) + " Reg=0x" + String(testReg, HEX) + "\n" + diag + "\n";
  if (ok) res += "OK! Gia tri: " + String(v[0]) + ", " + String(v[1]);
  server.send(200, "text/plain; charset=utf-8", res);
}

void handleScanStart() {
  testBaud = server.arg("b").toInt(); testId = server.arg("id").toInt();
  RS485.end(); RS485.begin(testBaud, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN); delay(50);
  scanIdx = 0; scanLog = ""; scanning = true;
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleScanLog() {
  String j = "{\"running\":" + String(scanning ? "true" : "false") + ",\"log\":\"" + scanLog + "\"}";
  server.send(200, "application/json", j);
}

void processScan() {
  if (!scanning) return;
  uint16_t v[2] = {0}; String diag;
  if (readRegs(testId, 0x03, scanIdx, 2, v, diag)) {
    scanLog += "0x" + String(scanIdx, HEX) + ": " + String(v[0]) + ", " + String(v[1]) + "\n";
  }
  scanIdx += 2;
  if (scanIdx >= 0x0400) { scanning = false; scanLog += "QUET XONG."; }
}

void setup() {
  Serial.begin(115200);
  RS485.begin(RS485_BAUD, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  delay(3000);

  server.on("/", handleRoot);
  server.on("/read", HTTP_GET, handleRead);
  server.on("/scan", HTTP_POST, handleScanStart);
  server.on("/scanlog", HTTP_GET, handleScanLog);
  server.begin();
}

void loop() {
  server.handleClient();
  processScan();
  delay(5);
}
