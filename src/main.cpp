// esp-tty — Bridge Serial-to-WiFi
// NodeMCU Amica (ESP8266 + CP2102 onboard)
// Conecta no WiFi salvo, fallback pra hotspot AP

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

// === Versão do firmware ===
#define FW_VERSION "1.0.0"

// === Defaults ===
#define DEFAULT_SSID "s24mario"
#define DEFAULT_WIFI_PASS "marszalek123"
#define DEFAULT_AP_NAME "ESP-TTY"
#define DEFAULT_AP_PASS "esp-tty-admin"
#define DEFAULT_BAUD 115200
#define DEFAULT_TCP_PORT 23
#define WIFI_CONNECT_TIMEOUT 15000  // 15s

// === Config ===
struct Config {
  String ssid;
  String wifiPass;
  String apName;
  String apPass;
  unsigned long baud;
  uint16_t tcpPort;
};

Config config;
ESP8266WebServer webServer(80);
WiFiServer* tcpServer = nullptr;
WiFiClient tcpClient;
bool apMode = false;

// === Página web embarcada ===
const char PAGE_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP-TTY Config</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:system-ui,sans-serif;background:#1a1a2e;color:#e0e0e0;padding:20px;max-width:480px;margin:0 auto}
h1{color:#0ff;margin-bottom:8px;font-size:1.4em}
.ver{color:#666;font-size:0.85em;margin-bottom:20px}
.mode{display:inline-block;padding:2px 8px;border-radius:4px;font-size:0.8em;margin-left:8px}
.mode-ap{background:#ff6b35;color:#fff}
.mode-sta{background:#00c853;color:#fff}
fieldset{border:1px solid #333;border-radius:8px;padding:16px;margin-bottom:16px}
legend{color:#0ff;font-weight:bold;padding:0 8px}
label{display:block;margin:8px 0 4px;font-size:0.9em;color:#aaa}
input,select{width:100%;padding:8px;border:1px solid #333;border-radius:4px;background:#16213e;color:#e0e0e0;font-size:1em}
input:focus,select:focus{outline:none;border-color:#0ff}
button{width:100%;padding:12px;border:none;border-radius:6px;font-size:1em;cursor:pointer;margin-top:8px;font-weight:bold}
.btn-save{background:#0ff;color:#1a1a2e}
.btn-save:hover{background:#00d4d4}
.btn-ota{background:#333;color:#e0e0e0}
.btn-ota:hover{background:#444}
.progress{display:none;width:100%;height:24px;background:#16213e;border-radius:4px;overflow:hidden;margin-top:8px}
.progress-bar{height:100%;background:#0ff;width:0%;transition:width 0.3s;text-align:center;line-height:24px;color:#1a1a2e;font-size:0.85em;font-weight:bold}
.status{text-align:center;padding:8px;margin-top:8px;border-radius:4px;display:none}
.info{color:#888;font-size:0.8em;margin-top:12px;text-align:center}
</style>
</head>
<body>
<h1>ESP-TTY<span id="modeTag" class="mode"></span></h1>
<p class="ver">Firmware v%FW_VERSION% | IP: %IP%</p>

<form id="configForm">
<fieldset>
<legend>WiFi</legend>
<label>SSID</label>
<input name="ssid" id="ssid" value="%SSID%" required>
<label>Senha WiFi</label>
<input name="wifiPass" id="wifiPass" type="password" value="%WIFI_PASS%">
<label>Nome do Hotspot (AP)</label>
<input name="apName" id="apName" value="%AP_NAME%" required>
<label>Senha do Hotspot</label>
<input name="apPass" id="apPass" type="password" value="%AP_PASS%" minlength="8" required>
</fieldset>

<fieldset>
<legend>Serial</legend>
<label>Baud Rate</label>
<select name="baud" id="baud">
<option value="9600">9600</option>
<option value="19200">19200</option>
<option value="38400">38400</option>
<option value="57600">57600</option>
<option value="115200">115200</option>
</select>
<label>Porta TCP</label>
<input name="tcpPort" id="tcpPort" type="number" value="%TCP_PORT%" min="1" max="65535" required>
</fieldset>

<button type="submit" class="btn-save">Salvar e Reiniciar</button>
</form>

<fieldset style="margin-top:16px">
<legend>Firmware Update</legend>
<form id="otaForm" enctype="multipart/form-data">
<input type="file" name="firmware" id="firmware" accept=".bin">
<button type="submit" class="btn-ota">Upload Firmware</button>
<div class="progress" id="progress"><div class="progress-bar" id="progressBar">0%</div></div>
<div class="status" id="otaStatus"></div>
</form>
</fieldset>

<p class="info">Conecte via: nc %IP% %TCP_PORT%</p>

<script>
document.getElementById('baud').value='%BAUD%';
document.getElementById('modeTag').className='mode mode-%MODE%';
document.getElementById('modeTag').textContent='%MODE_LABEL%';

document.getElementById('configForm').addEventListener('submit',function(e){
  e.preventDefault();
  var f=new FormData(this);
  var obj={};
  f.forEach(function(v,k){obj[k]=v});
  fetch('/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(obj)})
  .then(function(r){return r.text()})
  .then(function(){alert('Salvo! Reiniciando...')})
  .catch(function(){alert('Erro ao salvar')});
});

document.getElementById('otaForm').addEventListener('submit',function(e){
  e.preventDefault();
  var file=document.getElementById('firmware').files[0];
  if(!file)return;
  var xhr=new XMLHttpRequest();
  var prog=document.getElementById('progress');
  var bar=document.getElementById('progressBar');
  var st=document.getElementById('otaStatus');
  prog.style.display='block';
  st.style.display='none';
  xhr.open('POST','/update',true);
  xhr.upload.addEventListener('progress',function(ev){
    if(ev.lengthComputable){var p=Math.round(ev.loaded/ev.total*100);bar.style.width=p+'%';bar.textContent=p+'%'}
  });
  xhr.onload=function(){
    st.style.display='block';
    if(xhr.status===200){st.style.background='#00c853';st.style.color='#fff';st.textContent='OK! Reiniciando...'}
    else{st.style.background='#f44';st.style.color='#fff';st.textContent='Erro: '+xhr.responseText}
  };
  xhr.onerror=function(){st.style.display='block';st.style.background='#f44';st.style.color='#fff';st.textContent='Erro de conexão'};
  var fd=new FormData();
  fd.append('firmware',file);
  xhr.send(fd);
});
</script>
</body>
</html>
)rawliteral";

// === Funções de config ===

void loadConfig() {
  config.ssid = DEFAULT_SSID;
  config.wifiPass = DEFAULT_WIFI_PASS;
  config.apName = DEFAULT_AP_NAME;
  config.apPass = DEFAULT_AP_PASS;
  config.baud = DEFAULT_BAUD;
  config.tcpPort = DEFAULT_TCP_PORT;

  if (!LittleFS.exists("/config.json")) return;

  File f = LittleFS.open("/config.json", "r");
  if (!f) return;

  JsonDocument doc;
  if (deserializeJson(doc, f) == DeserializationError::Ok) {
    config.ssid = doc["ssid"] | DEFAULT_SSID;
    config.wifiPass = doc["wifiPass"] | DEFAULT_WIFI_PASS;
    config.apName = doc["apName"] | DEFAULT_AP_NAME;
    config.apPass = doc["apPass"] | DEFAULT_AP_PASS;
    config.baud = doc["baud"] | (long)DEFAULT_BAUD;
    config.tcpPort = doc["tcpPort"] | DEFAULT_TCP_PORT;
  }
  f.close();
}

void saveConfig() {
  JsonDocument doc;
  doc["ssid"] = config.ssid;
  doc["wifiPass"] = config.wifiPass;
  doc["apName"] = config.apName;
  doc["apPass"] = config.apPass;
  doc["baud"] = config.baud;
  doc["tcpPort"] = config.tcpPort;

  File f = LittleFS.open("/config.json", "w");
  if (f) {
    serializeJson(doc, f);
    f.close();
  }
}

// === WiFi ===

bool connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(config.ssid.c_str(), config.wifiPass.c_str());

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT) {
    delay(250);
  }
  return WiFi.status() == WL_CONNECTED;
}

void startAP() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(config.apName.c_str(), config.apPass.c_str());
  apMode = true;
}

// === Web Server ===

String processTemplate(const String& tpl) {
  String out = tpl;
  out.replace("%FW_VERSION%", FW_VERSION);
  out.replace("%IP%", apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString());
  out.replace("%SSID%", config.ssid);
  out.replace("%WIFI_PASS%", config.wifiPass);
  out.replace("%AP_NAME%", config.apName);
  out.replace("%AP_PASS%", config.apPass);
  out.replace("%BAUD%", String(config.baud));
  out.replace("%TCP_PORT%", String(config.tcpPort));
  out.replace("%MODE%", apMode ? "ap" : "sta");
  out.replace("%MODE_LABEL%", apMode ? "AP" : "STA");
  return out;
}

void handleRoot() {
  String page = FPSTR(PAGE_HTML);
  page = processTemplate(page);
  webServer.send(200, "text/html", page);
}

void handleConfigPost() {
  JsonDocument doc;
  if (deserializeJson(doc, webServer.arg("plain")) != DeserializationError::Ok) {
    webServer.send(400, "text/plain", "JSON inválido");
    return;
  }

  config.ssid = doc["ssid"] | config.ssid;
  config.wifiPass = doc["wifiPass"] | config.wifiPass;
  config.apName = doc["apName"] | config.apName;
  config.apPass = doc["apPass"] | config.apPass;
  config.baud = doc["baud"] | (long)config.baud;
  config.tcpPort = doc["tcpPort"] | (int)config.tcpPort;

  saveConfig();
  webServer.send(200, "text/plain", "OK");
  delay(500);
  ESP.restart();
}

// === OTA via Web ===

void handleUpdateUpload() {
  HTTPUpload& upload = webServer.upload();

  if (upload.status == UPLOAD_FILE_START) {
    uint32_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    Update.begin(maxSketchSpace);
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    Update.write(upload.buf, upload.currentSize);
  } else if (upload.status == UPLOAD_FILE_END) {
    if (Update.end(true)) {
      webServer.send(200, "text/plain", "OK");
      delay(500);
      ESP.restart();
    } else {
      webServer.send(500, "text/plain", "Erro no update");
    }
  }
}

void handleUpdateResponse() {
  // Resposta já enviada no handleUpdateUpload
}

void setupWebServer() {
  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/config", HTTP_POST, handleConfigPost);
  webServer.on("/update", HTTP_POST, handleUpdateResponse, handleUpdateUpload);
  webServer.begin();
}

// === Setup & Loop ===

void setup() {
  LittleFS.begin();
  loadConfig();
  Serial.begin(config.baud);

  if (connectWiFi()) {
    apMode = false;
  } else {
    startAP();
  }

  setupWebServer();

  // Só inicia o bridge TCP em modo station
  if (!apMode) {
    tcpServer = new WiFiServer(config.tcpPort);
    tcpServer->begin();
    tcpServer->setNoDelay(true);
  }
}

void loop() {
  webServer.handleClient();

  // Bridge TCP <-> Serial (só em modo station)
  if (!apMode && tcpServer) {
    // Aceitar novo cliente (substitui o anterior)
    if (tcpServer->hasClient()) {
      if (tcpClient && tcpClient.connected()) {
        tcpClient.stop();
      }
      tcpClient = tcpServer->accept();
      tcpClient.setNoDelay(true);
    }

    if (tcpClient && tcpClient.connected()) {
      // WiFi -> Serial
      while (tcpClient.available()) {
        Serial.write(tcpClient.read());
      }
      // Serial -> WiFi
      while (Serial.available()) {
        tcpClient.write(Serial.read());
      }
    }
  }
}
