#pragma once
#include <Arduino.h>
#include "app_state.h"

String getSlotPath(uint8_t p, uint8_t b);
const char* getCurBtnName(uint8_t p, uint8_t slot);
void formatSigDesc(const Sig& s, char* out, size_t maxLen);

bool loadSlotFromFS(uint8_t p, uint8_t b, Sig& s);
void saveSlotToFS(uint8_t profile, uint8_t slot, const Sig& sig);

void refreshAcSlotDesc(uint8_t p);
void refreshAllSlotCache();
void initDefaultProfileSlot(uint8_t idx, const char* customName = nullptr);

bool saveProfilesMetadata();
void loadProfilesMetadata();
void storageLoadAll();

bool buildStateJson(String& out);

bool addProfileSafe(const char* newName, String* outErr = nullptr);
void renameProfileSafe(uint8_t p, const char* newName);
void deleteProfileSafe(uint8_t p);
void renameButtonSafe(uint8_t p, uint8_t s, const char* newName);
bool toggleLedSafe();
void renameDeviceSafe(const char* newName);
void saveWifiSafe(const char* ssid, const char* pass);
void clearWifiSafe();
