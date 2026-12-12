#pragma once
#include <Arduino.h>
#include <IRremoteESP8266.h>
#include "config.h"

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
  UnivBtnDef btns[SLOTS];
};

#define AC_STD_BTNS {{"ON / OFF", 1, 0}, {"Nhiệt +", 2, 0}, {"Swing", 3, 0}, {"Nhiệt -", 4, 0}, {"Fan", 5, 0}}

extern const char* const AC_GROUPS[][2];
extern const int AC_GROUP_COUNT;
extern const UnivIRCode UNIV_CODES[];
extern const int UNIV_COUNT;

String buildUnivListJson();
int findNextUnivIdx(int fromIdx, UnivCat cat, int dir);
