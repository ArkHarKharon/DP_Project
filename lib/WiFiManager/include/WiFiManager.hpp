#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include "AppConfig.hpp"
#include "DeepSleepManager.hpp"

class WiFiManager {
public:
    static WiFiManager& instance();

    void begin();
    bool isConnected() const;
    bool isAP() const;
    bool hasInternet() const;
    String localIP() const;
    String apIP() const;
    String ssid() const;

    void checkAndReconnect();

    // ---- Диагностика энергосбережения --------------------------------
    // Фактический режим Wi-Fi power save из IDF (esp_wifi_get_ps):
    // 0 = WIFI_PS_NONE, 1 = WIFI_PS_MIN_MODEM, 2 = WIFI_PS_MAX_MODEM; -1 — ошибка.
    // WiFi.getSleep() отдаёт только запрошенное значение из Arduino-обёртки
    // (setSleep до WiFi.mode() — тихий no-op), поэтому для проверки настроек
    // нужен именно этот вызов: он читает состояние драйвера.
    static int powerSaveMode();
    static const char* powerSaveName(int ps);

private:
    WiFiManager() = default;

    void connectSTA();
    void startAP();

    unsigned long _lastApCheck = 0;
    int           _noInetStreak = 0;

    static constexpr int   MAX_RETRY        = 3;
    static constexpr int   CONNECT_TIMEOUT  = 10000;  // ms
    static constexpr int   NO_INET_THRESH   = 3;
    static constexpr unsigned long AP_RETRY_INTERVAL = 15UL * 60UL * 1000UL;
};