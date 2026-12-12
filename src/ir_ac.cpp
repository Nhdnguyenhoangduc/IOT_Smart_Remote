#include "ir_ac.h"
#include "ir_controller.h"
#include "storage_manager.h"
#include <LittleFS.h>
#include <IRutils.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

const char* acModeLabel(uint8_t m) {
  static const char* const lbl[] = {"Auto", "Cool", "Heat", "Dry", "Fan"};
  return (m < 5) ? lbl[m] : "?";
}

const char* acFanLabel(uint8_t f) {
  static const char* const lbl[] = {"Auto", "Min", "Low", "Med", "High", "Max"};
  return (f < 6) ? lbl[f] : "?";
}

const char* acSwingVLabel(uint8_t s) {
  static const char* const lbl[] = {"Off", "Auto", "Low", "Mid", "High"};
  return (s < 5) ? lbl[s] : "Off";
}

stdAc::opmode_t acModeFromCode(uint8_t c) {
  switch (c) {
    case 0: return stdAc::opmode_t::kAuto;
    case 1: return stdAc::opmode_t::kCool;
    case 2: return stdAc::opmode_t::kHeat;
    case 3: return stdAc::opmode_t::kDry;
    case 4: return stdAc::opmode_t::kFan;
    default: return stdAc::opmode_t::kCool;
  }
}

uint8_t acCodeFromMode(stdAc::opmode_t m) {
  switch (m) {
    case stdAc::opmode_t::kAuto: return 0;
    case stdAc::opmode_t::kCool: return 1;
    case stdAc::opmode_t::kHeat: return 2;
    case stdAc::opmode_t::kDry:  return 3;
    case stdAc::opmode_t::kFan:  return 4;
    default: return 1;
  }
}

stdAc::fanspeed_t acFanFromCode(uint8_t c) {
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

uint8_t acCodeFromFan(stdAc::fanspeed_t f) {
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

stdAc::swingv_t acSwingVFromCode(uint8_t c) {
  switch (c) {
    case 0: return stdAc::swingv_t::kOff;
    case 1: return stdAc::swingv_t::kAuto;
    case 2: return stdAc::swingv_t::kLowest;
    case 3: return stdAc::swingv_t::kMiddle;
    case 4: return stdAc::swingv_t::kHighest;
    default: return stdAc::swingv_t::kOff;
  }
}

uint8_t acCodeFromSwingV(stdAc::swingv_t v) {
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

bool acSupportsHalfDeg(decode_type_t p) {
  return p == decode_type_t::DAIKIN || p == decode_type_t::FUJITSU_AC ||
         p == decode_type_t::MITSUBISHI_AC || p == decode_type_t::TCL112AC;
}

float acRoundTemp(float t, decode_type_t p) {
  float c = max(16.0f, min(32.0f, t));
  return acSupportsHalfDeg(p) ? (roundf(c * 2.0f) / 2.0f) : roundf(c);
}

bool acSupportsFeature(decode_type_t p, int16_t model, const char* feat) {
  if (p == decode_type_t::MIRAGE && model == 1) {
    if (!strcmp(feat, "quiet") || !strcmp(feat, "econo")) return false;
  }
  return true;
}

void acInitDefaultState(AcState& st, decode_type_t proto, int16_t model, bool powerOn) {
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
    st.swingv = 3;
  }
}

int acProtoIdxInList(const char* ds, decode_type_t t) {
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

int acCountProtoInList(const char* ds) {
  if (!ds || !*ds) return 0;
  int n = 1;
  for (const char* p = ds; *p; p++) if (*p == ',') n++;
  return n;
}

decode_type_t acProtoAtInList(const char* ds, int targetIdx) {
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

const char* acGroupForName(const char* profName) {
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

const char* acGroupForProto(decode_type_t t) {
  for (int i = 0; i < AC_GROUP_COUNT; i++) {
    if (acProtoIdxInList(AC_GROUPS[i][0], t) >= 0) return AC_GROUPS[i][0];
  }
  return nullptr;
}

const char* acGroupForProfile(const ProfileMeta& pm) {
  const char* byName = acGroupForName(pm.name);
  if (byName && acProtoIdxInList(byName, (decode_type_t)pm.ac.proto) >= 0) return byName;
  return acGroupForProto((decode_type_t)pm.ac.proto);
}

void acFindBrandNameForProto(decode_type_t t, char* out, size_t maxLen) {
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

void formatTempShort(float t, char* out, size_t maxLen) {
  int i = (int)t;
  if (fabsf(t - i) >= 0.25f) snprintf(out, maxLen, "%.1f°", t);
  else snprintf(out, maxLen, "%d°", i);
}

void formatAcStatusLine(const char* profName, const AcState& st, char* out, size_t maxLen) {
  char tBuf[12];
  formatTempShort(st.temp, tBuf, sizeof(tBuf));
  snprintf(out, maxLen, "%s (%s): %s · %s · %s · Fan %s · Swing %s",
           profName, typeToString((decode_type_t)st.proto).c_str(),
           st.power ? "BẬT" : "TẮT", tBuf,
           acModeLabel(st.mode), acFanLabel(st.fan), acSwingVLabel(st.swingv));
}

void fillStdAcState(const AcState& s, stdAc::state_t& out) {
  decode_type_t proto = (decode_type_t)s.proto;
  int16_t model = s.model;
  if (proto == PANASONIC_AC && model < 0) model = (int16_t)kPanasonicRkr;
  if (proto == MIRAGE && model < 0) model = 1;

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

bool sendAcFromState(const AcState& cur, const AcState* prev) {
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

void sendStatefulAcSimple(decode_type_t proto, bool on) {
  AcState tmp;
  acInitDefaultState(tmp, proto, -1, on);
  sendAcFromState(tmp, nullptr);
}

void queueAcUpdate(uint8_t profile, int8_t power, float temp, int8_t mode, int8_t fan,
                   int8_t swingv, int8_t turbo, int8_t quiet, int8_t econo, int8_t sleep,
                   bool immediate) {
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

void processAcPendingBatch() {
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

  bool changed = false;
  bool flagChanged = false;

  if (!isnan(c.temp) && c.temp >= 16.0f && c.temp <= 32.0f) {
    next.temp = acRoundTemp(c.temp, proto);
    changed = true;
  }
  if (c.mode >= 0 && c.mode <= 4)     { next.mode = (uint8_t)c.mode; changed = true; }
  if (c.fan >= 0 && c.fan <= 5)       { next.fan = (uint8_t)c.fan; changed = true; }
  if (c.swingv >= 0 && c.swingv <= 4) { next.swingv = (uint8_t)c.swingv; changed = true; }

  if (c.turbo >= 0) {
    if (c.turbo) next.flags |= AC_F_TURBO; else next.flags &= ~AC_F_TURBO;
    flagChanged = true;
  }
  if (c.quiet >= 0 && acSupportsFeature(proto, next.model, "quiet")) {
    if (c.quiet) next.flags |= AC_F_QUIET; else next.flags &= ~AC_F_QUIET;
    flagChanged = true;
  }
  if (c.econo >= 0 && acSupportsFeature(proto, next.model, "econo")) {
    if (c.econo) next.flags |= AC_F_ECONO; else next.flags &= ~AC_F_ECONO;
    flagChanged = true;
  }
  if (c.sleep >= 0) {
    if (c.sleep) next.flags |= AC_F_SLEEP; else next.flags &= ~AC_F_SLEEP;
    flagChanged = true;
  }

  if (c.power < 0 && !changed && !flagChanged) return;

  bool needSend = true;
  if (c.power >= 0) {
    next.power = (c.power != 0);
  } else if (changed) {
    if (!next.power) next.power = true;
  } else if (!next.power) {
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

void applyAcProtocolToProfile(uint8_t p, decode_type_t proto, int16_t model,
                              const AcState* customState, const char* brandLabel) {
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
