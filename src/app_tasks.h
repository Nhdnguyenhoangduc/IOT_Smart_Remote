#pragma once
#include <Arduino.h>
#include <esp_system.h>

const char* appResetReasonStr(esp_reset_reason_t r);
void appTasksStart();
