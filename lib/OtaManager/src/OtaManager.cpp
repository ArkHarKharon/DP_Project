#include "OtaManager.hpp"
#include "OledManager.hpp"
#include "AppConfig.hpp"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <Update.h>
#include <ArduinoOTA.h>
#include <esp_ota_ops.h>

// ------------------------------------------------------------------ //
//  Вспомогательные функции                                           //
// ------------------------------------------------------------------ //

// Hostname для ArduinoOTA: имя устройства может содержать пробелы и точки
// (isLatinName их разрешает), а mDNS/espota ждут только [A-Za-z0-9-_].
static String otaHostname(const String& in) {
    String out;
    out.reserve(in.length());
    for (size_t i = 0; i < in.length(); ++i) {
        const char c = in[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '-' || c == '_';
        out += ok ? c : '-';
    }
    if (out.isEmpty()) out = "dp-project";
    return out;
}

// Версия из файловой системы (/config/version.json пишет сборка frontend).
static String otaVersion() {
    if (!LittleFS.exists("/config/version.json")) return String();
    File f = LittleFS.open("/config/version.json", "r");
    if (!f) return String();
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) return String();
    return String(doc["version"] | "");
}

// Одноразовая задача перезагрузки: ответ HTTP должен уйти в сокет до
// ESP.restart(), поэтому перезагрузка отложена (как sysRestartTask).
static void otaRestartTask(void* pv) {
    const uint32_t delayMs = (uint32_t)(uintptr_t)pv;
    vTaskDelay(pdMS_TO_TICKS(delayMs));
    Serial.println("[OTA] перезагрузка");
    Serial.flush();
    ESP.restart();
}

OtaManager& OtaManager::instance() {
    static OtaManager inst;
    return inst;
}

// ------------------------------------------------------------------ //
//  begin: настройка ArduinoOTA (сеть не нужна)                       //
// ------------------------------------------------------------------ //

void OtaManager::begin() {
    if (_configured) return;

    const DeviceConfig& dev = AppConfig::instance().device;

    ArduinoOTA.setHostname(otaHostname(dev.deviceName).c_str());
    if (!dev.otaPassword.isEmpty()) {
        ArduinoOTA.setPassword(dev.otaPassword.c_str());
    }
    ArduinoOTA.setMdnsEnabled(false);   // mDNS не поднимаем — лишняя память

    ArduinoOTA.onStart([]() {
        OtaManager& o = OtaManager::instance();
        o._target     = OtaTarget::Firmware;
        o._state      = OtaState::Receiving;
        o._bytes      = 0;
        o._total      = 0;
        o._percent    = 0;
        o._error      = "";
        o._httpStatus = 0;
        o.showOledProgress(0);
        Serial.println("[OTA] ArduinoOTA: старт приёма прошивки");
    });

    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
        OtaManager::instance().setProgress((uint32_t)progress, (uint32_t)total);
    });

    ArduinoOTA.onEnd([]() {
        OtaManager& o = OtaManager::instance();
        o._state   = OtaState::Done;
        o._percent = 100;
        o.showOledProgress(100);
        Serial.printf("[OTA] ArduinoOTA: готово (%u байт) — перезагрузка\n",
                      (unsigned)o._bytes);
    });

    ArduinoOTA.onError([](ota_error_t err) {
        OtaManager& o = OtaManager::instance();
        o._state      = OtaState::Error;
        o._httpStatus = 500;
        o._error      = String("espota error ") + String((int)err);
        OledManager::instance().clearOtaProgress();
        Serial.printf("[OTA] ArduinoOTA: ошибка %u (%s)\n",
                      (unsigned)err, o._error.c_str());
    });

    _configured = true;
    Serial.printf("[OTA] ArduinoOTA настроен: host '%s', пароль %s\n",
                  otaHostname(dev.deviceName).c_str(),
                  dev.otaPassword.isEmpty() ? "не задан" : "задан");
}

// ------------------------------------------------------------------ //
//  handle: обслуживание ArduinoOTA из otaTask (вызывать каждые ~20 мс) //
// ------------------------------------------------------------------ //

void OtaManager::handle() {
    if (!_configured) begin();

    if (WiFi.status() != WL_CONNECTED) return;

    if (!_otaStarted) {
        ArduinoOTA.begin();   // порт 3232 по умолчанию
        _otaStarted = true;
        Serial.printf("[OTA] ArduinoOTA слушает UDP 3232 (%s)\n",
                      WiFi.localIP().toString().c_str());
    }
    ArduinoOTA.handle();
}

// ------------------------------------------------------------------ //
//  Прогресс → OLED                                                    //
// ------------------------------------------------------------------ //

void OtaManager::showOledProgress(uint8_t percent) {
    const OTA_TYPE type = (_target == OtaTarget::Filesystem) ? SOTA : FOTA;
    OledManager::instance().setOtaProgress(percent, type);
}

void OtaManager::setProgress(uint32_t done, uint32_t total) {
    if (total == 0) return;
    _bytes = done;
    _total = total;
    const uint8_t pct = (uint8_t)((uint64_t)done * 100 / total);
    if (pct != _percent) {
        _percent = pct;
        showOledProgress(pct);
    }
}

// ------------------------------------------------------------------ //
//  HTTP-канал: начало приёма / запись чанков полей                   //
// ------------------------------------------------------------------ //

bool OtaManager::beginUpdate(OtaTarget target, size_t total, const String& token) {
    _error      = "";
    _httpStatus = 0;

    if (_state == OtaState::Receiving) {
        fail(409, "update already in progress");
        return false;
    }
    if (target == OtaTarget::None) {
        fail(400, "query param target=fw|fs required");
        return false;
    }

    // Пароль OTA (device.otaPassword): пусто — доступ открыт.
    const String& pwd = AppConfig::instance().device.otaPassword;
    if (!pwd.isEmpty() && token != pwd) {
        fail(401, "bad X-OTA-Token");
        return false;
    }

    const int command = (target == OtaTarget::Filesystem) ? U_SPIFFS : U_FLASH;
    const size_t size = (total > 0) ? total : (size_t)UPDATE_SIZE_UNKNOWN;
    // Для ФС метка обязательна: подтип spiffs (0x82) теперь у двух разделов
    // (spiffs — веб-ассеты, telemetry — история), а U_SPIFFS без метки берёт
    // первый по адресу. Явная метка убирает эту зависимость.
    const char* label = (target == OtaTarget::Filesystem) ? "spiffs" : nullptr;
    if (!Update.begin(size, command, -1, LOW, label)) {
        const String msg = String(Update.errorString());
        Update.printError(Serial);
        fail(500, msg.length() ? msg.c_str() : "Update.begin failed");
        return false;
    }

    _target  = target;
    _state   = OtaState::Receiving;
    _bytes   = 0;
    _total   = (uint32_t)total;
    _percent = 0;
    showOledProgress(0);
    Serial.printf("[OTA] HTTP: старт — %s, %u байт\n",
                  (target == OtaTarget::Filesystem) ? "ФС (U_SPIFFS)" : "прошивка (U_FLASH)",
                  (unsigned)total);
    return true;
}

bool OtaManager::feed(const uint8_t* data, size_t len) {
    if (_state != OtaState::Receiving) return false;
    if (len == 0) return true;

    if (Update.write((uint8_t*)data, len) != len) {
        const String msg = String(Update.errorString());
        Update.printError(Serial);
        Update.abort();
        OledManager::instance().clearOtaProgress();
        fail(500, msg.length() ? msg.c_str() : "Update.write failed");
        return false;
    }

    _bytes += len;
    if (_total > 0) {
        const uint8_t pct = (uint8_t)((uint64_t)_bytes * 100 / _total);
        if (pct != _percent) {
            _percent = pct;
            showOledProgress(pct);
        }
    }
    return true;
}

bool OtaManager::finishUpdate() {
    if (_state != OtaState::Receiving) return false;

    // evenIfRemaining=true: размер мог быть неизвестен (Chunked/без Content-Length).
    // Целостность образа проверяет сам Update (esp_ota_end / заголовок LittleFS).
    if (Update.end(true)) {
        _state   = OtaState::Done;
        _percent = 100;
        showOledProgress(100);
        Serial.printf("[OTA] запись завершена: %u байт — устройство перезагрузится\n",
                      (unsigned)_bytes);
        return true;
    }

    const String msg = String(Update.errorString());
    Update.printError(Serial);
    Update.abort();
    OledManager::instance().clearOtaProgress();
    fail(500, msg.length() ? msg.c_str() : "Update.end failed");
    return false;
}

void OtaManager::abortUpdate(const char* reason) {
    if (_state != OtaState::Receiving) return;
    Update.abort();
    OledManager::instance().clearOtaProgress();
    fail(500, reason ? reason : "upload aborted");
}

void OtaManager::resetResult() {
    if (_state != OtaState::Done && _state != OtaState::Error) return;
    _state      = OtaState::Idle;
    _target     = OtaTarget::None;
    _bytes      = 0;
    _total      = 0;
    _percent    = 0;
    _error      = "";
    _httpStatus = 0;
    OledManager::instance().clearOtaProgress();
}

void OtaManager::fail(int httpStatus, const char* msg) {
    _state      = OtaState::Error;
    _httpStatus = httpStatus;
    _error      = msg ? msg : "ota error";
    Serial.printf("[OTA] ошибка (%d): %s\n", httpStatus, _error.c_str());
}

void OtaManager::scheduleRestart(uint32_t delayMs) {
    if (_restarting) return;
    _restarting = true;
    if (xTaskCreate(otaRestartTask, "otaRestart", 2048,
                    (void*)(uintptr_t)delayMs, 1, nullptr) != pdPASS) {
        Serial.println("[OTA] не удалось создать задачу перезагрузки");
        _restarting = false;
    }
}

// ------------------------------------------------------------------ //
//  statusJSON: GET /api/system/ota                                   //
// ------------------------------------------------------------------ //

String OtaManager::statusJSON() const {
    JsonDocument doc;

    const char* st = "idle";
    switch (_state) {
        case OtaState::Receiving: st = "receiving"; break;
        case OtaState::Done:      st = "done";      break;
        case OtaState::Error:     st = "error";     break;
        default: break;
    }
    doc["state"] = st;

    const char* tg = "none";
    if (_target == OtaTarget::Firmware)        tg = "fw";
    else if (_target == OtaTarget::Filesystem) tg = "fs";
    doc["target"] = tg;

    doc["percent"] = _percent;
    doc["bytes"]   = _bytes;
    doc["total"]   = _total;
    doc["error"]   = _error;
    doc["authRequired"] = !AppConfig::instance().device.otaPassword.isEmpty();
    doc["version"]  = otaVersion();

    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* next    = esp_ota_get_next_update_partition(nullptr);
    doc["runningPartition"] = running ? running->label : "";
    doc["nextPartition"]    = next ? next->label : "";

    String out;
    serializeJson(doc, out);
    return out;
}
