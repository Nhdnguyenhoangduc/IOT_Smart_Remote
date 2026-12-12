#include "app_tasks.h"
#include "config.h"
#include "app_state.h"
#include "led_indicator.h"
#include "storage_manager.h"
#include "ir_controller.h"
#include "button_manager.h"
#include "network_manager.h"
#include <esp_task_wdt.h>

const char* appResetReasonStr(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_SW:        return "SW_RESET";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    default:                return "OTHER";
  }
}

static void irControlTask(void* pvParameters) {
  esp_task_wdt_add(NULL);
  IRCmdMessage cmd;
  for (;;) {
    esp_task_wdt_reset();

    if (sysState.otaInProgress) {
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }

    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));

    buttonsTick();

    while (xQueueReceive(irCmdQueue, &cmd, 0) == pdTRUE) {
      processIRCommand(cmd);
      esp_task_wdt_reset();
    }

    irStateMachineTick();
  }
}

static void systemNetworkTask(void* pvParameters) {
  esp_task_wdt_add(NULL);
  char logBuf[128];
  SaveSlotMsg saveMsg;
  MqttStatusMsg mqttEv;
  uint32_t lastHeartbeat = 0;
  uint32_t lastStateSync = 0;

  for (;;) {
    esp_task_wdt_reset();

    while (xQueueReceive(logQueue, logBuf, 0) == pdTRUE) {
      Serial.println(logBuf);
    }

    while (xQueueReceive(fsSaveQueue, &saveMsg, 0) == pdTRUE) {
      if (saveMsg.sigPtr) {
        saveSlotToFS(saveMsg.profile, saveMsg.slot, *saveMsg.sigPtr);
        mqttPublishLearnedSig(*saveMsg.sigPtr);
        mqttPublishStatus("ir_learned", getCurBtnName(saveMsg.profile, saveMsg.slot));
        markStateDirty();
        delete saveMsg.sigPtr;
      }
      esp_task_wdt_reset();
    }

    if (sysState.profilesDirty && !sysState.otaInProgress &&
        (millis() - sysState.profilesDirtyMs >= 1200UL)) {
      sysState.profilesDirty = false;
      saveProfilesMetadata();
    }

    while (xQueueReceive(mqttEvtQueue, &mqttEv, 0) == pdTRUE) {
      mqttPublishStatus(mqttEv.state, mqttEv.info);
    }

    networkLoop();
    esp_task_wdt_reset();

    if (sysState.stateDirty && sysState.mqttConnected && !sysState.otaInProgress) {
      if (millis() - lastStateSync >= 80) {
        lastStateSync = millis();
        sysState.stateDirty = false;
        mqttPublishFullState();
      }
    }

    ledServiceTick();

    if (millis() - lastHeartbeat >= 10000) {
      lastHeartbeat = millis();
      UBaseType_t irStk  = irTaskHandle  ? uxTaskGetStackHighWaterMark(irTaskHandle)  : 0;
      UBaseType_t netStk = netTaskHandle ? uxTaskGetStackHighWaterMark(netTaskHandle) : 0;
      Serial.printf("[HEARTBEAT] WiFi=%s(%s) | MQTT=%s | AP=%s | Heap=%u (Min=%u) | IR_Stk=%u Net_Stk=%u | BTN=%d%d%d%d%d%d\n",
                    sysState.wifiConnected ? "OK" : "NO", sysState.staIp,
                    sysState.mqttConnected ? "ONLINE" : "OFF",
                    sysState.apActive ? "ON" : "OFF",
                    ESP.getFreeHeap(), ESP.getMinFreeHeap(),
                    (unsigned)irStk, (unsigned)netStk,
                    digitalRead(PIN_BTN_N0), digitalRead(PIN_BTN_N1), digitalRead(PIN_BTN_N2),
                    digitalRead(PIN_BTN_N3), digitalRead(PIN_BTN_N4), digitalRead(PIN_BTN_N5));
    }

    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void appTasksStart() {
  xTaskCreate(irControlTask,     "IR_Ctrl_Task", 8192,  nullptr, 3, &irTaskHandle);
  xTaskCreate(systemNetworkTask, "Sys_Net_Task", 10240, nullptr, 1, &netTaskHandle);
}
