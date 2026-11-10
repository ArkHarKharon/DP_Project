#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <map>
#include <vector>

// ================================================================== //
//  AbstractDeviceObject — базовый класс для всех объектов            //
//  ObjectManager.                                                    //
//                                                                    //
//  Контракт: объект отдаёт значения в кэш ObjectManager через       //
//    readValues(floats, bools, valid) и сериализуется в JSON.        //
//                                                                    //
//  Чтобы добавить новый тип объекта:                                 //
//    1. Унаследовать AbstractDeviceObject                           //
//    2. Реализовать begin()/read()/readValues()/toJSON()             //
//    3. Одна строчка в main.cpp::setup():                            //
//       ObjectRegistry::instance().registerType("dht22",            //
//           [](JsonObjectConst s){ return new Dht22Object(s); });    //
// ================================================================== //
class AbstractDeviceObject {
public:
    // ---- Жизненный цикл ----------------------------------------------
    // begin() — инициализация железа.
    // Вызывается из ObjectManager::initAll() при старте и hot-reload.
    // Должен быть идемпотентным: повторный вызов не ломает состояние.
    virtual bool begin() = 0;

    // Для вызова в отдельной RTOS задаче при необходимости
    virtual void tick() {}  // по умолчанию ничего не делает

    // read() — опрос железа, обновление внутренних значений.
    // Вызывается из objectReadTask каждые N мс.
    // Для VAR_FLOAT/VAR_BOOL — no-op (значения меняются через write*).
    virtual void read() = 0;

    // ---- Чтение списка переменных для Oled
    virtual std::vector<String> getExportedVariables() const = 0;

    // Возвращает единицу измерения для конкретной переменной (опционально)
    virtual String getUnit(const String& variable) const { (void)variable; return ""; }

    // ---- Чтение значений в кэш ObjectManager -------------------------
    // Заполняет переданные map-ы текущими значениями.
    // Ключ — имя переменной (variable()), значение — текущее чтение.
    // Пример: floats["temperature"]=23.5, floats["humidity"]=65.0
    // Для реле: bools["relay1"]=true
    virtual void readValues(
        std::map<String, float>& floats,
        std::map<String, bool>&  bools,
        std::map<String, bool>&  valid) const = 0;

    // ---- Запись (для реле и логических переменных) -------------------
    // ObjectManager вызывает эти методы из setRelay/setGlobalFloat/setGlobalBool.
    // По умолчанию — no-op, возвращают false (объект read-only).
    // RelayObject переопределяет writeBool → digitalWrite.
    // VarFloatObject переопределяет writeFloat → обновляет внутреннее значение.
    virtual bool writeFloat(float v) { (void)v; return false; }
    virtual bool writeBool (bool  v) { (void)v; return false; }

    // writable() — capability-флаг: принимает ли объект запись через set.
    // По умолчанию false (датчики и прочие read-only объекты).
    // VarFloat/VarBool/Relay переопределяют на true.
    // Используется в ObjectManager::getVariablesJSON (поле "writable")
    // и в ObjectsAPI для выбора кода ответа 403 вместо 404.
    virtual bool writable() const { return false; }

    // setEnabled() — переключение участия объекта в пайплайне без пересоздания.
    // По умолчанию не поддерживается (false): новый тип объекта должен явно
    // переопределить метод, если его нужно включать/выключать из UI.
    // Сохранение в objects.json и обновление кэша делает ObjectManager.
    virtual bool setEnabled(bool v) { (void)v; return false; }

    // ---- Метаданные --------------------------------------------------
    virtual const String& id()       const = 0;
    virtual const String& name()     const = 0;
    virtual const String& variable() const = 0;  // первичная переменная
    virtual bool          enabled()  const = 0;
    virtual String        typeName() const = 0;   // "relay", "temp_ntc", …
    virtual String unit() const { return ""; }

    // ---- JSON round-trip ---------------------------------------------
    // toJSON записывает весь объект в dst (включая id, name, variable, type, config).
    virtual void toJSON(JsonObject dst) const = 0;

    virtual ~AbstractDeviceObject() = default;
};
