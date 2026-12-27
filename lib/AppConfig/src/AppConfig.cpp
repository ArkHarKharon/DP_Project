#include "AppConfig.hpp"

// ================================================================== //
//  Singleton                                                          //
// ================================================================== //
AppConfig& AppConfig::instance() {
    static AppConfig inst;
    return inst;
}

// ================================================================== //
//  Утилиты JSON                                                      //
// ================================================================== //
bool AppConfig::loadJSON(const char* nvs_key, const char* path, JsonDocument& doc, const bool& NVS) {
    if (NVS) {
        String config = NVSStorage::instance().getString("config", nvs_key, doc.as<String>());
        auto err = deserializeJson(doc, config);
        if (err != DeserializationError::Ok) {
            Serial.printf("[AppConfig] Ошибка парсинга %s: %s\n", path, err.c_str());
            return false;
        }
    } else {
        if (!LittleFS.exists(path)) return false;
        File f = LittleFS.open(path, "r");
        if (!f) return false;
        auto err = deserializeJson(doc, f);
        f.close();
        if (err != DeserializationError::Ok) {
            Serial.printf("[AppConfig] Ошибка парсинга %s: %s\n", path, err.c_str());
            return false;
        }
    }
    return true;
}

bool AppConfig::saveJSON(const char* nvs_key, const char* path, const JsonDocument& doc, const bool &NVS) {
    if (NVS) {
        NVSStorage::instance().putString("config", nvs_key, doc.as<String>());
        Serial.printf("[AppConfig] %s конфиг сохранён\n", nvs_key);
    } else {
        ensureConfigDir();
        File f = LittleFS.open(path, "w");
        if (!f) { Serial.printf("[AppConfig] Не удалось открыть %s\n", path); return false; }
        serializeJson(doc, f);
        f.close();
        Serial.printf("[AppConfig] Сохранён: %s\n", path);
    }
    return true;
}

void AppConfig::ensureConfigDir() {
    if (!LittleFS.exists("/config"))
        LittleFS.mkdir("/config");
}

// ================================================================== //
//  loadAll                                                           //
// ================================================================== //
void AppConfig::loadAll() {
    Serial.println("[AppConfig] Загрузка конфига...");
    timeouts.load();
    device.load();
    wifi.load();
    telemetry.load();
    integrations.load();
    hardware.load();
    Serial.println("[AppConfig] OK");
}

// ================================================================== //
//  DeviceConfig                                                      //
// ================================================================== //
bool DeviceConfig::load() {
    JsonDocument doc;
    if (!AppConfig::loadJSON(NVS_KEY, FILE, doc) || !NVSStorage::instance().isKeyExists("config", NVS_KEY)) {
        Serial.printf("[AppConfig] %s не найден, дефолты\n", FILE);
        return save();
    }
    deviceName = doc["deviceName"] | deviceName;
    sendPayloadMode = static_cast<SendPayloadMode>(doc["sendPayloadMode"] | static_cast<int>(sendPayloadMode));
    isOverridePayloadMode = doc["isOverridePayloadMode"] | isOverridePayloadMode;
    otaPassword = doc["otaPassword"] | otaPassword;
    Serial.println("[AppConfig] Device: " + doc.as<String>());
    return true;
}

bool DeviceConfig::save() const {
    JsonDocument doc;
    doc["deviceName"] = deviceName;
    doc["sendPayloadMode"] = static_cast<int>(sendPayloadMode);
    doc["isOverridePayloadMode"] = isOverridePayloadMode;
    doc["otaPassword"] = otaPassword;
    return AppConfig::saveJSON(NVS_KEY, FILE, doc);
}

// ================================================================== //
//  TimeOutsConfig                                                    //
// ================================================================== //
bool TimeOutsConfig::load() {
    JsonDocument doc;
    if (!AppConfig::loadJSON(NVS_KEY, FILE, doc) || !NVSStorage::instance().isKeyExists("config", NVS_KEY)) {
        Serial.printf("[AppConfig] %s не найден, дефолты\n", FILE);
        return save();
    }
    objectsReadTimeoutMs = doc["objectsReadTimeoutMs"] | objectsReadTimeoutMs;
    wiFiTxIntervalMs     = doc["wiFiTxIntervalMs"]     | wiFiTxIntervalMs;
    displayOffTimeoutMs  = doc["displayOffTimeoutMs"]  | displayOffTimeoutMs;
    Serial.println("[AppConfig] Timeouts: " + doc.as<String>());
    return true;
}

bool TimeOutsConfig::save() const {
    JsonDocument doc;
    doc["objectsReadTimeoutMs"] = objectsReadTimeoutMs;
    doc["wiFiTxIntervalMs"]     = wiFiTxIntervalMs;
    doc["displayOffTimeoutMs"]  = displayOffTimeoutMs;
    return AppConfig::saveJSON(NVS_KEY, FILE, doc);
}

// ================================================================== //
//  WiFiConfig                                                        //
// ================================================================== //
bool WiFiConfig::load() {
    JsonDocument doc;
    if (!AppConfig::loadJSON(NVS_KEY, FILE, doc) || !NVSStorage::instance().isKeyExists("config", NVS_KEY)) {
        Serial.printf("[AppConfig] %s не найден, дефолты\n", FILE);
        return save();
    }
    ssid       = doc["ssid"]       | ssid;
    password   = doc["password"]   | password;
    apSsid     = doc["apSsid"]     | apSsid;
    apPassword = doc["apPassword"] | apPassword;
    Serial.println("[AppConfig] WiFi: " + doc.as<String>());
    return true;
}

bool WiFiConfig::save() const {
    JsonDocument doc;
    doc["ssid"]       = ssid;
    doc["password"]   = password;
    doc["apSsid"]     = apSsid;
    doc["apPassword"] = apPassword;
    return AppConfig::saveJSON(NVS_KEY, FILE, doc);
}

// ================================================================== //
//  TelemetryConfig                                                   //
// ================================================================== //
bool TelemetryConfig::load() {
    JsonDocument doc;
    if (!AppConfig::loadJSON(NVS_KEY, FILE, doc) || !NVSStorage::instance().isKeyExists("config", NVS_KEY)) {
        Serial.printf("[AppConfig] %s не найден, дефолты\n", FILE);
        return save();
    }
    enabled    = doc["enabled"]    | enabled;
    intervalMs = doc["intervalMs"] | intervalMs;
    maxBytes   = doc["maxBytes"]   | maxBytes;
    Serial.println("[AppConfig] Telemetry: " + doc.as<String>());
    return true;
}

bool TelemetryConfig::save() const {
    JsonDocument doc;
    doc["enabled"]    = enabled;
    doc["intervalMs"] = intervalMs;
    doc["maxBytes"]   = maxBytes;
    return AppConfig::saveJSON(NVS_KEY, FILE, doc);
}

// ================================================================== //
//  IntegrationsConfig                                                //
// ================================================================== //
bool IntegrationsConfig::load() {
    JsonDocument doc;
    if (!AppConfig::loadJSON(NVS_KEY, FILE, doc) || !NVSStorage::instance().isKeyExists("config", NVS_KEY)) {
        Serial.printf("[AppConfig] %s не найден, дефолты\n", FILE);
        return save();
    }
    servers.clear();
    for (JsonObjectConst s : doc["servers"].as<JsonArrayConst>()) {
        HttpIntegration h;
        h.url   = s["url"].as<String>();
        h.token = s["token"].as<String>();
        servers.push_back(h);
    }
    Serial.println("[AppConfig] Integrations: " + doc.as<String>());
    return true;
}

bool IntegrationsConfig::save() const {
    JsonDocument doc;
    JsonArray arr = doc["servers"].to<JsonArray>();
    for (const auto& s : servers) {
        JsonObject o = arr.add<JsonObject>();
        o["url"]   = s.url;
        o["token"] = s.token;
    }
    return AppConfig::saveJSON(NVS_KEY, FILE, doc);
}

// ================================================================== //
//  HardwareConfig                                                    //
// ================================================================== //
bool HardwareConfig::load() {
    JsonDocument doc;
    if (!AppConfig::loadJSON(NVS_KEY, FILE, doc) || !NVSStorage::instance().isKeyExists("config", NVS_KEY)) {
        Serial.printf("[AppConfig] %s не найден, дефолты (Heltec v4)\n", FILE);
        return save();
    }
    JsonObjectConst rs = doc["rs485"];
    rs485Tx     = rs["tx"]      | rs485Tx;
    rs485Rx     = rs["rx"]      | rs485Rx;
    rs485De     = rs["de"]      | rs485De;
    rs485Re     = rs["re"]      | rs485Re;
    rs485Uart   = rs["uart"]    | rs485Uart;
    rs485Baud   = rs["baud"]    | rs485Baud;
    rs485AutoTX = rs["auto_tx"] | rs485AutoTX;
    Serial.println("[AppConfig] Hardware: " + doc.as<String>());
    return true;
}

bool HardwareConfig::save() const {
    JsonDocument doc;
    JsonObject rs = doc["rs485"].to<JsonObject>();
    rs["tx"]      = rs485Tx;
    rs["rx"]      = rs485Rx;
    rs["de"]      = rs485De;
    rs["re"]      = rs485Re;
    rs["uart"]    = rs485Uart;
    rs["baud"]    = rs485Baud;
    rs["auto_tx"] = rs485AutoTX;
    return AppConfig::saveJSON(NVS_KEY, FILE, doc);
}
