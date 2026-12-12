#include "storage_manager.h"
#include "version.h"
#include "ir_ac.h"
#include "led_indicator.h"
#include "secrets.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <IRutils.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

String getSlotPath(uint8_t p, uint8_t b) {
  return "/" + String(p) + "_" + String(b);
}

const char* getCurBtnName(uint8_t p, uint8_t slot) {
  if (p < sysState.profileCount && slot < SLOTS) {
    return sysState.profiles[p].btnNames[slot];
  }
  return (slot < SLOTS) ? DEFAULT_BTN_NAMES[slot] : "Btn";
}

void formatSigDesc(const Sig& s, char* out, size_t maxLen) {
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

bool loadSlotFromFS(uint8_t p, uint8_t b, Sig& s) {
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

void saveSlotToFS(uint8_t profile, uint8_t slot, const Sig& sig) {
  if (sig.len > MAXRAW) return;
  if (fsMux && xSemaphoreTake(fsMux, pdMS_TO_TICKS(500)) != pdTRUE) {
    Serial.printf("[LittleFS] Timeout fsMux khi ghi slot P%d-%s!\n", profile + 1, getCurBtnName(profile, slot));
    return;
  }
  size_t expectLen = offsetof(Sig, raw) + (size_t)sig.len * sizeof(uint16_t);
  File f = LittleFS.open(getSlotPath(profile, slot), "w");
  size_t written = 0;
  if (f) {
    written = f.write((const uint8_t*)&sig, expectLen);
    f.close();
  }
  if (fsMux) xSemaphoreGive(fsMux);

  if (written == expectLen) {
    Serial.printf("[LittleFS] Da luu xong slot P%d-%s (%uB)!\n",
                  profile + 1, getCurBtnName(profile, slot), (unsigned)written);
  } else {
    Serial.printf("[LittleFS] Loi ghi slot P%d-%s (%u/%u)!\n",
                  profile + 1, getCurBtnName(profile, slot), (unsigned)written, (unsigned)expectLen);
  }
}

void refreshAcSlotDesc(uint8_t p) {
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

void refreshAllSlotCache() {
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

void initDefaultProfileSlot(uint8_t idx, const char* customName) {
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

bool saveProfilesMetadata() {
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
  doc["ver"] = 4;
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

void loadProfilesMetadata() {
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

void storageLoadAll() {
  loadProfilesMetadata();

  Preferences wifiPref;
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
  sysState.debugLedEnabled = uiPref.getBool("led", true);
  String dn = uiPref.getString("dname", "");
  uiPref.end();
  strlcpy(sysState.devName, dn.c_str(), sizeof(sysState.devName));

  refreshAllSlotCache();
}

bool buildStateJson(String& out) {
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

bool addProfileSafe(const char* newName, String* outErr) {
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

void renameProfileSafe(uint8_t p, const char* newName) {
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

void deleteProfileSafe(uint8_t p) {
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

void renameButtonSafe(uint8_t p, uint8_t s, const char* newName) {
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

bool toggleLedSafe() {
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

void renameDeviceSafe(const char* newName) {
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

void saveWifiSafe(const char* ssid, const char* pass) {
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

void clearWifiSafe() {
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
