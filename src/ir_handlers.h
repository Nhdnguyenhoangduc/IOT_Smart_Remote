#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRrecv.h>
#include <IRutils.h>
#include <IRac.h>
#include <math.h>
#include "config.h"
#include "secrets.h"
#include "led_indicator.h"

// =========================================================================
// 2. BẢNG NHÓM HÃNG ĐIỀU HÒA & THƯ VIỆN UNIVERSAL REMOTE (TV + QUẠT + FULL AC)
// =========================================================================
// Bảng nhóm hãng & danh sách protocol biến thể từ khimsociu/air-conditioner-remote-control
static const char* const AC_GROUPS[][2] = {
  {"MIRAGE",       "mirage,sumikura"},
  {"PANASONIC_AC", "panasonic"},
  {"DAIKIN,DAIKIN2,DAIKIN216,DAIKIN176,DAIKIN160,DAIKIN152,DAIKIN128,DAIKIN64", "daikin"},
  {"LG2,LG",       "lg"},
  {"SAMSUNG_AC",   "samsung"},
  {"TOSHIBA_AC",   "toshiba"},
  {"MITSUBISHI_AC,MITSUBISHI112", "mitsubishi"},
  {"GREE",         "gree"},
  {"MIDEA,COOLIX", "midea"},
  {"CARRIER_AC",   "carrier"},
  {"SHARP_AC",     "sharp"},
  {"HITACHI_AC",   "hitachi"},
  {"HAIER_AC",     "haier,aqua"},
  {"FUJITSU_AC",   "fujitsu,general"},
  {"TCL112AC",     "tcl"},
  {"COOLIX",       "coolix"},
  {"GREE,COOLIX,MIDEA", "casper,reetech"},
  {"COOLIX,MIDEA,GREE", "funiki"},
  {"COOLIX,GREE,MIDEA", "nagakawa"}
};
static const int AC_GROUP_COUNT = sizeof(AC_GROUPS) / sizeof(AC_GROUPS[0]);

enum UnivCat : uint8_t {
  CAT_ALL = 0,
  CAT_TV  = 1,
  CAT_FAN = 2,
  CAT_AC  = 3
};

struct UnivBtnDef {
  const char* name;
  uint64_t code;
  uint16_t bits;
};

struct UnivIRCode {
  UnivCat cat;
  const char* label;
  decode_type_t proto;
  uint8_t repeat;
  bool isAc;
  UnivBtnDef btns[SLOTS]; // [0]=N0(Power), [1]=N1(Top), [2]=N2(Left), [3]=N3(Bottom), [4]=N4(Right)
};

#define AC_STD_BTNS {{"ON / OFF", 1, 0}, {"Nhiệt +", 2, 0}, {"Swing", 3, 0}, {"Nhiệt -", 4, 0}, {"Fan", 5, 0}}

static const UnivIRCode UNIV_CODES[] = {
  // --- TV (TIVI PHỔ BIẾN TẠI VN - Nạp đủ 5 nút: ON/OFF, Vol+, Mute, Vol-, Ch+) ---
  {CAT_TV,  "Samsung TV",         SAMSUNG,     1, false, {{"ON / OFF", 0xE0E040BF, 32}, {"Vol +", 0xE0E0E01F, 32}, {"Mute", 0xE0E0F00F, 32}, {"Vol -", 0xE0E0D02F, 32}, {"Ch +", 0xE0E048B7, 32}}},
  {CAT_TV,  "LG TV",              NEC,         1, false, {{"ON / OFF", 0x20DF10EF, 32}, {"Vol +", 0x20DF40BF, 32}, {"Mute", 0x20DF906F, 32}, {"Vol -", 0x20DFC03F, 32}, {"Ch +", 0x20DF00FF, 32}}},
  {CAT_TV,  "Sony TV",            SONY,        2, false, {{"ON / OFF", 0xA90,      12}, {"Vol +", 0x490,      12}, {"Mute", 0x290,      12}, {"Vol -", 0xC90,      12}, {"Ch +", 0x090,      12}}},
  {CAT_TV,  "Panasonic TV",       PANASONIC,   1, false, {{"ON / OFF", 0x40040100BCBD, 48}, {"Vol +", 0x400401000405, 48}, {"Mute", 0x400401004C4D, 48}, {"Vol -", 0x400401008485, 48}, {"Ch +", 0x400401002C2D, 48}}},
  {CAT_TV,  "TCL TV",             NEC,         1, false, {{"ON / OFF", 0xF14802FD, 32}, {"Vol +", 0xF148F00F, 32}, {"Mute", 0xF14804FB, 32}, {"Vol -", 0xF14808F7, 32}, {"Ch +", 0xF148D02F, 32}}},
  {CAT_TV,  "Xiaomi / China TV",  NEC,         1, false, {{"ON / OFF", 0x00FF02FD, 32}, {"Vol +", 0x00FFE01F, 32}, {"Mute", 0x00FF12ED, 32}, {"Vol -", 0x00FFA857, 32}, {"Ch +", 0x00FF629D, 32}}},
  {CAT_TV,  "Sharp TV",           SHARP,       1, false, {{"ON / OFF", 0x41A2,     15}, {"Vol +", 0x40A2,     15}, {"Mute", 0x43A2,     15}, {"Vol -", 0x42A2,     15}, {"Ch +", 0x4122,     15}}},
  {CAT_TV,  "Toshiba TV",         NEC,         1, false, {{"ON / OFF", 0x02FD48B7, 32}, {"Vol +", 0x02FD58A7, 32}, {"Mute", 0x02FD08F7, 32}, {"Vol -", 0x02FD7887, 32}, {"Ch +", 0x02FDD827, 32}}},
  {CAT_TV,  "Asanzo / Coocaa TV", NEC,         1, false, {{"ON / OFF", 0x00FF10EF, 32}, {"Vol +", 0x00FF40BF, 32}, {"Mute", 0x00FF906F, 32}, {"Vol -", 0x00FFC03F, 32}, {"Ch +", 0x00FF00FF, 32}}},
  {CAT_TV,  "Philips TV (RC5)",   RC5,         1, false, {{"ON / OFF", 0x00C,      12}, {"Vol +", 0x010,      12}, {"Mute", 0x00D,      12}, {"Vol -", 0x011,      12}, {"Ch +", 0x020,      12}}},
  {CAT_TV,  "Philips TV (RC6)",   RC6,         1, false, {{"ON / OFF", 0x1000C,    20}, {"Vol +", 0x10010,    20}, {"Mute", 0x1000D,    20}, {"Vol -", 0x10011,    20}, {"Ch +", 0x10020,    20}}},

  // --- QUẠT (FANS PHỔ BIẾN TẠI VN - Nạp đủ 5 nút: ON/OFF, Tốc độ, Quay, Hẹn giờ, Chế độ) ---
  {CAT_FAN, "Quạt Mitsubishi",    NEC,         1, false, {{"ON / OFF", 0xC364C03F, 32}, {"Tốc độ", 0xC364807F, 32}, {"Quay", 0xC36440BF, 32}, {"Hẹn giờ", 0xC36420DF, 32}, {"Chế độ", 0xC364A05F, 32}}},
  {CAT_FAN, "Quạt Panasonic",     NEC,         1, false, {{"ON / OFF", 0x02FD48B7, 32}, {"Tốc độ", 0x02FD58A7, 32}, {"Quay", 0x02FD08F7, 32}, {"Hẹn giờ", 0x02FD7887, 32}, {"Chế độ", 0x02FDD827, 32}}},
  {CAT_FAN, "Quạt Senko",         NEC,         1, false, {{"ON / OFF", 0x00FF02FD, 32}, {"Tốc độ", 0x00FF629D, 32}, {"Quay", 0x00FF22DD, 32}, {"Hẹn giờ", 0x00FFC23D, 32}, {"Chế độ", 0x00FFA25D, 32}}},
  {CAT_FAN, "Quạt Vinawind",      NEC,         1, false, {{"ON / OFF", 0x00FF9867, 32}, {"Tốc độ", 0x00FF6897, 32}, {"Quay", 0x00FFB04F, 32}, {"Hẹn giờ", 0x00FF30CF, 32}, {"Chế độ", 0x00FF18E7, 32}}},
  {CAT_FAN, "Quạt Asia/Sunhouse", NEC,         1, false, {{"ON / OFF", 0x00FF629D, 32}, {"Tốc độ", 0x00FFA857, 32}, {"Quay", 0x00FF22DD, 32}, {"Hẹn giờ", 0x00FFC23D, 32}, {"Chế độ", 0x00FF02FD, 32}}},
  {CAT_FAN, "Quạt Kangaroo",      NEC,         1, false, {{"ON / OFF", 0x00FFA25D, 32}, {"Tốc độ", 0x00FF629D, 32}, {"Quay", 0x00FFE21D, 32}, {"Hẹn giờ", 0x00FF22DD, 32}, {"Chế độ", 0x00FF02FD, 32}}},
  {CAT_FAN, "Quạt Electrolux",    NEC,         1, false, {{"ON / OFF", 0x04FB08F7, 32}, {"Tốc độ", 0x04FB28D7, 32}, {"Quay", 0x04FB48B7, 32}, {"Hẹn giờ", 0x04FB6897, 32}, {"Chế độ", 0x04FB8877, 32}}},
  {CAT_FAN, "Quạt Midea",         NEC,         1, false, {{"ON / OFF", 0x00FF02FD, 32}, {"Tốc độ", 0x00FF629D, 32}, {"Quay", 0x00FFE21D, 32}, {"Hẹn giờ", 0x00FF22DD, 32}, {"Chế độ", 0x00FFA25D, 32}}},
  {CAT_FAN, "Quạt Hatari",        NEC,         1, false, {{"ON / OFF", 0x807FA05F, 32}, {"Tốc độ", 0x807F609F, 32}, {"Quay", 0x807F807F, 32}, {"Hẹn giờ", 0x807FC03F, 32}, {"Chế độ", 0x807FE01F, 32}}},

  // --- FULL ĐIỀU HÒA STATEFUL (35 BIẾN THỂ THUỘC 19 NHÓM HÃNG TỪ REPO, MẶC ĐỊNH 26°C COOL) ---
  {CAT_AC, "ĐH Daikin 1 (DAIKIN)",        DAIKIN,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 2 (DAIKIN2)",       DAIKIN2,       0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 3 (DAIKIN216)",     DAIKIN216,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 4 (DAIKIN176)",     DAIKIN176,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 5 (DAIKIN160)",     DAIKIN160,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 6 (DAIKIN152)",     DAIKIN152,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 7 (DAIKIN128)",     DAIKIN128,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 8 (DAIKIN64)",      DAIKIN64,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Panasonic",                PANASONIC_AC,  0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH LG 1 (LG2)",               LG2,           0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH LG 2 (LG)",                LG,            0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Samsung",                  SAMSUNG_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Toshiba",                  TOSHIBA_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Mitsubishi 1 (AC)",        MITSUBISHI_AC, 0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Mitsubishi 2 (112)",       MITSUBISHI112, 0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Gree",                     GREE,          0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Midea 1 (MIDEA)",          MIDEA,         0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Midea 2 (COOLIX)",         COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Carrier",                  CARRIER_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Sharp",                    SHARP_AC,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Hitachi",                  HITACHI_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Haier / Aqua",             HAIER_AC,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Fujitsu / General",        FUJITSU_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH TCL",                      TCL112AC,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Coolix",                   COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Mirage / Sumikura",        MIRAGE,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Casper / Reetech 1 (Gree)",   GREE,       0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Casper / Reetech 2 (Coolix)", COOLIX,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Casper / Reetech 3 (Midea)",  MIDEA,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Funiki 1 (Coolix)",        COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Funiki 2 (Midea)",         MIDEA,         0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Funiki 3 (Gree)",          GREE,          0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Nagakawa 1 (Coolix)",      COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Nagakawa 2 (Gree)",        GREE,          0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Nagakawa 3 (Midea)",       MIDEA,         0, true, AC_STD_BTNS}
};
static const int UNIV_COUNT = sizeof(UNIV_CODES) / sizeof(UNIV_CODES[0]);

// =========================================================================
// 3. CẤU TRÚC LƯU TRỮ TÍN HIỆU IR, STATEFUL AC ĐẦY ĐỦ & QUEUE FREERTOS
// =========================================================================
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

// Bitmask tính năng phụ (chuẩn theo repo nguồn)
const uint8_t AC_F_TURBO  = 1;
const uint8_t AC_F_QUIET  = 2;
const uint8_t AC_F_ECONO  = 4;
const uint8_t AC_F_LIGHT  = 8;
const uint8_t AC_F_FILTER = 16;
const uint8_t AC_F_CLEAN  = 32;
const uint8_t AC_F_BEEP   = 64;
const uint8_t AC_F_SLEEP  = 128;

struct AcState {
  int16_t proto;   // decode_type_t
  int16_t model;   // -1 mặc định; MIRAGE = 1 (KKG9AC1)
  bool    power;
  float   temp;    // 16.0..32.0°C (mặc định 26.0°C)
  uint8_t mode;    // 0=Auto, 1=Cool, 2=Heat, 3=Dry, 4=Fan
  uint8_t fan;     // 0=Auto, 1=Min, 2=Low, 3=Med, 4=High, 5=Max
  uint8_t swingv;  // 0=Off, 1=Auto, 2=Low, 3=Mid, 4=High
  uint8_t flags;   // Bitmask AC_F_*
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
  int8_t   power;   // -1 = giữ nguyên
  float    temp;    // NAN = giữ nguyên
  int8_t   mode;    // -1 = giữ nguyên
  int8_t   fan;     // -1 = giữ nguyên
  int8_t   swingv;  // -1 = giữ nguyên
  int8_t   turbo;   // -1 = giữ nguyên
  int8_t   quiet;   // -1 = giữ nguyên
  int8_t   econo;   // -1 = giữ nguyên
  int8_t   sleep;   // -1 = giữ nguyên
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

QueueHandle_t irCmdQueue    = nullptr;
QueueHandle_t fsSaveQueue   = nullptr;
QueueHandle_t logQueue      = nullptr;
QueueHandle_t ledQueue      = nullptr;
QueueHandle_t mqttEvtQueue  = nullptr;
SemaphoreHandle_t stateMux  = nullptr;
SemaphoreHandle_t fsMux     = nullptr;
TaskHandle_t irTaskHandle   = nullptr;
TaskHandle_t netTaskHandle  = nullptr;

struct SystemState {
  uint8_t profileCount;                   // Ban đầu = 1, tối đa MAX_PROFILES (10)
  uint8_t currentProfile;
  ProfileMeta profiles[MAX_PROFILES];     // Tên Profile + Tên 5 nút riêng từng Profile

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

  // Trạng thái Mạng Dual-Mode (STA+MQTT <-> AP Fallback) & DHT11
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

SystemState sysState;
AcPendingUpdate acPending = {};

IRsend irsend(PIN_IR_TX);
IRrecv irrecv(PIN_IR_RX, 1024, 50, true);
IRac irac(PIN_IR_TX);
Preferences wifiPref;

// =========================================================================
// 4. HELPER ĐIỀU HÒA & TRA CỨU NHÓM HÃNG (CHUẨN REPO + GIỮ AN TOÀN PHẦN CỨNG)
// =========================================================================
inline void safeTxLow() {
  digitalWrite(PIN_IR_TX, LOW);
}

inline bool pauseRxIfActive() {
  bool was = (sysState.learning || sysState.detectingAc);
  if (was) irrecv.disableIRIn();
  return was;
}

inline void resumeRxIfNeeded(bool was) {
  if (was) {
    irrecv.enableIRIn();
    irrecv.resume();
  }
}

inline void markStateDirty() {
  sysState.stateDirty = true;
}

inline void markProfilesDirty(bool immediate = false) {
  sysState.profilesDirtyMs = immediate ? (millis() - 2000UL) : millis();
  sysState.profilesDirty   = true;
  sysState.stateDirty      = true;
}

inline void pushLog(const char* fmt, ...) {
  if (!logQueue) return;
  char buf[128];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  xQueueSend(logQueue, buf, 0);
}

inline void pushLedEvent(uint8_t r, uint8_t g, uint8_t b, uint8_t count = 1, uint16_t onMs = 80) {
  if (!ledQueue || !sysState.debugLedEnabled) return;
  LedEvent ev = {r, g, b, count, onMs};
  xQueueSend(ledQueue, &ev, 0);
}

inline void pushMqttEvent(const char* state, const char* info = "") {
  if (!mqttEvtQueue) return;
  MqttStatusMsg ev;
  strlcpy(ev.state, state, sizeof(ev.state));
  strlcpy(ev.info,  info,  sizeof(ev.info));
  xQueueSend(mqttEvtQueue, &ev, 0);
}

inline void setStatusMsg(const char* msg, bool ok = false) {
  if (!stateMux) return;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    strlcpy(sysState.statusMsg, msg, sizeof(sysState.statusMsg));
    sysState.statusOk   = ok;
    sysState.stateDirty = true;
    xSemaphoreGive(stateMux);
  }
}

inline String getSlotPath(uint8_t p, uint8_t b) {
  return "/" + String(p) + "_" + String(b);
}

inline const char* acModeLabel(uint8_t m) {
  static const char* const lbl[] = {"Auto", "Cool", "Heat", "Dry", "Fan"};
  return (m < 5) ? lbl[m] : "?";
}

inline const char* acFanLabel(uint8_t f) {
  static const char* const lbl[] = {"Auto", "Min", "Low", "Med", "High", "Max"};
  return (f < 6) ? lbl[f] : "?";
}

inline const char* acSwingVLabel(uint8_t s) {
  static const char* const lbl[] = {"Off", "Auto", "Low", "Mid", "High"};
  return (s < 5) ? lbl[s] : "Off";
}

inline stdAc::opmode_t acModeFromCode(uint8_t c) {
  switch (c) {
    case 0: return stdAc::opmode_t::kAuto;
    case 1: return stdAc::opmode_t::kCool;
    case 2: return stdAc::opmode_t::kHeat;
    case 3: return stdAc::opmode_t::kDry;
    case 4: return stdAc::opmode_t::kFan;
    default: return stdAc::opmode_t::kCool;
  }
}

inline uint8_t acCodeFromMode(stdAc::opmode_t m) {
  switch (m) {
    case stdAc::opmode_t::kAuto: return 0;
    case stdAc::opmode_t::kCool: return 1;
    case stdAc::opmode_t::kHeat: return 2;
    case stdAc::opmode_t::kDry:  return 3;
    case stdAc::opmode_t::kFan:  return 4;
    default: return 1;
  }
}

inline stdAc::fanspeed_t acFanFromCode(uint8_t c) {
  switch (c) {
    case 0: return stdAc::fanspeed_t::kAuto;
    case 1: return stdAc::fanspeed_t::kMin;
    case 2: return stdAc::fanspeed_t::kLow;
    case 3: return stdAc::fanspeed_t::kMedium;
    case 4: return stdAc::fanspeed_t::kHigh;
    case 5: return stdAc::fanspeed_t::kMax;
    default: return stdAc::fanspeed_t::kAuto;
  }
}

inline uint8_t acCodeFromFan(stdAc::fanspeed_t f) {
  switch (f) {
    case stdAc::fanspeed_t::kAuto:   return 0;
    case stdAc::fanspeed_t::kMin:    return 1;
    case stdAc::fanspeed_t::kLow:    return 2;
    case stdAc::fanspeed_t::kMedium: return 3;
    case stdAc::fanspeed_t::kHigh:   return 4;
    case stdAc::fanspeed_t::kMax:    return 5;
    default: return 0;
  }
}

inline stdAc::swingv_t acSwingVFromCode(uint8_t c) {
  switch (c) {
    case 0: return stdAc::swingv_t::kOff;
    case 1: return stdAc::swingv_t::kAuto;
    case 2: return stdAc::swingv_t::kLowest;
    case 3: return stdAc::swingv_t::kMiddle;
    case 4: return stdAc::swingv_t::kHighest;
    default: return stdAc::swingv_t::kOff;
  }
}

inline uint8_t acCodeFromSwingV(stdAc::swingv_t v) {
  switch (v) {
    case stdAc::swingv_t::kOff:     return 0;
    case stdAc::swingv_t::kAuto:    return 1;
    case stdAc::swingv_t::kLowest:
    case stdAc::swingv_t::kLow:     return 2;
    case stdAc::swingv_t::kMiddle:  return 3;
    case stdAc::swingv_t::kHigh:
    case stdAc::swingv_t::kHighest: return 4;
    default: return 0;
  }
}

// Protocol hỗ trợ nhiệt độ lẻ 0.5°C (theo IRremoteESP8266)
inline bool acSupportsHalfDeg(decode_type_t p) {
  return p == decode_type_t::DAIKIN || p == decode_type_t::FUJITSU_AC ||
         p == decode_type_t::MITSUBISHI_AC || p == decode_type_t::TCL112AC;
}

inline float acRoundTemp(float t, decode_type_t p) {
  float c = max(16.0f, min(32.0f, t));
  return acSupportsHalfDeg(p) ? (roundf(c * 2.0f) / 2.0f) : roundf(c);
}

inline bool acSupportsFeature(decode_type_t p, int16_t model, const char* feat) {
  if (p == decode_type_t::MIRAGE && model == 1) {
    if (!strcmp(feat, "quiet") || !strcmp(feat, "econo")) return false;
  }
  return true;
}

inline void acInitDefaultState(AcState& st, decode_type_t proto, int16_t model = -1, bool powerOn = true) {
  st.proto  = (int16_t)proto;
  st.model  = model;
  st.power  = powerOn;
  st.temp   = 26.0f;
  st.mode   = 1; // Cool
  st.fan    = 0; // Auto
  st.swingv = 0; // Off
  st.flags  = 0;
  if (proto == decode_type_t::MIRAGE) {
    if (st.model < 0) st.model = 1; // KKG9AC1
    st.swingv = 3; // kMiddle (giống frame remote gốc)
  }
}

inline int acProtoIdxInList(const char* ds, decode_type_t t) {
  if (!ds) return -1;
  String s = ds;
  int idx = 0, start = 0;
  while (start <= (int)s.length()) {
    int end = s.indexOf(',', start);
    if (end < 0) end = s.length();
    if (strToDecodeType(s.substring(start, end).c_str()) == t) return idx;
    idx++;
    start = end + 1;
  }
  return -1;
}

inline int acCountProtoInList(const char* ds) {
  if (!ds || !*ds) return 0;
  int n = 1;
  for (const char* p = ds; *p; p++) if (*p == ',') n++;
  return n;
}

inline decode_type_t acProtoAtInList(const char* ds, int targetIdx) {
  if (!ds) return UNKNOWN;
  String s = ds;
  int idx = 0, start = 0;
  while (start <= (int)s.length()) {
    int end = s.indexOf(',', start);
    if (end < 0) end = s.length();
    if (idx == targetIdx) return strToDecodeType(s.substring(start, end).c_str());
    idx++;
    start = end + 1;
  }
  return UNKNOWN;
}

// Tìm nhóm AC_GROUPS khớp theo tên profile (VD: "ĐH Casper..." -> "GREE,COOLIX,MIDEA")
inline const char* acGroupForName(const char* profName) {
  if (!profName || !*profName) return nullptr;
  String low = profName;
  low.toLowerCase();
  for (int i = 0; i < AC_GROUP_COUNT; i++) {
    String names = AC_GROUPS[i][1];
    int start = 0;
    while (start <= (int)names.length()) {
      int end = names.indexOf(',', start);
      if (end < 0) end = names.length();
      String tok = names.substring(start, end);
      tok.trim();
      if (tok.length() > 0 && low.indexOf(tok) >= 0) return AC_GROUPS[i][0];
      start = end + 1;
    }
  }
  return nullptr;
}

inline const char* acGroupForProto(decode_type_t t) {
  for (int i = 0; i < AC_GROUP_COUNT; i++) {
    if (acProtoIdxInList(AC_GROUPS[i][0], t) >= 0) return AC_GROUPS[i][0];
  }
  return nullptr;
}

inline const char* acGroupForProfile(const ProfileMeta& pm) {
  const char* byName = acGroupForName(pm.name);
  if (byName && acProtoIdxInList(byName, (decode_type_t)pm.ac.proto) >= 0) return byName;
  return acGroupForProto((decode_type_t)pm.ac.proto);
}

inline void acFindBrandNameForProto(decode_type_t t, char* out, size_t maxLen) {
  String combined = "";
  for (int i = 0; i < AC_GROUP_COUNT; i++) {
    if (acProtoIdxInList(AC_GROUPS[i][0], t) < 0) continue;
    String names = AC_GROUPS[i][1];
    int c = names.indexOf(',');
    String first = (c > 0) ? names.substring(0, c) : names;
    first.trim();
    if (first.length()) {
      first.setCharAt(0, toupper(first.charAt(0)));
      if (combined.length()) combined += "/";
      if (combined.length() + first.length() + 4 <= maxLen - 1) {
        combined += first;
      }
    }
  }
  if (combined.length()) {
    snprintf(out, maxLen, "ĐH %s", combined.c_str());
  } else {
    snprintf(out, maxLen, "ĐH %s", typeToString(t).c_str());
  }
}

inline void formatSigDesc(const Sig& s, char* out, size_t maxLen) {
  if (s.len > 0) {
    snprintf(out, maxLen, "RAW (%u)", s.len);
  } else if (s.bits == 0 && s.type != UNKNOWN) {
    snprintf(out, maxLen, "%s %s", typeToString((decode_type_t)s.type).c_str(), (s.value == 1) ? "ON" : "OFF");
  } else {
    String proto = typeToString((decode_type_t)s.type);
    String hex   = uint64ToString(s.value, 16);
    snprintf(out, maxLen, "%s 0x%s", proto.c_str(), hex.c_str());
  }
}

inline bool loadSlotFromFS(uint8_t p, uint8_t b, Sig& s) {
  if (p >= MAX_PROFILES || b >= SLOTS) return false;
  if (fsMux && xSemaphoreTake(fsMux, pdMS_TO_TICKS(200)) != pdTRUE) return false;
  bool ok = false;
  File f = LittleFS.open(getSlotPath(p, b), "r");
  if (f) {
    size_t fsz = (size_t)f.size();
    if (fsz >= offsetof(Sig, raw)) {
      memset(&s, 0, sizeof(Sig));
      size_t rd = f.read((uint8_t*)&s, min(fsz, sizeof(Sig)));
      if (rd >= offsetof(Sig, raw) && s.len <= MAXRAW &&
          rd >= offsetof(Sig, raw) + (size_t)s.len * sizeof(uint16_t)) {
        ok = true;
      }
    }
    f.close();
  }
  if (fsMux) xSemaphoreGive(fsMux);
  return ok;
}

inline void formatTempShort(float t, char* out, size_t maxLen) {
  int i = (int)t;
  if (fabsf(t - i) >= 0.25f) snprintf(out, maxLen, "%.1f°", t);
  else snprintf(out, maxLen, "%d°", i);
}

inline void refreshAcSlotDesc(uint8_t p) {
  if (p >= sysState.profileCount || sysState.profiles[p].kind != PKIND_AC) return;
  const AcState& ac = sysState.profiles[p].ac;
  char tBuf[12];
  formatTempShort(ac.temp, tBuf, sizeof(tBuf));
  snprintf(sysState.slotDesc[p][0], sizeof(sysState.slotDesc[p][0]), "%s", ac.power ? "Đang BẬT" : "Đang TẮT");
  snprintf(sysState.slotDesc[p][1], sizeof(sysState.slotDesc[p][1]), "+Nhiệt (%s)", tBuf);
  snprintf(sysState.slotDesc[p][2], sizeof(sysState.slotDesc[p][2]), "Swing: %s", acSwingVLabel(ac.swingv));
  snprintf(sysState.slotDesc[p][3], sizeof(sysState.slotDesc[p][3]), "-Nhiệt (%s)", tBuf);
  snprintf(sysState.slotDesc[p][4], sizeof(sysState.slotDesc[p][4]), "Fan: %s", acFanLabel(ac.fan));
}

inline void refreshAllSlotCache() {
  static Sig cacheBuf;
  for (uint8_t p = 0; p < sysState.profileCount; p++) {
    if (sysState.profiles[p].kind == PKIND_AC) {
      refreshAcSlotDesc(p);
    }
    for (uint8_t b = 0; b < SLOTS; b++) {
      if (loadSlotFromFS(p, b, cacheBuf)) {
        formatSigDesc(cacheBuf, sysState.slotDesc[p][b], sizeof(sysState.slotDesc[p][b]));
      } else if (sysState.profiles[p].kind != PKIND_AC) {
        sysState.slotDesc[p][b][0] = '\0';
      }
    }
  }
}

inline void initDefaultProfileSlot(uint8_t idx, const char* customName = nullptr) {
  if (idx >= MAX_PROFILES) return;
  if (customName && strlen(customName) > 0) {
    strlcpy(sysState.profiles[idx].name, customName, sizeof(sysState.profiles[idx].name));
  } else {
    snprintf(sysState.profiles[idx].name, sizeof(sysState.profiles[idx].name), "Profile %d", idx + 1);
  }
  sysState.profiles[idx].kind = PKIND_GENERIC;
  acInitDefaultState(sysState.profiles[idx].ac, DAIKIN, -1, false);
  for (uint8_t b = 0; b < SLOTS; b++) {
    strlcpy(sysState.profiles[idx].btnNames[b], DEFAULT_BTN_NAMES[b], sizeof(sysState.profiles[idx].btnNames[b]));
    sysState.slotDesc[idx][b][0] = '\0';
  }
}

inline bool saveProfilesMetadata() {
  ProfileMeta* snap = new (std::nothrow) ProfileMeta[MAX_PROFILES];
  if (!snap) return false;

  uint8_t cnt = 1, cur = 0;
  if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    cnt = max((uint8_t)1, min(sysState.profileCount, (uint8_t)MAX_PROFILES));
    cur = sysState.currentProfile % cnt;
    memcpy(snap, sysState.profiles, sizeof(ProfileMeta) * cnt);
    xSemaphoreGive(stateMux);
  } else if (!stateMux) {
    cnt = max((uint8_t)1, min(sysState.profileCount, (uint8_t)MAX_PROFILES));
    cur = sysState.currentProfile % cnt;
    memcpy(snap, sysState.profiles, sizeof(ProfileMeta) * cnt);
  } else {
    delete[] snap;
    return false;
  }

  JsonDocument doc;
  doc["ver"] = 4; // Full AC State (proto, model, mode, fan, swingv, flags, 0.5°C)
  doc["cur"] = cur;
  JsonArray arr = doc["profiles"].to<JsonArray>();
  for (uint8_t p = 0; p < cnt; p++) {
    JsonObject obj = arr.add<JsonObject>();
    obj["name"] = snap[p].name;
    obj["kind"] = snap[p].kind;
    if (snap[p].kind == PKIND_AC) {
      JsonObject aco = obj["ac"].to<JsonObject>();
      aco["proto"]  = snap[p].ac.proto;
      aco["model"]  = snap[p].ac.model;
      aco["power"]  = snap[p].ac.power;
      aco["temp"]   = snap[p].ac.temp;
      aco["mode"]   = snap[p].ac.mode;
      aco["fan"]    = snap[p].ac.fan;
      aco["swingv"] = snap[p].ac.swingv;
      aco["flags"]  = snap[p].ac.flags;
    }
    JsonArray barr = obj["btns"].to<JsonArray>();
    for (uint8_t b = 0; b < SLOTS; b++) {
      barr.add(snap[p].btnNames[b]);
    }
  }
  delete[] snap;

  if (fsMux && xSemaphoreTake(fsMux, pdMS_TO_TICKS(500)) != pdTRUE) return false;
  bool ok = false;
  const char* tmpPath = "/profiles.tmp";
  File f = LittleFS.open(tmpPath, "w");
  if (f) {
    size_t written = serializeJson(doc, f);
    f.close();
    if (written > 0) {
      if (LittleFS.exists(PROFILES_JSON_PATH)) LittleFS.remove(PROFILES_JSON_PATH);
      ok = LittleFS.rename(tmpPath, PROFILES_JSON_PATH);
    } else {
      LittleFS.remove(tmpPath);
    }
  }
  if (fsMux) xSemaphoreGive(fsMux);
  return ok;
}

inline void loadProfilesMetadata() {
  const char* tmpPath = "/profiles.tmp";
  JsonDocument doc;
  DeserializationError err = DeserializationError::EmptyInput;

  if (fsMux) xSemaphoreTake(fsMux, pdMS_TO_TICKS(500));
  if (LittleFS.exists(PROFILES_JSON_PATH)) {
    File f = LittleFS.open(PROFILES_JSON_PATH, "r");
    if (f) {
      err = deserializeJson(doc, f);
      f.close();
    }
  }
  if ((err || !doc["profiles"].is<JsonArray>() || doc["profiles"].as<JsonArray>().size() == 0) &&
      LittleFS.exists(tmpPath)) {
    doc.clear();
    File ft = LittleFS.open(tmpPath, "r");
    if (ft) {
      err = deserializeJson(doc, ft);
      ft.close();
      if (!err && doc["profiles"].is<JsonArray>() && doc["profiles"].as<JsonArray>().size() > 0) {
        if (LittleFS.exists(PROFILES_JSON_PATH)) LittleFS.remove(PROFILES_JSON_PATH);
        LittleFS.rename(tmpPath, PROFILES_JSON_PATH);
      }
    }
  }
  if (fsMux) xSemaphoreGive(fsMux);

  if (err || !doc["profiles"].is<JsonArray>() || doc["profiles"].as<JsonArray>().size() == 0) {
    sysState.profileCount   = 1;
    sysState.currentProfile = 0;
    initDefaultProfileSlot(0, "Profile 1");
    saveProfilesMetadata();
    return;
  }

  int ver = doc["ver"] | 0;
  bool needMigrateBtns = (ver < 2);

  JsonArray arr = doc["profiles"].as<JsonArray>();
  uint8_t cnt = min((int)arr.size(), MAX_PROFILES);
  sysState.profileCount = cnt;

  for (uint8_t p = 0; p < cnt; p++) {
    JsonObject obj = arr[p];
    strlcpy(sysState.profiles[p].name, obj["name"] | "Profile", sizeof(sysState.profiles[p].name));
    sysState.profiles[p].kind = (uint8_t)(obj["kind"] | PKIND_GENERIC);
    JsonObject aco = obj["ac"];
    decode_type_t pr = (decode_type_t)(int)(aco["proto"] | (int)DAIKIN);
    int16_t mdl = (int16_t)(aco["model"] | ((pr == MIRAGE) ? 1 : -1));
    acInitDefaultState(sysState.profiles[p].ac, pr, mdl, aco["power"] | false);

    float t = aco["temp"] | 26.0f;
    sysState.profiles[p].ac.temp = (t >= 16.0f && t <= 32.0f) ? acRoundTemp(t, pr) : 26.0f;

    if (ver >= 4) {
      sysState.profiles[p].ac.mode   = (uint8_t)(aco["mode"]   | 1) % 5;
      sysState.profiles[p].ac.fan    = (uint8_t)(aco["fan"]    | 0) % 6;
      sysState.profiles[p].ac.swingv = (uint8_t)(aco["swingv"] | 0) % 5;
      sysState.profiles[p].ac.flags  = (uint8_t)(aco["flags"]  | 0);
    } else {
      // Migrate mượt từ v3 cũ (mode=0 cũ là Cool -> 1, fan 0..3 -> 0/2/3/4, swing bool -> 0/1)
      static const uint8_t oldFanMap[4] = {0, 2, 3, 4};
      uint8_t oldFan = (uint8_t)(aco["fan"] | 0) % 4;
      sysState.profiles[p].ac.mode   = 1;
      sysState.profiles[p].ac.fan    = oldFanMap[oldFan];
      sysState.profiles[p].ac.swingv = (aco["swing"] | false) ? 1 : 0;
      sysState.profiles[p].ac.flags  = 0;
    }

    JsonArray barr = obj["btns"].as<JsonArray>();
    for (uint8_t b = 0; b < SLOTS; b++) {
      const char* bname = (!needMigrateBtns && b < barr.size()) ? (barr[b] | DEFAULT_BTN_NAMES[b]) : DEFAULT_BTN_NAMES[b];
      strlcpy(sysState.profiles[p].btnNames[b], bname, sizeof(sysState.profiles[p].btnNames[b]));
    }
  }

  uint8_t cur = doc["cur"] | 0;
  sysState.currentProfile = (cur < cnt) ? cur : 0;

  if (ver < 4) {
    saveProfilesMetadata();
  }
}

inline const char* getCurBtnName(uint8_t p, uint8_t slot) {
  if (p < sysState.profileCount && slot < SLOTS) {
    return sysState.profiles[p].btnNames[slot];
  }
  return (slot < SLOTS) ? DEFAULT_BTN_NAMES[slot] : "Btn";
}

// =========================================================================
// 4B. HÀM CHIA SẺ STATE JSON & QUẢN LÝ PROFILE/LED/WIFI (WEB + MQTT DÙNG CHUNG)
// =========================================================================
inline bool buildStateJson(String& out) {
  JsonDocument doc;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(100)) != pdTRUE) {
    return false;
  }
  uint8_t cnt = max((uint8_t)1, min(sysState.profileCount, (uint8_t)MAX_PROFILES));
  uint8_t p   = sysState.currentProfile % cnt;

  doc["fw"]           = FW_VERSION;
  doc["profile"]      = p;
  doc["learning"]     = sysState.learning;
  doc["detecting_ac"] = sysState.detectingAc;
  doc["scanning"]     = sysState.scanning;
  doc["scan_label"]   = sysState.scanLabel;
  doc["scan_prog"]    = sysState.scanProgress;
  doc["scan_is_ac"]   = (sysState.lastSentIdx >= 0 && sysState.lastSentIdx < UNIV_COUNT) ? UNIV_CODES[sysState.lastSentIdx].isAc : false;
  doc["status"]       = sysState.statusMsg;
  doc["msg_ok"]       = sysState.statusOk;
  doc["saved_ssid"]   = sysState.savedSsid;
  doc["dev_id"]       = sysState.devId;
  doc["dev_name"]     = sysState.devName;
  doc["wifi_ok"]      = sysState.wifiConnected;
  doc["mqtt_ok"]      = sysState.mqttConnected;
  doc["ap_on"]        = sysState.apActive;
  doc["sta_ip"]       = sysState.staIp;
  doc["dht_ok"]       = sysState.dhtValid;
  doc["temp"]         = sysState.temp;
  doc["hum"]          = sysState.hum;
  doc["led_on"]       = sysState.debugLedEnabled;

  JsonArray pArr = doc["profiles"].to<JsonArray>();
  for (uint8_t i = 0; i < cnt; i++) {
    JsonObject po = pArr.add<JsonObject>();
    po["name"] = sysState.profiles[i].name;
    po["kind"] = sysState.profiles[i].kind;
    if (sysState.profiles[i].kind == PKIND_AC) {
      const AcState& acs = sysState.profiles[i].ac;
      decode_type_t pr = (decode_type_t)acs.proto;
      const char* grp = acGroupForProfile(sysState.profiles[i]);
      int varTotal = grp ? acCountProtoInList(grp) : 1;
      int varIdx   = grp ? acProtoIdxInList(grp, pr) : 0;
      if (varIdx < 0) varIdx = 0;

      JsonObject aco = po["ac"].to<JsonObject>();
      aco["proto"]          = acs.proto;
      aco["proto_name"]     = typeToString(pr);
      aco["model"]          = acs.model;
      aco["half_deg"]       = acSupportsHalfDeg(pr);
      aco["power"]          = acs.power;
      aco["temp"]           = acs.temp;
      aco["mode"]           = acs.mode;
      aco["fan"]            = acs.fan;
      aco["swingv"]         = acs.swingv;
      aco["flags"]          = acs.flags;
      aco["turbo"]          = (acs.flags & AC_F_TURBO) != 0;
      aco["quiet"]          = (acs.flags & AC_F_QUIET) != 0;
      aco["econo"]          = (acs.flags & AC_F_ECONO) != 0;
      aco["sleep"]          = (acs.flags & AC_F_SLEEP) != 0;
      aco["supports_quiet"] = acSupportsFeature(pr, acs.model, "quiet");
      aco["supports_econo"] = acSupportsFeature(pr, acs.model, "econo");
      aco["variants"]       = varTotal;
      aco["variant_idx"]    = varIdx + 1;
    }
    JsonArray ba = po["btns"].to<JsonArray>();
    for (uint8_t b = 0; b < SLOTS; b++) {
      ba.add(sysState.profiles[i].btnNames[b]);
    }
  }

  JsonArray sArr = doc["slots"].to<JsonArray>();
  for (uint8_t i = 0; i < SLOTS; i++) {
    sArr.add(sysState.slotDesc[p][i]);
  }
  xSemaphoreGive(stateMux);

  out.reserve(1024);
  serializeJson(doc, out);
  return true;
}

inline String buildUnivListJson() {
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < UNIV_COUNT; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["id"]    = i;
    o["cat"]   = (uint8_t)UNIV_CODES[i].cat;
    o["name"]  = UNIV_CODES[i].label;
    o["is_ac"] = UNIV_CODES[i].isAc;
  }
  String out;
  out.reserve(3072);
  serializeJson(doc, out);
  return out;
}

inline bool addProfileSafe(const char* newName, String* outErr = nullptr) {
  if (sysState.profileCount >= MAX_PROFILES) {
    if (outErr) *outErr = "Đã đạt tối đa 10 Profile!";
    return false;
  }
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(40)) == pdTRUE) {
    uint8_t newIdx = sysState.profileCount;
    initDefaultProfileSlot(newIdx, newName);
    sysState.profileCount++;
    sysState.currentProfile = newIdx;
    snprintf(sysState.statusMsg, sizeof(sysState.statusMsg), "Đã thêm '%s'", sysState.profiles[newIdx].name);
    sysState.statusOk   = true;
    sysState.stateDirty = true;
    xSemaphoreGive(stateMux);
  }
  markProfilesDirty(true);
  pushLedEvent(0, 150, 0, 1, 100);
  return true;
}

inline void renameProfileSafe(uint8_t p, const char* newName) {
  if (p < sysState.profileCount && newName && strlen(newName) > 0) {
    if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(30)) == pdTRUE) {
      strlcpy(sysState.profiles[p].name, newName, sizeof(sysState.profiles[p].name));
      snprintf(sysState.statusMsg, sizeof(sysState.statusMsg), "Đã đổi tên thành '%s'", sysState.profiles[p].name);
      sysState.statusOk   = true;
      sysState.stateDirty = true;
      xSemaphoreGive(stateMux);
    }
    markProfilesDirty(true);
  }
}

inline void deleteProfileSafe(uint8_t p) {
  uint8_t oldCnt = 0;
  bool deleted = false;
  if (sysState.profileCount > 1 && p < sysState.profileCount) {
    if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
      if (sysState.profileCount > 1 && p < sysState.profileCount) {
        oldCnt = sysState.profileCount;
        for (uint8_t k = p; k < oldCnt - 1; k++) {
          sysState.profiles[k] = sysState.profiles[k + 1];
          for (uint8_t b = 0; b < SLOTS; b++) {
            strlcpy(sysState.slotDesc[k][b], sysState.slotDesc[k + 1][b], sizeof(sysState.slotDesc[k][b]));
          }
        }
        sysState.profileCount--;
        if (sysState.currentProfile >= sysState.profileCount) {
          sysState.currentProfile = sysState.profileCount - 1;
        }
        strlcpy(sysState.statusMsg, "Đã xóa Profile!", sizeof(sysState.statusMsg));
        sysState.statusOk   = true;
        sysState.stateDirty = true;
        deleted = true;
      }
      xSemaphoreGive(stateMux);
    }
    if (deleted) {
      if (!fsMux || xSemaphoreTake(fsMux, pdMS_TO_TICKS(500)) == pdTRUE) {
        for (uint8_t b = 0; b < SLOTS; b++) {
          String pt = getSlotPath(p, b);
          if (LittleFS.exists(pt)) LittleFS.remove(pt);
        }
        for (uint8_t k = p; k < oldCnt - 1; k++) {
          for (uint8_t b = 0; b < SLOTS; b++) {
            String src = getSlotPath(k + 1, b);
            String dst = getSlotPath(k, b);
            if (LittleFS.exists(dst)) LittleFS.remove(dst);
            if (LittleFS.exists(src)) LittleFS.rename(src, dst);
          }
        }
        if (fsMux) xSemaphoreGive(fsMux);
      }
      markProfilesDirty(true);
    }
  }
}

inline void renameButtonSafe(uint8_t p, uint8_t s, const char* newName) {
  if (p < sysState.profileCount && s < SLOTS && newName && strlen(newName) > 0) {
    if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(30)) == pdTRUE) {
      strlcpy(sysState.profiles[p].btnNames[s], newName, sizeof(sysState.profiles[p].btnNames[s]));
      snprintf(sysState.statusMsg, sizeof(sysState.statusMsg), "Đã đổi tên nút thành '%s'", sysState.profiles[p].btnNames[s]);
      sysState.statusOk   = true;
      sysState.stateDirty = true;
      xSemaphoreGive(stateMux);
    }
    markProfilesDirty(true);
  }
}

inline bool toggleLedSafe() {
  bool newSt = false;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    sysState.debugLedEnabled = !sysState.debugLedEnabled;
    newSt = sysState.debugLedEnabled;
    sysState.stateDirty = true;
    xSemaphoreGive(stateMux);
  }
  Preferences uiPref;
  uiPref.begin("ui", false);
  uiPref.putBool("led", newSt);
  uiPref.end();
  ledSetEnabled(newSt);
  return newSt;
}

inline void renameDeviceSafe(const char* newName) {
  String clean = newName ? newName : "";
  clean.trim();
  if (clean.length() > 31) clean = clean.substring(0, 31);
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(30)) == pdTRUE) {
    strlcpy(sysState.devName, clean.c_str(), sizeof(sysState.devName));
    if (clean.length() > 0) {
      snprintf(sysState.statusMsg, sizeof(sysState.statusMsg), "Đã đổi tên thiết bị: %s", sysState.devName);
    } else {
      strlcpy(sysState.statusMsg, "Đã đặt lại tên thiết bị mặc định", sizeof(sysState.statusMsg));
    }
    sysState.statusOk   = true;
    sysState.stateDirty = true;
    xSemaphoreGive(stateMux);
  }
  Preferences uiPref;
  uiPref.begin("ui", false);
  uiPref.putString("dname", clean);
  uiPref.end();
}

inline void saveWifiSafe(const char* ssid, const char* pass) {
  Preferences wp;
  wp.begin("wifi", false);
  wp.putBool("cleared", false);
  wp.putString("ssid", ssid);
  wp.putString("pass", pass);
  wp.end();

  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    strlcpy(sysState.savedSsid, ssid, sizeof(sysState.savedSsid));
    strlcpy(sysState.savedPass, pass, sizeof(sysState.savedPass));
    sysState.forceReconnectWifi = true;
    sysState.stateDirty = true;
    xSemaphoreGive(stateMux);
  }
}

inline void clearWifiSafe() {
  Preferences wp;
  wp.begin("wifi", false);
  wp.clear();
  wp.putBool("cleared", true);
  wp.end();
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    sysState.savedSsid[0]   = '\0';
    sysState.savedPass[0]   = '\0';
    sysState.forceClearWifi = true;
    sysState.stateDirty     = true;
    xSemaphoreGive(stateMux);
  }
}

// =========================================================================
// 5. KHỞI TẠO HỆ THỐNG IR & BỘ NHỚ
// =========================================================================
inline void irInitSystem() {
  pinMode(PIN_IR_TX, OUTPUT);
  digitalWrite(PIN_IR_TX, LOW);

  pinMode(PIN_RX_PWR, OUTPUT);
  digitalWrite(PIN_RX_PWR, LOW);

  irsend.begin();
  safeTxLow();

  // Cấu hình bộ thu IR chuẩn theo repo (giảm lỗi nhiễu xung khi chạy Wi-Fi)
  irrecv.setUnknownThreshold(12);
  irrecv.setTolerance(35);

  memset(&sysState, 0, sizeof(sysState));
  memset(&acPending, 0, sizeof(acPending));
  acPending.temp = NAN;

  sysState.profileCount = 1;
  sysState.lastSentIdx  = -1;
  initDefaultProfileSlot(0, "Profile 1");
  strlcpy(sysState.statusMsg, "Sẵn sàng sao chép & phát lệnh", sizeof(sysState.statusMsg));

  irCmdQueue   = xQueueCreate(12, sizeof(IRCmdMessage));
  fsSaveQueue  = xQueueCreate(10, sizeof(SaveSlotMsg));
  logQueue     = xQueueCreate(12, 128);
  ledQueue     = xQueueCreate(8,  sizeof(LedEvent));
  mqttEvtQueue = xQueueCreate(8,  sizeof(MqttStatusMsg));
  stateMux     = xSemaphoreCreateMutex();
  fsMux        = xSemaphoreCreateMutex();
}

inline bool enqueueSaveSlot(uint8_t p, uint8_t b, Sig* sigPtr) {
  if (!sigPtr) return false;
  if (!fsSaveQueue) { delete sigPtr; return false; }
  SaveSlotMsg msg = {p, b, sigPtr};
  if (xQueueSend(fsSaveQueue, &msg, 0) != pdTRUE) {
    delete sigPtr;
    return false;
  }
  return true;
}

inline void irLoadInitialData() {
  loadProfilesMetadata();

  wifiPref.begin("wifi", true);
  bool wifiCleared = wifiPref.getBool("cleared", false);
  String s  = wifiPref.getString("ssid", "");
  String pw = wifiPref.getString("pass", "");
  wifiPref.end();
  if (!wifiCleared && s.length() == 0) {
    s  = WIFI_SSID;
    pw = WIFI_PASS;
  }
  strlcpy(sysState.savedSsid, s.c_str(), sizeof(sysState.savedSsid));
  strlcpy(sysState.savedPass, pw.c_str(), sizeof(sysState.savedPass));

  Preferences uiPref;
  uiPref.begin("ui", true);
  sysState.debugLedEnabled = uiPref.getBool("led", true); // Mặc định BẬT để chạy DEMO_PATTERN Fechner
  String dn = uiPref.getString("dname", "");
  uiPref.end();
  strlcpy(sysState.devName, dn.c_str(), sizeof(sysState.devName));

  refreshAllSlotCache();
}

// =========================================================================
// 6. HÀM PHÁT TÍN HIỆU (SLOT, UNIVERSAL CODE, STATEFUL AC CHUẨN REPO)
// =========================================================================
inline void fillStdAcState(const AcState& s, stdAc::state_t& out) {
  decode_type_t proto = (decode_type_t)s.proto;
  int16_t model = s.model;
  if (proto == PANASONIC_AC && model < 0) model = (int16_t)kPanasonicRkr;
  if (proto == MIRAGE && model < 0) model = 1; // KKG9AC1

  IRac::initState(&out, proto, model, s.power, acModeFromCode(s.mode),
                  acRoundTemp(s.temp, proto), true, acFanFromCode(s.fan),
                  acSwingVFromCode(s.swingv), stdAc::swingh_t::kOff,
                  (s.flags & AC_F_QUIET)  != 0,
                  (s.flags & AC_F_TURBO)  != 0,
                  (s.flags & AC_F_ECONO)  != 0,
                  (s.flags & AC_F_LIGHT)  != 0,
                  (s.flags & AC_F_FILTER) != 0,
                  (s.flags & AC_F_CLEAN)  != 0,
                  (s.flags & AC_F_BEEP)   != 0,
                  (s.flags & AC_F_SLEEP) ? 0 : -1, -1);
}

inline bool sendAcFromState(const AcState& cur, const AcState* prev = nullptr) {
  decode_type_t proto = (decode_type_t)cur.proto;
  if (proto == UNKNOWN || !IRac::isProtocolSupported(proto)) return false;

  stdAc::state_t desired, prevState;
  fillStdAcState(cur, desired);

  bool wasRxActive = pauseRxIfActive();

  bool ok = false;
  irac.next = desired;
  if (prev) {
    fillStdAcState(*prev, prevState);
    ok = irac.sendAc(desired, &prevState);
  } else {
    ok = irac.sendAc(desired, nullptr);
  }
  if (ok) irac.markAsSent();
  safeTxLow();

  resumeRxIfNeeded(wasRxActive);
  return ok;
}

inline void sendStatefulAcSimple(decode_type_t proto, bool on) {
  AcState tmp;
  acInitDefaultState(tmp, proto, -1, on);
  sendAcFromState(tmp, nullptr);
}

inline void transmitUnivCode(int idx) {
  if (idx < 0 || idx >= UNIV_COUNT) return;
  const UnivIRCode& c = UNIV_CODES[idx];
  if (c.isAc) {
    sendStatefulAcSimple(c.proto, true);
  } else {
    bool wasRxActive = pauseRxIfActive();
    irsend.send(c.proto, c.btns[0].code, c.btns[0].bits, c.repeat);
    safeTxLow();
    resumeRxIfNeeded(wasRxActive);
  }
  pushLedEvent(0, 0, 140, 1, 50);
  pushLog("[UNIV TX] [%d/%d] %s (%s)", idx + 1, UNIV_COUNT, c.label, typeToString(c.proto).c_str());
}

inline void formatAcStatusLine(const char* profName, const AcState& st, char* out, size_t maxLen) {
  char tBuf[12];
  formatTempShort(st.temp, tBuf, sizeof(tBuf));
  snprintf(out, maxLen, "%s (%s): %s · %s · %s · Fan %s · Swing %s",
           profName, typeToString((decode_type_t)st.proto).c_str(),
           st.power ? "BẬT" : "TẮT", tBuf,
           acModeLabel(st.mode), acFanLabel(st.fan), acSwingVLabel(st.swingv));
}

inline void queueAcUpdate(uint8_t profile, int8_t power, float temp, int8_t mode, int8_t fan,
                          int8_t swingv, int8_t turbo, int8_t quiet, int8_t econo, int8_t sleep,
                          bool immediate = false) {
  if (!stateMux) return;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    if (!acPending.has || acPending.profile != profile) {
      acPending = {};
      acPending.profile = profile;
      acPending.power = -1; acPending.temp = NAN; acPending.mode = -1; acPending.fan = -1;
      acPending.swingv = -1; acPending.turbo = -1; acPending.quiet = -1; acPending.econo = -1; acPending.sleep = -1;
    }
    if (power  >= 0) acPending.power  = power ? 1 : 0;
    if (!isnan(temp)) acPending.temp  = temp;
    if (mode   >= 0) acPending.mode   = mode;
    if (fan    >= 0) acPending.fan    = fan;
    if (swingv >= 0) acPending.swingv = swingv;
    if (turbo  >= 0) acPending.turbo  = turbo ? 1 : 0;
    if (quiet  >= 0) acPending.quiet  = quiet ? 1 : 0;
    if (econo  >= 0) acPending.econo  = econo ? 1 : 0;
    if (sleep  >= 0) acPending.sleep  = sleep ? 1 : 0;
    acPending.has    = true;
    acPending.lastMs = immediate ? (millis() - AC_CMD_BATCH_MS) : millis();
    xSemaphoreGive(stateMux);
  }
}

// Xử lý gom lệnh 300ms (theo xuLyHubCmd của repo nguồn)
inline void processAcPendingBatch() {
  AcPendingUpdate c = {};
  bool ready = false;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(15)) == pdTRUE) {
    if (acPending.has && (millis() - acPending.lastMs >= AC_CMD_BATCH_MS)) {
      c = acPending;
      acPending.has = false;
      ready = true;
    }
    xSemaphoreGive(stateMux);
  }
  if (!ready) return;

  uint8_t p = c.profile;
  if (p >= sysState.profileCount || sysState.profiles[p].kind != PKIND_AC) return;

  AcState prev = sysState.profiles[p].ac;
  AcState next = prev;
  decode_type_t proto = (decode_type_t)next.proto;
  if (proto == UNKNOWN || !IRac::isProtocolSupported(proto)) return;

  bool doi = false;
  bool tinhNang = false;

  if (!isnan(c.temp) && c.temp >= 16.0f && c.temp <= 32.0f) {
    next.temp = acRoundTemp(c.temp, proto);
    doi = true;
  }
  if (c.mode >= 0 && c.mode <= 4)   { next.mode = (uint8_t)c.mode; doi = true; }
  if (c.fan >= 0 && c.fan <= 5)     { next.fan = (uint8_t)c.fan; doi = true; }
  if (c.swingv >= 0 && c.swingv <= 4) { next.swingv = (uint8_t)c.swingv; doi = true; }

  if (c.turbo >= 0) {
    if (c.turbo) next.flags |= AC_F_TURBO; else next.flags &= ~AC_F_TURBO;
    tinhNang = true;
  }
  if (c.quiet >= 0 && acSupportsFeature(proto, next.model, "quiet")) {
    if (c.quiet) next.flags |= AC_F_QUIET; else next.flags &= ~AC_F_QUIET;
    tinhNang = true;
  }
  if (c.econo >= 0 && acSupportsFeature(proto, next.model, "econo")) {
    if (c.econo) next.flags |= AC_F_ECONO; else next.flags &= ~AC_F_ECONO;
    tinhNang = true;
  }
  if (c.sleep >= 0) {
    if (c.sleep) next.flags |= AC_F_SLEEP; else next.flags &= ~AC_F_SLEEP;
    tinhNang = true;
  }

  if (c.power < 0 && !doi && !tinhNang) return;

  bool needSend = true;
  if (c.power >= 0) {
    next.power = (c.power != 0);
  } else if (doi) {
    // Theo batNeuTat() của repo: chỉnh thông số chính khi máy đang tắt -> tự bật kèm
    if (!next.power) next.power = true;
  } else if (!next.power) {
    // Chỉ đổi cờ tính năng khi máy đang tắt: lưu lại, không tự bật máy
    needSend = false;
  }

  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    sysState.profiles[p].ac = next;
    refreshAcSlotDesc(p);
    xSemaphoreGive(stateMux);
  }

  if (needSend) {
    sendAcFromState(next, &prev);
    pushLedEvent(0, 0, 140, 1, 90);
  }
  markProfilesDirty(false);

  char msg[96];
  formatAcStatusLine(sysState.profiles[p].name, next, msg, sizeof(msg));
  setStatusMsg(msg, true);
  if (needSend) pushMqttEvent("ir_ac_sent", msg);
  pushLog("[AC CMD] %s%s", needSend ? "" : "(saved) ", msg);
}

inline void sendSlotNow(uint8_t p, uint8_t b) {
  if (p >= sysState.profileCount || b >= SLOTS) return;
  const char* bName = getCurBtnName(p, b);
  static Sig slotBuf;
  if (loadSlotFromFS(p, b, slotBuf)) {
    if (slotBuf.len > 0) {
      bool wasRx = pauseRxIfActive();
      irsend.sendRaw(slotBuf.raw, slotBuf.len, 38);
      safeTxLow();
      resumeRxIfNeeded(wasRx);
      pushLog("[IR TX] Phat RAW (%u) | %s -> %s", slotBuf.len, sysState.profiles[p].name, bName);
    } else if (slotBuf.bits == 0) {
      sendStatefulAcSimple((decode_type_t)slotBuf.type, slotBuf.value == 1);
      pushLog("[IR TX] Phat Stateful AC %s | %s -> %s", slotBuf.value ? "ON" : "OFF", sysState.profiles[p].name, bName);
    } else {
      bool wasRx = pauseRxIfActive();
      uint16_t repeat = (slotBuf.type == SONY) ? 2 : 0;
      irsend.send((decode_type_t)slotBuf.type, slotBuf.value, slotBuf.bits, repeat);
      safeTxLow();
      resumeRxIfNeeded(wasRx);
      pushLog("[IR TX] Phat %s 0x%s (%ub) | %s -> %s",
              typeToString((decode_type_t)slotBuf.type).c_str(),
              uint64ToString(slotBuf.value, 16).c_str(), slotBuf.bits, sysState.profiles[p].name, bName);
    }
    pushLedEvent(0, 0, 140, 1, 90);
    pushMqttEvent("ir_slot_sent", sysState.slotDesc[p][b]);

    char msg[80];
    snprintf(msg, sizeof(msg), "Đã phát '%s' (%s)", bName, sysState.slotDesc[p][b]);
    setStatusMsg(msg, true);
    return;
  }

  // Nếu là Profile Điều hòa Stateful: xử lý 5 nút cứng N0(ON/OFF), N1(+Nhiệt), N2(Swing), N3(-Nhiệt), N4(Fan)
  if (sysState.profiles[p].kind == PKIND_AC) {
    AcState prev = sysState.profiles[p].ac;
    AcState next = prev;
    decode_type_t proto = (decode_type_t)next.proto;
    float step = acSupportsHalfDeg(proto) ? 0.5f : 1.0f;
    if (next.temp < 16.0f || next.temp > 32.0f) next.temp = 26.0f;

    switch (b) {
      case 0: next.power = !next.power; break;
      case 1: next.power = true; next.temp = acRoundTemp(min(32.0f, next.temp + step), proto); break;
      case 2: next.power = true; next.swingv = (next.swingv + 1) % 5; break;
      case 3: next.power = true; next.temp = acRoundTemp(max(16.0f, next.temp - step), proto); break;
      case 4: next.power = true; next.fan = (next.fan + 1) % 6; break;
    }

    if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
      sysState.profiles[p].ac = next;
      refreshAcSlotDesc(p);
      xSemaphoreGive(stateMux);
    }

    sendAcFromState(next, &prev);
    markProfilesDirty(false);
    pushLedEvent(0, 0, 140, 1, 90);

    char msg[96];
    formatAcStatusLine(sysState.profiles[p].name, next, msg, sizeof(msg));
    setStatusMsg(msg, true);
    pushMqttEvent("ir_ac_sent", msg);
    pushLog("[AC TX] %s", msg);
    return;
  }

  char msg[72];
  snprintf(msg, sizeof(msg), "Nút '%s' (%s) chưa học lệnh!", bName, sysState.profiles[p].name);
  setStatusMsg(msg, false);
  pushLedEvent(120, 0, 0, 2, 70);
  pushMqttEvent("ir_slot_empty", bName);
  pushLog("[IR TX] Slot p=%d b=%d dang trong!", p + 1, b);
}

// =========================================================================
// 7. HỌC LỆNH (LEARN 10S), TỰ ĐO HÃNG ĐIỀU HÒA (15S) & UNIVERSAL SCANNER
// =========================================================================
inline void stopRxHardware() {
  irrecv.disableIRIn();
  digitalWrite(PIN_RX_PWR, LOW);
}

inline void startLearnMode(uint8_t p, uint8_t b) {
  if (p >= sysState.profileCount || b >= SLOTS) return;

  digitalWrite(PIN_RX_PWR, HIGH);
  vTaskDelay(pdMS_TO_TICKS(35)); // Đợi mắt thu VS1838B ổn định nguồn + AGC
  irrecv.enableIRIn();
  irrecv.resume();

  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    sysState.scanning     = false;
    sysState.detectingAc  = false;
    sysState.learning     = true;
    sysState.learnProfile = p;
    sysState.learnSlot    = b;
    sysState.learnStartMs = millis();
    snprintf(sysState.statusMsg, sizeof(sysState.statusMsg),
             "Đang chờ bấm remote gốc cho nút '%s' (10s)...", getCurBtnName(p, b));
    sysState.statusOk   = false;
    sysState.stateDirty = true;
    xSemaphoreGive(stateMux);
  }
  pushLog("[LEARN] Cho tin hieu remote cho %s - Nut '%s' (10s)...",
          sysState.profiles[p].name, getCurBtnName(p, b));
}

inline void stopLearnMode() {
  stopRxHardware();
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    sysState.learning    = false;
    sysState.detectingAc = false;
    sysState.stateDirty  = true;
    xSemaphoreGive(stateMux);
  }
}

inline void startAcDetectMode(uint8_t p) {
  if (p >= sysState.profileCount) return;

  digitalWrite(PIN_RX_PWR, HIGH);
  vTaskDelay(pdMS_TO_TICKS(35)); // Đợi mắt thu VS1838B ổn định nguồn + AGC
  irrecv.enableIRIn();
  irrecv.resume();

  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    sysState.scanning      = false;
    sysState.learning      = false;
    sysState.detectingAc   = true;
    sysState.detectProfile = p;
    sysState.detectStartMs = millis();
    strlcpy(sysState.statusMsg,
            "Hướng remote điều hòa vào mắt thu và bấm 1 nút bất kỳ (15s)...",
            sizeof(sysState.statusMsg));
    sysState.statusOk   = false;
    sysState.stateDirty = true;
    xSemaphoreGive(stateMux);
  }
  pushLog("[AC DETECT] Dang cho remote dieu hoa cho Profile %d (15s)...", p + 1);
}

inline int findNextUnivIdx(int fromIdx, UnivCat cat, int dir) {
  for (int step = 0; step < UNIV_COUNT; step++) {
    int idx = fromIdx + dir * step;
    if (idx < 0 || idx >= UNIV_COUNT) return -1;
    if (cat == CAT_ALL || UNIV_CODES[idx].cat == cat) return idx;
  }
  return -1;
}

inline void applyAcProtocolToProfile(uint8_t p, decode_type_t proto, int16_t model, const AcState* customState, const char* brandLabel) {
  if (p >= sysState.profileCount) return;
  static const char* const acBtns[SLOTS] = {"ON / OFF", "Nhiệt +", "Swing", "Nhiệt -", "Fan"};

  if (!fsMux || xSemaphoreTake(fsMux, pdMS_TO_TICKS(300)) == pdTRUE) {
    for (uint8_t b = 0; b < SLOTS; b++) {
      String pt = getSlotPath(p, b);
      if (LittleFS.exists(pt)) LittleFS.remove(pt);
    }
    if (fsMux) xSemaphoreGive(fsMux);
  }

  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(40)) == pdTRUE) {
    if (brandLabel && strlen(brandLabel) > 0 &&
        (strncmp(sysState.profiles[p].name, "Profile", 7) == 0 || strncmp(sysState.profiles[p].name, "ĐH ", 4) == 0)) {
      strlcpy(sysState.profiles[p].name, brandLabel, sizeof(sysState.profiles[p].name));
    }
    for (uint8_t b = 0; b < SLOTS; b++) {
      strlcpy(sysState.profiles[p].btnNames[b], acBtns[b], sizeof(sysState.profiles[p].btnNames[b]));
    }
    sysState.profiles[p].kind = PKIND_AC;
    if (customState) {
      sysState.profiles[p].ac = *customState;
    } else {
      acInitDefaultState(sysState.profiles[p].ac, proto, model, true);
    }
    refreshAcSlotDesc(p);
    xSemaphoreGive(stateMux);
  }
  markProfilesDirty(true);
}

inline void processIRCommand(const IRCmdMessage& msg) {
  switch (msg.type) {
    case CMD_STOP_ALL: {
      bool wasActive = sysState.learning || sysState.scanning || sysState.detectingAc;
      if (sysState.learning || sysState.detectingAc) stopLearnMode();
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.scanning    = false;
        sysState.detectingAc = false;
        if (sysState.lastSentIdx >= 0 && sysState.lastSentIdx < UNIV_COUNT) {
          snprintf(sysState.statusMsg, sizeof(sysState.statusMsg),
                   "Đã chốt mã: %s", UNIV_CODES[sysState.lastSentIdx].label);
          sysState.statusOk = true;
        } else if (wasActive) {
          strlcpy(sysState.statusMsg, "Đã dừng tiến trình", sizeof(sysState.statusMsg));
          sysState.statusOk = false;
        }
        xSemaphoreGive(stateMux);
      }
      safeTxLow();
      pushLog("[STOP] Da dung quet/hoc/do!");
      break;
    }

    case CMD_SET_PROFILE: {
      uint8_t np = (sysState.profileCount > 0) ? (msg.profile % sysState.profileCount) : 0;
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.currentProfile = np;
        snprintf(sysState.statusMsg, sizeof(sysState.statusMsg),
                 "Đang dùng: %s", sysState.profiles[np].name);
        sysState.statusOk = true;
        xSemaphoreGive(stateMux);
      }
      markProfilesDirty(false);
      pushLedEvent(100, 0, 120, np + 1, 110);
      char pStr[8]; snprintf(pStr, sizeof(pStr), "%d", np + 1);
      pushMqttEvent("profile_changed", pStr);
      pushLog("[Profile] Chuyen sang %s (#%d)", sysState.profiles[np].name, np + 1);
      break;
    }

    case CMD_NEXT_PROFILE: {
      uint8_t cnt = max((uint8_t)1, sysState.profileCount);
      uint8_t np = (sysState.currentProfile + 1) % cnt;
      IRCmdMessage m = {CMD_SET_PROFILE, np, 0, 0};
      processIRCommand(m);
      break;
    }

    case CMD_SEND_SLOT:
      if (sysState.learning || sysState.detectingAc) stopLearnMode();
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.scanning = false;
        xSemaphoreGive(stateMux);
      }
      sendSlotNow(msg.profile, msg.slot);
      break;

    case CMD_LEARN_SLOT:
      startLearnMode(msg.profile, msg.slot);
      break;

    case CMD_AC_DETECT_START:
      startAcDetectMode(msg.profile);
      break;

    case CMD_AC_CYCLE_VARIANT: {
      uint8_t p = msg.profile % max((uint8_t)1, sysState.profileCount);
      if (sysState.profiles[p].kind != PKIND_AC) break;
      const char* ds = acGroupForProfile(sysState.profiles[p]);
      if (!ds) {
        setStatusMsg("Hãng này chỉ có 1 biến thể protocol!", false);
        break;
      }
      int total = acCountProtoInList(ds);
      if (total <= 1) {
        setStatusMsg("Hãng này chỉ có 1 biến thể protocol!", false);
        break;
      }
      int curIdx = acProtoIdxInList(ds, (decode_type_t)sysState.profiles[p].ac.proto);
      int nextIdx = ((curIdx < 0 ? 0 : curIdx) + 1) % total;
      decode_type_t nextProto = acProtoAtInList(ds, nextIdx);
      if (nextProto == UNKNOWN || !IRac::isProtocolSupported(nextProto)) break;

      AcState nextSt = sysState.profiles[p].ac;
      nextSt.proto = (int16_t)nextProto;
      nextSt.model = (nextProto == MIRAGE) ? 1 : -1;
      nextSt.power = true;
      nextSt.temp  = acRoundTemp(nextSt.temp, nextProto);

      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.profiles[p].ac = nextSt;
        refreshAcSlotDesc(p);
        xSemaphoreGive(stateMux);
      }
      markProfilesDirty(true);
      sendAcFromState(nextSt, nullptr);
      pushLedEvent(0, 0, 140, 1, 90);

      char msgBuf[96];
      snprintf(msgBuf, sizeof(msgBuf), "Đã chuyển sang biến thể [%d/%d]: %s",
               nextIdx + 1, total, typeToString(nextProto).c_str());
      setStatusMsg(msgBuf, true);
      pushLog("[AC VARIANT] %s", msgBuf);
      break;
    }

    case CMD_DELETE_SLOT: {
      if (msg.profile < sysState.profileCount && msg.slot < SLOTS) {
        String pt = getSlotPath(msg.profile, msg.slot);
        if (!fsMux || xSemaphoreTake(fsMux, pdMS_TO_TICKS(300)) == pdTRUE) {
          if (LittleFS.exists(pt)) LittleFS.remove(pt);
          if (fsMux) xSemaphoreGive(fsMux);
        }
        if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
          sysState.slotDesc[msg.profile][msg.slot][0] = '\0';
          if (sysState.profiles[msg.profile].kind == PKIND_AC) {
            refreshAcSlotDesc(msg.profile);
          }
          xSemaphoreGive(stateMux);
        }
        char buf[72];
        snprintf(buf, sizeof(buf), "Đã xóa mã nút '%s'", getCurBtnName(msg.profile, msg.slot));
        setStatusMsg(buf, true);
        pushLog("[Storage] Da xoa slot P%d-%d", msg.profile + 1, msg.slot);
      }
      break;
    }

    case CMD_SCAN_START: {
      if (sysState.learning || sysState.detectingAc) stopLearnMode();
      UnivCat cat = (UnivCat)(msg.param % 4);
      int first = findNextUnivIdx(0, cat, +1);
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.scanning     = (first >= 0);
        sysState.scanCat      = cat;
        sysState.scanCursor   = first;
        sysState.lastSentIdx  = -1;
        sysState.lastScanMs   = 0;
        sysState.scanLabel[0] = '\0';
        strlcpy(sysState.statusMsg, "Đang quét mã Universal...", sizeof(sysState.statusMsg));
        xSemaphoreGive(stateMux);
      }
      pushLog("[SCAN] Bat dau Universal Scan (cat=%d)...", (int)cat);
      break;
    }

    case CMD_SCAN_PREV: {
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.scanning = false;
        xSemaphoreGive(stateMux);
      }
      if (sysState.lastSentIdx > 0) {
        int prev = findNextUnivIdx(sysState.lastSentIdx - 1, sysState.scanCat, -1);
        if (prev >= 0) {
          if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
            sysState.lastSentIdx = prev;
            strlcpy(sysState.scanLabel, UNIV_CODES[prev].label, sizeof(sysState.scanLabel));
            snprintf(sysState.scanProgress, sizeof(sysState.scanProgress), "%d/%d", prev + 1, UNIV_COUNT);
            snprintf(sysState.statusMsg, sizeof(sysState.statusMsg), "Đã lùi về: %s", UNIV_CODES[prev].label);
            sysState.statusOk = true;
            xSemaphoreGive(stateMux);
          }
          transmitUnivCode(prev);
        }
      }
      break;
    }

    case CMD_SCAN_NEXT: {
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.scanning = false;
        xSemaphoreGive(stateMux);
      }
      int startFrom = (sysState.lastSentIdx >= 0) ? (sysState.lastSentIdx + 1) : 0;
      int next = findNextUnivIdx(startFrom, sysState.scanCat, +1);
      if (next >= 0) {
        if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
          sysState.lastSentIdx = next;
          strlcpy(sysState.scanLabel, UNIV_CODES[next].label, sizeof(sysState.scanLabel));
          snprintf(sysState.scanProgress, sizeof(sysState.scanProgress), "%d/%d", next + 1, UNIV_COUNT);
          snprintf(sysState.statusMsg, sizeof(sysState.statusMsg), "Đã tiến tới: %s", UNIV_CODES[next].label);
          sysState.statusOk = true;
          xSemaphoreGive(stateMux);
        }
        transmitUnivCode(next);
      } else {
        setStatusMsg("Đã tới cuối danh sách mã!", false);
      }
      break;
    }

    case CMD_SCAN_TEST: {
      int idx = (msg.param < UNIV_COUNT) ? (int)msg.param : sysState.lastSentIdx;
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.scanning = false;
        if (idx >= 0 && idx < UNIV_COUNT) {
          sysState.lastSentIdx = idx;
          strlcpy(sysState.scanLabel, UNIV_CODES[idx].label, sizeof(sysState.scanLabel));
          snprintf(sysState.scanProgress, sizeof(sysState.scanProgress), "%d/%d", idx + 1, UNIV_COUNT);
        }
        xSemaphoreGive(stateMux);
      }
      if (idx >= 0 && idx < UNIV_COUNT) {
        transmitUnivCode(idx);
        char buf[64];
        snprintf(buf, sizeof(buf), "Đã bắn thử: %s", UNIV_CODES[idx].label);
        setStatusMsg(buf, true);
      }
      break;
    }

    case CMD_SCAN_SAVE: {
      int idx = (msg.param < UNIV_COUNT) ? (int)msg.param : sysState.lastSentIdx;
      uint8_t p = msg.profile % max((uint8_t)1, sysState.profileCount);
      uint8_t s = msg.slot % SLOTS;
      if (idx >= 0 && idx < UNIV_COUNT) {
        const UnivIRCode& c = UNIV_CODES[idx];
        Sig* sig = new (std::nothrow) Sig();
        if (!sig) break;
        memset(sig, 0, sizeof(Sig));
        sig->type  = c.proto;
        sig->bits  = c.isAc ? 0 : c.btns[0].bits;
        sig->value = c.isAc ? 1 : c.btns[0].code;
        sig->len   = 0;

        char desc[28];
        formatSigDesc(*sig, desc, sizeof(desc));

        if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
          strlcpy(sysState.slotDesc[p][s], desc, sizeof(desc));
          snprintf(sysState.statusMsg, sizeof(sysState.statusMsg),
                   "Đã lưu '%s' vào '%s'!", c.label, getCurBtnName(p, s));
          sysState.statusOk = true;
          xSemaphoreGive(stateMux);
        }
        enqueueSaveSlot(p, s, sig);
        pushLedEvent(0, 150, 0, 2, 120);
        pushLog("[UNIV SAVE] Luu '%s' (%s) -> P%d-%s", c.label, desc, p + 1, getCurBtnName(p, s));
      }
      break;
    }

    case CMD_SCAN_APPLY_ALL: {
      int idx = (msg.param < UNIV_COUNT) ? (int)msg.param : sysState.lastSentIdx;
      uint8_t p = msg.profile % max((uint8_t)1, sysState.profileCount);
      if (idx >= 0 && idx < UNIV_COUNT) {
        const UnivIRCode& c = UNIV_CODES[idx];
        if (c.isAc) {
          applyAcProtocolToProfile(p, c.proto, -1, nullptr, c.label);
          sendAcFromState(sysState.profiles[p].ac, nullptr);
          char buf[80];
          snprintf(buf, sizeof(buf), "Đã nạp trọn bộ 5 nút '%s' vào %s!", c.label, sysState.profiles[p].name);
          setStatusMsg(buf, true);
        } else {
          if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(40)) == pdTRUE) {
            if (strncmp(sysState.profiles[p].name, "Profile", 7) == 0 || strncmp(sysState.profiles[p].name, "ĐH ", 4) == 0) {
              strlcpy(sysState.profiles[p].name, c.label, sizeof(sysState.profiles[p].name));
            }
            for (uint8_t b = 0; b < SLOTS; b++) {
              strlcpy(sysState.profiles[p].btnNames[b], c.btns[b].name, sizeof(sysState.profiles[p].btnNames[b]));
            }
            sysState.profiles[p].kind = PKIND_GENERIC;
            snprintf(sysState.statusMsg, sizeof(sysState.statusMsg),
                     "Đã nạp trọn bộ 5 nút '%s' vào %s!", c.label, sysState.profiles[p].name);
            sysState.statusOk = true;
            xSemaphoreGive(stateMux);
          }
          for (uint8_t b = 0; b < SLOTS; b++) {
            Sig* sig = new (std::nothrow) Sig();
            if (!sig) continue;
            memset(sig, 0, sizeof(Sig));
            sig->type  = c.proto;
            sig->bits  = c.btns[b].bits;
            sig->value = c.btns[b].code;
            sig->len   = 0;
            char desc[28];
            formatSigDesc(*sig, desc, sizeof(desc));
            if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
              strlcpy(sysState.slotDesc[p][b], desc, sizeof(desc));
              xSemaphoreGive(stateMux);
            }
            enqueueSaveSlot(p, b, sig);
          }
          markProfilesDirty(true);
        }
        pushLedEvent(0, 150, 0, 3, 100);
        pushLog("[UNIV APPLY] Nap 5 nut '%s' -> P%d (%s)", c.label, p + 1, sysState.profiles[p].name);
      }
      break;
    }

    case CMD_SEND_DIRECT: {
      if (msg.proto != UNKNOWN) {
        bool wasRx = pauseRxIfActive();
        irsend.send(msg.proto, msg.code, msg.bits, msg.param);
        safeTxLow();
        resumeRxIfNeeded(wasRx);
        pushLedEvent(0, 0, 140, 1, 90);
        pushMqttEvent("ir_sent", typeToString(msg.proto).c_str());
        pushLog("[MQTT TX] Phat truc tiep %s 0x%llX (%ub)", typeToString(msg.proto).c_str(), msg.code, msg.bits);
      }
      break;
    }

    case CMD_SEND_RAW: {
      if (msg.rawPtr && msg.bits > 0) {
        uint16_t freq = (msg.param > 0) ? msg.param : 38;
        bool wasRx = pauseRxIfActive();
        irsend.sendRaw(msg.rawPtr, msg.bits, freq);
        safeTxLow();
        resumeRxIfNeeded(wasRx);
        delete[] msg.rawPtr;
        pushLedEvent(0, 0, 140, 1, 90);
        pushMqttEvent("ir_raw_sent", "");
        pushLog("[MQTT TX] Phat RAW %u xung (%ukHz)", msg.bits, freq);
      } else if (msg.rawPtr) {
        delete[] msg.rawPtr;
      }
      break;
    }

    default:
      break;
  }
}

// =========================================================================
// 8. STATE MACHINE NON-BLOCKING (CHẠY TRONG TASK 1)
// =========================================================================
inline void irStateMachineTick() {
  uint32_t now = millis();

  // 0. Gom lệnh điều hòa 300ms (chống gửi lặp khi chỉnh nhiều thông số cùng lúc)
  processAcPendingBatch();

  // 1. Universal Scanner tự động
  if (sysState.scanning) {
    if (now - sysState.lastScanMs >= SCAN_INTERVAL_MS) {
      sysState.lastScanMs = now;
      int idx = sysState.scanCursor;
      if (idx < 0 || idx >= UNIV_COUNT) {
        if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
          sysState.scanning = false;
          xSemaphoreGive(stateMux);
        }
        setStatusMsg("Đã quét hết danh sách thiết bị!", true);
        pushLedEvent(0, 150, 0, 2, 100);
        return;
      }

      transmitUnivCode(idx);

      int nextIdx = findNextUnivIdx(idx + 1, sysState.scanCat, +1);
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.lastSentIdx = idx;
        sysState.scanCursor  = nextIdx;
        if (nextIdx < 0) sysState.scanning = false;
        strlcpy(sysState.scanLabel, UNIV_CODES[idx].label, sizeof(sysState.scanLabel));
        snprintf(sysState.scanProgress, sizeof(sysState.scanProgress), "%d/%d", idx + 1, UNIV_COUNT);
        snprintf(sysState.statusMsg, sizeof(sysState.statusMsg),
                 "Đang thử [%s]: %s", sysState.scanProgress, sysState.scanLabel);
        sysState.stateDirty = true;
        xSemaphoreGive(stateMux);
      }

      if (nextIdx < 0) {
        setStatusMsg("Đã quét xong danh sách! Hãy bấm Lưu hoặc Thử lại", true);
        pushLedEvent(0, 150, 0, 2, 100);
      }
    }
    return;
  }

  // 2. Chế độ tự nhận dạng hãng & biến thể điều hòa từ remote gốc (theo repo nguồn)
  if (sysState.detectingAc) {
    decode_results r;
    // max_skip = 1: xử lý cả các remote Daikin gửi 6 bit mở đầu thay vì 5
    if (irrecv.decode(&r, NULL, 1)) {
      if (r.overflow || r.rawlen < 6 || r.value == kRepeat) {
        irrecv.resume();
        return;
      }

      stdAc::state_t st;
      bool giaiMa = IRAcUtils::decodeToState(&r, &st);
      if (giaiMa && IRac::isProtocolSupported(st.protocol)) {
        stopRxHardware();
        uint8_t dp = sysState.detectProfile % max((uint8_t)1, sysState.profileCount);

        AcState detected;
        detected.proto  = (int16_t)st.protocol;
        detected.model  = st.model;
        detected.power  = st.power;
        detected.temp   = (st.degrees >= 16.0f && st.degrees <= 32.0f) ? acRoundTemp(st.degrees, st.protocol) : 26.0f;
        detected.mode   = acCodeFromMode(st.mode);
        detected.fan    = acCodeFromFan(st.fanspeed);
        detected.swingv = acCodeFromSwingV(st.swingv);
        detected.flags  = 0;
        if (st.turbo)  detected.flags |= AC_F_TURBO;
        if (st.quiet)  detected.flags |= AC_F_QUIET;
        if (st.econo)  detected.flags |= AC_F_ECONO;
        if (st.light)  detected.flags |= AC_F_LIGHT;
        if (st.filter) detected.flags |= AC_F_FILTER;
        if (st.clean)  detected.flags |= AC_F_CLEAN;
        if (st.beep)   detected.flags |= AC_F_BEEP;
        if (st.sleep >= 0) detected.flags |= AC_F_SLEEP;

        char brandName[28];
        acFindBrandNameForProto(st.protocol, brandName, sizeof(brandName));

        if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
          sysState.detectingAc = false;
          xSemaphoreGive(stateMux);
        }

        applyAcProtocolToProfile(dp, st.protocol, st.model, &detected, brandName);
        irac.next = st;
        irac.markAsSent();

        char msg[96];
        char tBuf[12];
        formatTempShort(detected.temp, tBuf, sizeof(tBuf));
        snprintf(msg, sizeof(msg), "Nhận dạng OK: %s (%s) · %s %s",
                 brandName, typeToString(st.protocol).c_str(), tBuf, acModeLabel(detected.mode));
        setStatusMsg(msg, true);
        pushLedEvent(0, 150, 0, 3, 100);
        pushMqttEvent("ac_detected", typeToString(st.protocol).c_str());
        pushLog("[AC DETECT OK] P%d -> %s (%s, model=%d)", dp + 1, brandName, typeToString(st.protocol).c_str(), st.model);
        return;
      }

      if (r.decode_type != UNKNOWN) {
        char msg[88];
        snprintf(msg, sizeof(msg), "Đo được %s (%ub) nhưng không phải mã AC hỗ trợ!",
                 typeToString(r.decode_type).c_str(), (unsigned)r.bits);
        setStatusMsg(msg, false);
      } else {
        setStatusMsg("Tín hiệu chưa rõ (UNKNOWN), hãy bấm lại nút trên remote ĐH!", false);
      }
      irrecv.resume();
      return;
    }

    if (now - sysState.detectStartMs >= AC_DETECT_TIMEOUT_MS) {
      stopLearnMode();
      pushLedEvent(150, 0, 0, 3, 100);
      setStatusMsg("Hết 15s không nhận được tín hiệu remote điều hòa!", false);
      pushLog("[AC DETECT] Timeout 15s!");
    }
    return;
  }

  // 3. Chế độ học lệnh thông thường cho 1 nút (10s)
  if (!sysState.learning) return;

  decode_results r;
  if (irrecv.decode(&r, NULL, 1)) {
    bool simple = (r.decode_type != UNKNOWN && r.bits <= 64 && !hasACState(r.decode_type));
    uint16_t n = getCorrectedRawLength(&r);

    if (r.overflow || r.rawlen < 6 || r.value == kRepeat || (!simple && n > MAXRAW)) {
      irrecv.resume();
      return;
    }

    Sig* sig = new (std::nothrow) Sig();
    if (!sig) {
      irrecv.resume();
      return;
    }
    memset(sig, 0, sizeof(Sig));
    uint8_t lp    = sysState.learnProfile;
    uint8_t ls    = sysState.learnSlot;
    sig->type     = r.decode_type;
    sig->bits     = r.bits;
    sig->value    = r.value;

    if (!simple) {
      uint16_t* rawArr = resultToRawArray(&r);
      if (!rawArr) {
        delete sig;
        irrecv.resume();
        return;
      }
      sig->len = min(n, (uint16_t)MAXRAW);
      memcpy(sig->raw, rawArr, sig->len * sizeof(uint16_t));
      delete[] rawArr;
    }

    char desc[28];
    formatSigDesc(*sig, desc, sizeof(desc));

    if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
      strlcpy(sysState.slotDesc[lp][ls], desc, sizeof(desc));
      snprintf(sysState.statusMsg, sizeof(sysState.statusMsg),
               "Học thành công '%s': %s", getCurBtnName(lp, ls), desc);
      sysState.statusOk   = true;
      sysState.learning   = false;
      sysState.stateDirty = true;
      xSemaphoreGive(stateMux);
    }

    stopRxHardware();

    enqueueSaveSlot(lp, ls, sig);
    pushLedEvent(0, 150, 0, 2, 120);
    pushLog("[LEARN OK] P%d-%s -> %s", lp + 1, getCurBtnName(lp, ls), desc);
    return;
  }

  if (now - sysState.learnStartMs >= LEARN_TIMEOUT_MS) {
    stopLearnMode();
    pushLedEvent(150, 0, 0, 3, 100);
    pushMqttEvent("ir_learning_timeout", "");
    setStatusMsg("Hết 10s không nhận được tín hiệu remote!", false);
    pushLog("[LEARN] Timeout 10s!");
  }
}

inline bool enqueueIRCommand(const IRCmdMessage& msg) {
  if (!irCmdQueue || xQueueSend(irCmdQueue, &msg, 0) != pdTRUE) {
    if (msg.type == CMD_SEND_RAW && msg.rawPtr) {
      delete[] msg.rawPtr;
    }
    return false;
  }
  return true;
}
