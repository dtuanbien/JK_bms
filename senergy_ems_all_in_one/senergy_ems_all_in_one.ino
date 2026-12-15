// ============================================================
// SENERGY 4K GREEN + JK BMS B1A8S10P 8S 280Ah
// ALL-IN-ONE GỘP HTML 3D VÀO TRONG CODE
// ============================================================

#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <HardwareSerial.h>
#include "driver/twai.h"
#include <ArduinoJson.h>

const char* WIFI_SSID = "TUAN BIEN";
const char* WIFI_PASS = "76767676";
const char* AP_SSID = "SENERGY_EMS";
const char* AP_PASS = "12345678";

#define JK_RX_PIN     16
#define JK_TX_PIN     17
#define CAN_TX_PIN    4
#define CAN_RX_PIN    5
#define RS485_RX_PIN  25
#define RS485_TX_PIN  26

WebServer server(80);
HardwareSerial JkSerial(2);
HardwareSerial Rs485Serial(1);

float batV = 0, batI = 0, temp = 0;
uint8_t soc = 0;
float maxChgV = 27.6, minDisV = 24.0;
float maxChgI = 100.0, maxDisI = 100.0;
float pvPower = 0, loadPower = 0, gridPower = 0, invBatV = 0;
float schedPower = 165; int schedStart = 22, schedEnd = 6; bool schedEnable = true;

uint16_t REG_PV = 0x0000, REG_LOAD = 0x0000, REG_GRID = 0x0000, REG_BATV = 0x0000;
bool isScanning = false; int scanAddr = 0; String scanLog = "", scanResult = "";

// ---------- HTML 3D NHÚNG TRỰC TIẾP ----------
const char MAIN_page[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Senergy EMS 3D</title>
<script src="https://cdnjs.cloudflare.com/ajax/libs/three.js/r128/three.min.js"></script>
<style>
*{box-sizing:border-box;margin:0;padding:0;font-family:Segoe UI,sans-serif}
body{background:#070a10;color:#fff;display:flex;justify-content:center;min-height:100vh}
.app{width:100%;max-width:440px;background:#0b0f18;padding:14px;display:flex;flex-direction:column;gap:12px}
.header h1{font-size:20px}
.header p{font-size:12px;color:#8b95a5;margin-top:4px}
.badge{background:#1d2b4f;color:#5b9bff;font-size:11px;padding:2px 8px;border-radius:10px;margin-left:6px}
.trial{background:rgba(46,213,115,.12);border:1px solid rgba(46,213,115,.25);padding:10px 14px;border-radius:12px;font-size:13px}
.card{background:radial-gradient(circle at 50% 35%,#172238,#0a0e17 85%);border-radius:24px;padding:16px 12px;border:1px solid #1b2438;position:relative}
.card-title h2{font-size:20px}
.card-title span{color:#2ed573;font-size:13px;font-weight:600}
.scene{position:relative;height:330px;width:100%;margin-top:6px}
canvas{width:100%;height:100%;display:block}
.lbl{position:absolute;text-align:center;font-weight:700;pointer-events:none;text-shadow:0 2px 12px #000}
.lbl .v{font-size:19px;display:block}
.lbl .n{font-size:10px;letter-spacing:.8px}
.lbl-solar{top:6px;left:50%;transform:translateX(-50%);color:#ffa502}
.lbl-grid{top:48px;left:8px;color:#5b9bff}
.lbl-load{top:58px;right:8px;color:#ff6348}
.lbl-bat{bottom:2px;left:50%;transform:translateX(-50%);color:#2ed573}
.lbl-bat .v{font-size:24px;color:#fff}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-top:8px}
.box{background:#111726;border-radius:18px;padding:12px;border:1px solid #1c263a}
.box .t{font-size:12px;color:#8b95a5}
.box .val{font-size:22px;font-weight:700;margin:6px 0}
.bar{display:flex;gap:3px;margin:8px 0}
.seg{flex:1;height:9px;border-radius:3px;background:#202a3f}
.seg.on{background:#2ed573}
.sub{font-size:12px;font-weight:600;color:#dbe4f0}
button{background:#2ed573;color:#04140a;border:0;padding:10px;border-radius:10px;font-weight:700;width:100%;margin-top:6px}
input{width:100%;padding:8px;border-radius:8px;border:1px solid #2a3650;background:#0b101a;color:#fff;margin:4px 0}
pre{background:#0b101a;padding:8px;border-radius:8px;font-size:11px;max-height:150px;overflow:auto;white-space:pre-wrap}
details{margin-top:4px;background:#111726;border-radius:14px;padding:10px;border:1px solid #1c263a}
summary{cursor:pointer;font-weight:700;font-size:14px}
</style>
</head>
<body>
<div class="app">
  <div class="header">
    <h1>Senergy SE 4K Green</h1>
    <p>4kW · 1 pha · 1 MPPT · pin 24V <span class="badge">Hòa lưới</span></p>
  </div>
  <div class="trial">🎁 Đang dùng thử — còn 4 ngày</div>
  <div class="card">
    <div class="card-title"><h2>Tuấn Biên</h2><span id="status">Pin đang xả</span></div>
    <div class="scene">
      <div class="lbl lbl-solar"><span class="v" id="pvVal">0 W</span><span class="n">MẶT TRỜI</span></div>
      <div class="lbl lbl-grid"><span class="v" id="gridVal">0 W</span><span class="n">LƯỚI</span></div>
      <div class="lbl lbl-load"><span class="v" id="loadVal">163 W</span><span class="n">TẢI</span></div>
      <div class="lbl lbl-bat"><span class="v" id="socVal">69%</span><span class="n" id="batSub">PIN · XẢ 165 W</span></div>
      <canvas id="c3d"></canvas>
    </div>
    <div class="grid2">
      <div class="box"><div class="t">🟡 Mặt trời hôm nay</div><div class="val">5.4 kWh</div>
        <svg viewBox="0 0 100 28" style="width:100%;height:28px"><polyline fill="none" stroke="#ffa502" stroke-width="2" points="0,26 28,26 45,8 55,20 65,6 78,26 100,26"/></svg>
      </div>
      <div class="box"><div class="t">🟢 Pin</div><div class="val" id="socBox">69 %</div><div class="bar" id="bar"></div><div class="sub" id="batDetail">26.5 V · 6.6 A xả</div></div>
    </div>
  </div>
  <details open><summary>⚙️ Lịch xả theo công suất</summary>
    <input type="number" id="schedP" value="165"><input type="number" id="schedStart" value="22"><input type="number" id="schedEnd" value="6">
    <button onclick="saveSched()">Lưu lịch xả</button>
  </details>
  <details><summary>🔍 Quét thanh ghi RS485</summary>
    <button onclick="startScan()">Bắt đầu quét</button><pre id="scanLog">Chưa quét...</pre>
  </details>
  <details><summary>📦 Cập nhật OTA</summary>
    <form method="POST" action="/update" enctype="multipart/form-data"><input type="file" name="update" accept=".bin"><button type="submit">Nạp Firmware</button></form>
  </details>
</div>
<script>
const canvas=document.getElementById('c3d'),wrap=canvas.parentElement;
const scene=new THREE.Scene(),cam=new THREE.PerspectiveCamera(35,wrap.clientWidth/wrap.clientHeight,.1,1000);
cam.position.set(7.2,5.8,7.8);cam.lookAt(0,.6,0);
const ren=new THREE.WebGLRenderer({canvas,alpha:true,antialias:true});
ren.setSize(wrap.clientWidth,wrap.clientHeight);ren.setPixelRatio(Math.min(devicePixelRatio,2));
scene.add(new THREE.AmbientLight(0xffffff,.55));
const d=new THREE.DirectionalLight(0xaaccff,.9);d.position.set(6,12,8);scene.add(d);
const plat=new THREE.Mesh(new THREE.BoxGeometry(5.6,.22,5.6),new THREE.MeshPhongMaterial({color:0x10192b,emissive:0x060c18}));
plat.position.y=-.11;scene.add(plat);
scene.add(new THREE.LineSegments(new THREE.EdgesGeometry(plat.geometry),new THREE.LineBasicMaterial({color:0x1e6bff})));
const gh=new THREE.GridHelper(5.6,10,0x18488a,0x0f2547);gh.position.y=.01;scene.add(gh);
// Nhà
const house=new THREE.Group();
const body=new THREE.Mesh(new THREE.BoxGeometry(2.3,1.85,2.3),new THREE.MeshPhongMaterial({color:0x1b253a}));
body.position.y=.925;house.add(body);
const roof=new THREE.Mesh(new THREE.BoxGeometry(2.5,.14,2.5),new THREE.MeshPhongMaterial({color:0x24324d}));
roof.position.y=1.92;roof.rotation.z=.24;house.add(roof);
const sol=new THREE.Mesh(new THREE.BoxGeometry(1.85,.06,1.7),new THREE.MeshPhongMaterial({color:0x154c79,emissive:0x081f33}));
sol.position.y=2.04;sol.rotation.z=.24;house.add(sol);
const winMat=new THREE.MeshBasicMaterial({color:0xffaa22});
const w1=new THREE.Mesh(new THREE.PlaneGeometry(.55,.55),winMat);w1.position.set(-1.16,1,.25);w1.rotation.y=-Math.PI/2;house.add(w1);
const w2=new THREE.Mesh(new THREE.PlaneGeometry(.55,.55),winMat);w2.position.set(.25,1,1.16);house.add(w2);
scene.add(house);
// Cột điện
const pole=new THREE.Group(),pm=new THREE.MeshPhongMaterial({color:0x6b7a99});
const pBody=new THREE.Mesh(new THREE.CylinderGeometry(.06,.08,2.8,8),pm);pBody.position.y=1.4;pole.add(pBody);
const cb=new THREE.Mesh(new THREE.BoxGeometry(.85,.07,.07),pm);cb.position.y=2.45;pole.add(cb);
const orb=new THREE.Mesh(new THREE.SphereGeometry(.12,12,12),new THREE.MeshBasicMaterial({color:0x00aaff}));orb.position.y=2.15;pole.add(orb);
pole.position.set(-2.2,0,-1.2);scene.add(pole);
// Tủ Inverter + Pin
const inv=new THREE.Mesh(new THREE.BoxGeometry(.8,1.1,.65),new THREE.MeshPhongMaterial({color:0x2b3854}));inv.position.set(1.35,.55,1.1);scene.add(inv);
const scr=new THREE.Mesh(new THREE.BoxGeometry(.45,.28,.04),new THREE.MeshBasicMaterial({color:0x2ed573}));scr.position.set(1.35,.75,1.44);scene.add(scr);
const batB=new THREE.Mesh(new THREE.BoxGeometry(.95,1.35,.85),new THREE.MeshPhongMaterial({color:0x1e2a42}));batB.position.set(1.6,.675,.1);scene.add(batB);
// Đường ống phát sáng
function tube(pts,col){const c=new THREE.CatmullRomCurve3(pts);scene.add(new THREE.Mesh(new THREE.TubeGeometry(c,32,.035,8,false),new THREE.MeshBasicMaterial({color:col})));return c;}
const batC=tube([new THREE.Vector3(1.35,.15,1.1),new THREE.Vector3(.8,.08,1.3),new THREE.Vector3(.1,.15,1.15),new THREE.Vector3(.25,.6,1.16)],0x2ed573);
const gridC=tube([new THREE.Vector3(-2.2,2.15,-1.2),new THREE.Vector3(-1.5,1.6,-.5),new THREE.Vector3(-1.16,1,.25)],0x3b82f6);
const parts=[],pGeo=new THREE.SphereGeometry(.07,8,8);
function addP(c,n){for(let i=0;i<n;i++){const p=new THREE.Mesh(pGeo,new THREE.MeshBasicMaterial({color:0xaaffcc}));p.userData={c,t:i/n};scene.add(p);parts.push(p);}}
addP(batC,5);addP(gridC,3);
function anim(){requestAnimationFrame(anim);parts.forEach(p=>{p.userData.t=(p.userData.t+.008)%1;p.position.copy(p.userData.c.getPointAt(p.userData.t));});ren.render(scene,cam);}
anim();
window.addEventListener('resize',()=>{ren.setSize(wrap.clientWidth,wrap.clientHeight);cam.aspect=wrap.clientWidth/wrap.clientHeight;cam.updateProjectionMatrix();});
function updateUI(d){
  pvVal.textContent=Math.round(d.pv)+' W';gridVal.textContent=Math.round(d.grid)+' W';
  loadVal.textContent=Math.round(d.load)+' W';socVal.textContent=d.soc+'%';
  socBox.innerHTML=d.soc+' <span class="unit">%</span>';
  batSub.textContent='PIN · XẢ '+Math.abs(Math.round(d.v*d.i))+' W';
  batDetail.textContent=d.v.toFixed(1)+' V · '+Math.abs(d.i).toFixed(1)+' A xả';
  status.textContent=d.i<-0.5?'Pin đang xả':(d.i>0.5?'Pin đang sạc':'Pin nghỉ');
  bar.innerHTML='';for(let i=0;i<10;i++){const s=document.createElement('div');s.className='seg'+(i<Math.round(d.soc/10)?' on':'');bar.appendChild(s);}
}
async function poll(){try{const r=await fetch('/api/state');updateUI(await r.json());}catch(e){}}
setInterval(poll,2000);poll();
async function saveSched(){await fetch(`/api/schedule?power=${schedP.value}&start=${schedStart.value}&end=${schedEnd.value}&en=1`,{method:'POST'});alert('Đã lưu');}
async function startScan(){await fetch('/api/scan/start',{method:'POST'});scanLog.textContent='Đang quét...';const t=setInterval(async()=>{const r=await fetch('/api/scan/status');const d=await r.json();scanLog.textContent=d.log+'\n'+d.result;if(!d.scanning)clearInterval(t);},1000);}
</script>
</body>
</html>
)rawliteral";

// ---------- CÁC HÀM MODBUS/JK/CAN ----------
uint16_t modbusCRC16(uint8_t* buf, int len) {
    uint16_t crc = 0xFFFF;
    for (int pos = 0; pos < len; pos++) {
        crc ^= (uint16_t)buf[pos];
        for (int i = 0; i < 8; i++) {
            if (crc & 0x0001) { crc >>= 1; crc ^= 0xA001; }
            else crc >>= 1;
        }
    }
    return crc;
}
bool readHoldingRegs(uint8_t slave, uint16_t addr, uint16_t count, uint16_t* out) {
    while (Rs485Serial.available()) Rs485Serial.read();
    uint8_t req[8] = {slave, 0x03, (uint8_t)(addr>>8), (uint8_t)(addr&0xFF), (uint8_t)(count>>8), (uint8_t)(count&0xFF)};
    uint16_t crc = modbusCRC16(req, 6); req[6] = crc & 0xFF; req[7] = crc >> 8;
    Rs485Serial.write(req, 8); Rs485Serial.flush();
    unsigned long t0 = millis(); uint8_t resp[64]; int idx = 0; int need = 5 + count * 2;
    while (millis() - t0 < 400) {
        if (Rs485Serial.available()) { resp[idx++] = Rs485Serial.read(); if (idx >= need) break; }
    }
    if (idx < need) return false;
    uint16_t rcrc = modbusCRC16(resp, idx - 2);
    if ((resp[idx - 2] | (resp[idx - 1] << 8)) != rcrc) return false;
    for (int i = 0; i < count; i++) out[i] = (resp[3 + i * 2] << 8) | resp[4 + i * 2];
    return true;
}
uint8_t jkBuf[320]; int jkIdx = 0;
void requestJK() {
    uint8_t cmd[20] = {0xAA,0x55,0x90,0xEB,0x97,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
    uint8_t sum = 0; for (int i = 0; i < 19; i++) sum += cmd[i]; cmd[19] = sum;
    JkSerial.write(cmd, 20);
}
void parseJK() {
    while (JkSerial.available()) {
        uint8_t b = JkSerial.read();
        if (jkIdx == 0 && b != 0x55) continue;
        jkBuf[jkIdx++] = b;
        if (jkIdx >= 300) {
            if (jkBuf[0]==0x55 && jkBuf[1]==0xAA && jkBuf[2]==0xEB && jkBuf[3]==0x90) {
                int32_t vraw = ((uint32_t)jkBuf[118] | ((uint32_t)jkBuf[119]<<8) | ((uint32_t)jkBuf[120]<<16) | ((uint32_t)jkBuf[121]<<24));
                batV = vraw * 0.001f;
                int32_t iraw = ((uint32_t)jkBuf[126] | ((uint32_t)jkBuf[127]<<8) | ((uint32_t)jkBuf[128]<<16) | ((uint32_t)jkBuf[129]<<24));
                batI = (float)iraw * 0.001f;
                soc = jkBuf[141];
                temp = ((jkBuf[144] | (jkBuf[145]<<8)) * 0.1f) - 273.15f;
            }
            jkIdx = 0;
        }
    }
}
void sendCan(uint32_t id, uint8_t* d) {
    twai_message_t m; m.identifier = id; m.extd = 0; m.data_length_code = 8; memcpy(m.data, d, 8);
    twai_transmit(&m, pdMS_TO_TICKS(50));
}
void sendPylonCAN() {
    uint8_t d[8];
    uint16_t cV = maxChgV*10, cI = maxChgI*10, dV = minDisV*10, dI = maxDisI*10;
    d[0]=cV&0xFF;d[1]=cV>>8;d[2]=cI&0xFF;d[3]=cI>>8;d[4]=dV&0xFF;d[5]=dV>>8;d[6]=dI&0xFF;d[7]=dI>>8;
    sendCan(0x351,d);
    d[0]=soc;d[1]=100;memset(d+2,0,6); sendCan(0x355,d);
    int16_t v100=(int16_t)(batV*100), i10=(int16_t)(batI*10), t10=(int16_t)(temp*10);
    d[0]=v100&0xFF;d[1]=v100>>8;d[2]=i10&0xFF;d[3]=i10>>8;d[4]=t10&0xFF;d[5]=t10>>8;d[6]=0;d[7]=0;
    sendCan(0x356,d); memset(d,0,8); sendCan(0x359,d);
}
void readSenergy() {
    uint16_t r[4];
    if (readHoldingRegs(1, REG_PV, 2, r)) pvPower = (float)(r[0] + r[1]*65536) * 0.1f;
    if (readHoldingRegs(1, REG_LOAD, 1, r)) loadPower = (float)r[0] * 0.1f;
    if (readHoldingRegs(1, REG_GRID, 1, r)) gridPower = (float)r[0] * 0.1f;
    if (readHoldingRegs(1, REG_BATV, 1, r)) invBatV = (float)r[0] * 0.1f;
}

// ---------- WEB HANDLERS ----------
void handleRoot() { server.send_P(200, "text/html", MAIN_page); }
void handleState() {
    StaticJsonDocument<512> doc;
    doc["soc"]=soc; doc["v"]=batV; doc["i"]=batI; doc["t"]=temp;
    doc["pv"]=pvPower; doc["load"]=loadPower; doc["grid"]=gridPower;
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
}
void handleSchedule() {
    if(server.hasArg("power")) schedPower = server.arg("power").toFloat();
    if(server.hasArg("start")) schedStart = server.arg("start").toInt();
    if(server.hasArg("end")) schedEnd = server.arg("end").toInt();
    if(server.hasArg("en")) schedEnable = server.arg("en")=="1";
    if(schedEnable) maxDisI = schedPower / (batV>10?batV:26.5f);
    server.send(200, "application/json", "{\"ok\":true}");
}
void handleOTAResult() {
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", Update.hasError() ? "OTA FAIL" : "OTA OK");
    delay(800); ESP.restart();
}
void handleOTAUpload() {
    HTTPUpload& u = server.upload();
    if (u.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
    else if (u.status == UPLOAD_FILE_WRITE) Update.write(u.buf, u.currentSize);
    else if (u.status == UPLOAD_FILE_END) Update.end(true);
}
void handleScanStart() { isScanning=true; scanAddr=0; scanLog=""; scanResult=""; server.send(200,"application/json","{\"ok\":true}"); }
void handleScanStatus() {
    StaticJsonDocument<2048> doc;
    doc["scanning"]=isScanning; doc["addr"]=scanAddr; doc["log"]=scanLog; doc["result"]=scanResult;
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
}
void processScanStep() {
    if (!isScanning) return;
    uint16_t r[4];
    if (readHoldingRegs(1, scanAddr, 4, r)) {
        String line = "0x" + String(scanAddr, HEX) + ": ";
        for(int i=0;i<4;i++) line += String(r[i]) + " ";
        scanLog += line + "\n";
        if(scanLog.length()>1500) scanLog = scanLog.substring(500);
    }
    scanAddr += 4;
    if (scanAddr >= 0x0200) { isScanning=false; scanResult="Quét xong 0x0000-0x0200."; }
}

void setup() {
    Serial.begin(115200);
    JkSerial.begin(115200, SERIAL_8N1, JK_RX_PIN, JK_TX_PIN);
    Rs485Serial.begin(9600, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)CAN_TX_PIN, (gpio_num_t)CAN_RX_PIN, TWAI_MODE_NORMAL);
    twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    twai_driver_install(&g, &t, &f); twai_start();

    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    unsigned long w0 = millis();
    while (WiFi.status()!=WL_CONNECTED && millis()-w0 < 10000) delay(300);
    WiFi.softAP(AP_SSID, AP_PASS);

    server.on("/", handleRoot);
    server.on("/api/state", HTTP_GET, handleState);
    server.on("/api/schedule", HTTP_POST, handleSchedule);
    server.on("/api/scan/start", HTTP_POST, handleScanStart);
    server.on("/api/scan/status", HTTP_GET, handleScanStatus);
    server.on("/update", HTTP_POST, handleOTAResult, handleOTAUpload);
    server.begin();
}

void loop() {
    server.handleClient();
    static unsigned long lastJK=0, lastCAN=0, lastRS=0;
    if(millis()-lastJK>300){ requestJK(); lastJK=millis(); }
    parseJK();
    if(millis()-lastCAN>1000){ sendPylonCAN(); lastCAN=millis(); }
    if(millis()-lastRS>1000 && !isScanning){ readSenergy(); lastRS=millis(); }
    processScanStep();
}
