#pragma once
#include <Arduino.h>

void otaInit();
void otaConfirmFirmware();
void otaRequestUpdate(const String& url, const String& expectSha);
void otaLoop(uint32_t now);
