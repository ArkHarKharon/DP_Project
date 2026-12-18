#pragma once
#include <Arduino.h>

// ================================================================== //
//  OtaManager — обновление прошивки и файловой системы по сети.      //
//                                                                    //
//  Два транспорта:                                                   //
//   1. HTTP (OtaAPI): тело `POST /api/system/ota?target=fw|fs`       //
//      стримится чанками в feed() — без буферизации всего образа.    //
//   2. ArduinoOTA (espota, порт 3232): PlatformIO / Arduino IDE      //
//      (`pio run -e heltec_wifi_lora_32_V4_ota -t upload`),          //
//      опрашивается из otaTask через handle(). Только прошивка.      //
//                                                                    //
//  Таблица разделов OTA-совместима без изменений (default_16MB.csv: //
//  app0 / app1 / otadata; littlefs.bin пишется в раздел spiffs).    //
//  После OTA образ стартует с состоянием PENDING_VERIFY и            //
//  подтверждается фреймворком в initArduino()                        //
//  (esp_ota_mark_app_valid_cancel_rollback), поэтому «залипания»     //
//  на старой прошивке нет.                                           //
//                                                                    //
//  Доступ: если AppConfig::device.otaPassword не пуст, HTTP требует  //
//  заголовок X-OTA-Token, а ArduinoOTA — пароль espota (--auth).     //
// ================================================================== //

enum class OtaTarget : uint8_t { None, Firmware, Filesystem };
enum class OtaState  : uint8_t { Idle, Receiving, Done, Error };

class OtaManager {
public:
    static OtaManager& instance();

    // Настройка ArduinoOTA (hostname, пароль, колбэки). Сеть не нужна;
    // вызывать в setup() после AppConfig::loadAll().
    void begin();

    // Из otaTask: ленивая ArduinoOTA.begin() при первом WL_CONNECTED и
    // ArduinoOTA.handle(). На время передачи espota handle() блокируется —
    // для отдельной задачи это нормально.
    void handle();

    // ---- HTTP-канал (OtaAPI) -------------------------------------
    // true — приём начат (Update.begin выполнен). false — state() == Error,
    // код ответа в errorCode() (400 / 401 / 409 / 500).
    bool beginUpdate(OtaTarget target, size_t total, const String& token);
    bool feed(const uint8_t* data, size_t len);
    // Завершает приём: Update.end(true) → state() == Done (перезагрузку
    // планирует вызывающий через scheduleRestart()).
    bool finishUpdate();
    // Обрыв соединения посреди тела: Update.abort(), экран — к ротации.
    // Иначе Update остался бы «в работе», а следующий POST получил бы 409.
    void abortUpdate(const char* reason);
    // Сбрасывает результат (Done/Error → Idle), чтобы следующий запрос
    // не увидел состояние предыдущего.
    void resetResult();

    OtaState  state()     const { return _state; }
    OtaTarget target()    const { return _target; }
    uint8_t   percent()   const { return _percent; }
    uint32_t  bytes()     const { return _bytes; }
    uint32_t  total()     const { return _total; }
    int       errorCode() const { return _httpStatus; }
    const String& error() const { return _error; }

    // Перезагрузка вне потока async-сервера: ответ должен уйти в сокет.
    void scheduleRestart(uint32_t delayMs = 700);

    // JSON для GET /api/system/ota: state, target, percent, bytes, total,
    // error, version, runningPartition, nextPartition, authRequired.
    String statusJSON() const;

private:
    OtaManager() = default;
    OtaManager(const OtaManager&)            = delete;
    OtaManager& operator=(const OtaManager&) = delete;

    void fail(int httpStatus, const char* msg);
    void setProgress(uint32_t done, uint32_t total);
    void showOledProgress(uint8_t percent);   // FOTA/SOTA по _target

    OtaState  _state      = OtaState::Idle;
    OtaTarget _target     = OtaTarget::None;
    uint32_t  _bytes      = 0;
    uint32_t  _total      = 0;
    uint8_t   _percent    = 0;
    int       _httpStatus = 0;
    String    _error;
    bool      _configured = false;
    bool      _otaStarted = false;   // ArduinoOTA.begin() выполнен
    bool      _restarting = false;
};
