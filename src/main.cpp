#include <Arduino.h>
#include <LittleFS.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include "config.h"
#include "version.h"
#include "app_state.h"
#include "led_indicator.h"
#include "storage_manager.h"
#include "ir_controller.h"
#include "button_manager.h"
#include "dht_sensor.h"
#include "ota_manager.h"
#include "network_manager.h"
#include "web_server.h"
#include "app_tasks.h"

void setup() {
  appStateInit();
  irInitHardware();
  ledInit();

  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0 < 1500)) delay(10);

  Serial.printf("\n[BOOT] Universal Smart Remote v%s (EMQX TLS | RESET=%s)\n",
                FW_VERSION, appResetReasonStr(esp_reset_reason()));

  esp_task_wdt_init(25, true);

  if (!LittleFS.begin(true)) {
    Serial.println("[LittleFS] Loi mount he thong tap tin!");
  }
  storageLoadAll();
  ledSetEnabled(sysState.debugLedEnabled);
  if (!sysState.debugLedEnabled) ledSetOff();

  otaInit();
  dhtInit();
  networkInit();
  webServerInit();
  Serial.println("[Web UI] ESPAsyncWebServer da san sang tren cong 80!");

  buttonsInit();
  appTasksStart();
}

void loop() {
  vTaskDelete(NULL);
}
