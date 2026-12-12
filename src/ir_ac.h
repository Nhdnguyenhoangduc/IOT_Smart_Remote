#pragma once
#include <Arduino.h>
#include <IRremoteESP8266.h>
#include <IRac.h>
#include "app_state.h"

const char* acModeLabel(uint8_t m);
const char* acFanLabel(uint8_t f);
const char* acSwingVLabel(uint8_t s);

stdAc::opmode_t acModeFromCode(uint8_t c);
uint8_t acCodeFromMode(stdAc::opmode_t m);
stdAc::fanspeed_t acFanFromCode(uint8_t c);
uint8_t acCodeFromFan(stdAc::fanspeed_t f);
stdAc::swingv_t acSwingVFromCode(uint8_t c);
uint8_t acCodeFromSwingV(stdAc::swingv_t v);

bool acSupportsHalfDeg(decode_type_t p);
float acRoundTemp(float t, decode_type_t p);
bool acSupportsFeature(decode_type_t p, int16_t model, const char* feat);
void acInitDefaultState(AcState& st, decode_type_t proto, int16_t model = -1, bool powerOn = true);

int acProtoIdxInList(const char* ds, decode_type_t t);
int acCountProtoInList(const char* ds);
decode_type_t acProtoAtInList(const char* ds, int targetIdx);
const char* acGroupForName(const char* profName);
const char* acGroupForProto(decode_type_t t);
const char* acGroupForProfile(const ProfileMeta& pm);
void acFindBrandNameForProto(decode_type_t t, char* out, size_t maxLen);

void formatTempShort(float t, char* out, size_t maxLen);
void formatAcStatusLine(const char* profName, const AcState& st, char* out, size_t maxLen);

void fillStdAcState(const AcState& s, stdAc::state_t& out);
bool sendAcFromState(const AcState& cur, const AcState* prev = nullptr);
void sendStatefulAcSimple(decode_type_t proto, bool on);

void queueAcUpdate(uint8_t profile, int8_t power, float temp, int8_t mode, int8_t fan,
                   int8_t swingv, int8_t turbo, int8_t quiet, int8_t econo, int8_t sleep,
                   bool immediate = false);
void processAcPendingBatch();
void applyAcProtocolToProfile(uint8_t p, decode_type_t proto, int16_t model,
                              const AcState* customState, const char* brandLabel);
