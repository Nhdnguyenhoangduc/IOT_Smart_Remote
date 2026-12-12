#pragma once
#include <Arduino.h>
#include "app_state.h"

void networkInit();
void networkLoop();

bool networkIsMqttConnected();
void networkStopApForOta();
void networkDisconnectForOta();
void networkPumpMqtt();
bool networkReconnectMqtt();
void networkFinishOtaRebootReport();

void mqttPublishStatus(const char* state, const char* extra = "");
void mqttPublishStatusEx(const char* state, const char* extra = "", int otaPct = -1, bool retained = true);
void mqttPublishDHT(float t, float h);
void mqttPublishLearnedSig(const Sig& s);
void mqttPublishFullState();
void mqttPublishUnivList();
