#include "ir_database.h"
#include <ArduinoJson.h>

const char* const AC_GROUPS[][2] = {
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
const int AC_GROUP_COUNT = sizeof(AC_GROUPS) / sizeof(AC_GROUPS[0]);

const UnivIRCode UNIV_CODES[] = {
  // TV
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

  // Quat
  {CAT_FAN, "Quạt Mitsubishi",    NEC,         1, false, {{"ON / OFF", 0xC364C03F, 32}, {"Tốc độ", 0xC364807F, 32}, {"Quay", 0xC36440BF, 32}, {"Hẹn giờ", 0xC36420DF, 32}, {"Chế độ", 0xC364A05F, 32}}},
  {CAT_FAN, "Quạt Panasonic",     NEC,         1, false, {{"ON / OFF", 0x02FD48B7, 32}, {"Tốc độ", 0x02FD58A7, 32}, {"Quay", 0x02FD08F7, 32}, {"Hẹn giờ", 0x02FD7887, 32}, {"Chế độ", 0x02FDD827, 32}}},
  {CAT_FAN, "Quạt Senko",         NEC,         1, false, {{"ON / OFF", 0x00FF02FD, 32}, {"Tốc độ", 0x00FF629D, 32}, {"Quay", 0x00FF22DD, 32}, {"Hẹn giờ", 0x00FFC23D, 32}, {"Chế độ", 0x00FFA25D, 32}}},
  {CAT_FAN, "Quạt Vinawind",      NEC,         1, false, {{"ON / OFF", 0x00FF9867, 32}, {"Tốc độ", 0x00FF6897, 32}, {"Quay", 0x00FFB04F, 32}, {"Hẹn giờ", 0x00FF30CF, 32}, {"Chế độ", 0x00FF18E7, 32}}},
  {CAT_FAN, "Quạt Asia/Sunhouse", NEC,         1, false, {{"ON / OFF", 0x00FF629D, 32}, {"Tốc độ", 0x00FFA857, 32}, {"Quay", 0x00FF22DD, 32}, {"Hẹn giờ", 0x00FFC23D, 32}, {"Chế độ", 0x00FF02FD, 32}}},
  {CAT_FAN, "Quạt Kangaroo",      NEC,         1, false, {{"ON / OFF", 0x00FFA25D, 32}, {"Tốc độ", 0x00FF629D, 32}, {"Quay", 0x00FFE21D, 32}, {"Hẹn giờ", 0x00FF22DD, 32}, {"Chế độ", 0x00FF02FD, 32}}},
  {CAT_FAN, "Quạt Electrolux",    NEC,         1, false, {{"ON / OFF", 0x04FB08F7, 32}, {"Tốc độ", 0x04FB28D7, 32}, {"Quay", 0x04FB48B7, 32}, {"Hẹn giờ", 0x04FB6897, 32}, {"Chế độ", 0x04FB8877, 32}}},
  {CAT_FAN, "Quạt Midea",         NEC,         1, false, {{"ON / OFF", 0x00FF02FD, 32}, {"Tốc độ", 0x00FF629D, 32}, {"Quay", 0x00FFE21D, 32}, {"Hẹn giờ", 0x00FF22DD, 32}, {"Chế độ", 0x00FFA25D, 32}}},
  {CAT_FAN, "Quạt Hatari",        NEC,         1, false, {{"ON / OFF", 0x807FA05F, 32}, {"Tốc độ", 0x807F609F, 32}, {"Quay", 0x807F807F, 32}, {"Hẹn giờ", 0x807FC03F, 32}, {"Chế độ", 0x807FE01F, 32}}},

  // Dieu hoa Stateful
  {CAT_AC, "ĐH Daikin 1 (DAIKIN)",           DAIKIN,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 2 (DAIKIN2)",          DAIKIN2,       0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 3 (DAIKIN216)",        DAIKIN216,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 4 (DAIKIN176)",        DAIKIN176,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 5 (DAIKIN160)",        DAIKIN160,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 6 (DAIKIN152)",        DAIKIN152,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 7 (DAIKIN128)",        DAIKIN128,     0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Daikin 8 (DAIKIN64)",         DAIKIN64,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Panasonic",                   PANASONIC_AC,  0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH LG 1 (LG2)",                  LG2,           0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH LG 2 (LG)",                   LG,            0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Samsung",                     SAMSUNG_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Toshiba",                     TOSHIBA_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Mitsubishi 1 (AC)",           MITSUBISHI_AC, 0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Mitsubishi 2 (112)",          MITSUBISHI112, 0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Gree",                        GREE,          0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Midea 1 (MIDEA)",             MIDEA,         0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Midea 2 (COOLIX)",            COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Carrier",                     CARRIER_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Sharp",                       SHARP_AC,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Hitachi",                     HITACHI_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Haier / Aqua",                HAIER_AC,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Fujitsu / General",           FUJITSU_AC,    0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH TCL",                         TCL112AC,      0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Coolix",                      COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Mirage / Sumikura",           MIRAGE,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Casper / Reetech 1 (Gree)",   GREE,          0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Casper / Reetech 2 (Coolix)", COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Casper / Reetech 3 (Midea)",  MIDEA,         0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Funiki 1 (Coolix)",           COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Funiki 2 (Midea)",            MIDEA,         0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Funiki 3 (Gree)",             GREE,          0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Nagakawa 1 (Coolix)",         COOLIX,        0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Nagakawa 2 (Gree)",           GREE,          0, true, AC_STD_BTNS},
  {CAT_AC, "ĐH Nagakawa 3 (Midea)",          MIDEA,         0, true, AC_STD_BTNS}
};
const int UNIV_COUNT = sizeof(UNIV_CODES) / sizeof(UNIV_CODES[0]);

String buildUnivListJson() {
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

int findNextUnivIdx(int fromIdx, UnivCat cat, int dir) {
  for (int step = 0; step < UNIV_COUNT; step++) {
    int idx = fromIdx + dir * step;
    if (idx < 0 || idx >= UNIV_COUNT) return -1;
    if (cat == CAT_ALL || UNIV_CODES[idx].cat == cat) return idx;
  }
  return -1;
}
