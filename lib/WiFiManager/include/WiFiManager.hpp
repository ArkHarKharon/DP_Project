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