#pragma once
#include <Arduino.h>
#include "config.h"

enum LedMode {
  LED_MODE_NORMAL,
  LED_MODE_OTA_PROGRESS,
  LED_MODE_OTA_SUCCESS,
  LED_MODE_OTA_FAILED,
  LED_MODE_OFF
};

void ledInit();
void ledSetColor(uint8_t r, uint8_t g, uint8_t b);
void ledSetOff();
void ledSetNormalMode();
void ledSetEnabled(bool en);
bool ledIsEnabled();
void ledSetOtaProgress(int pct);
void ledOtaSuccess();
void ledOtaFail();
void ledRollbackAlert();
void ledLoop();
void ledServiceTick();
