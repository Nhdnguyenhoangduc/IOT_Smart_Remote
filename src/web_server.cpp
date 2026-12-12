#include "web_server.h"
#include "web_ui_assets.h"
#include "config.h"
#include "app_state.h"
#include "ir_database.h"
#include "ir_ac.h"
#include "storage_manager.h"
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static AsyncWebServer server(80);

static bool parseJsonBody(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total, JsonDocument& doc) {
  if (total == 0 || total > 4096) return false;
  if (index == 0) {
    if (request->_tempObject) {
      free(request->_tempObject);
      request->_tempObject = nullptr;
    }
    request->_tempObject = malloc(total + 1);
  }
  char* buf = (char*)request->_tempObject;
  if (!buf) return false;
  if (index + len <= total && len > 0) {
    memcpy(buf + index, data, len);
  }
  if (index + len == total) {
    buf[total] = '\0';
    DeserializationError err = deserializeJson(doc, buf, total);
    free(buf);
    request->_tempObject = nullptr;
    return !err;
  }
  return false;
}

static void sendStateJsonResponse(AsyncWebServerRequest* req) {
  String out;
  if (!buildStateJson(out)) {
    req->send(503, "application/json", "{\"msg\":\"Hệ thống đang bận!\"}");
    return;
  }
  req->send(200, "application/json", out);
}

void webServerInit() {
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
    AsyncWebServerResponse* response = request->beginResponse(200, "text/html", INDEX_HTML_GZ, sizeof(INDEX_HTML_GZ));
    response->addHeader("Content-Encoding", "gzip");
    response->addHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    request->send(response);
  });

  server.on("/api/state", HTTP_GET, [](AsyncWebServerRequest* req) {
    sendStateJsonResponse(req);
  });

  server.on("/api/profile/select", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      uint8_t np = (uint8_t)(doc["profile"] | 0) % max((uint8_t)1, sysState.profileCount);
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(30)) == pdTRUE) {
        sysState.currentProfile = np;
        snprintf(sysState.statusMsg, sizeof(sysState.statusMsg), "Đang dùng: %s", sysState.profiles[np].name);
        sysState.statusOk = true;
        xSemaphoreGive(stateMux);
      }
      IRCmdMessage msg = {CMD_SET_PROFILE, np, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);
      sendStateJsonResponse(req);
    });

  server.on("/api/profile/add", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      if (sysState.otaInProgress) {
        req->send(503, "application/json", "{\"msg\":\"Đang cập nhật firmware (OTA)!\"}");
        return;
      }
      String errMsg;
      if (!addProfileSafe(doc["name"] | "", &errMsg)) {
        req->send(400, "application/json", "{\"msg\":\"" + errMsg + "\"}");
        return;
      }
      sendStateJsonResponse(req);
    });

  server.on("/api/profile/rename", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      if (sysState.otaInProgress) {
        req->send(503, "application/json", "{\"msg\":\"Đang cập nhật firmware (OTA)!\"}");
        return;
      }
      renameProfileSafe((uint8_t)(doc["profile"] | 0), doc["name"] | "");
      sendStateJsonResponse(req);
    });

  server.on("/api/profile/delete", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      if (sysState.otaInProgress) {
        req->send(503, "application/json", "{\"msg\":\"Đang cập nhật firmware (OTA)!\"}");
        return;
      }
      deleteProfileSafe((uint8_t)(doc["profile"] | 0));
      sendStateJsonResponse(req);
    });

  server.on("/api/btn/rename", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      if (sysState.otaInProgress) {
        req->send(503, "application/json", "{\"msg\":\"Đang cập nhật firmware (OTA)!\"}");
        return;
      }
      renameButtonSafe((uint8_t)(doc["profile"] | 0), (uint8_t)(doc["slot"] | 0), doc["name"] | "");
      sendStateJsonResponse(req);
    });

  server.on("/api/send", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      uint8_t p = (uint8_t)(doc["profile"] | 0) % max((uint8_t)1, sysState.profileCount);
      uint8_t s = (uint8_t)(doc["slot"]    | 0) % SLOTS;
      IRCmdMessage msg = {CMD_SEND_SLOT, p, s, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);

      char resp[80];
      snprintf(resp, sizeof(resp), "{\"msg\":\"Đã gửi lệnh '%s'!\"}", getCurBtnName(p, s));
      req->send(200, "application/json", resp);
    });

  server.on("/api/learn", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      uint8_t p = (uint8_t)(doc["profile"] | 0) % max((uint8_t)1, sysState.profileCount);
      uint8_t s = (uint8_t)(doc["slot"]    | 0) % SLOTS;
      IRCmdMessage msg = {CMD_LEARN_SLOT, p, s, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);

      char resp[96];
      snprintf(resp, sizeof(resp), "{\"msg\":\"Đang học nút '%s' (10s)... Hãy bấm remote gốc!\"}", getCurBtnName(p, s));
      req->send(200, "application/json", resp);
    });

  server.on("/api/delete", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      uint8_t p = (uint8_t)(doc["profile"] | 0) % max((uint8_t)1, sysState.profileCount);
      uint8_t s = (uint8_t)(doc["slot"]    | 0) % SLOTS;
      if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        sysState.slotDesc[p][s][0] = '\0';
        snprintf(sysState.statusMsg, sizeof(sysState.statusMsg), "Đã xóa mã nút '%s'", getCurBtnName(p, s));
        sysState.statusOk = true;
        xSemaphoreGive(stateMux);
      }
      IRCmdMessage msg = {CMD_DELETE_SLOT, p, s, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);
      sendStateJsonResponse(req);
    });

  server.on("/api/scan/start", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      uint8_t cat = (uint8_t)(doc["cat"] | 1) % 4;
      IRCmdMessage msg = {CMD_SCAN_START, 0, 0, cat, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);
      req->send(200, "application/json", "{\"msg\":\"Bắt đầu quét mã Universal...\"}");
    });

  server.on("/api/scan/stop", HTTP_POST, [](AsyncWebServerRequest* req) {
    IRCmdMessage msg = {CMD_STOP_ALL, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(msg);
    req->send(200, "application/json", "{\"msg\":\"Đã DỪNG & CHỐT mã!\"}");
  });

  server.on("/api/scan/prev", HTTP_POST, [](AsyncWebServerRequest* req) {
    IRCmdMessage msg = {CMD_SCAN_PREV, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(msg);
    req->send(200, "application/json", "{\"msg\":\"Đã lùi 1 mã & bắn thử!\"}");
  });

  server.on("/api/scan/next", HTTP_POST, [](AsyncWebServerRequest* req) {
    IRCmdMessage msg = {CMD_SCAN_NEXT, 0, 0, 0, UNKNOWN, 0, 0, nullptr};
    enqueueIRCommand(msg);
    req->send(200, "application/json", "{\"msg\":\"Đã tiến 1 mã & bắn thử!\"}");
  });

  server.on("/api/univ/list", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(200, "application/json", buildUnivListJson());
  });

  server.on("/api/scan/test", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      uint8_t id = 255;
      JsonDocument doc;
      if (parseJsonBody(req, data, len, idx, total, doc)) {
        id = (uint8_t)(doc["id"] | 255);
      }
      IRCmdMessage msg = {CMD_SCAN_TEST, 0, 0, id, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);
      req->send(200, "application/json", "{\"msg\":\"Đã bắn thử mã!\"}");
    });

  server.on("/api/scan/save", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      uint8_t p  = (uint8_t)(doc["profile"] | 0) % max((uint8_t)1, sysState.profileCount);
      uint8_t s  = (uint8_t)(doc["slot"]    | 0) % SLOTS;
      uint8_t id = (uint8_t)(doc["id"]      | 255);
      IRCmdMessage msg = {CMD_SCAN_SAVE, p, s, id, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);
      char resp[80];
      snprintf(resp, sizeof(resp), "{\"msg\":\"Đã lưu vào '%s'!\"}", getCurBtnName(p, s));
      req->send(200, "application/json", resp);
    });

  server.on("/api/scan/apply", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      uint8_t p  = (uint8_t)(doc["profile"] | 0) % max((uint8_t)1, sysState.profileCount);
      uint8_t id = (uint8_t)(doc["id"]      | 255);
      IRCmdMessage msg = {CMD_SCAN_APPLY_ALL, p, 0, id, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);
      req->send(200, "application/json", "{\"msg\":\"Đã nạp trọn bộ 5 nút vào Profile!\"}");
    });

  server.on("/api/ac/set", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      uint8_t p = (uint8_t)(doc["profile"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      if (sysState.profiles[p].kind != PKIND_AC) {
        req->send(400, "application/json", "{\"msg\":\"Profile hiện tại không phải Điều hòa!\"}");
        return;
      }
      int8_t power  = doc["power"].is<bool>()  ? (doc["power"].as<bool>() ? 1 : 0) : (doc["power"].is<int>() ? (doc["power"].as<int>() ? 1 : 0) : -1);
      float  temp   = (doc["temp"].is<float>() || doc["temp"].is<int>()) ? doc["temp"].as<float>() : NAN;
      int8_t mode   = doc["mode"].is<int>()    ? (int8_t)doc["mode"].as<int>()   : -1;
      int8_t fan    = doc["fan"].is<int>()     ? (int8_t)doc["fan"].as<int>()    : -1;
      int8_t swingv = doc["swingv"].is<int>()  ? (int8_t)doc["swingv"].as<int>() : -1;
      int8_t turbo  = doc["turbo"].is<bool>()  ? (doc["turbo"].as<bool>() ? 1 : 0) : (doc["turbo"].is<int>() ? (doc["turbo"].as<int>() ? 1 : 0) : -1);
      int8_t quiet  = doc["quiet"].is<bool>()  ? (doc["quiet"].as<bool>() ? 1 : 0) : (doc["quiet"].is<int>() ? (doc["quiet"].as<int>() ? 1 : 0) : -1);
      int8_t econo  = doc["econo"].is<bool>()  ? (doc["econo"].as<bool>() ? 1 : 0) : (doc["econo"].is<int>() ? (doc["econo"].as<int>() ? 1 : 0) : -1);
      int8_t sleep  = doc["sleep"].is<bool>()  ? (doc["sleep"].as<bool>() ? 1 : 0) : (doc["sleep"].is<int>() ? (doc["sleep"].as<int>() ? 1 : 0) : -1);
      bool immediate = doc["immediate"] | false;

      queueAcUpdate(p, power, temp, mode, fan, swingv, turbo, quiet, econo, sleep, immediate);
      req->send(200, "application/json", "{\"msg\":\"Đã gửi lệnh Điều hòa!\"}");
    });

  server.on("/api/ac/detect", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      uint8_t p = sysState.currentProfile;
      if (parseJsonBody(req, data, len, idx, total, doc)) {
        p = (uint8_t)(doc["profile"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      }
      IRCmdMessage msg = {CMD_AC_DETECT_START, p, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);
      req->send(200, "application/json", "{\"msg\":\"Hướng remote điều hòa vào mắt thu và bấm 1 nút (15s)...\"}");
    });

  server.on("/api/ac/variant", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      uint8_t p = sysState.currentProfile;
      if (parseJsonBody(req, data, len, idx, total, doc)) {
        p = (uint8_t)(doc["profile"] | sysState.currentProfile) % max((uint8_t)1, sysState.profileCount);
      }
      IRCmdMessage msg = {CMD_AC_CYCLE_VARIANT, p, 0, 0, UNKNOWN, 0, 0, nullptr};
      enqueueIRCommand(msg);
      req->send(200, "application/json", "{\"msg\":\"Đang chuyển & bắn thử biến thể tiếp theo...\"}");
    });

  server.on("/api/wifi", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      if (sysState.otaInProgress) {
        req->send(503, "application/json", "{\"msg\":\"Đang cập nhật firmware (OTA)!\"}");
        return;
      }
      const char* ssid = doc["ssid"] | "";
      const char* pass = doc["pass"] | "";
      if (strlen(ssid) == 0) {
        req->send(400, "application/json", "{\"msg\":\"Tên WiFi không được trống!\"}");
        return;
      }
      saveWifiSafe(ssid, pass);
      pushLog("[WiFi Config] Da luu SSID='%s' -> Dang thu ket noi STA + MQTT!", ssid);
      req->send(200, "application/json", "{\"msg\":\"Đã lưu WiFi! Mạch đang kết nối STA & MQTT...\"}");
    });

  server.on("/api/wifi/clear", HTTP_POST, [](AsyncWebServerRequest* req) {
    if (sysState.otaInProgress) {
      req->send(503, "application/json", "{\"msg\":\"Đang cập nhật firmware (OTA)!\"}");
      return;
    }
    clearWifiSafe();
    pushLog("[WiFi Config] Da xoa WiFi da luu -> Chi chay AP Local!");
    req->send(200, "application/json", "{\"msg\":\"Đã xóa WiFi! Mạch chỉ chạy AP Local.\"}");
  });

  server.on("/api/led/toggle", HTTP_POST, [](AsyncWebServerRequest* req) {
    bool newSt = toggleLedSafe();
    req->send(200, "application/json", newSt ? "{\"msg\":\"Đã BẬT LED RGB (GPIO 10)!\"}" : "{\"msg\":\"Đã TẮT LED RGB (GPIO 10)!\"}");
  });

  server.on("/api/device/rename", HTTP_POST, [](AsyncWebServerRequest* req) {}, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t idx, size_t total) {
      JsonDocument doc;
      if (!parseJsonBody(req, data, len, idx, total, doc)) {
        if (idx + len == total) req->send(400, "application/json", "{\"msg\":\"JSON error\"}");
        return;
      }
      if (sysState.otaInProgress) {
        req->send(503, "application/json", "{\"msg\":\"Đang cập nhật firmware (OTA)!\"}");
        return;
      }
      renameDeviceSafe(doc["name"] | "");
      sendStateJsonResponse(req);
    });

  server.begin();
}
