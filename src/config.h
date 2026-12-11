#pragma once
#include <Arduino.h>

// ============================================================
//  CAU HINH PHAN CUNG CHUAN ESP32-C3 SUPER MINI / ZERO
// ============================================================

// --- Phien ban firmware ---
#ifndef FW_VERSION
  #define FW_VERSION "1.0.0"
#endif

// --- CHÂN HỒNG NGOẠI & LED & DHT11 ---
#define PIN_IR_TX    1     // GPIO 1: High-Z / LOW khi boot, chống cháy LED 100%!
#define PIN_IR_RX    7     // Chan OUT (Signal) cua mat thu IR VS1838B
#define PIN_RX_PWR   8     // Cap nguon (VCC) cho mat thu IR, chi bat khi hoc lenh!
#define PIN_DHT      9     // Chân DATA của DHT11 (GPIO9 khong vuong nut/IR/LED)
#define PIN_RGB_LED  10    // LED RGB WS2812 onboard

// --- 6 NUT NHAN VAT LY (Active LOW, Pull-up noi) ---
#define NBTN          6
#define SLOTS         5    // 5 nut lenh moi profile (N0=ON/OFF, N1..N4)
#define MAX_PROFILES  10   // Ho tro toi da 10 Profile dong
#define BTN_FUNC_IDX  5    // Nut N5 (FUNC) nam o chi so 5 (GPIO 0)

#define PIN_BTN_N0    5    // Nut N0 (Slot 0) -> GPIO 5
#define PIN_BTN_N1    3    // Nut N1 (Slot 1) -> GPIO 3
#define PIN_BTN_N2    4    // Nut N2 (Slot 2) -> GPIO 4
#define PIN_BTN_N3    6    // Nut N3 (Slot 3) -> GPIO 6
#define PIN_BTN_N4    2    // Nut N4 (Slot 4) -> GPIO 2
#define PIN_BTN_N5    0    // Nut N5 (FUNC)   -> GPIO 0

const uint8_t BTN_PINS[NBTN] = {PIN_BTN_N0, PIN_BTN_N1, PIN_BTN_N2, PIN_BTN_N3, PIN_BTN_N4, PIN_BTN_N5};
const char* const BTN_NAMES[NBTN] = {"ON/OFF (N0)", "N1", "N2", "N3", "N4", "FUNC (N5)"};
const char* const DEFAULT_BTN_NAMES[SLOTS] = {"ON / OFF", "Nút N1", "Nút N2", "Nút N3", "Nút N4"};

// --- THÔNG SỐ HỒNG NGOẠI & LƯU TRỮ ---
#define MAXRAW              700
#define HOLD_LEARN_MS       1500
#define HOLD_WIFI_MS        3000
#define LEARN_TIMEOUT_MS    10000UL
#define AC_DETECT_TIMEOUT_MS 15000UL
#define AC_CMD_BATCH_MS     300UL
#define SCAN_INTERVAL_MS    450UL
#define PROFILES_JSON_PATH  "/profiles.json"

// --- CẤU HÌNH MẠNG KÉP (STA + MQTT <-> AP FALLBACK) & FOTA ---
#define AP_SSID_NAME          "Universal-Smart-Remote"
#define AP_SSID_PASS          "12345678"
#define FALLBACK_TIMEOUT_MS   15000UL   // Mất WiFi/MQTT quá 15s -> Tự bật AP Fallback
#define MANUAL_AP_HOLD_MS     120000UL  // Giữ N5 3s -> Giữ AP tối thiểu 2 phút để cấu hình
#define ROLLBACK_TIMEOUT_MS   180000UL  // 180s chờ kết nối MQTT ổn định sau FOTA
#define WIFI_RETRY_INTERVAL_MS 15000UL
#define WIFI_RETRY_AP_MS      60000UL   // Giãn retry STA khi đang có client kết nối AP
#define MQTT_BUFFER_SIZE      2048
#define MQTT_KEEPALIVE_SEC    30
#define DHT_READ_INTERVAL_MS  10000UL   // Đọc DHT11 định kỳ 10s

// --- LED Patterns ---
enum LedPattern {
  PATTERN_VERSION_COLOR = 0,
  PATTERN_RAINBOW       = 1,
  PATTERN_STROBE        = 2,
  PATTERN_BREATHING     = 3,
  PATTERN_TRI_COLOR     = 4
};

#ifndef DEMO_PATTERN
  #define DEMO_PATTERN PATTERN_VERSION_COLOR
#endif
#ifndef DEMO_R
  #define DEMO_R 0
#endif
#ifndef DEMO_G
  #define DEMO_G 150
#endif
#ifndef DEMO_B
  #define DEMO_B 255
#endif
