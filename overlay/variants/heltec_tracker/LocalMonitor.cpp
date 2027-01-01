#ifdef MESHTALK_LOCAL_MONITOR
#include "LocalMonitor.h"
#include "target.h"
#include <WiFi.h>
#include <Preferences.h>
#include <ESPAsyncWebServer.h>
#include <mqtt_client.h>
#include <ArduinoJson.h>
#include <atomic>

static Preferences prefs;
static AsyncWebServer server(80);
static esp_mqtt_client_handle_t mqtt = nullptr;
static std::atomic<bool> connected{false}, announce{false};
static std::atomic<int> wifiReason{0};
static std::atomic<bool> wifiAssociated{false};
static String ssid, wifiPassword, broker, mqttUser, mqttPassword;
static uint16_t brokerPort = 1883;
static String deviceId, stateTopic, availabilityTopic;
static SemaphoreHandle_t snapshotLock;
static String snapshot = "{}";
static bool enabled = false;
static uint32_t lastSample = 0, lastPublish = 0;
#ifdef MESHTALK_TRACK_GATEWAY
static uint8_t trackKey[PUB_KEY_SIZE];
static bool trackConfigured = false;
static String trackKeyHex, trackIngestTopic, trackAckTopic;
static SemaphoreHandle_t trackAckLock;
static char acknowledgedToken[33] = {};

const uint8_t* localTrackKey() { return trackConfigured ? trackKey : nullptr; }

bool localTrackSubmit(const char* token, const track::Record* records, uint8_t count) {
  if (!trackConfigured || !connected || !mqtt || !trackAckLock) return false;
  xSemaphoreTake(trackAckLock, portMAX_DELAY);
  bool stored = strcmp(acknowledgedToken, token) == 0;
  xSemaphoreGive(trackAckLock);
  if (stored) return true;
  JsonDocument doc;
  doc["batch"] = token;
  doc["sender"] = trackKeyHex;
  JsonArray points = doc["records"].to<JsonArray>();
  for (uint8_t i = 0; i < count; ++i) {
    const auto& record = records[i];
    JsonObject point = points.add<JsonObject>();
    char id[17]; mesh::Utils::toHex(id, record.id, sizeof(record.id));
    point["id"] = id;
    point["timestamp"] = record.timestamp;
    point["kind"] = record.kind == track::Sos ? "sos" : "position";
    point["latitude_e6"] = record.latitude;
    point["longitude_e6"] = record.longitude;
    point["has_fix"] = bool(record.flags & track::HasFix);
  }
  String json;
  serializeJson(doc, json);
  esp_mqtt_client_enqueue(mqtt, trackIngestTopic.c_str(), json.c_str(), json.length(), 1, 0, true);
  return false; // only the collector's acknowledgement releases the tracker queue
}
#endif

static String savedString(const char* key) {
  return prefs.isKey(key) ? prefs.getString(key) : String();
}

static const char* wifiReasonText(int reason) {
  switch (reason) {
    case 0: return "none";
    case WIFI_REASON_NO_AP_FOUND: return "network not found";
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_AUTH_EXPIRE: return "authentication failed";
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return "handshake timeout";
    case WIFI_REASON_BEACON_TIMEOUT: return "signal lost";
    case WIFI_REASON_ASSOC_FAIL: return "association failed";
    default: return "disconnected";
  }
}

static bool privateAddress(const String& address) {
  IPAddress ip;
  return ip.fromString(address) && (ip[0] == 10 ||
    (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) ||
    (ip[0] == 192 && ip[1] == 168));
}

static const char dashboard[] PROGMEM = R"HTML(<!doctype html><html lang="pt-BR"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>MeshTalk Repetidor</title><style>body{font:16px system-ui;background:#101b25;color:#eff7ff;max-width:900px;margin:32px auto;padding:0 18px}h1{font-size:26px}#cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:12px}.card{background:#203342;border-radius:12px;padding:18px}.value{font-size:26px;color:#82dec8;margin-top:8px}small{color:#aac3d0}</style><h1>MeshTalk · Repetidor</h1><p id="status">Aguardando leituras</p><div id="cards"></div><section class="card" style="margin-top:16px">
<label>Alerta do chip neste navegador (°C) <input id="chipLimit" type="number" step="any" placeholder="Desativado" style="max-width:105px"></label>
<button id="chipSave" type="button">Salvar</button> <button id="chipOff" type="button">Desativar</button>
<p id="chipMessage" role="status"></p>
<small>Alerta visual enquanto a página estiver aberta. O Home Assistant tem configuração própria.</small>
</section>
<script>
const chipInput=document.getElementById('chipLimit'),chipStatus=document.getElementById('chipMessage');
let chipValue=null,chipLimit=null;
try{const saved=localStorage.getItem('mt-chip-limit');if(saved && Number.isFinite(Number(saved)))chipLimit=Number(saved)}catch{}
chipInput.value=chipLimit===null?'':chipLimit;
function showHeat(){
 const hot=chipLimit!==null && chipValue!==null && chipValue>=chipLimit;
 chipStatus.style.color=hot?'#ffaf74':'#bfdfed';
 chipStatus.textContent=chipLimit===null?'Alerta desativado.':chipValue===null?'Sem leitura atual do chip.':(hot?'Atenção! Chip em '+chipValue+' °C. ':'')+'Limite: '+chipLimit+' °C.';
}
function saveHeat(value){
 chipLimit=value;
 showHeat();
 try{if(value===null)localStorage.removeItem('mt-chip-limit');else localStorage.setItem('mt-chip-limit',String(value))}
 catch{chipStatus.textContent+=' Alteração válida só nesta página.'}
}
document.getElementById('chipSave').onclick=()=>{if(chipInput.reportValidity() && Number.isFinite(chipInput.valueAsNumber))saveHeat(chipInput.valueAsNumber)};
document.getElementById('chipOff').onclick=()=>{chipInput.value='';saveHeat(null)};
const fields=[['internal_temperature','Temperatura interna','°C'],['internal_humidity','Umidade interna','%'],['external_temperature','Temperatura externa','°C'],['external_humidity','Umidade externa','%'],['mcu_temperature','Temperatura ESP32-S3','°C'],['mcu_box_delta','Diferença chip − caixa','°C'],['battery_voltage','Bateria','V'],['uptime','Tempo ligado','s'],['rx_packets','Pacotes recebidos',''],['tx_packets','Pacotes enviados',''],['rx_errors','Erros de recepção',''],['tx_airtime','Tempo TX','s'],['rx_airtime','Tempo RX','s']];async function refresh(){try{let r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)throw Error();let d=await r.json();chipValue=Number.isFinite(d.mcu_temperature)?d.mcu_temperature:null;showHeat();document.getElementById('status').textContent='Wi-Fi local · MQTT '+(d.mqtt_connected?'conectado':'desconectado');document.getElementById('cards').innerHTML=fields.map(([k,n,u])=>'<div class="card"><small>'+n+'</small><div class="value">'+(d[k]==null?'—':Number(d[k]).toLocaleString('pt-BR',{maximumFractionDigits:2})+' '+u)+'</div></div>').join('')}catch(e){chipValue=null;showHeat();document.getElementById('cards').textContent='';document.getElementById('status').textContent='Sem comunicação com o repetidor'}}refresh();setInterval(refresh,5000);</script></html>)HTML";

static bool sameLan(AsyncWebServerRequest* request) {
  IPAddress remote = request->client()->remoteIP();
  IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
  if (WiFi.status() == WL_CONNECTED && privateAddress(remote.toString()) &&
      (uint32_t(remote) & uint32_t(mask)) == (uint32_t(ip) & uint32_t(mask))) return true;
  return false;
}

static bool localRequest(AsyncWebServerRequest* request) {
  if (sameLan(request)) return true;
  request->send(403, "text/plain", "Local network only");
  return false;
}

#include "TrackerOta.inc"
#include "TrackerMqtt.inc"

static esp_err_t mqttEvent(esp_mqtt_event_handle_t event) {
  if (event->event_id == MQTT_EVENT_CONNECTED) {
    connected = true;
    announce = true;
  } else if (event->event_id == MQTT_EVENT_DISCONNECTED) {
    connected = false;
#ifdef MESHTALK_TRACK_GATEWAY
  } else if (event->event_id == MQTT_EVENT_DATA && trackAckLock &&
             event->topic_len == trackAckTopic.length() && !memcmp(event->topic, trackAckTopic.c_str(), event->topic_len) &&
             event->current_data_offset == 0 && event->total_data_len == 32 && event->data_len == 32) {
    char token[33]; memcpy(token, event->data, 32); token[32] = 0;
    uint8_t bytes[16];
    if (mesh::Utils::fromHex(bytes, sizeof(bytes), token)) {
      xSemaphoreTake(trackAckLock, portMAX_DELAY);
      mesh::Utils::toHex(acknowledgedToken, bytes, sizeof(bytes));
      xSemaphoreGive(trackAckLock);
    }
#endif
  }
  return ESP_OK;
}

static void publish(const String& topic, const String& value) {
  if (connected && mqtt) esp_mqtt_client_enqueue(mqtt, topic.c_str(), value.c_str(), value.length(), 1, 1, true);
}

struct Metric { const char* key; const char* name; const char* unit; const char* deviceClass; };
static const Metric metrics[] = {
  {"internal_temperature", "Temperatura interna", "°C", "temperature"},
  {"internal_humidity", "Umidade interna", "%", "humidity"},
  {"external_temperature", "Temperatura externa", "°C", "temperature"},
  {"external_humidity", "Umidade externa", "%", "humidity"},
  {"mcu_temperature", "Temperatura ESP32-S3", "°C", "temperature"},
  {"mcu_box_delta", "Diferença chip − caixa", "°C", ""},
  {"battery_voltage", "Tensão bateria", "V", "voltage"},
  {"uptime", "Tempo ligado", "s", "duration"},
  {"rx_packets", "Pacotes recebidos", "", ""},
  {"tx_packets", "Pacotes enviados", "", ""},
  {"rx_errors", "Erros de recepção", "", ""},
  {"tx_airtime", "Tempo TX", "s", "duration"},
  {"rx_airtime", "Tempo RX", "s", "duration"}
};

static void discovery() {
  for (const Metric& metric : metrics) {
    JsonDocument doc;
    doc["name"] = metric.name;
    doc["unique_id"] = deviceId + "_" + metric.key;
    doc["state_topic"] = stateTopic;
    doc["availability_topic"] = availabilityTopic;
    doc["value_template"] = String("{{ value_json.") + metric.key + " }}";
    if (*metric.unit) doc["unit_of_measurement"] = metric.unit;
    if (*metric.deviceClass) doc["device_class"] = metric.deviceClass;
    // A difference in °C must never be converted as an absolute temperature.
    if (!strcmp(metric.key, "mcu_temperature") || !strcmp(metric.key, "mcu_box_delta"))
      doc["state_class"] = "measurement";
    doc["device"]["identifiers"][0] = deviceId;
    doc["device"]["name"] = "MeshTalk Tracker Repeater";
    doc["device"]["manufacturer"] = "MeshTalk";
    doc["device"]["model"] = "Heltec Tracker V1";
    String json;
    serializeJson(doc, json);
    publish(String("homeassistant/sensor/") + deviceId + "/" + metric.key + "/config", json);
  }
  publish(availabilityTopic, "online");
}

void localMonitorBegin() {
  prefs.begin("mt-local", false);
#ifdef MESHTALK_TRACK_GATEWAY
  trackKeyHex = savedString("track-key");
  trackConfigured = trackKeyHex.length() == 64 && mesh::Utils::fromHex(trackKey, sizeof(trackKey), trackKeyHex.c_str());
  if (trackConfigured) {
    char canonical[65]; mesh::Utils::toHex(canonical, trackKey, sizeof(trackKey));
    trackKeyHex = canonical;
    trackIngestTopic = "meshtalk/track/" + trackKeyHex + "/ingest";
    trackAckTopic = "meshtalk/track/" + trackKeyHex + "/ack";
    trackAckLock = xSemaphoreCreateMutex();
  }
#endif
  enabled = prefs.getBool("enabled", false);
  if (!enabled) return;
  ssid = savedString("ssid");
  wifiPassword = savedString("wifi-pass");
  broker = savedString("broker");
  brokerPort = prefs.getUShort("port", 1883);
  trackerMqttLoad();
  mqttUser = savedString("mqtt-user");
  mqttPassword = savedString("mqtt-pass");
  if (ssid.isEmpty()) { enabled = false; Serial.println("[WiFi] No SSID configured"); return; }
  board.setInhibitSleep(true);
  snapshotLock = xSemaphoreCreateMutex();
  char id[32];
  snprintf(id, sizeof(id), "meshtalk_%012llx", (unsigned long long)ESP.getEfuseMac());
  deviceId = id;
  stateTopic = "meshtalk/" + deviceId + "/state";
  availabilityTopic = "meshtalk/" + deviceId + "/availability";
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
      wifiAssociated = true;
      wifiReason = 0;
    } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
      wifiAssociated = true;
      wifiReason = 0;
      Serial.printf("\r\n[WiFi] Connected, IP=%s\r\n", WiFi.localIP().toString().c_str());
    } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
      wifiAssociated = false;
      int reason = info.wifi_sta_disconnected.reason;
      if (wifiReason.exchange(reason) != reason) {
        Serial.printf("\r\n[WiFi] Disconnected: %s (%d)\r\n", wifiReasonText(reason), reason);
      }
    }
  });
  Serial.printf("[WiFi] Connecting to SSID: %s\r\n", ssid.c_str());
  WiFi.begin(ssid.c_str(), wifiPassword.c_str());
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
    if (localRequest(req)) {
      auto* response = req->beginResponseStream("text/html; charset=utf-8");
      response->print(dashboard);
      response->print(mqttPanel);
      response->print(otaPanel);
      req->send(response);
    }
  });
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest* req) {
    if (!localRequest(req)) return;
    xSemaphoreTake(snapshotLock, portMAX_DELAY);
    String copy = snapshot;
    xSemaphoreGive(snapshotLock);
    req->send(200, "application/json", copy);
  });
  trackerOtaBegin();
  trackerMqttBegin();
  server.begin();
  if (privateAddress(broker)) {
    esp_mqtt_client_config_t config = {};
    config.host = broker.c_str();
    config.port = brokerPort;
    config.transport = MQTT_TRANSPORT_OVER_TCP;
    config.client_id = deviceId.c_str();
    config.username = mqttUser.isEmpty() ? nullptr : mqttUser.c_str();
    config.password = mqttPassword.isEmpty() ? nullptr : mqttPassword.c_str();
    config.lwt_topic = availabilityTopic.c_str();
    config.lwt_msg = "offline";
    config.lwt_qos = 1;
    config.lwt_retain = true;
    config.event_handle = mqttEvent;
    mqtt = esp_mqtt_client_init(&config);
    if (mqtt) esp_mqtt_client_start(mqtt);
  }
}

static void field(JsonDocument& doc, const char* key, float value) {
  if (isfinite(value)) doc[key] = value;
  else doc[key] = nullptr;
}

void localMonitorLoop(uint32_t txAirMs, uint32_t rxAirMs) {
  if (!enabled) return;
  trackerOtaLoop();
  const uint32_t now = millis();
  if (lastSample == 0 || now - lastSample >= 5000) {
    lastSample = now;
    float values[4];
    localSensorValues(values);
    JsonDocument doc;
    for (int i = 0; i < 4; ++i) field(doc, metrics[i].key, values[i]);
    const float mcu = board.getMCUTemperature();  // Same source as MeshCore channel 1.
    field(doc, "mcu_temperature", mcu);
    field(doc, "mcu_box_delta", roundf((mcu - values[0]) * 10.0f) / 10.0f);
    doc["battery_voltage"] = board.getBattMilliVolts() / 1000.0f;
    doc["uptime"] = now / 1000;
    doc["rx_packets"] = radio_driver.getPacketsRecv();
    doc["tx_packets"] = radio_driver.getPacketsSent();
    doc["rx_errors"] = radio_driver.getPacketsRecvErrors();
    doc["tx_airtime"] = txAirMs / 1000.0f;
    doc["rx_airtime"] = rxAirMs / 1000.0f;
    doc["mqtt_connected"] = connected.load();
    doc["mqtt_host"] = broker;
    doc["mqtt_port"] = brokerPort;
    String json;
    serializeJson(doc, json);
    xSemaphoreTake(snapshotLock, portMAX_DELAY);
    snapshot = json;
    xSemaphoreGive(snapshotLock);
  }
  if (connected && announce.exchange(false)) {
#ifdef MESHTALK_TRACK_GATEWAY
    if (trackConfigured && trackAckLock) esp_mqtt_client_subscribe(mqtt, trackAckTopic.c_str(), 1);
#endif
    discovery();
    publish(stateTopic, snapshot);
    lastPublish = now;
  } else if (connected && now - lastPublish >= 60000) {
    lastPublish = now;
    publish(stateTopic, snapshot);
  }
}

// Only the physical serial CLI calls this function. Settings take effect at reboot.
bool localMonitorCommand(char* command, char* reply) {
  if (strncmp(command, "local ", 6) != 0) return false;
  char* args = command + 6;
#ifdef MESHTALK_TRACK_GATEWAY
  if (strcmp(args, "track status") == 0) {
    String key = savedString("track-key");
    snprintf(reply, 160, "Tracking key: %s", key.isEmpty() ? "off" : key.c_str());
    return true;
  }
  if (strncmp(args, "track ", 6) == 0) {
    const char* key = args + 6;
    uint8_t raw[PUB_KEY_SIZE];
    if (strcmp(key, "off") == 0) {
      prefs.remove("track-key");
      strcpy(reply, "OK - tracking off after reboot");
    } else if (strlen(key) == 64 && mesh::Utils::fromHex(raw, sizeof(raw), key)) {
      char canonical[65]; mesh::Utils::toHex(canonical, raw, sizeof(raw));
      prefs.putString("track-key", canonical);
      strcpy(reply, "OK - authorized tracker saved; reboot to apply");
    } else strcpy(reply, "ERR: local track FULL_PUBLIC_KEY (64 hex chars) or off");
    return true;
  }
#endif
  if (strcmp(args, "status") == 0) {
    int reason = wifiReason.load();
    bool up = WiFi.status() == WL_CONNECTED;
    Serial.printf("[WiFi] Saved SSID: %s\r\n", savedString("ssid").c_str());
    if (up) Serial.printf("[WiFi] Active SSID: %s, RSSI=%d dBm\r\n", WiFi.SSID().c_str(), WiFi.RSSI());
    snprintf(reply, 160, "saved=%s WiFi=%s IP=%s MQTT=%s broker=%s:%u reason=%d (%s)", prefs.getBool("enabled", false) ? "on" : "off",
             up ? "up" : (wifiAssociated ? "waiting DHCP" : (enabled ? "connecting" : "off")),
             WiFi.localIP().toString().c_str(), connected ? "up" : "down", broker.c_str(), brokerPort, reason, wifiReasonText(reason));
  } else if (strcmp(args, "on") == 0 || strcmp(args, "off") == 0) {
    prefs.putBool("enabled", strcmp(args, "on") == 0);
    strcpy(reply, "OK - reboot to apply");
  } else if (strncmp(args, "wifi ", 5) == 0) {
    char* separator = strchr(args + 5, '|');
    if (!separator || separator == args + 5 || separator - (args + 5) > 32 || strlen(separator + 1) > 63) {
      strcpy(reply, "ERR: local wifi SSID|PASSWORD");
    } else {
      *separator = 0;
      prefs.putString("ssid", args + 5);
      prefs.putString("wifi-pass", separator + 1);
      if (savedString("ssid") == args + 5 && savedString("wifi-pass") == separator + 1) {
        snprintf(reply, 160, "OK - SSID saved: %s - reboot to apply", args + 5);
      } else strcpy(reply, "ERR: unable to save WiFi settings");
    }
  } else if (strncmp(args, "mqtt ", 5) == 0) {
    char* host = args + 5;
    char* port = strchr(host, '|');
    char* user = port ? strchr(port + 1, '|') : nullptr;
    char* password = user ? strchr(user + 1, '|') : nullptr;
    if (!port || !user || !password) { strcpy(reply, "ERR: local mqtt IP|PORT|USER|PASSWORD"); return true; }
    *port++ = 0; *user++ = 0; *password++ = 0;
    char* end;
    long number = strtol(port, &end, 10);
    if (!privateAddress(host) || *end || number < 1 || number > 65535) { strcpy(reply, "ERR: private IPv4 and valid port required"); return true; }
    prefs.putString("broker", host);
    prefs.putUShort("port", number);
    prefs.putString("mqtt-user", user);
    prefs.putString("mqtt-pass", password);
    prefs.remove("mqtt-endpoint");
    snprintf(reply, 160, "OK - MQTT broker saved: %s:%ld - reboot to apply", host, number);
  } else if (strcmp(args, "mqtt-off") == 0) {
    prefs.remove("mqtt-endpoint");
    prefs.remove("broker");
    prefs.remove("mqtt-user");
    prefs.remove("mqtt-pass");
    strcpy(reply, "OK - reboot to apply");
  } else strcpy(reply, "local status | local wifi SSID|PASS | local mqtt IP|PORT|USER|PASS | local on/off | local mqtt-off");
  return true;
}
#endif
