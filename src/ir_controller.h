#pragma once
#include <Arduino.h>
#include <IRac.h>
#include "app_state.h"

extern IRac irac;

void safeTxLow();
bool pauseRxIfActive();
void resumeRxIfNeeded(bool was);

void irInitHardware();
void transmitUnivCode(int idx);
void sendSlotNow(uint8_t p, uint8_t b);
void stopRxHardware();
void startLearnMode(uint8_t p, uint8_t b);
void stopLearnMode();
void startAcDetectMode(uint8_t p);

void processIRCommand(const IRCmdMessage& msg);
void irStateMachineTick();
