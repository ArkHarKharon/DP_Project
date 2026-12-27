#include "TimeSync.hpp"
#include <time.h>
#include <sys/time.h>
#include "esp_sntp.h"

// Пришло время от NTP — ставит lwIP SNTP (колбэк
// sntp_set_time_sync_notification_cb). Флаг нужен, чтобы отличать источник:
// после ручной установки от клиента признак «client» снимается только
// следующей синхронизацией по сети.
static volatile bool gNtpSynced = false;

static void onNtpTimeSync(struct timeval* tv) {
    (void)tv;
    gNtpSynced = true;
}

TimeSync& TimeSync::instance() {
    static TimeSync inst;
    return inst;
}

void TimeSync::begin() {
    if (_started) return;
    _started = true;

    // gmtOffset/daylightOffset = 0: системные часы платы хранят UTC, локальное
    // время считает клиент (UI/приложение) — часовой пояс плате не нужен.
    // configTime() сам останавливает прежний SNTP, задаёт 3 сервера и sntp_init().
    configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    sntp_set_time_sync_notification_cb(onNtpTimeSync);
    sntp_set_sync_interval(3600UL * 1000UL);   // повторная синхронизация раз в час

    Serial.println("[TimeSync] SNTP запущен: pool.ntp.org, time.google.com, time.cloudflare.com");
}

uint32_t TimeSync::epoch() const {
    const time_t now = time(nullptr);
    if (now < (time_t)MIN_VALID_EPOCH) return 0;
    return (uint32_t)now;
}

bool TimeSync::synced() const {
    return epoch() != 0;
}

const char* TimeSync::source() const {
    if (!synced()) return "none";
    if (gNtpSynced) return "ntp";
    return _fromClient ? "client" : "ntp";
}

bool TimeSync::setFromClient(uint32_t epochSec) {
    if (epochSec < MIN_VALID_EPOCH || epochSec > MAX_VALID_EPOCH) return false;

    struct timeval tv;
    tv.tv_sec  = (time_t)epochSec;
    tv.tv_usec = 0;
    if (settimeofday(&tv, nullptr) != 0) return false;

    _fromClient = true;
    gNtpSynced  = false;   // до следующей NTP-синхронизации источник — клиент
    Serial.printf("[TimeSync] время выставлено клиентом: %lu (%s)\n",
                  (unsigned long)epochSec, ctime(&tv.tv_sec));
    return true;
}
