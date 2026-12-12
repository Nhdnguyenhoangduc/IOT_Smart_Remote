#include "app_state.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

QueueHandle_t irCmdQueue    = nullptr;
QueueHandle_t fsSaveQueue   = nullptr;
QueueHandle_t logQueue      = nullptr;
QueueHandle_t ledQueue      = nullptr;
QueueHandle_t mqttEvtQueue  = nullptr;
SemaphoreHandle_t stateMux  = nullptr;
SemaphoreHandle_t fsMux     = nullptr;
TaskHandle_t irTaskHandle   = nullptr;
TaskHandle_t netTaskHandle  = nullptr;

SystemState sysState;
AcPendingUpdate acPending = {};

void appStateInit() {
  memset(&sysState, 0, sizeof(sysState));
  memset(&acPending, 0, sizeof(acPending));
  acPending.temp = NAN;

  sysState.profileCount = 1;
  sysState.lastSentIdx  = -1;
  strlcpy(sysState.statusMsg, "Sẵn sàng sao chép & phát lệnh", sizeof(sysState.statusMsg));

  irCmdQueue   = xQueueCreate(12, sizeof(IRCmdMessage));
  fsSaveQueue  = xQueueCreate(10, sizeof(SaveSlotMsg));
  logQueue     = xQueueCreate(12, 128);
  ledQueue     = xQueueCreate(8,  sizeof(LedEvent));
  mqttEvtQueue = xQueueCreate(8,  sizeof(MqttStatusMsg));
  stateMux     = xSemaphoreCreateMutex();
  fsMux        = xSemaphoreCreateMutex();
}

void markStateDirty() {
  sysState.stateDirty = true;
}

void markProfilesDirty(bool immediate) {
  sysState.profilesDirtyMs = immediate ? (millis() - 2000UL) : millis();
  sysState.profilesDirty   = true;
  sysState.stateDirty      = true;
}

void pushLog(const char* fmt, ...) {
  if (!logQueue) return;
  char buf[128];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  xQueueSend(logQueue, buf, 0);
}

void pushLedEvent(uint8_t r, uint8_t g, uint8_t b, uint8_t count, uint16_t onMs) {
  if (!ledQueue || !sysState.debugLedEnabled) return;
  LedEvent ev = {r, g, b, count, onMs};
  xQueueSend(ledQueue, &ev, 0);
}

void pushMqttEvent(const char* state, const char* info) {
  if (!mqttEvtQueue) return;
  MqttStatusMsg ev;
  strlcpy(ev.state, state, sizeof(ev.state));
  strlcpy(ev.info,  info,  sizeof(ev.info));
  xQueueSend(mqttEvtQueue, &ev, 0);
}

void setStatusMsg(const char* msg, bool ok) {
  if (!stateMux) return;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    strlcpy(sysState.statusMsg, msg, sizeof(sysState.statusMsg));
    sysState.statusOk   = ok;
    sysState.stateDirty = true;
    xSemaphoreGive(stateMux);
  }
}

bool enqueueSaveSlot(uint8_t p, uint8_t b, Sig* sigPtr) {
  if (!sigPtr) return false;
  if (!fsSaveQueue) { delete sigPtr; return false; }
  SaveSlotMsg msg = {p, b, sigPtr};
  if (xQueueSend(fsSaveQueue, &msg, 0) != pdTRUE) {
    delete sigPtr;
    return false;
  }
  return true;
}

bool enqueueIRCommand(const IRCmdMessage& msg) {
  if (!irCmdQueue || xQueueSend(irCmdQueue, &msg, 0) != pdTRUE) {
    if (msg.type == CMD_SEND_RAW && msg.rawPtr) {
      delete[] msg.rawPtr;
    }
    return false;
  }
  return true;
}
