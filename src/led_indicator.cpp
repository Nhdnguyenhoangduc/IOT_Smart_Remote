#include "led_indicator.h"
#include "version.h"
#include "app_state.h"

static LedMode currentMode = LED_MODE_NORMAL;
static int currentOtaPct   = -1;
static bool ledEnabled     = true;

static int getVersionPatch() {
  String v = FW_VERSION;
  int last = v.lastIndexOf('.');
  return (last >= 0) ? v.substring(last + 1).toInt() : 1;
}

void ledSetColor(uint8_t r, uint8_t g, uint8_t b) {
  neopixelWrite(PIN_RGB_LED, r, g, b);
}

void ledSetOff() {
  neopixelWrite(PIN_RGB_LED, 0, 0, 0);
}

void ledSetNormalMode() {
  currentMode   = LED_MODE_NORMAL;
  currentOtaPct = -1;
  if (!ledEnabled) ledSetOff();
}

void ledSetEnabled(bool en) {
  ledEnabled = en;
}

bool ledIsEnabled() {
  return ledEnabled;
}

void ledInit() {
  ledSetColor(80, 0, 0); delay(150);
  ledSetColor(0, 80, 0); delay(150);
  ledSetColor(0, 0, 80); delay(150);
  ledSetOff();
  currentMode = LED_MODE_NORMAL;
}

void ledSetOtaProgress(int pct) {
  currentMode = LED_MODE_OTA_PROGRESS;
  if (pct != currentOtaPct) {
    currentOtaPct = pct;
    uint8_t bri = (uint8_t)map(constrain(pct, 0, 100), 0, 100, 10, 255);
    ledSetColor(0, (uint8_t)((bri * 3) / 4), bri);
  }
}

void ledOtaSuccess() {
  currentMode = LED_MODE_OTA_SUCCESS;
  ledSetColor(0, 255, 0);
}

void ledOtaFail() {
  currentMode = LED_MODE_OTA_FAILED;
  ledSetColor(200, 0, 0);
}

void ledRollbackAlert() {
  for (int i = 0; i < 6; i++) {
    if (i % 2) ledSetColor(120, 0, 0); else ledSetOff();
    delay(200);
  }
}

static void blinkSolid(uint8_t r, uint8_t g, uint8_t b, uint16_t onMs, uint16_t offMs) {
  static uint32_t t = 0;
  static bool on = false;
  uint16_t waitMs = on ? onMs : offMs;
  if (millis() - t < waitMs) return;
  t = millis();
  on = !on;
  if (on) ledSetColor(r, g, b);
  else ledSetOff();
}

static void patternTriColor() {
  static uint32_t t = 0;
  static uint8_t phase = 0;
  if (millis() - t < 400) return;
  t = millis();
  if (phase == 0)      ledSetColor(120, 100, 0);   // Vang
  else if (phase == 1) ledSetColor(140, 20, 90);   // Hong
  else                 ledSetColor(100, 100, 100); // Trang
  phase = (phase + 1) % 3;
}

void ledLoop() {
  if (!ledEnabled || currentMode != LED_MODE_NORMAL) return;

  switch (getVersionPatch()) {
    case 1:  blinkSolid(120, 100, 0, 500, 500);   break; // 1.0.1: Nhay Vang
    case 2:  blinkSolid(140, 20, 90, 500, 500);   break; // 1.0.2: Nhay Hong
    case 3:  blinkSolid(100, 100, 100, 500, 500); break; // 1.0.3: Nhay Trang
    case 4:  blinkSolid(80, 130, 0, 100, 250);    break; // 1.0.4: Chop Vang chanh nhanh
    case 5:  patternTriColor();                   break; // 1.0.5: Doi 3 mau Vang-Hong-Trang
    default: blinkSolid(120, 100, 0, 500, 500);   break;
  }
}

void ledServiceTick() {
  if (sysState.otaInProgress) return;

  static uint32_t lastLedBeat = 0;
  static bool learnBlink      = false;
  static bool prevLedOn       = true;

  if (!ledIsEnabled()) {
    if (prevLedOn) {
      prevLedOn = false;
      ledSetOff();
    }
    if (ledQueue) xQueueReset(ledQueue);
    return;
  }

  prevLedOn = true;
  LedEvent ledEv;
  if (ledQueue && xQueueReceive(ledQueue, &ledEv, 0) == pdTRUE) {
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
}
