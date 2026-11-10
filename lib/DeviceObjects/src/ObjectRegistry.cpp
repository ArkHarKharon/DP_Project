#include "ObjectRegistry.hpp"

ObjectRegistry& ObjectRegistry::instance() {
    static ObjectRegistry inst;
    return inst;
}

void ObjectRegistry::registerType(const String& typeName, ObjectCreatorFn creator) {
    _creators[typeName] = creator;
    Serial.printf("[ObjectRegistry] Тип зарегистрирован: '%s'\n", typeName.c_str());
}

AbstractDeviceObject* ObjectRegistry::create(JsonObjectConst src) const {
    String typeName = src["type"] | "";
    auto it = _creators.find(typeName);
    if (it == _creators.end()) {
        Serial.printf("[ObjectRegistry] ОШИБКА: тип '%s' не зарегистрирован\n",
                      typeName.c_str());
        return nullptr;
    }
    AbstractDeviceObject* obj = it->second(src);
    if (obj) {
        Serial.printf("[ObjectRegistry] Создан объект '%s' типа '%s'\n",
                      (src["id"] | "?"), typeName.c_str());
    }
    return obj;
}

std::vector<String> ObjectRegistry::registeredTypes() const {
    std::vector<String> out;
    out.reserve(_creators.size());
    for (const auto& kv : _creators) out.push_back(kv.first);
    return out;
}

bool ObjectRegistry::hasType(const String& typeName) const {
    return _creators.count(typeName) > 0;
}
