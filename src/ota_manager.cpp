#include "ota_manager.h"
#include "config.h"
#include "app_state.h"
#include "led_indicator.h"
#include "network_manager.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include "mbedtls/sha256.h"
#include "esp_ota_ops.h"
#include "esp_task_wdt.h"

extern "C" bool verifyRollbackLater() { return true; }

static bool   otaPendingVerify = false;
static bool   otaTriggerFlag   = false;
static String otaTargetUrl;
static String otaTargetSha;

static String shaBytesToHex(const uint8_t* h, size_t n) {
  static const char* d = "0123456789abcdef";
  String s;
  for (size_t i = 0; i < n; i++) {
    s += d[h[i] >> 4];
    s += d[h[i] & 15];
  }
  return s;
}

static bool runHttpsOtaAttempt(const String& url, const String& expectSha, bool keepMqtt,
                               char* errWhy, size_t errLen, int* outWritten) {
  errWhy[0] = '\0';
  if (outWritten) *outWritten = 0;

  if (!keepMqtt) {
    networkDisconnectForOta();
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  Serial.printf("[OTA] Free Heap truoc HTTPS (keepMqtt=%d): %u (MaxAlloc=%u)\n",
                keepMqtt ? 1 : 0, ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  bool ok = false;
  WiFiClientSecure client;
  client.setInsecure(); // Doi chieu toan ven bang SHA-256 ben duoi
  client.setHandshakeTimeout(10);
  client.setTimeout(15);

  HTTPClient http;
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  http.useHTTP10(true);
  http.setTimeout(15000);

  esp_task_wdt_reset();
  if (!http.begin(client, url)) {
    strlcpy(errWhy, "begin", errLen);
  } else {
    int code = http.GET();
    esp_task_wdt_reset();
    if (code != HTTP_CODE_OK) {
      snprintf(errWhy, errLen, "http_%d", code);
    } else {
      int total = http.getSize();
      if (total <= 0 || !Update.begin(total)) {
        strlcpy(errWhy, "size_or_space", errLen);
      } else {
        mbedtls_sha256_context ctx;
        mbedtls_sha256_init(&ctx);
        mbedtls_sha256_starts_ret(&ctx, 0);

        WiFiClient* stream = http.getStreamPtr();
        uint8_t buf[512];
        int written = 0, lastLogPct = -10, lastMqttPct = 0;
        uint32_t lastData = millis(), lastPump = millis();
        bool timedOut = false, writeErr = false;

        ledSetOtaProgress(0);
        if (keepMqtt) {
          mqttPublishStatusEx("ota_progress", "", 0, false);
          networkPumpMqtt();
        }

        while (written < total) {
          esp_task_wdt_reset();
          uint32_t now = millis();
          if (keepMqtt && (now - lastPump >= 1000UL)) {
            lastPump = now;
            networkPumpMqtt();
          }

          size_t avail = stream->available();
          if (avail) {
            int n = stream->readBytes(buf, min(avail, sizeof(buf)));
            mbedtls_sha256_update_ret(&ctx, buf, n);
            if (Update.write(buf, n) != (size_t)n) {
              writeErr = true;
              break;
            }
            written += n;
            if (outWritten) *outWritten = written;
            lastData = now;

            int pct = (int)((int64_t)written * 100 / total);
            sysState.otaPct = pct;
            ledSetOtaProgress(pct);

            if (keepMqtt && (pct >= lastMqttPct + 5 || pct == 100)) {
              lastMqttPct = pct;
              mqttPublishStatusEx("ota_progress", "", pct, false);
              networkPumpMqtt();
            }
            if (pct >= lastLogPct + 10) {
              lastLogPct = pct;
              Serial.printf("[OTA] %d%% (Heap=%u)\n", pct, ESP.getFreeHeap());
            }
          } else {
            if (now - lastData > 20000UL) {
              timedOut = true;
              break;
            }
            if (!http.connected()) break;
            vTaskDelay(pdMS_TO_TICKS(1));
          }
        }

        esp_task_wdt_reset();
        uint8_t hash[32];
        mbedtls_sha256_finish_ret(&ctx, hash);
        mbedtls_sha256_free(&ctx);

        if (writeErr) {
          Update.abort();
          strlcpy(errWhy, "write_failed", errLen);
        } else if (timedOut) {
          Update.abort();
          strlcpy(errWhy, "timeout", errLen);
        } else if (written != total) {
          Update.abort();
          strlcpy(errWhy, "incomplete", errLen);
        } else {
          if (keepMqtt) {
            mqttPublishStatusEx("ota_verifying", "", 100, false);
            networkPumpMqtt();
          }
          if (!shaBytesToHex(hash, 32).equalsIgnoreCase(expectSha)) {
            Update.abort();
            strlcpy(errWhy, "sha256_mismatch", errLen);
          } else if (!Update.end(true)) {
            strlcpy(errWhy, "end", errLen);
          } else {
            ok = true;
          }
        }
      }
    }
    http.end();
  }
  client.stop();
  return ok;
}

static void executeOtaUpdate(const String& url, const String& expectSha) {
  Serial.printf("[OTA] Bat dau tai firmware: %s\n", url.c_str());
  sysState.otaInProgress = true;
  sysState.otaPct = 0;

  networkStopApForOta();
  mqttPublishStatusEx("ota_start", "", 0, false);
  networkPumpMqtt();
  delay(80);

  // Giu MQTT TLS trong luc tai de gui % realtime neu du RAM; thieu RAM se tu dong thu lai khi ngat MQTT
  bool keepMqtt = (ESP.getFreeHeap() >= 90000 && ESP.getMaxAllocHeap() >= 55000);
  char errWhy[24] = "";
  int written = 0;

  bool ok = runHttpsOtaAttempt(url, expectSha, keepMqtt, errWhy, sizeof(errWhy), &written);
  if (!ok && keepMqtt && written == 0 &&
      (strncmp(errWhy, "begin", 5) == 0 || strncmp(errWhy, "http_-", 6) == 0)) {
    Serial.printf("[OTA] Thu lai sau khi giai phong MQTT TLS (loi truoc: %s)...\n", errWhy);
    vTaskDelay(pdMS_TO_TICKS(150));
    ok = runHttpsOtaAttempt(url, expectSha, false, errWhy, sizeof(errWhy), &written);
  }

  if (!ok) {
    Serial.printf("[OTA] Loi: %s | Free Heap: %u\n", errWhy, ESP.getFreeHeap());
    ledOtaFail();
    esp_task_wdt_reset();
    if (!networkIsMqttConnected() && WiFi.status() == WL_CONNECTED) {
      networkReconnectMqtt();
    }
    if (networkIsMqttConnected()) {
      mqttPublishStatusEx("ota_failed", errWhy, sysState.otaPct, false);
      networkPumpMqtt();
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
  if (networkIsMqttConnected()) {
    mqttPublishStatusEx("ota_ok_rebooting", "", 100, false);
    networkPumpMqtt();
    delay(200);
    networkDisconnectForOta();
  } else {
    networkFinishOtaRebootReport();
  }
  WiFi.disconnect(true);
  delay(100);
  ESP.restart();
}

void otaInit() {
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
      st == ESP_OTA_IMG_PENDING_VERIFY) {
    otaPendingVerify = true;
    Serial.println("[OTA] Firmware moi dang cho xac nhan (Rollback timeout 180s)...");
  }
}

void otaConfirmFirmware() {
  if (otaPendingVerify) {
    esp_ota_mark_app_valid_cancel_rollback();
    otaPendingVerify = false;
    Serial.println("[OTA] >>> DA XAC NHAN FIRMWARE MOI (HUY ROLLBACK THANH CONG) <<<");
  }
}

void otaRequestUpdate(const String& url, const String& expectSha) {
  otaTargetUrl   = url;
  otaTargetSha   = expectSha;
  otaTriggerFlag = true;
}

void otaLoop(uint32_t now) {
  if (otaPendingVerify && now > ROLLBACK_TIMEOUT_MS) {
    Serial.println("[OTA] Qua 180s khong ket noi duoc MQTT -> Tu dong Rollback!");
    ledRollbackAlert();
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }

  if (otaTriggerFlag && networkIsMqttConnected()) {
    otaTriggerFlag = false;
    executeOtaUpdate(otaTargetUrl, otaTargetSha);
  }
}
