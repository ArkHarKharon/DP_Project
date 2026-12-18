#include "WiFiManager.hpp"
#include "HttpServer.hpp"
#include "BoardPins.hpp"

WiFiManager& WiFiManager::instance() {
    static WiFiManager inst;
    return inst;
}

void WiFiManager::begin() {
    const auto& cfg = AppConfig::instance().wifi;

    // Энергосбережение: Wi-Fi modem sleep (WIFI_PS_MIN_MODEM). Прежняя
    // строка принудительно выключала сон — радиомодуль потреблял десятки мА
    // постоянно. Цена включённого сна — +50…100 мс к отклику HTTP.
    WiFi.setSleep(POWER_WIFI_MODEM_SLEEP != 0);

    if (cfg.ssid.isEmpty()) {
        Serial.println("[WiFi] Нет SSID → AP режим");
        startAP();
        return;
    }

    connectSTA();
}

void WiFiManager::connectSTA() {
    const auto& cfg = AppConfig::instance().wifi;
    Serial.printf("[WiFi] Подключение к '%s'...\n", cfg.ssid.c_str());
    WiFi.mode(WIFI_STA);

    for (int attempt = 1; attempt <= MAX_RETRY; ++attempt) {
        Serial.printf("[WiFi] Попытка %d/%d\n", attempt, MAX_RETRY);
        WiFi.begin(cfg.ssid.c_str(), cfg.password.c_str());

        unsigned long t = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - t < (unsigned)CONNECT_TIMEOUT)
            delay(100);

        if (WiFi.status() == WL_CONNECTED) {
            Serial.printf("[WiFi] OK, IP: %s\n", WiFi.localIP().toString().c_str());
            HttpServer::instance().begin();
            return;
        }
        WiFi.disconnect(true);
        delay(500);
    }

    Serial.println("[WiFi] Не удалось подключиться → AP режим");
    startAP();
}

void WiFiManager::startAP() {
    const auto& cfg = AppConfig::instance().wifi;
    WiFi.mode(WIFI_AP);
    WiFi.softAP(cfg.apSsid.c_str(), cfg.apPassword.c_str());
    Serial.printf("[WiFi-AP] SSID: '%s', IP: %s\n",
                  cfg.apSsid.c_str(), WiFi.softAPIP().toString().c_str());
    HttpServer::instance().begin();
}

bool WiFiManager::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}

bool WiFiManager::isAP() const {
    return WiFi.getMode() == WIFI_AP || WiFi.getMode() == WIFI_AP_STA;
}

bool WiFiManager::hasInternet() const {
    return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0);
}

String WiFiManager::localIP() const { return WiFi.localIP().toString(); }
String WiFiManager::apIP()    const { return WiFi.softAPIP().toString(); }
String WiFiManager::ssid()    const { return WiFi.SSID(); }

void WiFiManager::checkAndReconnect() {
    if (isAP()) {
        unsigned long now = millis();
        if (now - _lastApCheck >= AP_RETRY_INTERVAL) {
            _lastApCheck = now;
            Serial.println("[WiFi] AP watchdog: попытка переключиться на STA...");
            connectSTA();
        }
        return;
    }

    if (!isConnected()) {
        connectSTA();
        return;
    }

    if (!hasInternet()) {
        _noInetStreak++;
        if (_noInetStreak >= NO_INET_THRESH) {
            _noInetStreak = 0;
            Serial.println("[WiFi] Нет интернета, переподключение...");
            WiFi.disconnect(true);
            delay(500);
            connectSTA();
        }
    } else {
        _noInetStreak = 0;
    }
}