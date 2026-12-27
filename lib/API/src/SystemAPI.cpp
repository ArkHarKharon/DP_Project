#include "SystemAPI.hpp"
#include "AppConfig.hpp"
#include "WiFiManager.hpp"
#include "BatteryMonitor.hpp"
#include "OledManager.hpp"
#include "TimeSync.hpp"
#include "ITransport.hpp"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// ---- Отложенная перезагрузка вне потока async-сервера --------------
// Ответ 200 должен уйти в сокет до ESP.restart(), поэтому перезагрузка
// выполняется отдельной одноразовой задачей, а не в обработчике.
static void sysRestartTask(void*) {
    vTaskDelay(pdMS_TO_TICKS(300));
    ESP.restart();
}

// ---- Вспомогательная: аккумуляция тела запроса -------------------
static bool sysAccumBody(AsyncWebServerRequest* req,
                          uint8_t* data, size_t len,
                          size_t index, size_t total, String& out) {
    if (index == 0) {
        char* buf = (char*)malloc(total + 1);
        if (!buf) { req->send(500, "application/json",
                              R"({"status":"error","msg":"oom"})"); return false; }
        req->_tempObject = buf;
    }
    if (!req->_tempObject) return false;
    char* buf = (char*)req->_tempObject;
    memcpy(buf + index, data, len);
    if (index + len >= total) {
        buf[total] = '\0'; out = String(buf);
        free(req->_tempObject); req->_tempObject = nullptr;
        return true;
    }
    return false;
}

// ---- Загрузка секции в JSON для ответа ---------------------------
static String configSectionToJSON(const String& section) {
    const char* path = nullptr;
    if (section == "wifi")              path = WiFiConfig::FILE;
    else if (section == "telemetry")    path = TelemetryConfig::FILE;
    else if (section == "integrations") path = IntegrationsConfig::FILE;
    else if (section == "hardware")     path = HardwareConfig::FILE;
    else if (section == "device")       path = DeviceConfig::FILE;
    else if (section == "timeouts")     path = TimeOutsConfig::FILE;
    else {
        JsonDocument err;
        err["status"] = "error";
        err["msg"] = "unknown section";
        String out;
        serializeJson(err, out);
        return out;
    }

    JsonDocument doc;
    if (AppConfig::loadJSON(section.c_str(), path, doc)) {
        String out;
        serializeJson(doc, out);
        return out;
    } else {
        JsonDocument fallback;
        fallback["status"] = "error";
        fallback["msg"] = "config file missing or broken";
        String out;
        serializeJson(fallback, out);
        return out;
    }
}

// ---- Применение JSON к секции конфига ----------------------------
static bool applyConfigSection(const String& section, const String& body) {
    auto& cfg = AppConfig::instance();

    JsonDocument doc;
    if (deserializeJson(doc, body) != DeserializationError::Ok) return false;

    if (section == "wifi") {
        if (doc["ssid"].is<const char*>())       cfg.wifi.ssid       = doc["ssid"].as<String>();
        if (doc["password"].is<const char*>())   cfg.wifi.password   = doc["password"].as<String>();
        if (doc["apPassword"].is<const char*>()) cfg.wifi.apPassword = doc["apPassword"].as<String>();
        return cfg.wifi.save();
    }
    if (section == "telemetry") {
        if (doc["enabled"].is<bool>()) cfg.telemetry.enabled = doc["enabled"].as<bool>();
        cfg.telemetry.intervalMs = doc["intervalMs"] | cfg.telemetry.intervalMs;
        cfg.telemetry.maxBytes   = doc["maxBytes"]   | cfg.telemetry.maxBytes;
        // Нижняя граница периода: чаще раза в 5 с историю писать бессмысленно.
        if (cfg.telemetry.intervalMs < 5000) cfg.telemetry.intervalMs = 5000;
        return cfg.telemetry.save();
    }
    if (section == "integrations") {
        cfg.integrations.servers.clear();
        for (JsonObjectConst s : doc["servers"].as<JsonArrayConst>())
            cfg.integrations.servers.push_back({s["url"] | "", s["token"] | ""});
        return cfg.integrations.save();
    }
    if (section == "hardware") {
        JsonObjectConst rs = doc["rs485"];
        cfg.hardware.rs485Tx     = rs["tx"]      | cfg.hardware.rs485Tx;
        cfg.hardware.rs485Rx     = rs["rx"]      | cfg.hardware.rs485Rx;
        cfg.hardware.rs485De     = rs["de"]      | cfg.hardware.rs485De;
        cfg.hardware.rs485Re     = rs["re"]      | cfg.hardware.rs485Re;
        cfg.hardware.rs485Uart   = rs["uart"]    | cfg.hardware.rs485Uart;
        cfg.hardware.rs485Baud   = rs["baud"]    | cfg.hardware.rs485Baud;
        cfg.hardware.rs485AutoTX = rs["auto_tx"] | cfg.hardware.rs485AutoTX;
        return cfg.hardware.save();
    }
    if (section == "device") {
        if (doc["deviceName"].is<const char*>()) cfg.device.deviceName = doc["deviceName"].as<String>();
        cfg.device.sendPayloadMode = static_cast<SendPayloadMode>(
            doc["sendPayloadMode"] | static_cast<int>(cfg.device.sendPayloadMode));
        if (doc["otaPassword"].is<const char*>()) cfg.device.otaPassword = doc["otaPassword"].as<String>();
        return cfg.device.save();
    }
    if (section == "timeouts") {
        cfg.timeouts.objectsReadTimeoutMs = doc["objectsReadTimeoutMs"] | cfg.timeouts.objectsReadTimeoutMs;
        cfg.timeouts.wiFiTxIntervalMs     = doc["wiFiTxIntervalMs"]     | cfg.timeouts.wiFiTxIntervalMs;
        cfg.timeouts.displayOffTimeoutMs  = doc["displayOffTimeoutMs"]  | cfg.timeouts.displayOffTimeoutMs;
        return cfg.timeouts.save();
    }
    return false;
}

// ==================================================================
void SystemAPI::registerRoutes(AsyncWebServer& server) {

    // ---- GET /api/system/status ----------------------------------
    server.on("/api/system/status", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            JsonDocument doc;
            doc["uptime"]        = millis() / 1000;
            doc["freeHeap"]      = ESP.getFreeHeap();
            doc["heapMin"]       = ESP.getMinFreeHeap();
            doc["maxAllocHeap"]  = ESP.getMaxAllocHeap();
            doc["taskCount"]     = uxTaskGetNumberOfTasks();
            doc["chipRev"]       = ESP.getChipRevision();
            doc["flashSize"]     = ESP.getFlashChipSize();
            doc["cpuFreqMHz"]    = ESP.getCpuFreqMHz();
            doc["deviceName"]    = AppConfig::instance().device.deviceName;

            // Память: размер heap и PSRAM (0 — не найдена/не включена в сборке),
            // размер образа и свободное место под следующий OTA-раздел.
            doc["heapSize"]        = ESP.getHeapSize();
            doc["psramSize"]       = ESP.getPsramSize();
            doc["psramFree"]       = ESP.getFreePsram();
            doc["sketchSize"]      = ESP.getSketchSize();
            doc["freeSketchSpace"] = ESP.getFreeSketchSpace();

            // Файловая система: занято/всего в разделе LittleFS.
            JsonObject fs = doc["fs"].to<JsonObject>();
            fs["usedBytes"]  = LittleFS.usedBytes();
            fs["totalBytes"] = LittleFS.totalBytes();

            JsonObject wifi = doc["wifi"].to<JsonObject>();
            wifi["connected"] = WiFi.status() == WL_CONNECTED;
            wifi["ssid"]      = WiFi.SSID();
            wifi["ip"]        = WiFi.localIP().toString();
            wifi["rssi"]      = WiFi.RSSI();
            wifi["apMode"]    = WiFi.getMode() == WIFI_AP;
            wifi["apIp"]      = WiFi.softAPIP().toString();

            // Диагностика энергосбережения: фактический режим Wi-Fi power save из
            // драйвера (esp_wifi_get_ps: 0 = NONE, 1 = MIN_MODEM, 2 = MAX_MODEM),
            // что запрошено из Arduino-обёртки, мощность передатчика и канал.
            const int ps = WiFiManager::powerSaveMode();
            wifi["psMode"]         = ps;
            wifi["psModeName"]     = WiFiManager::powerSaveName(ps);
            wifi["sleepRequested"] = (WiFi.getSleep() != WIFI_PS_NONE);
            wifi["txPowerDbm"]     = serialized(String(WiFi.getTxPower() / 4.0f, 1));
            wifi["channel"]        = WiFi.channel();

            // Батарея: замер делает oledTask (BatteryMonitor::update), здесь
            // читается кэш — АЦП в async-обработчике не опрашивается.
            const BatteryMonitor& bat = BatteryMonitor::instance();
            JsonObject battery = doc["battery"].to<JsonObject>();
            battery["valid"]   = bat.valid();
            battery["percent"] = bat.percent();   // -1 = нет данных
            if (bat.valid()) battery["voltage"] = serialized(String(bat.voltage(), 2));
            else             battery["voltage"] = nullptr;
            // Диагностика для калибровки множителя: медиана последнего окна
            // и его границы, последний отсчёт и множитель из прошивки.
            battery["rawMv"]      = bat.rawMv();
            battery["medianMv"]   = bat.windowMv();
            battery["minMv"]      = bat.minMv();
            battery["maxMv"]      = bat.maxMv();
            battery["samples"]    = bat.samples();
            battery["multiplier"] = serialized(String(BAT_ADC_MULTIPLIER, 4));
            battery["dividerOn"]  = bat.dividerEnabled();   // ключ делителя (BAT_MEAS_EN_PIN) = HIGH

            // Экран: погашен ли (энергосбережение), идёт ли цикл по кнопке PRG,
            // занят ли прогрессом OTA — три состояния, влияющие на потребление.
            const OledManager& oled = OledManager::instance();
            JsonObject oledObj = doc["oled"].to<JsonObject>();
            oledObj["asleep"]      = oled.isDisplayAsleep();
            oledObj["oneCycle"]    = oled.oneCycleActive();
            oledObj["otaProgress"] = oled.otaProgressActive();

            // Часы реального времени (RTC на плате нет): epoch — UTC-секунды,
            // source — "ntp" | "client" | "none". Нужно для времени в истории.
            const TimeSync& ts = TimeSync::instance();
            JsonObject timeObj = doc["time"].to<JsonObject>();
            timeObj["synced"] = ts.synced();
            timeObj["source"] = ts.source();
            if (ts.synced()) timeObj["epoch"] = ts.epoch();
            else             timeObj["epoch"] = nullptr;

            String out; serializeJson(doc, out);
            req->send(200, "application/json", out);
        });

    // ---- POST /api/system/time ------------------------------------
    // Ручная установка часов: тело {"epoch": 1766841600} (UTC-секунды).
    // Нужна там, где SNTP недоступен (локальная сеть без интернета):
    // UI/приложение присылают своё время.
    server.on("/api/system/time", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
           size_t index, size_t total) {
            String body;
            if (!sysAccumBody(req, data, len, index, total, body)) return;

            JsonDocument doc;
            if (deserializeJson(doc, body) != DeserializationError::Ok ||
                !doc["epoch"].is<uint32_t>()) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"body must be {\"epoch\": <unix seconds>}"})");
                return;
            }
            const uint32_t epoch = doc["epoch"].as<uint32_t>();
            if (!TimeSync::instance().setFromClient(epoch)) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"epoch out of range"})");
                return;
            }

            JsonDocument out;
            out["status"] = "ok";
            out["epoch"]  = epoch;
            String json;
            serializeJson(out, json);
            req->send(200, "application/json", json);
        });

    // ---- GET /api/config?section=... ------------------------------
    server.on("/api/config", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            if (!req->hasParam("section")) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"section param required"})");
                return;
            }
            String section = req->getParam("section")->value();
            req->send(200, "application/json", configSectionToJSON(section));
        });

    // ---- POST /api/config?section=... -----------------------------
    server.on("/api/config", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
           size_t index, size_t total) {
            String body;
            if (!sysAccumBody(req, data, len, index, total, body)) return;

            if (!req->hasParam("section")) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"section param required"})");
                return;
            }
            String section = req->getParam("section")->value();
            bool ok = applyConfigSection(section, body);
            req->send(ok ? 200 : 400, "application/json",
                ok ? R"({"status":"ok"})"
                   : R"({"status":"error","msg":"parse or save failed"})");
        });

    // ---- POST /api/system/restart --------------------------------
    server.on("/api/system/restart", HTTP_POST,
        [](AsyncWebServerRequest* req) {
            req->send(200, "application/json", R"({"status":"ok","msg":"restarting"})");
            if (xTaskCreate(sysRestartTask, "sysRestart", 2048, nullptr, 1, nullptr) != pdPASS) {
                Serial.println("[SystemAPI] restart task create failed");
            }
        });

    // ---- GET /api/system/files -----------------------------------
    server.on("/api/system/files", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            JsonDocument doc;
            JsonArray arr = doc.to<JsonArray>();
            File root = LittleFS.open("/");
            File file = root.openNextFile();
            while (file) {
                JsonObject f = arr.add<JsonObject>();
                f["name"] = String(file.name());
                f["size"] = file.size();
                file = root.openNextFile();
            }
            String out; serializeJson(doc, out);
            req->send(200, "application/json", out);
        });
}
