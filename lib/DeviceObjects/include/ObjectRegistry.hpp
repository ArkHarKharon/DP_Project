#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include <map>
#include <vector>
#include "AbstractDeviceObject.hpp"

// ================================================================== //
//  ObjectRegistry — фабрика объектов по строке типа                 //
//                                                                    //
//  Использование в main.cpp:                                         //
//    auto& r = ObjectRegistry::instance();                          //
//    r.registerType("relay",    [](JsonObjectConst s){ return new RelayObject(s);   }); //
//    r.registerType("temp_ntc", [](JsonObjectConst s){ return new NtcObject(s);     }); //
//    r.registerType("dht22",    [](JsonObjectConst s){ return new Dht22Object(s);   }); //
//                                                                    //
//  ObjectManager::fromJSON вызывает create() для каждого объекта.   //
// ================================================================== //

using ObjectCreatorFn = std::function<AbstractDeviceObject*(JsonObjectConst)>;

class ObjectRegistry {
public:
    static ObjectRegistry& instance();

    // Зарегистрировать тип. Повторная регистрация обновляет creator.
    void registerType(const String& typeName, ObjectCreatorFn creator);

    // Создать объект из JSON-элемента.
    // JSON должен содержать "type", "id", "name", "variable", "enabled", "config".
    // Возвращает nullptr если тип не зарегистрирован.
    AbstractDeviceObject* create(JsonObjectConst src) const;

    // Список зарегистрированных типов (для /api/nocode/object-types).
    std::vector<String> registeredTypes() const;

    bool hasType(const String& typeName) const;

private:
    ObjectRegistry() = default;
    std::map<String, ObjectCreatorFn> _creators;
};
