#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <vector>

// ================================================================== //
//  TelemetryStore — история измерений в отдельном разделе LittleFS.   //
//                                                                    //
//  Раздел `telemetry` (partitions/heltec_v4_16mb.csv) живёт отдельно  //
//  от `spiffs` (веб-ассеты), поэтому обновление ФС по OTA историю не  //
//  стирает. Монтируется собственным экземпляром fs::LittleFSFS в      //
//  точку /tel (глобальный объект LittleFS остаётся на разделе spiffs).//
//                                                                    //
//  Формат — JSONL: одна строка на снимок всех датчиков, ключи и       //
//  порядок фиксированы:                                              //
//    {"up":172800,"boot":3,"co2":612,"temp":21.4,"rh":48.2,"lux":55.3,"mv":3740}
//  up   — uptime, с; boot — номер загрузки (счётчик в NVS);           //
//  co2/temp/rh/lux — значения переменных co2/temperature/humidity/    //
//  illuminance; mv — напряжение батареи, мВ; нет данных → null.       //
//                                                                    //
//  Файлы: /seg_00001.jsonl … (ротация по SEGMENT_BYTES). Метаданные    //
//  отдельно не ведутся — состояние восстанавливается по каталогу.     //
// ================================================================== //

struct TelemetryInfo {
    bool     mounted    = false;
    uint32_t records    = 0;   // строк в кольце
    uint32_t bytes      = 0;   // занято сегментами
    uint32_t segments   = 0;
    uint32_t totalBytes = 0;   // размер раздела (LittleFS)
    uint32_t usedBytes  = 0;   // usedBytes() раздела
    uint32_t boot       = 0;   // номер текущей загрузки
    uint32_t lastUp     = 0;   // up последней записи (0 — записей нет)
};

class TelemetryStore {
public:
    static TelemetryStore& instance();

    static constexpr const char* PARTITION     = "telemetry";
    static constexpr const char* BASE_PATH     = "/tel";
    static constexpr uint32_t    SEGMENT_BYTES = 512 * 1024;   // размер сегмента

    // Смонтировать раздел (при первом запуске — отформатировать), посчитать
    // сегменты/записи, увеличить счётчик загрузок в NVS.
    bool begin();

    bool     mounted() const { return _mounted; }
    uint32_t boot()    const { return _boot; }

    // Дописать строку (без '\n'): открыть активный сегмент на дозапись,
    // закрыть. Ротация по SEGMENT_BYTES и обрезка старых сегментов под
    // maxBytes (0 — не ограничивать) выполняются здесь же.
    bool append(const String& line, uint32_t maxBytes);

    // Удалить все сегменты.
    bool clear();

    TelemetryInfo info();

    // Имена сегментов от старых к новым — для чтения и выгрузки.
    std::vector<String> segmentNames() const;

    fs::FS& fs() { return _fs; }

private:
    TelemetryStore() = default;

    struct Seg {
        String   name;
        uint32_t bytes   = 0;
        uint32_t records = 0;
    };

    void     scan();                 // перечитать каталог /tel
    void     trim(uint32_t maxBytes);
    uint32_t lastUpFromNewest();

    // Запись идёт из telemetryTask, чтение/очистка — из async-обработчиков
    // HTTP, поэтому состояние (список сегментов, счётчики) под мьютексом.
    bool     lock(uint32_t timeoutMs = 2000);
    void     unlock();

    fs::LittleFSFS      _fs;
    SemaphoreHandle_t   _mtx     = nullptr;
    bool                _mounted = false;
    uint32_t            _boot    = 0;
    uint32_t            _records = 0;
    uint32_t            _bytes   = 0;
    uint32_t            _lastUp  = 0;   // up последней записи (0 — записей нет)
    std::vector<Seg>    _segs;       // старые → новые
};

// ================================================================== //
//  TelemetryReader — построчная отдача сегментов для chunked-ответа.  //
//                                                                    //
//  begin(skipLines, limitLines): пропустить первые skipLines строк и  //
//  отдать не больше limitLines (0 — до конца). read() возвращает 0,   //
//  когда данных больше нет.                                          //
// ================================================================== //
class TelemetryReader {
public:
    bool   begin(uint32_t skipLines, uint32_t limitLines);
    size_t read(uint8_t* buf, size_t maxLen);
    void   end();

private:
    bool openNext();

    std::vector<String> _names;
    size_t   _idx   = 0;
    File     _file;
    uint32_t _skip  = 0;
    uint32_t _limit = 0;
};
