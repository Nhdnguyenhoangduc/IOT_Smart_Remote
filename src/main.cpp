#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <OneButton.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <driver/gpio.h>
#include "config.h"
#include "led_indicator.h"
#include "ir_handlers.h"
#include "network_ota_dht.h"
#include "web_server.h"

static const char* resetReasonStr(esp_reset_reason_t r) {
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

// =========================================================================
// 1. KHỞI TẠO 6 NÚT BẤM VẬT LÝ (ONE_BUTTON + NGẮT PHẦN CỨNG ISR)
// =========================================================================
OneButton btnN0;
OneButton btnN1;
OneButton btnN2;
OneButton btnN3;
OneButton btnN4;
OneButton btnN5;

void IRAM_ATTR isrButtonChanged() {
  if (irTaskHandle != nullptr) {
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(irTaskHandle, &xHigherPriorityTaskWoken);
    if (xHigherPriorityTaskWoken) portYIELD_FROM_ISR();
  }
}

static void triggerSlotClick(uint8_t slot) {
  pushLog("[BTN] Click N%d (GPIO %d)", slot, BTN_PINS[slot]);
  if (sysState.scanning || sysState.learning || sysState.detectingAc) {
    IRCmdMessage m = {CMD_STOP_ALL, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
    return;
  }
  IRCmdMessage m = {CMD_SEND_SLOT, sysState.currentProfile, slot, 0, UNKNOWN, 0, 0, nullptr};
  enqueueIRCommand(m);
}

static void triggerSlotHold(uint8_t slot) {
  pushLog("[BTN] Hold N%d (GPIO %d)", slot, BTN_PINS[slot]);
  IRCmdMessage m = {CMD_LEARN_SLOT, sysState.currentProfile, slot, 0, UNKNOWN, 0, 0, nullptr};
  enqueueIRCommand(m);
}

void onN0Click() { triggerSlotClick(0); }
void onN0Hold()  { triggerSlotHold(0);  }

void onN1Click() { triggerSlotClick(1); }
void onN1Hold()  { triggerSlotHold(1);  }

void onN2Click() { triggerSlotClick(2); }
void onN2Hold()  { triggerSlotHold(2);  }

void onN3Click() { triggerSlotClick(3); }
void onN3Hold()  { triggerSlotHold(3);  }

void onN4Click() { triggerSlotClick(4); }
void onN4Hold()  { triggerSlotHold(4);  }

void onN5Click() {
  if (sysState.scanning || sysState.learning || sysState.detectingAc) {
    IRCmdMessage m = {CMD_STOP_ALL, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
    return;
  }
  IRCmdMessage m = {CMD_NEXT_PROFILE, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
  enqueueIRCommand(m);
}

void onN5Hold3s() {
  // Nhấn giữ N5 (GPIO 0) trong 3s -> Ép bật WiFi AP để cấu hình/điều khiển Local
  sysState.forceApMode = true;
  pushLedEvent(0, 120, 120, 4, 70);
  pushMqttEvent("func_held_3s");
  pushLog("[WiFi AP] Nut N5 (GPIO 0) giu 3s -> Ep bat AP Fallback!");
  setStatusMsg("Đã bật chế độ Phát WiFi AP (2 phút)", true);
}

void setupButtons() {
  OneButton* allBtns[NBTN] = {&btnN0, &btnN1, &btnN2, &btnN3, &btnN4, &btnN5};
  for (uint8_t i = 0; i < NBTN; i++) {
    gpio_reset_pin((gpio_num_t)BTN_PINS[i]);
    allBtns[i]->setup(BTN_PINS[i], INPUT_PULLUP, true);
    allBtns[i]->setDebounceMs(25);
    allBtns[i]->setClickMs(250);
    allBtns[i]->setPressMs((i == BTN_FUNC_IDX) ? HOLD_WIFI_MS : HOLD_LEARN_MS);
    allBtns[i]->reset();
  }

  btnN0.attachClick(onN0Click); btnN0.attachLongPressStart(onN0Hold);
  btnN1.attachClick(onN1Click); btnN1.attachLongPressStart(onN1Hold);
  btnN2.attachClick(onN2Click); btnN2.attachLongPressStart(onN2Hold);
  btnN3.attachClick(onN3Click); btnN3.attachLongPressStart(onN3Hold);
  btnN4.attachClick(onN4Click); btnN4.attachLongPressStart(onN4Hold);
  btnN5.attachClick(onN5Click); btnN5.attachLongPressStart(onN5Hold3s);

  for (uint8_t p : BTN_PINS) {
    attachInterrupt(digitalPinToInterrupt(p), isrButtonChanged, CHANGE);
  }

  delay(5);
  Serial.printf("[BTN INIT] N0(G5)=%d N1(G3)=%d N2(G4)=%d N3(G6)=%d N4(G2)=%d N5(G0)=%d\n",
                digitalRead(PIN_BTN_N0), digitalRead(PIN_BTN_N1), digitalRead(PIN_BTN_N2),
                digitalRead(PIN_BTN_N3), digitalRead(PIN_BTN_N4), digitalRead(PIN_BTN_N5));
}

// =========================================================================
// 2. FREERTOS TASK 1 (PRIORITY CAO): XỬ LÝ NGẮT, NÚT BẤM & THU/PHÁT IR
// =========================================================================
void irControlTask(void* pvParameters) {
  esp_task_wdt_add(NULL);
  IRCmdMessage cmd;
  for (;;) {
    esp_task_wdt_reset();

    // Đóng băng IR trong lúc nạp FOTA để giữ Flash ổn định tuyệt đối
    if (sysState.otaInProgress) {
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }

    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));

    btnN0.tick(); btnN1.tick(); btnN2.tick();
    btnN3.tick(); btnN4.tick(); btnN5.tick();

    while (xQueueReceive(irCmdQueue, &cmd, 0) == pdTRUE) {
      processIRCommand(cmd);
      esp_task_wdt_reset();
    }

    irStateMachineTick();
  }
}

// =========================================================================
// 3. FREERTOS TASK 2 (PRIORITY THẤP HƠN): WIFI DUAL-MODE, MQTT, DHT11, FOTA, FS
// =========================================================================
void saveSlotToFS(uint8_t profile, uint8_t slot, const Sig& sig) {
  if (sig.len > MAXRAW) return;
  if (fsMux && xSemaphoreTake(fsMux, pdMS_TO_TICKS(500)) != pdTRUE) {
    Serial.printf("[LittleFS] Timeout fsMux khi ghi slot P%d-%s!\n", profile + 1, getCurBtnName(profile, slot));
    return;
  }
  size_t expectLen = offsetof(Sig, raw) + (size_t)sig.len * sizeof(uint16_t);
  File f = LittleFS.open(getSlotPath(profile, slot), "w");
  size_t written = 0;
  if (f) {
    written = f.write((const uint8_t*)&sig, expectLen);
    f.close();
  }
  if (fsMux) xSemaphoreGive(fsMux);

  if (written == expectLen) {
    Serial.printf("[LittleFS] Da luu xong slot P%d-%s (%uB)!\n",
                  profile + 1, getCurBtnName(profile, slot), (unsigned)written);
  } else {
    Serial.printf("[LittleFS] Loi ghi slot P%d-%s (%u/%u)!\n",
                  profile + 1, getCurBtnName(profile, slot), (unsigned)written, (unsigned)expectLen);
  }
}

void systemNetworkTask(void* pvParameters) {
  esp_task_wdt_add(NULL);
  char logBuf[128];
  SaveSlotMsg saveMsg;
  MqttStatusMsg mqttEv;
  LedEvent ledEv;
  uint32_t lastHeartbeat = 0;
  uint32_t lastLedBeat   = 0;
  uint32_t lastStateSync = 0;
  bool learnBlink        = false;
  bool prevLedOn         = ledIsEnabled();

  for (;;) {
    esp_task_wdt_reset();

    // 1. In log từ Task IR ra Serial
    while (xQueueReceive(logQueue, logBuf, 0) == pdTRUE) {
      Serial.println(logBuf);
    }

    // 2. Lưu slot vừa học vào LittleFS + đồng bộ gửi lên MQTT nếu Online + giải phóng con trỏ Sig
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

    // 2b. Gom ghi metadata Profile (debounced 1.2s)
    if (sysState.profilesDirty && !sysState.otaInProgress &&
        (millis() - sysState.profilesDirtyMs >= 1200UL)) {
      sysState.profilesDirty = false;
      saveProfilesMetadata();
    }

    // 3. Gửi sự kiện trạng thái lên MQTT
    while (xQueueReceive(mqttEvtQueue, &mqttEv, 0) == pdTRUE) {
      mqttPublishStatus(mqttEv.state, mqttEv.info);
    }

    // 4. Vòng lặp Mạng Kép (STA + EMQX MQTT TLS <-> AP Fallback), DHT11 và FOTA
    networkSystemLoop();
    esp_task_wdt_reset();

    // 5. Đồng bộ toàn bộ State lên Node-RED Dashboard khi có thay đổi
    if (sysState.stateDirty && sysState.mqttConnected && !sysState.otaInProgress) {
      if (millis() - lastStateSync >= 80) {
        lastStateSync = millis();
        sysState.stateDirty = false;
        mqttPublishFullState();
      }
    }

    // 6. Điều khiển LED RGB (chỉ Sys_Net_Task thao tác RMT GPIO 10 tránh xung đột)
    if (!sysState.otaInProgress) {
      if (ledIsEnabled()) {
        prevLedOn = true;
        if (xQueueReceive(ledQueue, &ledEv, 0) == pdTRUE) {
          for (uint8_t i = 0; i < ledEv.count; i++) {
            ledSetColor(ledEv.r, ledEv.g, ledEv.b);
            vTaskDelay(pdMS_TO_TICKS(ledEv.onMs));
            ledSetOff();
            if (i + 1 < ledEv.count) vTaskDelay(pdMS_TO_TICKS(70));
          }
          ledSetNormalMode();
        } else if (sysState.learning || sysState.detectingAc) {
          if (millis() - lastLedBeat >= 180) {
            lastLedBeat = millis();
            learnBlink = !learnBlink;
            ledSetColor(learnBlink ? 100 : 0, learnBlink ? 45 : 0, 0);
          }
        } else {
          ledLoop();
        }
      } else {
        if (prevLedOn) {
          prevLedOn = false;
          ledSetOff();
        }
        xQueueReset(ledQueue);
      }
    }

    // 7. Log Heartbeat mỗi 10s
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

// =========================================================================
// 4. SETUP & LOOP CHÍNH
// =========================================================================
void setup() {
  // BƯỚC 1: Khóa GPIO 1 = LOW ngay lập tức chống cháy LED hồng ngoại!
  irInitSystem();
  ledInit();

  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0 < 1500)) delay(10);

  Serial.println("\n=======================================================");
  Serial.printf("   UNIVERSAL SMART REMOTE v%s (EMQX TLS | RESET=%s)\n", FW_VERSION, resetReasonStr(esp_reset_reason()));
  Serial.println("=======================================================");

  esp_task_wdt_init(25, true);

  // BƯỚC 2: Khởi tạo LittleFS & nạp Profiles / Slots / WiFi / LED đã lưu
  if (!LittleFS.begin(true)) {
    Serial.println("[LittleFS] Loi mount he thong tap tin!");
  }
  irLoadInitialData();
  ledSetEnabled(sysState.debugLedEnabled);
  if (!sysState.debugLedEnabled) ledSetOff();

  // BƯỚC 3: Khởi tạo Mạng Kép (EMQX TLS + AP Fallback) & AsyncWebServer
  networkSystemInit();
  initWebServer();
  Serial.println("[Web UI] ESPAsyncWebServer da san sang tren cong 80!");

  // BƯỚC 4: Cài đặt 6 nút bấm vật lý & ngắt ISR
  setupButtons();

  // BƯỚC 5: Khởi tạo 2 FreeRTOS Tasks
  xTaskCreate(irControlTask,     "IR_Ctrl_Task", 8192,  nullptr, 3, &irTaskHandle);
  xTaskCreate(systemNetworkTask, "Sys_Net_Task", 10240, nullptr, 1, &netTaskHandle);
}

void loop() {
  vTaskDelete(NULL);
}
