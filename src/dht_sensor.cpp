#include "dht_sensor.h"
#include "config.h"
#include "app_state.h"
#include "network_manager.h"
#include <DHT.h>
#include <math.h>

static DHT dht(PIN_DHT, DHT11);
static uint32_t lastDhtReadMs = 0;

void dhtInit() {
  dht.begin();
  lastDhtReadMs = millis() - (DHT_READ_INTERVAL_MS - 1500UL - (esp_random() % 2000UL));
}

void dhtLoop(uint32_t now) {
  bool irBusy = (sysState.learning || sysState.detectingAc || sysState.scanning || sysState.otaInProgress);
  if (irBusy || (now - lastDhtReadMs < DHT_READ_INTERVAL_MS)) return;

  lastDhtReadMs = now;
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t) && !isnan(h)) {
    sysState.temp       = t;
    sysState.hum        = h;
    sysState.dhtValid   = true;
    sysState.stateDirty = true;
    Serial.printf("[DHT11] Nhiet do: %.1f C | Do am: %.1f %%\n", t, h);
    mqttPublishDHT(t, h);
  } else {
    sysState.dhtValid = false;
  }
}
