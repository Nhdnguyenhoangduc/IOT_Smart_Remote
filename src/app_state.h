#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <IRremoteESP8266.h>
#include "config.h"
#include "ir_database.h"

struct Sig {
  uint8_t  type;
  uint16_t bits;
  uint64_t value;
  uint16_t len;
  uint16_t raw[MAXRAW];
};

enum ProfileKind : uint8_t {
  PKIND_GENERIC = 0,
  PKIND_AC      = 1
};

const uint8_t AC_F_TURBO  = 1;
const uint8_t AC_F_QUIET  = 2;
const uint8_t AC_F_ECONO  = 4;
const uint8_t AC_F_LIGHT  = 8;
const uint8_t AC_F_FILTER = 16;
const uint8_t AC_F_CLEAN  = 32;
const uint8_t AC_F_BEEP   = 64;
const uint8_t AC_F_SLEEP  = 128;

struct AcState {
  int16_t proto;
  int16_t model;
  bool    power;
  float   temp;
  uint8_t mode;    // 0=Auto, 1=Cool, 2=Heat, 3=Dry, 4=Fan
  uint8_t fan;     // 0=Auto, 1=Min, 2=Low, 3=Med, 4=High, 5=Max
  uint8_t swingv;  // 0=Off, 1=Auto, 2=Low, 3=Mid, 4=High
  uint8_t flags;
};

struct ProfileMeta {
  char name[28];
  char btnNames[SLOTS][24];
  uint8_t kind;
  AcState ac;
};

struct AcPendingUpdate {
  bool     has;
  uint32_t lastMs;
  uint8_t  profile;
  int8_t   power;
  float    temp;
  int8_t   mode;
  int8_t   fan;
  int8_t   swingv;
  int8_t   turbo;
  int8_t   quiet;
  int8_t   econo;
  int8_t   sleep;
};

enum IRCmdType : uint8_t {
  CMD_NONE = 0,
  CMD_SEND_SLOT,
  CMD_LEARN_SLOT,
  CMD_DELETE_SLOT,
  CMD_SET_PROFILE,
  CMD_NEXT_PROFILE,
  CMD_STOP_ALL,
  CMD_SCAN_START,
  CMD_SCAN_PREV,
  CMD_SCAN_NEXT,
  CMD_SCAN_TEST,
  CMD_SCAN_SAVE,
  CMD_SCAN_APPLY_ALL,
  CMD_SEND_DIRECT,
  CMD_SEND_RAW,
  CMD_AC_DETECT_START,
  CMD_AC_CYCLE_VARIANT
};

struct IRCmdMessage {
  IRCmdType type;
  uint8_t profile;
  uint8_t slot;
  uint8_t param;
  decode_type_t proto;
  uint64_t code;
  uint16_t bits;
  uint16_t* rawPtr;
};

struct SaveSlotMsg {
  uint8_t profile;
  uint8_t slot;
  Sig* sigPtr;
};

struct MqttStatusMsg {
  char state[28];
  char info[48];
};

struct LedEvent {
  uint8_t r, g, b;
  uint8_t count;
  uint16_t onMs;
};

struct SystemState {
  uint8_t profileCount;
  uint8_t currentProfile;
  ProfileMeta profiles[MAX_PROFILES];

  bool learning;
  uint8_t learnProfile;
  uint8_t learnSlot;
  uint32_t learnStartMs;

  bool detectingAc;
  uint8_t detectProfile;
  uint32_t detectStartMs;

  bool scanning;
  UnivCat scanCat;
  int scanCursor;
  int lastSentIdx;
  uint32_t lastScanMs;
  char scanLabel[40];
  char scanProgress[32];

  bool statusOk;
  char statusMsg[96];
  char slotDesc[MAX_PROFILES][SLOTS][28];
  char savedSsid[36];
  char savedPass[64];

  char devId[24];
  char devName[32];
  bool wifiConnected;
  bool mqttConnected;
  bool apActive;
  char staIp[20];
  bool dhtValid;
  float temp;
  float hum;
  bool otaInProgress;
  int otaPct;
  volatile bool forceReconnectWifi;
  volatile bool forceApMode;
  volatile bool forceClearWifi;
  volatile bool profilesDirty;
  uint32_t profilesDirtyMs;
  volatile bool stateDirty;
  bool debugLedEnabled;
};

extern QueueHandle_t irCmdQueue;
extern QueueHandle_t fsSaveQueue;
extern QueueHandle_t logQueue;
extern QueueHandle_t ledQueue;
extern QueueHandle_t mqttEvtQueue;
extern SemaphoreHandle_t stateMux;
extern SemaphoreHandle_t fsMux;
extern TaskHandle_t irTaskHandle;
extern TaskHandle_t netTaskHandle;

extern SystemState sysState;
extern AcPendingUpdate acPending;

void appStateInit();
void markStateDirty();
void markProfilesDirty(bool immediate = false);
void pushLog(const char* fmt, ...);
void pushLedEvent(uint8_t r, uint8_t g, uint8_t b, uint8_t count = 1, uint16_t onMs = 80);
void pushMqttEvent(const char* state, const char* info = "");
void setStatusMsg(const char* msg, bool ok = false);
bool enqueueSaveSlot(uint8_t p, uint8_t b, Sig* sigPtr);
bool enqueueIRCommand(const IRCmdMessage& msg);
