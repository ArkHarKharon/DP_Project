#pragma once
#include <Arduino.h>

// ================================================================== //
//  TimeSync — часы реального времени на плате без RTC.               //
//                                                                    //
//  Источники, оба пишут в системные часы ESP32 (time()/settimeofday)://
//   1) SNTP по Wi-Fi (configTime → lwIP SNTP): синхронизируется сам, //
//      когда есть интернет; дальше раз в час;                         //
//   2) клиент (браузер/Android): POST /api/system/time {"epoch": N} — //
//      для сетей без интернета.                                      //
//                                                                    //
//  Важно: RTC на плате нет — после снятия питания время теряется и    //
//  восстанавливается при следующей синхронизации. В данные (история   //
//  измерений) пишется UTC-epoch; часовой пояс — забота клиента.      //
// ================================================================== //

class TimeSync {
public:
    static TimeSync& instance();

    // Меньше этого значения time() — «часы не выставлены» (2023-11-14).
    static constexpr uint32_t MIN_VALID_EPOCH = 1700000000UL;
    // Верхняя граница разумного (2100-01-01) — защита от мусора в запросе.
    static constexpr uint32_t MAX_VALID_EPOCH = 4102444800UL;

    // Запустить SNTP (серверы по умолчанию: pool.ntp.org, time.google.com,
    // time.cloudflare.com). Вызывать после появления сетевого интерфейса.
    void begin();

    bool     synced() const;                  // часы достоверны
    uint32_t epoch()  const;                  // UTC-секунды (0 — нет времени)
    const char* source() const;               // "ntp" | "client" | "none"

    // Выставить часы от клиента (POST /api/system/time).
    bool setFromClient(uint32_t epochSec);

private:
    TimeSync() = default;

    bool _started    = false;
    bool _fromClient = false;   // время выставлено клиентом, а не NTP
};
