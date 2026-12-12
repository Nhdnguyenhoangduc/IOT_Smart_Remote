#include "button_manager.h"
#include "config.h"
#include "app_state.h"
#include <OneButton.h>
#include <driver/gpio.h>

static OneButton btnN0;
static OneButton btnN1;
static OneButton btnN2;
static OneButton btnN3;
static OneButton btnN4;
static OneButton btnN5;

static void IRAM_ATTR isrButtonChanged() {
  if (irTaskHandle != nullptr) {
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(irTaskHandle, &xHigherPriorityTaskWoken);
    if (xHigherPriorityTaskWoken) portYIELD_FROM_ISR();
  }
}

static void triggerSlotClick(uint8_t slot) {
  pushLog("[BTN] Click N%d (GPIO %d)", slot, BTN_PINS[slot]);
  if (sysState.scanning || sysState.learning || sysState.detectingAc) {
    IRCmdMessage m = {CMD_STOP_ALL, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
    return;
  }
  IRCmdMessage m = {CMD_SEND_SLOT, sysState.currentProfile, slot, 0, UNKNOWN, 0, 0, nullptr};
  enqueueIRCommand(m);
}

static void triggerSlotHold(uint8_t slot) {
  pushLog("[BTN] Hold N%d (GPIO %d)", slot, BTN_PINS[slot]);
  IRCmdMessage m = {CMD_LEARN_SLOT, sysState.currentProfile, slot, 0, UNKNOWN, 0, 0, nullptr};
  enqueueIRCommand(m);
}

static void onN0Click() { triggerSlotClick(0); }
static void onN0Hold()  { triggerSlotHold(0);  }
static void onN1Click() { triggerSlotClick(1); }
static void onN1Hold()  { triggerSlotHold(1);  }
static void onN2Click() { triggerSlotClick(2); }
static void onN2Hold()  { triggerSlotHold(2);  }
static void onN3Click() { triggerSlotClick(3); }
static void onN3Hold()  { triggerSlotHold(3);  }
static void onN4Click() { triggerSlotClick(4); }
static void onN4Hold()  { triggerSlotHold(4);  }

static void onN5Click() {
  if (sysState.scanning || sysState.learning || sysState.detectingAc) {
    IRCmdMessage m = {CMD_STOP_ALL, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(m);
    return;
  }
  IRCmdMessage m = {CMD_NEXT_PROFILE, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
  enqueueIRCommand(m);
}

static void onN5Hold3s() {
  sysState.forceApMode = true;
  pushLedEvent(0, 120, 120, 4, 70);
  pushMqttEvent("func_held_3s");
  pushLog("[WiFi AP] Nut N5 (GPIO 0) giu 3s -> Ep bat AP Fallback!");
  setStatusMsg("Đã bật chế độ Phát WiFi AP (2 phút)", true);
}

void buttonsInit() {
  OneButton* allBtns[NBTN] = {&btnN0, &btnN1, &btnN2, &btnN3, &btnN4, &btnN5};
  for (uint8_t i = 0; i < NBTN; i++) {
    gpio_reset_pin((gpio_num_t)BTN_PINS[i]);
    allBtns[i]->setup(BTN_PINS[i], INPUT_PULLUP, true);
    allBtns[i]->setDebounceMs(25);
    allBtns[i]->setClickMs(250);
    allBtns[i]->setPressMs((i == BTN_FUNC_IDX) ? HOLD_WIFI_MS : HOLD_LEARN_MS);
    allBtns[i]->reset();
  }

  btnN0.attachClick(onN0Click); btnN0.attachLongPressStart(onN0Hold);
  btnN1.attachClick(onN1Click); btnN1.attachLongPressStart(onN1Hold);
  btnN2.attachClick(onN2Click); btnN2.attachLongPressStart(onN2Hold);
  btnN3.attachClick(onN3Click); btnN3.attachLongPressStart(onN3Hold);
  btnN4.attachClick(onN4Click); btnN4.attachLongPressStart(onN4Hold);
  btnN5.attachClick(onN5Click); btnN5.attachLongPressStart(onN5Hold3s);

  for (uint8_t p : BTN_PINS) {
    attachInterrupt(digitalPinToInterrupt(p), isrButtonChanged, CHANGE);
  }

  delay(5);
  Serial.printf("[BTN INIT] N0(G5)=%d N1(G3)=%d N2(G4)=%d N3(G6)=%d N4(G2)=%d N5(G0)=%d\n",
                digitalRead(PIN_BTN_N0), digitalRead(PIN_BTN_N1), digitalRead(PIN_BTN_N2),
                digitalRead(PIN_BTN_N3), digitalRead(PIN_BTN_N4), digitalRead(PIN_BTN_N5));
}

void buttonsTick() {
  btnN0.tick();
  btnN1.tick();
  btnN2.tick();
  btnN3.tick();
  btnN4.tick();
  btnN5.tick();
}
