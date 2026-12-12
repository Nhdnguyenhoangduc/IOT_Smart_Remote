#pragma once
#include <Arduino.h>

// Chan hong ngoai, cam bien DHT11 va LED RGB
#define PIN_IR_TX    1   // Giữ LOW lúc khởi động để tránh quá nhiệt LED IR
#define PIN_IR_RX    7   // Chân tín hiệu mắt thu VS1838B
#define PIN_RX_PWR   8   // Cấp nguồn mắt thu IR (chỉ bật khi học/đo mã)
#define PIN_DHT      9   // Chân DATA DHT11
#define PIN_RGB_LED  10  // LED RGB WS2812 onboard

// 6 nut nhan vat ly (Active LOW, Pull-up noi)
#define NBTN          6
#define SLOTS         5
#define MAX_PROFILES  10
#define BTN_FUNC_IDX  5

#define PIN_BTN_N0    5
#define PIN_BTN_N1    3
#define PIN_BTN_N2    4
#define PIN_BTN_N3    6
#define PIN_BTN_N4    2
#define PIN_BTN_N5    0

static const uint8_t BTN_PINS[NBTN] = {
  PIN_BTN_N0, PIN_BTN_N1, PIN_BTN_N2, PIN_BTN_N3, PIN_BTN_N4, PIN_BTN_N5
};
static const char* const BTN_NAMES[NBTN] = {
  "ON/OFF (N0)", "N1", "N2", "N3", "N4", "FUNC (N5)"
};
static const char* const DEFAULT_BTN_NAMES[SLOTS] = {
  "ON / OFF", "Nút N1", "Nút N2", "Nút N3", "Nút N4"
};

// Thong so hong ngoai & luu tru
#define MAXRAW               700
#define HOLD_LEARN_MS        1500
#define HOLD_WIFI_MS         3000
#define LEARN_TIMEOUT_MS     10000UL
#define AC_DETECT_TIMEOUT_MS 15000UL
#define AC_CMD_BATCH_MS      300UL
#define SCAN_INTERVAL_MS     450UL
#define PROFILES_JSON_PATH   "/profiles.json"

// Mang kep (STA + MQTT <-> AP Fallback) & OTA
#define AP_SSID_NAME           "Universal-Smart-Remote"
#define AP_SSID_PASS           "12345678"
#define AP_WIFI_CHANNEL        6
#define AP_MAX_CLIENTS         4
#define AP_IDLE_GRACE_MS       15000UL
#define FALLBACK_TIMEOUT_MS    15000UL
#define MANUAL_AP_HOLD_MS      120000UL
#define ROLLBACK_TIMEOUT_MS    180000UL
#define WIFI_RETRY_INTERVAL_MS 15000UL
#define WIFI_RETRY_AP_MS       60000UL
#define WIFI_TX_POWER          WIFI_POWER_13dBm
#define MQTT_BUFFER_SIZE       2048
#define MQTT_KEEPALIVE_SEC     15
#define DHT_READ_INTERVAL_MS   10000UL
#define STATUS_HEARTBEAT_MS    30000UL
