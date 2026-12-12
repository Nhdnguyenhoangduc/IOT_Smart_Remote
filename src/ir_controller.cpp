#include "ir_controller.h"
#include "ir_ac.h"
#include "storage_manager.h"
#include <LittleFS.h>
#include <IRsend.h>
#include <IRrecv.h>
#include <IRutils.h>
#include <stdio.h>
#include <string.h>

static IRsend irsend(PIN_IR_TX);
static IRrecv irrecv(PIN_IR_RX, 1024, 50, true);
IRac irac(PIN_IR_TX);

void safeTxLow() {
  digitalWrite(PIN_IR_TX, LOW);
}

bool pauseRxIfActive() {
  bool was = (sysState.learning || sysState.detectingAc);
  if (was) irrecv.disableIRIn();
  return was;
}

void resumeRxIfNeeded(bool was) {
  if (was) {
    irrecv.enableIRIn();
    irrecv.resume();
  }
}

void irInitHardware() {
  pinMode(PIN_IR_TX, OUTPUT);
  digitalWrite(PIN_IR_TX, LOW);

  pinMode(PIN_RX_PWR, OUTPUT);
  digitalWrite(PIN_RX_PWR, LOW);

  irsend.begin();
  safeTxLow();

  irrecv.setUnknownThreshold(12);
  irrecv.setTolerance(35);

  initDefaultProfileSlot(0, "Profile 1");
}

void transmitUnivCode(int idx) {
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

void sendSlotNow(uint8_t p, uint8_t b) {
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

void stopRxHardware() {
  irrecv.disableIRIn();
  digitalWrite(PIN_RX_PWR, LOW);
}

void startLearnMode(uint8_t p, uint8_t b) {
  if (p >= sysState.profileCount || b >= SLOTS) return;

  digitalWrite(PIN_RX_PWR, HIGH);
  vTaskDelay(pdMS_TO_TICKS(35));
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

void stopLearnMode() {
  stopRxHardware();
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    sysState.learning    = false;
    sysState.detectingAc = false;
    sysState.stateDirty  = true;
    xSemaphoreGive(stateMux);
  }
}

void startAcDetectMode(uint8_t p) {
  if (p >= sysState.profileCount) return;

  digitalWrite(PIN_RX_PWR, HIGH);
  vTaskDelay(pdMS_TO_TICKS(35));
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

void processIRCommand(const IRCmdMessage& msg) {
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
      IRCmdMessage m = {CMD_SET_PROFILE, np, 0, 0, UNKNOWN, 0, 0, nullptr};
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

void irStateMachineTick() {
  uint32_t now = millis();

  processAcPendingBatch();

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

  if (sysState.detectingAc) {
    decode_results r;
    if (irrecv.decode(&r, NULL, 1)) {
      if (r.overflow || r.rawlen < 6 || r.value == kRepeat) {
        irrecv.resume();
        return;
      }

      stdAc::state_t st;
      if (IRAcUtils::decodeToState(&r, &st) && IRac::isProtocolSupported(st.protocol)) {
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
