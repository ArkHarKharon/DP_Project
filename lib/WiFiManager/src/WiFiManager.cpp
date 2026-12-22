#include "WiFiManager.hpp"
#include "HttpServer.hpp"
#include "BoardPins.hpp"
#include <esp_wifi.h>

WiFiManager& WiFiManager::instance() {
    static WiFiManager inst;
    return inst;
}

int WiFiManager::powerSaveMode() {
    wifi_ps_type_t ps = WIFI_PS_NONE;
    if (esp_wifi_get_ps(&ps) != ESP_OK) return -1;
    return (int)ps;
}

const char* WiFiManager::powerSaveName(int ps) {
    switch (ps) {
        case WIFI_PS_NONE:      return "none";
        case WIFI_PS_MIN_MODEM: return "min_modem";
        case WIFI_PS_MAX_MODEM: return "max_modem";
        default:                return "unknown";
    }
}

void WiFiManager::begin() {
    const auto& cfg = AppConfig::instance().wifi;

    // Энергосбережение: Wi-Fi modem sleep (WIFI_PS_MIN_MODEM). Прежняя
    // строка принудительно выключала сон — радиомодуль потреблял десятки мА
    // постоянно. Цена включённого сна — +50…100 мс к отклику HTTP.
    //
    // Тонкость arduino-esp32 2.0.17 (WiFiGeneric.cpp::setSleep): esp_wifi_set_ps()
    // вызывается только если режим уже STA, а при совпадении с _sleepEnabled
    // (по умолчанию для ESP32-S3 — MIN_MODEM) setSleep() вообще ничего не делает.
    // Сам режим применяется в обработчике события STA_START — поэтому строка
    // здесь фактически no-op, а для MAX_MODEM вызов переносится ПОСЛЕ
    // WiFi.mode(WIFI_STA). Фактическое состояние смотрит esp_wifi_get_ps()
    // (WiFiManager::powerSaveMode(), поле wifi.psMode в /api/system/status).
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

    // POWER_WIFI_PS_MODE (BoardPins.hpp): 1 = MIN_MODEM (по умолчанию),
    // 2 = MAX_MODEM (сон до DTIM-маяка), 0 = NONE. Вызов строго ПОСЛЕ
    // WiFi.mode(): до этого setSleep(wifi_ps_type_t) не применяется.
#if POWER_WIFI_PS_MODE == 2
    WiFi.setSleep(WIFI_PS_MAX_MODEM);
#elif POWER_WIFI_PS_MODE == 0
    WiFi.setSleep(WIFI_PS_NONE);
#endif

    for (int attempt = 1; attempt <= MAX_RETRY; ++attempt) {
        Serial.printf("[WiFi] Попытка %d/%d\n", attempt, MAX_RETRY);
        WiFi.begin(cfg.ssid.c_str(), cfg.password.c_str());

        unsigned long t = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - t < (unsigned)CONNECT_TIMEOUT)
            delay(100);

        if (WiFi.status() == WL_CONNECTED) {
            Serial.printf("[WiFi] OK, IP: %s\n", WiFi.localIP().toString().c_str());
            // Диагностика энергосбережения в Serial: фактический режим power save
            // драйвера, мощность передатчика и канал — по этой строке проверяются
            // A/B по потреблению (одно изменение в build_flags за раз).
            Serial.printf("[WiFi] энергосбережение: ps=%d (%s), TX=%.1f dBm, канал %d\n",
                          powerSaveMode(), powerSaveName(powerSaveMode()),
                          (double)WiFi.getTxPower() / 4.0, (int)WiFi.channel());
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