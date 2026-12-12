#include "network_manager.h"
#include "config.h"
#include "version.h"
#include "secrets.h"
#include "ir_database.h"
#include "ir_ac.h"
#include "storage_manager.h"
#include "dht_sensor.h"
#include "ota_manager.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <IRutils.h>
#include <ctype.h>
#include <esp_wifi.h>
#include "esp_task_wdt.h"

static WiFiClientSecure netClient;
static PubSubClient mqtt(netClient);

static String topicStatus;
static String topicSensor;
static String topicIrLearned;
static String topicState;
static String topicUniv;
static String topicCmdOta;
static String topicCmdIrPrefix;

static uint32_t disconnectStartMs     = 0;
static bool     manualApActive        = false;
static uint32_t manualApStartMs       = 0;
static uint32_t lastWifiAttemptMs     = 0;
static uint32_t lastMqttAttemptMs     = 0;
static uint32_t mqttBackoffMs         = 3000;
static uint32_t lastStatusBeatMs      = 0;
static volatile uint32_t lastApClientMs = 0;
static uint32_t reconnectGraceStartMs = 0;
static bool     staPausedForAp        = false;
static char     apSsid[32]            = AP_SSID_NAME;

static bool mqttPublishChunked(const String& topic, const String& payload, bool retained) {
  if (!mqtt.connected()) return false;
  size_t total = payload.length();
  if (!mqtt.beginPublish(topic.c_str(), total, retained)) return false;
  const uint8_t* ptr = (const uint8_t*)payload.c_str();
  size_t off = 0;
  while (off < total) {
    size_t chunk = min((size_t)256, total - off);
    mqtt.write(ptr + off, chunk);
    off += chunk;
  }
  return mqtt.endPublish();
}

void mqttPublishStatusEx(const char* state, const char* extra, int otaPct, bool retained) {
  if (!mqtt.connected()) return;
  JsonDocument d;
  d["state"]   = state;
  d["fw"]      = FW_VERSION;
  d["rssi"]    = WiFi.RSSI();
  d["heap"]    = ESP.getFreeHeap();
  d["profile"] = sysState.currentProfile + 1;
  if (otaPct >= 0)         d["pct"]  = otaPct;
  if (sysState.devName[0]) d["name"] = sysState.devName;
  if (sysState.staIp[0])   d["ip"]   = sysState.staIp;
  if (extra && *extra)     d["info"] = extra;

  char buf[340];
  size_t n = serializeJson(d, buf);
  mqtt.publish(topicStatus.c_str(), (const uint8_t*)buf, n, retained);
}

void mqttPublishStatus(const char* state, const char* extra) {
  mqttPublishStatusEx(state, extra, -1, true);
}

void mqttPublishDHT(float t, float h) {
  if (!mqtt.connected()) return;
  JsonDocument d;
  d["temp"] = round(t * 10) / 10.0;
  d["hum"]  = round(h * 10) / 10.0;
  d["rssi"] = WiFi.RSSI();

  char buf[128];
  size_t n = serializeJson(d, buf);
  mqtt.publish(topicSensor.c_str(), (const uint8_t*)buf, n, false);
}

void mqttPublishLearnedSig(const Sig& s) {
  if (!mqtt.connected()) return;
  JsonDocument d;
  if (s.len > 0) {
    d["protocol"] = "RAW";
    d["code"]     = "RAW";
    d["bits"]     = s.len;
    JsonArray arr = d["raw"].to<JsonArray>();
    for (uint16_t i = 0; i < s.len && i < 200; i++) arr.add(s.raw[i]);
  } else {
    d["protocol"] = typeToString((decode_type_t)s.type);
    d["code"]     = "0x" + uint64ToString(s.value, 16);
    d["bits"]     = s.bits;
  }

  size_t len = measureJson(d);
  if (mqtt.beginPublish(topicIrLearned.c_str(), len, false)) {
    serializeJson(d, mqtt);
    mqtt.endPublish();
  }
}

void mqttPublishFullState() {
  if (!mqtt.connected()) return;
  String payload;
  if (buildStateJson(payload)) {
    mqttPublishChunked(topicState, payload, true);
  }
}

void mqttPublishUnivList() {
  if (!mqtt.connected()) return;
  mqttPublishChunked(topicUniv, buildUnivListJson(), true);
}

static void onMqttMessage(char* topic, byte* payload, unsigned int len) {
  String topStr(topic);
  JsonDocument d;
  if (deserializeJson(d, payload, len)) {
    Serial.println("[MQTT] Loi parse JSON!");
    return;
  }

  if (topStr == topicCmdOta) {
    const char* url = d["url"] | "";
    String sha      = String((const char*)(d["sha256"] | ""));
    sha.trim();
    if (sha.startsWith("sha256:") || sha.startsWith("SHA256:")) {
      sha = sha.substring(7);
      sha.trim();
    }

    bool shaValid = (sha.length() == 64);
    for (int i = 0; i < 64 && shaValid; i++) {
      if (!isxdigit((unsigned char)sha[i])) shaValid = false;
    }

    if (!*url || strncmp(url, "https://", 8) != 0) { mqttPublishStatusEx("ota_rejected", "url", 0, false); return; }
    if (!shaValid) { mqttPublishStatusEx("ota_rejected", "sha256", 0, false); return; }

    otaRequestUpdate(url, sha);
    Serial.println("[OTA] Nhan lenh FOTA hop le, chuan bi nap...");
    return;
  }

  if (!topStr.startsWith(topicCmdIrPrefix)) return;

  String subAction = topStr.substring(topicCmdIrPrefix.length());
  uint8_t profCnt = max((uint8_t)1, sysState.profileCount);

  if (subAction == "slot") {
    uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % profCnt;
    uint8_t b = (uint8_t)(d["b"] | 0) % SLOTS;
    IRCmdMessage m = {CMD_SEND_SLOT, p, b, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "profile") {
    uint8_t p = (uint8_t)(d["p"] | 0) % profCnt;
    IRCmdMessage m = {CMD_SET_PROFILE, p, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "profile_add") {
    addProfileSafe(d["name"] | "");
  } else if (subAction == "profile_rename") {
    renameProfileSafe((uint8_t)(d["p"] | sysState.currentProfile), d["name"] | "");
  } else if (subAction == "profile_delete") {
    deleteProfileSafe((uint8_t)(d["p"] | sysState.currentProfile));
  } else if (subAction == "btn_rename") {
    renameButtonSafe((uint8_t)(d["p"] | sysState.currentProfile), (uint8_t)(d["b"] | 0), d["name"] | "");
  } else if (subAction == "send") {
    decode_type_t pType = strToDecodeType(d["protocol"] | "NEC");
    uint16_t bits       = d["bits"] | 32;
    uint8_t repeat      = d["repeat"] | 0;
    uint64_t code       = d["value"].is<const char*>() ? strtoull(d["value"].as<const char*>(), nullptr, 0) : d["value"].as<uint64_t>();
    IRCmdMessage m = {CMD_SEND_DIRECT, 0, 0, repeat, pType, code, bits, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "raw") {
    JsonArrayConst arr = d["raw"].as<JsonArrayConst>();
    uint16_t freq = d["freq"] | 38;
    if (arr.size() > 0 && arr.size() <= MAXRAW) {
      uint16_t* rawBuf = new (std::nothrow) uint16_t[arr.size()];
      if (rawBuf) {
        for (size_t i = 0; i < arr.size(); i++) rawBuf[i] = arr[i].as<uint16_t>();
        IRCmdMessage m = {CMD_SEND_RAW, 0, 0, (uint8_t)freq, UNKNOWN, 0, (uint16_t)arr.size(), rawBuf};
        enqueueIRCommand(m);
      }
    }
  } else if (subAction == "learn") {
    uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % profCnt;
    uint8_t b = (uint8_t)(d["b"] | 0) % SLOTS;
    IRCmdMessage m = {CMD_LEARN_SLOT, p, b, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "del") {
    uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % profCnt;
    uint8_t b = (uint8_t)(d["b"] | 0) % SLOTS;
    IRCmdMessage m = {CMD_DELETE_SLOT, p, b, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "stop_learn" || subAction == "scan_stop") {
    IRCmdMessage m = {CMD_STOP_ALL, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "scan_start") {
    uint8_t cat = (uint8_t)(d["cat"] | 1) % 4;
    IRCmdMessage m = {CMD_SCAN_START, 0, 0, cat, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "scan_prev") {
    IRCmdMessage m = {CMD_SCAN_PREV, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "scan_next") {
    IRCmdMessage m = {CMD_SCAN_NEXT, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "scan_test") {
    uint8_t id = (uint8_t)(d["id"] | 255);
    IRCmdMessage m = {CMD_SCAN_TEST, 0, 0, id, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "scan_save") {
    uint8_t p  = (uint8_t)(d["p"]  | sysState.currentProfile) % profCnt;
    uint8_t b  = (uint8_t)(d["b"]  | 0) % SLOTS;
    uint8_t id = (uint8_t)(d["id"] | 255);
    IRCmdMessage m = {CMD_SCAN_SAVE, p, b, id, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "scan_apply") {
    uint8_t p  = (uint8_t)(d["p"]  | sysState.currentProfile) % profCnt;
    uint8_t id = (uint8_t)(d["id"] | 255);
    IRCmdMessage m = {CMD_SCAN_APPLY_ALL, p, 0, id, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "func") {
    IRCmdType t = (sysState.scanning || sysState.learning || sysState.detectingAc) ? CMD_STOP_ALL : CMD_NEXT_PROFILE;
    IRCmdMessage m = {t, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "led_toggle") {
    toggleLedSafe();
  } else if (subAction == "wifi_set") {
    const char* ssid = d["ssid"] | "";
    const char* pass = d["pass"] | "";
    if (strlen(ssid) > 0) saveWifiSafe(ssid, pass);
  } else if (subAction == "wifi_clear") {
    clearWifiSafe();
  } else if (subAction == "dev_rename") {
    renameDeviceSafe(d["name"] | "");
    if (mqtt.connected()) mqttPublishStatus("online", sysState.devName);
  } else if (subAction == "ac") {
    uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % profCnt;
    if (sysState.profiles[p].kind == PKIND_AC) {
      int8_t power  = d["power"].is<bool>()  ? (d["power"].as<bool>() ? 1 : 0) : (d["power"].is<int>() ? (d["power"].as<int>() ? 1 : 0) : -1);
      float  temp   = (d["temp"].is<float>() || d["temp"].is<int>()) ? d["temp"].as<float>() : NAN;
      int8_t mode   = d["mode"].is<int>()    ? (int8_t)d["mode"].as<int>()   : -1;
      int8_t fan    = d["fan"].is<int>()     ? (int8_t)d["fan"].as<int>()    : -1;
      int8_t swingv = d["swingv"].is<int>()  ? (int8_t)d["swingv"].as<int>() : -1;
      int8_t turbo  = d["turbo"].is<bool>()  ? (d["turbo"].as<bool>() ? 1 : 0) : (d["turbo"].is<int>() ? (d["turbo"].as<int>() ? 1 : 0) : -1);
      int8_t quiet  = d["quiet"].is<bool>()  ? (d["quiet"].as<bool>() ? 1 : 0) : (d["quiet"].is<int>() ? (d["quiet"].as<int>() ? 1 : 0) : -1);
      int8_t econo  = d["econo"].is<bool>()  ? (d["econo"].as<bool>() ? 1 : 0) : (d["econo"].is<int>() ? (d["econo"].as<int>() ? 1 : 0) : -1);
      int8_t sleep  = d["sleep"].is<bool>()  ? (d["sleep"].as<bool>() ? 1 : 0) : (d["sleep"].is<int>() ? (d["sleep"].as<int>() ? 1 : 0) : -1);
      queueAcUpdate(p, power, temp, mode, fan, swingv, turbo, quiet, econo, sleep, false);
    }
  } else if (subAction == "ac_detect") {
    uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % profCnt;
    IRCmdMessage m = {CMD_AC_DETECT_START, p, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "ac_variant") {
    uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % profCnt;
    IRCmdMessage m = {CMD_AC_CYCLE_VARIANT, p, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
  } else if (subAction == "get_state") {
    if (mqtt.connected()) {
      lastStatusBeatMs = millis();
      mqttPublishStatus("online");
    }
    mqttPublishUnivList();
    markStateDirty();
  }
}

static void applyWifiStability() {
  WiFi.setSleep(false);
  esp_wifi_set_ps(WIFI_PS_NONE);
  WiFi.setTxPower(WIFI_TX_POWER);
}

static void pauseStaForAp() {
  if (staPausedForAp) return;
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false, false);
  staPausedForAp = true;
  Serial.println("[WiFi AP] Tam dung quet STA de giu ket noi AP on dinh");
}

static void startApFallback(const char* reason) {
  if (sysState.apActive) return;
  bool hasSaved = (strlen(sysState.savedSsid) > 0);
  WiFi.mode(hasSaved ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(apSsid, AP_SSID_PASS, AP_WIFI_CHANNEL, 0, AP_MAX_CLIENTS);
  applyWifiStability();
  if (hasSaved && !sysState.wifiConnected) {
    pauseStaForAp();
  }
  sysState.apActive   = true;
  sysState.stateDirty = true;
  Serial.printf("[WiFi AP] DA BAT PHAT WIFI (%s) -> SSID='%s' CH=%d IP=%s\n",
                reason, apSsid, AP_WIFI_CHANNEL, WiFi.softAPIP().toString().c_str());
}

static void stopApFallback() {
  if (!sysState.apActive) return;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  applyWifiStability();
  WiFi.setAutoReconnect(true);
  staPausedForAp    = false;
  sysState.apActive = false;
  sysState.stateDirty = true;
  Serial.println("[WiFi AP] MQTT da Online on dinh -> DA TAT PHAT WIFI AP!");
}

bool networkIsMqttConnected() {
  return mqtt.connected();
}

void networkStopApForOta() {
  if (sysState.apActive) {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    applyWifiStability();
    sysState.apActive = false;
  }
}

void networkPumpMqtt() {
  if (mqtt.connected()) {
    mqtt.loop();
  }
}

void networkDisconnectForOta() {
  mqtt.disconnect();
  netClient.stop();
  sysState.mqttConnected = false;
  networkStopApForOta();
}

bool networkReconnectMqtt() {
  if (WiFi.status() != WL_CONNECTED) return false;
  bool ok = mqtt.connect(sysState.devId, MQTT_USER, MQTT_PASS,
                         topicStatus.c_str(), 1, true, "{\"state\":\"offline\"}");
  if (ok) {
    sysState.mqttConnected = true;
    mqtt.subscribe(topicCmdOta.c_str(), 1);
    mqtt.subscribe((topicCmdIrPrefix + "#").c_str(), 1);
  }
  return ok;
}

void networkFinishOtaRebootReport() {
  if (WiFi.status() == WL_CONNECTED &&
      mqtt.connect(sysState.devId, MQTT_USER, MQTT_PASS,
                   topicStatus.c_str(), 1, true, "{\"state\":\"offline\"}")) {
    mqttPublishStatusEx("ota_ok_rebooting", "", 100, false);
    delay(200);
    mqtt.disconnect();
    netClient.stop();
  }
}

void networkInit() {
  char id[13];
  snprintf(id, sizeof(id), "%012llX", (unsigned long long)ESP.getEfuseMac());
  String devIdStr = String("irb-") + id;
  strlcpy(sysState.devId, devIdStr.c_str(), sizeof(sysState.devId));
  snprintf(apSsid, sizeof(apSsid), "SmartIR-%s", id + 8);

  topicStatus      = "ir/" + devIdStr + "/status";
  topicSensor      = "ir/" + devIdStr + "/dht";
  topicIrLearned   = "ir/" + devIdStr + "/learned";
  topicState       = "ir/" + devIdStr + "/state";
  topicUniv        = "ir/" + devIdStr + "/univ";
  topicCmdOta      = "ir/" + devIdStr + "/cmd/ota";
  topicCmdIrPrefix = "ir/" + devIdStr + "/cmd/ir/";

  Serial.printf("[System] Device ID: %s | FW: %s\n", sysState.devId, FW_VERSION);

  netClient.setCACert(EMQX_CA);
  netClient.setHandshakeTimeout(5);
  netClient.setTimeout(5);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  mqtt.setBufferSize(MQTT_BUFFER_SIZE);
  mqtt.setSocketTimeout(5);
  mqtt.setKeepAlive(MQTT_KEEPALIVE_SEC);

  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);
  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) {
      lastApClientMs = millis();
      Serial.printf("[WiFi AP] Client ket noi (tong=%u)\n", WiFi.softAPgetStationNum());
    } else if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) {
      lastApClientMs = millis();
      Serial.printf("[WiFi AP] Client ngat ket noi (con=%u)\n", WiFi.softAPgetStationNum());
    }
  });

  if (strlen(sysState.savedSsid) > 0) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(sysState.savedSsid, sysState.savedPass);
    applyWifiStability();
    disconnectStartMs = millis();
    lastWifiAttemptMs = millis();
    sysState.apActive = false;
    Serial.printf("[WiFi STA] Uu tien ket noi WiFi '%s'...\n", sysState.savedSsid);
  } else {
    startApFallback("Chua luu WiFi");
  }
}

void networkLoop() {
  uint32_t now = millis();

  otaLoop(now);

  if (manualApActive && (now - manualApStartMs >= MANUAL_AP_HOLD_MS)) {
    manualApActive = false;
  }
  if (sysState.forceApMode) {
    sysState.forceApMode = false;
    manualApActive  = true;
    manualApStartMs = now;
    startApFallback("Nhan giu nut N5 3s");
  }

  if (sysState.forceClearWifi) {
    sysState.forceClearWifi = false;
    manualApActive        = false;
    staPausedForAp        = false;
    reconnectGraceStartMs = 0;
    if (mqtt.connected()) mqtt.disconnect();
    netClient.stop();
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(true);
    sysState.wifiConnected = false;
    sysState.mqttConnected = false;
    sysState.staIp[0] = '\0';
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
    WiFi.softAP(apSsid, AP_SSID_PASS, AP_WIFI_CHANNEL, 0, AP_MAX_CLIENTS);
    applyWifiStability();
    sysState.apActive   = true;
    sysState.stateDirty = true;
    Serial.println("[WiFi AP] Da xoa WiFi -> Chuyen han sang AP Local!");
  }

  if (sysState.forceReconnectWifi) {
    sysState.forceReconnectWifi = false;
    if (mqtt.connected()) mqtt.disconnect();
    netClient.stop();
    staPausedForAp = false;
    WiFi.mode(sysState.apActive ? WIFI_AP_STA : WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(sysState.savedSsid, sysState.savedPass);
    applyWifiStability();
    disconnectStartMs     = now;
    lastWifiAttemptMs     = now;
    reconnectGraceStartMs = now;
    mqttBackoffMs         = 3000;
    Serial.printf("[WiFi STA] Thu ket noi WiFi moi '%s'...\n", sysState.savedSsid);
  }

  uint8_t apClients = sysState.apActive ? WiFi.softAPgetStationNum() : 0;
  if (apClients > 0) lastApClientMs = now;
  bool apInUse = sysState.apActive &&
                 (apClients > 0 || manualApActive ||
                  (lastApClientMs > 0 && (now - lastApClientMs < AP_IDLE_GRACE_MS)));
  bool inReconnectGrace = (reconnectGraceStartMs > 0) && (now - reconnectGraceStartMs < FALLBACK_TIMEOUT_MS);
  if (reconnectGraceStartMs > 0 && !inReconnectGrace) reconnectGraceStartMs = 0;

  bool wifiOk = (strlen(sysState.savedSsid) > 0 && WiFi.status() == WL_CONNECTED);
  if (wifiOk != sysState.wifiConnected) sysState.stateDirty = true;
  sysState.wifiConnected = wifiOk;
  if (wifiOk) {
    strlcpy(sysState.staIp, WiFi.localIP().toString().c_str(), sizeof(sysState.staIp));
    staPausedForAp = false;
    reconnectGraceStartMs = 0;
    WiFi.setAutoReconnect(true);
  } else {
    sysState.staIp[0] = '\0';
    if (strlen(sysState.savedSsid) > 0) {
      if (sysState.apActive) {
        if (apInUse && !inReconnectGrace) {
          pauseStaForAp();
        } else if (!apInUse && (now - lastWifiAttemptMs >= WIFI_RETRY_AP_MS)) {
          lastWifiAttemptMs = now;
          staPausedForAp = false;
          WiFi.setAutoReconnect(false);
          WiFi.begin(sysState.savedSsid, sysState.savedPass);
          applyWifiStability();
          Serial.printf("[WiFi STA] Thu ket noi lai '%s' (AP dang ranh)...\n", sysState.savedSsid);
        }
      } else if (now - lastWifiAttemptMs >= WIFI_RETRY_INTERVAL_MS) {
        lastWifiAttemptMs = now;
        WiFi.setAutoReconnect(true);
        WiFi.disconnect();
        WiFi.begin(sysState.savedSsid, sysState.savedPass);
        applyWifiStability();
        Serial.printf("[WiFi STA] Dang thu ket noi lai '%s'...\n", sysState.savedSsid);
      }
    }
  }

  if (wifiOk) {
    if (!mqtt.connected()) {
      if (sysState.mqttConnected) sysState.stateDirty = true;
      sysState.mqttConnected = false;
      uint32_t retryDelay = apInUse ? max<uint32_t>(mqttBackoffMs, 30000UL) : mqttBackoffMs;
      if (now - lastMqttAttemptMs >= retryDelay) {
        lastMqttAttemptMs = now;
        Serial.println("[MQTT] Dang ket noi MQTTS TLS...");
        esp_task_wdt_reset();
        bool connOk = networkReconnectMqtt();
        esp_task_wdt_reset();
        if (connOk) {
          mqttBackoffMs = 3000;
          Serial.println("[MQTT] >>> KET NOI THANH CONG! <<<");
          mqttPublishStatus("online");
          lastStatusBeatMs = now;
          otaConfirmFirmware();
          mqttPublishUnivList();
          mqttPublishFullState();
        } else {
          mqttBackoffMs = min<uint32_t>(mqttBackoffMs * 2 + (esp_random() % 1000UL), 30000);
          Serial.printf("[MQTT] Loi rc=%d, thu lai sau %lus\n", mqtt.state(), (unsigned long)(mqttBackoffMs / 1000));
        }
      }
    } else {
      sysState.mqttConnected = true;
      mqtt.loop();
    }
  } else {
    if (sysState.mqttConnected) sysState.stateDirty = true;
    sysState.mqttConnected = false;
  }

  if (sysState.mqttConnected) {
    disconnectStartMs = now;
    if (sysState.apActive && !apInUse) {
      stopApFallback();
    }
  } else if (!sysState.apActive && (now - disconnectStartMs >= FALLBACK_TIMEOUT_MS)) {
    startApFallback(wifiOk ? "Mat ket noi MQTT" : "Khong co WiFi");
  }

  dhtLoop(now);

  bool irBusy = (sysState.learning || sysState.detectingAc || sysState.scanning || sysState.otaInProgress);
  if (!irBusy && sysState.mqttConnected && (now - lastStatusBeatMs >= STATUS_HEARTBEAT_MS)) {
    lastStatusBeatMs = now;
    mqttPublishStatus("online");
  }
}
