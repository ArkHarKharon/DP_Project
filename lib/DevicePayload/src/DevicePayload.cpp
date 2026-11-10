#include "DevicePayload.hpp"

const char* DevicePayload::overridedPayloadPath = "/config/overridedPayload.json";

const char* DevicePayload::getOverridedPayloadPath() { return overridedPayloadPath; }

DevicePayload DevicePayload::getOverridedPayload() {
    DevicePayload overridedPayload;

    bool fileExists = LittleFS.exists(overridedPayloadPath);
    File file = LittleFS.open(overridedPayloadPath, "r");
    if (!file && fileExists) {
        return overridedPayload;  // файл существует, но открыть не удалось
    }

    JsonDocument doc;
    if (file) {
        DeserializationError error = deserializeJson(doc, file);
        file.close();

        if (!error) {
            // Успешный парсинг — обходим содержимое
            if (doc.is<JsonObject>()) {
                JsonObject obj = doc.as<JsonObject>();
                for (JsonPair kv : obj) {
                    String key = kv.key().c_str();
                    String value;
                    serializeJson(kv.value(), value);
                    overridedPayload.add(key.c_str(), value.c_str());
                }
            } else if (doc.is<JsonArray>()) {
                JsonArray arr = doc.as<JsonArray>();
                for (size_t i = 0; i < arr.size(); i++) {
                    String key = String(i);
                    String value;
                    serializeJson(arr[i], value);
                    overridedPayload.add(key.c_str(), value.c_str());
                }
            }
            // Если doc не объект и не массив (например, просто число/строка) — можно игнорировать
        }
        // При ошибке парсинга doc.clear() не нужен — документ уже сброшен десериализатором,
        // либо можно оставить пустым. В любом случае ничего не добавляем
    }

    return overridedPayload;
}



// Глобальный снэпшот
SemaphoreHandle_t gPayloadMutex  = nullptr;
DevicePayload     gSharedPayload;

// ================================================================== //
//  Add                                                               //
// ================================================================== //
void DevicePayload::add(const String& key, float val) {
    // Удаляем дубликат если есть
    for (auto& e : _entries) { if (e.key == key) { e.value = String(val, 4); return; } }
    _entries.emplace_back(key, String(val, 4));
}

void DevicePayload::add(const String& key, int val) {
    for (auto& e : _entries) { if (e.key == key) { e.value = String(val); return; } }
    _entries.emplace_back(key, String(val));
}

void DevicePayload::add(const String& key, unsigned long val) {
    for (auto& e : _entries) { if (e.key == key) { e.value = String(val); return; } }
    _entries.emplace_back(key, String(val));
}

// void DevicePayload::add(const String& key, bool val) {
//     const char* s = val ? "true" : "false";
//     for (auto& e : _entries) { if (e.key == key) { e.value = s; return; } }
//     _entries.emplace_back(key, s);
// }

void DevicePayload::add(const String& key, const String& val) {
    for (auto& e : _entries) { if (e.key == key) { e.value = val; return; } }
    _entries.emplace_back(key, val);
}

// ================================================================== //
//  Read                                                              //
// ================================================================== //
String DevicePayload::getValue(const String& key) const {
    for (const auto& e : _entries) if (e.key == key) return e.value;
    return "";
}

bool DevicePayload::hasKey(const String& key) const {
    for (const auto& e : _entries) if (e.key == key) return true;
    return false;
}

void DevicePayload::forEach(const std::function<void(const String&, const String&)>& cb) const {
    for (const auto& e : _entries) cb(e.key, e.value);
}

// ================================================================== //
//  Utility                                                           //
// ================================================================== //
void DevicePayload::clear() {
    _entries.clear();
}

String DevicePayload::toJSONString() const {
    if (_entries.empty()) return "{}";
    String out;
    out.reserve(_entries.size() * 24 + 4);
    out += '{';
    for (size_t i = 0; i < _entries.size(); ++i) {
        out += '"'; out += _entries[i].key; out += "\":";
        // Значение уже сериализовано как JSON (строка в кавычках, объект, массив,
        // число, bool или null) — не оборачиваем повторно.
        const String& v = _entries[i].value;
        const bool isRawJson = !v.isEmpty() &&
            (v[0] == '"' || v[0] == '{' || v[0] == '[' ||
             isdigit((unsigned char)v[0]) || v[0] == '-' ||
             v == "true" || v == "false" || v == "null");
        if (!isRawJson) out += '"';
        out += v;
        if (!isRawJson) out += '"';
        if (i + 1 < _entries.size()) out += ',';
    }
    out += '}';
    return out;
}

// ================================================================== //
//  update() — горячий путь, без alloc/dealloc String ключей         //
// ================================================================== //
void DevicePayload::update(const String& key, float val) {
    for (auto& e : _entries) {
        if (e.key == key) {
            e.value = String(val, 4);  // String::operator= переиспользует буфер
            return;
        }
    }
    _entries.push_back({key, String(val, 4)}); // первый вызов — создаём
}

void DevicePayload::update(const String& key, bool val) {
    const char* s = val ? "true" : "false";
    for (auto& e : _entries) {
        if (e.key == key) {
            e.value = s;  // Arduino String::operator=(const char*) — reuse buffer
            return;
        }
    }
    _entries.push_back({key, String(s)});
}

bool DevicePayload::getFloat(const String& key, float& out) const {
    String v = getValue(key);
    if (v.isEmpty()) return false;
    out = v.toFloat();
    return true;
}

bool DevicePayload::getInt(const String& key, int32_t& out) const {
    String v = getValue(key);
    if (v.isEmpty()) return false;
    out = v.toInt();
    return true;
}

std::vector<String> DevicePayload::keys() const {
    std::vector<String> res;
    res.reserve(_entries.size());
    for (const auto& e : _entries) res.push_back(e.key);
    return res;
}