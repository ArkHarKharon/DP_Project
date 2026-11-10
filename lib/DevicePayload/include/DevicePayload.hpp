#pragma once
#include <Arduino.h>
#include <vector>
#include <utility>
#include <functional>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

// ================================================================== //
//  DevicePayload — хранилище телеметрии «ключ → строковое значение». //
//                                                                    //
//  Заполняется из ObjectManager в objectReadTask и передаётся        //
//  в TransportManager::send* → PayloadSerializer → транспорт.       //
//                                                                    //
//  Не зависит ни от FSConfig, ни от DeviceParams.                   //
// ================================================================== //

struct PayloadEntry {
    String key;
    String value;

    PayloadEntry() = default;
    PayloadEntry(const String& k, const String& v) : key(k), value(v) {}
};

class DevicePayload {
public:
    DevicePayload() = default;
    DevicePayload(const DevicePayload&) = default;
    DevicePayload& operator=(const DevicePayload&) = default;

    // ---- Конфигурация переопределения (LittleFS) ----
    static DevicePayload getOverridedPayload();
    static const char*   getOverridedPayloadPath();

    // ---- Добавление значений --------------------------------------
    void add(const String& key, float          value);
    void add(const String& key, int            value);
    void add(const String& key, unsigned long value);
    void add(const String& key, const String& value);

    // update(): если ключ есть — обновляет значение на месте (String переиспользует буфер).
    // Если ключа нет (первый вызов) — добавляет как add().
    // Использовать вместо clear()+add() в горячем пути (objectReadTask каждые 500 мс).
    void update(const String& key, float val);
    void update(const String& key, bool  val);

    // ---- Чтение ---------------------------------------------------
    String getValue(const String& key) const;
    bool   hasKey  (const String& key) const;

    // ---- Итерация -------------------------------------------------
    void forEach(const std::function<void(const String& key, const String& val)>& cb) const;
    size_t size() const { return _entries.size(); }

    // ---- Служебные ------------------------------------------------
    void clear();
    String toJSONString() const;  // {"k1":v1,"k2":v2,...}

    // ---- Получение значений ---------------------------------------
    bool getFloat(const String& key, float& out) const;
    bool getInt(const String& key, int32_t& out) const;
    std::vector<String> keys() const;

private:
    std::vector<PayloadEntry> _entries;
    static const char* overridedPayloadPath;
};

// ================================================================== //
//  SharedPayload — глобальный снэпшот, защищённый мьютексом.         //
//  Обновляется в objectReadTask, читается транспортными задачами.    //
// ================================================================== //
extern SemaphoreHandle_t gPayloadMutex;  // инициализируется в main.cpp
extern DevicePayload     gSharedPayload;