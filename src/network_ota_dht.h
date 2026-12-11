#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <HTTPClient.h>
#include <Update.h>
#include <DHT.h>
#include <ArduinoJson.h>
#include "mbedtls/sha256.h"
#include "esp_ota_ops.h"
#include "esp_task_wdt.h"
#include "config.h"
#include "secrets.h"
#include "led_indicator.h"
#include "ir_handlers.h"

// =========================================================================
// 1. CẤU HÌNH MẠNG KÉP (STA + EMQX TLS 8883 <-> AP FALLBACK) & FOTA
// =========================================================================
// Cho phép tự kiểm tra xác nhận firmware mới sau khi MQTT kết nối ổn định
extern "C" bool verifyRollbackLater() { return true; }

WiFiClientSecure netClient;
PubSubClient mqtt(netClient);
DHT dht(PIN_DHT, DHT11);

String topicStatus, topicSensor, topicIrLearned, topicState, topicUniv, topicCmdOta, topicCmdIrPrefix;

bool otaPendingVerify = false;
bool otaTriggerFlag   = false;
String otaTargetUrl, otaTargetSha;

uint32_t disconnectStartMs = 0;
bool     manualApActive    = false;
uint32_t manualApStartMs   = 0;
uint32_t lastWifiAttemptMs = 0;
uint32_t lastMqttAttemptMs = 0;
uint32_t mqttBackoffMs     = 3000;
uint32_t lastDhtReadMs     = 0;
char     apSsid[32]        = AP_SSID_NAME;

// =========================================================================
// 2. HÀM PHỤ TRỢ MQTT & ĐỒNG BỘ TRẠNG THÁI (NODE-RED DASHBOARD)
// =========================================================================
inline bool mqttPublishChunked(const String& topic, const String& payload, bool retained) {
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

inline void mqttPublishStatus(const char* state, const char* extra = "") {
  if (!mqtt.connected()) return;
  JsonDocument d;
  d["state"]   = state;
  d["fw"]      = FW_VERSION;
  d["rssi"]    = WiFi.RSSI();
  d["heap"]    = ESP.getFreeHeap();
  d["profile"] = sysState.currentProfile + 1;
  if (sysState.devName[0]) d["name"] = sysState.devName;
  if (sysState.staIp[0])   d["ip"]   = sysState.staIp;
  if (extra && *extra) d["info"] = extra;

  char buf[320];
  size_t n = serializeJson(d, buf);
  mqtt.publish(topicStatus.c_str(), (const uint8_t*)buf, n, true);
}

inline void mqttPublishDHT(float t, float h) {
  if (!mqtt.connected()) return;
  JsonDocument d;
  d["temp"] = round(t * 10) / 10.0;
  d["hum"]  = round(h * 10) / 10.0;
  d["rssi"] = WiFi.RSSI();

  char buf[128];
  size_t n = serializeJson(d, buf);
  mqtt.publish(topicSensor.c_str(), (const uint8_t*)buf, n, false);
}

inline void mqttPublishLearnedSig(const Sig& s) {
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

inline void mqttPublishFullState() {
  if (!mqtt.connected()) return;
  String payload;
  if (buildStateJson(payload)) {
    mqttPublishChunked(topicState, payload, true);
  }
}

inline void mqttPublishUnivList() {
  if (!mqtt.connected()) return;
  mqttPublishChunked(topicUniv, buildUnivListJson(), true);
}

// =========================================================================
// 3. FOTA HTTPS + MBEDTLS SHA-256 + LED FECHNER + AUTO ROLLBACK (BẢO TOÀN 100%)
// =========================================================================
inline String shaBytesToHex(const uint8_t* h, size_t n) {
  static const char* d = "0123456789abcdef";
  String s;
  for (size_t i = 0; i < n; i++) { s += d[h[i] >> 4]; s += d[h[i] & 15]; }
  return s;
}

inline void otaConfirmFirmware() {
  if (otaPendingVerify) {
    esp_ota_mark_app_valid_cancel_rollback();
    otaPendingVerify = false;
    Serial.println("[OTA] >>> DA XAC NHAN FIRMWARE MOI (HUY ROLLBACK THANH CONG) <<<");
  }
}

inline void executeOtaUpdate(const String& url, const String& expectSha) {
  Serial.printf("[OTA] Bat dau tai firmware: %s\n", url.c_str());
  sysState.otaInProgress = true;
  sysState.otaPct = 0;
  mqttPublishStatus("ota_start");
  delay(120);

  // Giải phóng RAM (~40-60KB từ phiên MQTT TLS & AP) trước khi mở phiên HTTPS TLS tải FOTA
  mqtt.disconnect();
  netClient.stop();
  sysState.mqttConnected = false;
  if (sysState.apActive) {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    sysState.apActive = false;
  }
  vTaskDelay(pdMS_TO_TICKS(100));
  Serial.printf("[OTA] Free Heap truoc HTTPS: %u (Min=%u)\n", ESP.getFreeHeap(), ESP.getMinFreeHeap());

  bool ok = false;
  char errWhy[24] = "";

  {
    WiFiClientSecure client;
    client.setInsecure(); // Bảo vệ toàn vẹn bằng đối chiếu SHA-256 bên dưới
    client.setHandshakeTimeout(10);
    client.setTimeout(15);

    HTTPClient http;
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    http.useHTTP10(true);
    http.setTimeout(15000);

    esp_task_wdt_reset();
    if (!http.begin(client, url)) {
      strlcpy(errWhy, "begin", sizeof(errWhy));
    } else {
      int code = http.GET();
      esp_task_wdt_reset();
      if (code != HTTP_CODE_OK) {
        snprintf(errWhy, sizeof(errWhy), "http_%d", code);
      } else {
        int total = http.getSize();
        if (total <= 0 || !Update.begin(total)) {
          strlcpy(errWhy, "size_or_space", sizeof(errWhy));
        } else {
          mbedtls_sha256_context ctx;
          mbedtls_sha256_init(&ctx);
          mbedtls_sha256_starts_ret(&ctx, 0);

          WiFiClient* stream = http.getStreamPtr();
          uint8_t buf[512];
          int written = 0, lastPct = -10;
          uint32_t lastData = millis();

          ledSetOtaProgress(0);

          while (written < total) {
            esp_task_wdt_reset();
            size_t avail = stream->available();
            if (avail) {
              int n = stream->readBytes(buf, min(avail, sizeof(buf)));
              mbedtls_sha256_update_ret(&ctx, buf, n);
              if (Update.write(buf, n) != (size_t)n) break;
              written += n;
              lastData = millis();

              int pct = (int)((int64_t)written * 100 / total);
              sysState.otaPct = pct;

              // Cập nhật độ sáng LED Cyan theo đường cong thị giác Weber-Fechner
              ledSetOtaProgress(pct);

              if (pct >= lastPct + 10) {
                lastPct = pct;
                Serial.printf("[OTA] %d%% (Heap=%u)\n", pct, ESP.getFreeHeap());
              }
            } else {
              if (!http.connected() || millis() - lastData > 20000) break;
              vTaskDelay(pdMS_TO_TICKS(1));
            }
          }

          esp_task_wdt_reset();
          uint8_t hash[32];
          mbedtls_sha256_finish_ret(&ctx, hash);
          mbedtls_sha256_free(&ctx);

          if (written != total) {
            Update.abort();
            strlcpy(errWhy, "incomplete", sizeof(errWhy));
          } else if (!shaBytesToHex(hash, 32).equalsIgnoreCase(expectSha)) {
            Update.abort();
            strlcpy(errWhy, "sha256_mismatch", sizeof(errWhy));
          } else if (!Update.end(true)) {
            strlcpy(errWhy, "end", sizeof(errWhy));
          } else {
            ok = true;
          }
        }
      }
      http.end();
    }
    client.stop();
  } // Giải phóng hoàn toàn bộ nhớ TLS HTTPS trước khi nối lại MQTT

  if (!ok) {
    Serial.printf("[OTA] Loi: %s | Free Heap: %u\n", errWhy, ESP.getFreeHeap());
    ledOtaFail();
    esp_task_wdt_reset();
    if (WiFi.status() == WL_CONNECTED &&
        mqtt.connect(sysState.devId, MQTT_USER, MQTT_PASS,
                     topicStatus.c_str(), 1, true, "{\"state\":\"offline\"}")) {
      sysState.mqttConnected = true;
      mqtt.subscribe(topicCmdOta.c_str(), 1);
      mqtt.subscribe((topicCmdIrPrefix + "#").c_str(), 1);
      mqttPublishStatus("ota_failed", errWhy);
    }
    esp_task_wdt_reset();
    delay(400);
    sysState.otaInProgress = false;
    ledSetNormalMode();
    return;
  }

  ledOtaSuccess();
  Serial.println("[OTA] Hoan tat 100%! Dang bao Node-RED va khoi dong lai...");
  esp_task_wdt_reset();
  if (WiFi.status() == WL_CONNECTED &&
      mqtt.connect(sysState.devId, MQTT_USER, MQTT_PASS,
                   topicStatus.c_str(), 1, true, "{\"state\":\"offline\"}")) {
    mqttPublishStatus("ota_ok_rebooting");
    delay(200);
    mqtt.disconnect();
    netClient.stop();
  }
  WiFi.disconnect(true);
  delay(100);
  ESP.restart();
}

// =========================================================================
// 4. BỘ ĐỊNH TUYẾN LỆNH MQTT (TƯƠNG THÍCH NODE-RED CŨ + FULL WEB UI SYNC)
// =========================================================================
inline void onMqttMessage(char* topic, byte* payload, unsigned int len) {
  String topStr(topic);
  JsonDocument d;
  if (deserializeJson(d, payload, len)) {
    Serial.println("[MQTT] Loi parse JSON!");
    return;
  }

  // 1. Lệnh OTA: ir/<devId>/cmd/ota
  if (topStr == topicCmdOta) {
    const char* url = d["url"] | "";
    const char* ver = d["version"] | "";
    bool force      = d["force"] | false;
    String sha      = String((const char*)(d["sha256"] | ""));
    sha.replace("sha256:", "");
    sha.trim();

    if (!*url || strncmp(url, "https://", 8) != 0) { mqttPublishStatus("ota_rejected", "url"); return; }
    if (sha.length() != 64) { mqttPublishStatus("ota_rejected", "sha256"); return; }
    if (!force && *ver && String(ver) == FW_VERSION) { mqttPublishStatus("ota_skipped", "same_version"); return; }

    otaTargetUrl   = url;
    otaTargetSha   = sha;
    otaTriggerFlag = true;
    Serial.println("[OTA] Nhan lenh FOTA hop le, chuan bi nap...");
    return;
  }

  // 2. Lệnh IR & Đồng bộ Dashboard: ir/<devId>/cmd/ir/<action>
  if (topStr.startsWith(topicCmdIrPrefix)) {
    String subAction = topStr.substring(topicCmdIrPrefix.length());

    if (subAction == "slot") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      uint8_t b = (uint8_t)(d["b"] | 0) % SLOTS;
      IRCmdMessage m = {CMD_SEND_SLOT, p, b, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "profile") {
      uint8_t p = (uint8_t)(d["p"] | 0) % max((uint8_t)1, sysState.profileCount);
      IRCmdMessage m = {CMD_SET_PROFILE, p, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "profile_add") {
      const char* name = d["name"] | "";
      addProfileSafe(name);
    }
    else if (subAction == "profile_rename") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile);
      const char* name = d["name"] | "";
      renameProfileSafe(p, name);
    }
    else if (subAction == "profile_delete") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile);
      deleteProfileSafe(p);
    }
    else if (subAction == "btn_rename") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile);
      uint8_t b = (uint8_t)(d["b"] | 0);
      const char* name = d["name"] | "";
      renameButtonSafe(p, b, name);
    }
    else if (subAction == "send") {
      const char* protoStr = d["protocol"] | "NEC";
      decode_type_t pType  = strToDecodeType(protoStr);
      uint16_t bits        = d["bits"] | 32;
      uint8_t repeat       = d["repeat"] | 0;
      uint64_t code = 0;
      if (d["value"].is<const char*>()) code = strtoull(d["value"].as<const char*>(), nullptr, 0);
      else code = d["value"].as<uint64_t>();

      IRCmdMessage m = {CMD_SEND_DIRECT, 0, 0, repeat, pType, code, bits, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "raw") {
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
    }
    else if (subAction == "learn") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      uint8_t b = (uint8_t)(d["b"] | 0) % SLOTS;
      IRCmdMessage m = {CMD_LEARN_SLOT, p, b, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "del") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      uint8_t b = (uint8_t)(d["b"] | 0) % SLOTS;
      IRCmdMessage m = {CMD_DELETE_SLOT, p, b, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "stop_learn" || subAction == "scan_stop") {
      IRCmdMessage m = {CMD_STOP_ALL, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "scan_start") {
      uint8_t cat = (uint8_t)(d["cat"] | 1) % 4;
      IRCmdMessage m = {CMD_SCAN_START, 0, 0, cat, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "scan_prev") {
      IRCmdMessage m = {CMD_SCAN_PREV, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "scan_next") {
      IRCmdMessage m = {CMD_SCAN_NEXT, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "scan_test") {
      uint8_t id = (uint8_t)(d["id"] | 255);
      IRCmdMessage m = {CMD_SCAN_TEST, 0, 0, id, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "scan_save") {
      uint8_t p  = (uint8_t)(d["p"]  | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      uint8_t b  = (uint8_t)(d["b"]  | 0) % SLOTS;
      uint8_t id = (uint8_t)(d["id"] | 255);
      IRCmdMessage m = {CMD_SCAN_SAVE, p, b, id, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "scan_apply") {
      uint8_t p  = (uint8_t)(d["p"]  | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      uint8_t id = (uint8_t)(d["id"] | 255);
      IRCmdMessage m = {CMD_SCAN_APPLY_ALL, p, 0, id, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "func") {
      if (sysState.scanning || sysState.learning || sysState.detectingAc) {
        IRCmdMessage m = {CMD_STOP_ALL, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
        enqueueIRCommand(m);
      } else {
        IRCmdMessage m = {CMD_NEXT_PROFILE, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
        enqueueIRCommand(m);
      }
    }
    else if (subAction == "led_toggle") {
      toggleLedSafe();
    }
    else if (subAction == "wifi_set") {
      const char* ssid = d["ssid"] | "";
      const char* pass = d["pass"] | "";
      if (strlen(ssid) > 0) saveWifiSafe(ssid, pass);
    }
    else if (subAction == "wifi_clear") {
      clearWifiSafe();
    }
    else if (subAction == "dev_rename") {
      renameDeviceSafe(d["name"] | "");
      if (mqtt.connected()) mqttPublishStatus("online", sysState.devName);
    }
    else if (subAction == "ac") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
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
    }
    else if (subAction == "ac_detect") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      IRCmdMessage m = {CMD_AC_DETECT_START, p, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "ac_variant") {
      uint8_t p = (uint8_t)(d["p"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      IRCmdMessage m = {CMD_AC_CYCLE_VARIANT, p, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(m);
    }
    else if (subAction == "get_state") {
      mqttPublishUnivList();
      markStateDirty();
    }
  }
}

// =========================================================================
// 5. QUẢN LÝ CHUYỂN ĐỔI MẠNG KÉP (STA + MQTT <-> AP FALLBACK)
// =========================================================================
inline void startApFallback(const char* reason) {
  if (sysState.apActive) return;
  WiFi.mode(strlen(sysState.savedSsid) > 0 ? WIFI_AP_STA : WIFI_AP);
  WiFi.setSleep(false);
  WiFi.softAP(apSsid, AP_SSID_PASS);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  sysState.apActive   = true;
  sysState.stateDirty = true;
  Serial.printf("[WiFi AP] DA BAT PHAT WIFI (%s) -> SSID='%s' IP=%s\n",
                reason, apSsid, WiFi.softAPIP().toString().c_str());
}

inline void stopApFallback() {
  if (!sysState.apActive) return;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  sysState.apActive   = false;
  sysState.stateDirty = true;
  Serial.println("[WiFi AP] MQTT da Online on dinh -> DA TAT PHAT WIFI AP!");
}

inline void networkSystemInit() {
  // Tạo Device ID chuẩn theo EFUSE MAC + SSID AP riêng từng mạch để triển khai nhiều mạch cạnh nhau
  char id[13];
  snprintf(id, sizeof(id), "%012llX", (unsigned long long)ESP.getEfuseMac());
  String devIdStr = String("irb-") + id;
  strlcpy(sysState.devId, devIdStr.c_str(), sizeof(sysState.devId));
  snprintf(apSsid, sizeof(apSsid), "SmartIR-%s", id + 8);
  lastDhtReadMs = millis() - (DHT_READ_INTERVAL_MS - 1500UL - (esp_random() % 2000UL));

  topicStatus      = "ir/" + devIdStr + "/status";
  topicSensor      = "ir/" + devIdStr + "/dht";
  topicIrLearned   = "ir/" + devIdStr + "/learned";
  topicState       = "ir/" + devIdStr + "/state";
  topicUniv        = "ir/" + devIdStr + "/univ";
  topicCmdOta      = "ir/" + devIdStr + "/cmd/ota";
  topicCmdIrPrefix = "ir/" + devIdStr + "/cmd/ir/";

  Serial.printf("[System] Device ID: %s | FW: %s\n", sysState.devId, FW_VERSION);

  // Kiểm tra trạng thái Rollback OTA
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
      st == ESP_OTA_IMG_PENDING_VERIFY) {
    otaPendingVerify = true;
    Serial.println("[OTA] Firmware moi dang cho xac nhan (Rollback timeout 180s)...");
  }

  dht.begin();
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

  if (strlen(sysState.savedSsid) > 0) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(sysState.savedSsid, sysState.savedPass);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
    disconnectStartMs = millis();
    lastWifiAttemptMs = millis();
    sysState.apActive = false;
    Serial.printf("[WiFi STA] Uu tien ket noi WiFi '%s'...\n", sysState.savedSsid);
  } else {
    startApFallback("Chua luu WiFi");
  }
}

inline void networkSystemLoop() {
  uint32_t now = millis();

  // 1. Kiểm tra Auto Rollback nếu firmware mới bị lỗi không lên được MQTT trong 180s
  if (otaPendingVerify && now > ROLLBACK_TIMEOUT_MS) {
    Serial.println("[OTA] Qua 180s khong ket noi duoc MQTT -> Tu dong Rollback!");
    ledRollbackAlert();
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }

  // 2. Thực thi OTA nếu có lệnh
  if (otaTriggerFlag && mqtt.connected()) {
    otaTriggerFlag = false;
    executeOtaUpdate(otaTargetUrl, otaTargetSha);
  }

  // 3. Nếu người dùng vừa bấm giữ N5 3s -> Ép bật AP ngay
  if (manualApActive && (now - manualApStartMs >= MANUAL_AP_HOLD_MS)) {
    manualApActive = false;
  }
  if (sysState.forceApMode) {
    sysState.forceApMode = false;
    manualApActive  = true;
    manualApStartMs = now;
    startApFallback("Nhan giu nut N5 3s");
  }

  // 3b. Nếu người dùng vừa yêu cầu xóa WiFi -> Ngắt STA/MQTT hoàn toàn và giữ AP Local
  if (sysState.forceClearWifi) {
    sysState.forceClearWifi = false;
    manualApActive = false;
    if (mqtt.connected()) mqtt.disconnect();
    netClient.stop();
    WiFi.disconnect(true);
    sysState.wifiConnected = false;
    sysState.mqttConnected = false;
    sysState.staIp[0] = '\0';
    WiFi.mode(WIFI_AP);
    WiFi.setSleep(false);
    WiFi.softAP(apSsid, AP_SSID_PASS);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
    sysState.apActive   = true;
    sysState.stateDirty = true;
    Serial.println("[WiFi AP] Da xoa WiFi -> Chuyen han sang AP Local!");
  }

  // 4. Nếu người dùng vừa lưu WiFi mới trên Web UI -> Thử kết nối STA ngay
  if (sysState.forceReconnectWifi) {
    sysState.forceReconnectWifi = false;
    if (mqtt.connected()) mqtt.disconnect();
    netClient.stop();
    WiFi.mode(sysState.apActive ? WIFI_AP_STA : WIFI_STA);
    WiFi.begin(sysState.savedSsid, sysState.savedPass);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
    disconnectStartMs = now;
    lastWifiAttemptMs = now;
    mqttBackoffMs     = 3000;
    Serial.printf("[WiFi STA] Thu ket noi WiFi moi '%s'...\n", sysState.savedSsid);
  }

  // 5. Cập nhật trạng thái WiFi STA
  bool wifiOk = (strlen(sysState.savedSsid) > 0 && WiFi.status() == WL_CONNECTED);
  if (wifiOk != sysState.wifiConnected) sysState.stateDirty = true;
  sysState.wifiConnected = wifiOk;
  if (wifiOk) {
    strlcpy(sysState.staIp, WiFi.localIP().toString().c_str(), sizeof(sysState.staIp));
  } else {
    sysState.staIp[0] = '\0';
    bool apClientBusy = sysState.apActive && (manualApActive || WiFi.softAPgetStationNum() > 0);
    uint32_t retryInterval = apClientBusy ? WIFI_RETRY_AP_MS : WIFI_RETRY_INTERVAL_MS;
    if (strlen(sysState.savedSsid) > 0 && (now - lastWifiAttemptMs >= retryInterval)) {
      lastWifiAttemptMs = now;
      Serial.printf("[WiFi STA] Dang thu ket noi lai '%s'...\n", sysState.savedSsid);
      if (!apClientBusy) WiFi.disconnect();
      WiFi.begin(sysState.savedSsid, sysState.savedPass);
      WiFi.setTxPower(WIFI_POWER_8_5dBm);
    }
  }

  // 6. Quản lý MQTT TLS (EMQX Serverless 8883)
  if (wifiOk) {
    if (!mqtt.connected()) {
      if (sysState.mqttConnected) sysState.stateDirty = true;
      sysState.mqttConnected = false;
      if (now - lastMqttAttemptMs >= mqttBackoffMs) {
        lastMqttAttemptMs = now;
        Serial.println("[MQTT] Dang ket noi MQTTS TLS...");
        esp_task_wdt_reset();
        bool connOk = mqtt.connect(sysState.devId, MQTT_USER, MQTT_PASS,
                                   topicStatus.c_str(), 1, true, "{\"state\":\"offline\"}");
        esp_task_wdt_reset();
        if (connOk) {
          mqttBackoffMs = 3000;
          sysState.mqttConnected = true;
          mqtt.subscribe(topicCmdOta.c_str(), 1);
          String irPattern = topicCmdIrPrefix + "#";
          mqtt.subscribe(irPattern.c_str(), 1);
          Serial.println("[MQTT] >>> KET NOI THANH CONG! <<<");
          mqttPublishStatus("online");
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

  // 7. Logic Chuyển đổi Dual-Mode: Chỉ phát WiFi AP khi mất WiFi hoặc mất MQTT!
  if (sysState.mqttConnected) {
    disconnectStartMs = now;
    if (sysState.apActive && !manualApActive) {
      stopApFallback();
    }
  } else {
    if (!sysState.apActive && (now - disconnectStartMs >= FALLBACK_TIMEOUT_MS)) {
      startApFallback(wifiOk ? "Mat ket noi MQTT" : "Khong co WiFi");
    }
  }

  // 8. Đọc cảm biến DHT11 định kỳ 10 giây (tránh chạy khi đang thu/phát IR hoặc OTA)
  bool irBusy = (sysState.learning || sysState.detectingAc || sysState.scanning || sysState.otaInProgress);
  if (!irBusy && (now - lastDhtReadMs >= DHT_READ_INTERVAL_MS)) {
    lastDhtReadMs = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      sysState.temp       = t;
      sysState.hum        = h;
      sysState.dhtValid   = true;
      sysState.stateDirty = true;
      Serial.printf("[DHT11] Nhiet do: %.1f C | Do am: %.1f %%\n", t, h);
      mqttPublishDHT(t, h);
    } else {
      sysState.dhtValid = false;
    }
  }
}
