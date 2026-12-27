#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <vector>
#include "NVSStorage.hpp"

//  AppConfig — конфигурация устройства из NVS / LittleFS JSON-файлов.
//
//  Каждая секция — отдельный файл, независимая загрузка/сохранение.
//  Фронтенд читает/пишет через SystemAPI (/api/config/*).
//
//  NVS пространство - config.
//  NVS ключ - секция конфига.
//  NVS значение - строка в формате JSON.
//
//  Секции:
//    device       — имя устройства, режим отправки телеметрии
//    wifi         — WiFi SSID/пароль, AP-настройки
//    integrations — HTTP-серверы телеметрии
//    timeouts     — интервалы опроса и отправки
//    telemetry    — история измерений (вкл/выкл, период, предел кольца)
//    hardware     — RS485 пины, UART

enum SendPayloadMode {
    HTTP_sendPayloadMode
};

struct DeviceConfig {
    String deviceName = "DP_Project";
    SendPayloadMode sendPayloadMode = SendPayloadMode::HTTP_sendPayloadMode;
    bool isOverridePayloadMode = false;   // использовать overridedPayload.json вместо живых данных
    // Пароль OTA: HTTP требует заголовок X-OTA-Token, ArduinoOTA — --auth.
    // Пустая строка — доступ к OTA без пароля (локальная сеть).
    String otaPassword = "";

    static constexpr const char* FILE = "/config/device.json";
    static constexpr const char* NVS_KEY = "device";
    bool load();
    bool save() const;
};

struct TimeOutsConfig {
    uint32_t objectsReadTimeoutMs = 15000;   // 15 секунд
    uint32_t wiFiTxIntervalMs     = 30000;   // 30 секунд
    // Автогашение экрана по бездействию (энергосбережение), мс; 0 — экран
    // никогда не выключается (удобно при отладке от USB).
    uint32_t displayOffTimeoutMs  = 30000;   // 30 секунд

    static constexpr const char* NVS_KEY = "timeouts";
    static constexpr const char* FILE = "/config/timeouts.json";
    bool load();
    bool save() const;
};

struct TelemetryConfig {
    bool     enabled    = true;                // писать историю измерений
    uint32_t intervalMs = 120000;              // период точки, мс (2 минуты)
    uint32_t maxBytes   = 2 * 1024 * 1024;     // предел кольца, байт (2 МБ ≈ 38 суток)

    static constexpr const char* NVS_KEY = "telemetry";
    static constexpr const char* FILE = "/config/telemetry.json";
    bool load();
    bool save() const;
};

struct WiFiConfig {
    String ssid       = "";
    String password   = "";
    String apSsid     = "DP_Project-AP";
    String apPassword = "12345678";

    static constexpr const char* NVS_KEY = "wifi";
    static constexpr const char* FILE = "/config/wifi.json";
    bool load();
    bool save() const;
};

// Одна HTTP-интеграция (собственный сервер телеметрии)
struct HttpIntegration {
    String url;    // "http://192.168.1.100:8080"
    String token;  // device access token
};

struct IntegrationsConfig {
    std::vector<HttpIntegration> servers;  // HTTP POST telemetry

    static constexpr const char* NVS_KEY = "integrations";
    static constexpr const char* FILE = "/config/integrations.json";
    bool load();
    bool save() const;
};

struct HardwareConfig {
    // RS485 шина (Heltec v4 дефолты)
    int      rs485Tx     = 47;
    int      rs485Rx     = 48;
    int      rs485De     = 45;
    int      rs485Re     = 46;
    int      rs485Uart   = 2;     // Serial2
    bool     rs485AutoTX = false;
    uint32_t rs485Baud   = 9600;

    static constexpr const char* NVS_KEY = "hardware";
    static constexpr const char* FILE = "/config/hardware.json";
    bool load();
    bool save() const;
};

// ================================================================== //
//  AppConfig — синглтон, агрегирует все секции                       //
// ================================================================== //
class AppConfig {
public:
    static AppConfig& instance();

    TimeOutsConfig     timeouts;
    DeviceConfig       device;
    WiFiConfig         wifi;
    TelemetryConfig    telemetry;
    IntegrationsConfig integrations;
    HardwareConfig     hardware;

    // Загрузить все секции (вызывать после LittleFS.begin())
    void loadAll();

    // Убедиться что /config/ существует
    static void ensureConfigDir();

    // Утилиты JSON
    static bool loadJSON(const char* nvs_key, const char* path, JsonDocument& doc, const bool &NVS = true);
    static bool saveJSON(const char* nvs_key, const char* path, const JsonDocument& doc, const bool &NVS = true);
};
