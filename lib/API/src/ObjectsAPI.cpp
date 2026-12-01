#include "ObjectsAPI.hpp"
#include "ObjectManager.hpp"
#include "ObjectRegistry.hpp"
#include "RTOSManager.hpp"
#include <ArduinoJson.h>
#include <LittleFS.h>

static bool ncAccum(AsyncWebServerRequest* req,
                     uint8_t* data, size_t len,
                     size_t index, size_t total, String& out) {
    if (index == 0) {
        char* buf = (char*)malloc(total + 1);
        if (!buf) { req->send(500, "application/json",
                              R"({"status":"error","msg":"oom"})"); return false; }
        req->_tempObject = buf;
    }
    if (!req->_tempObject) return false;
    char* buf = (char*)req->_tempObject;
    memcpy(buf + index, data, len);
    if (index + len >= total) {
        buf[total] = '\0'; out = String(buf);
        free(req->_tempObject); req->_tempObject = nullptr;
        return true;
    }
    return false;
}

// Имя объекта: латиница, цифры, пробел, '.', '_', '-'. Кириллица и прочие
// многобайтовые символы запрещены: шрифты OLED (Latin-1) их не содержат.
static bool isLatinName(const String& s) {
    for (size_t i = 0; i < s.length(); ++i) {
        const uint8_t c = (uint8_t)s[i];
        if (c >= 0x80) return false;
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == ' ' || c == '.' ||
                        c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

void ObjectsAPI::registerRoutes(AsyncWebServer& server) {

    // Подмаршруты регистрируются ДО префикса "/api/nocode/objects":
    // canHandle() совпадает по префиксу, иначе GET-префикс перехватит их.

    // ---- POST /api/nocode/objects/add ---------------------------
    server.on("/api/nocode/objects/add", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
           size_t index, size_t total) {
            String body;
            if (!ncAccum(req, data, len, index, total, body)) return;
            JsonDocument doc;
            if (deserializeJson(doc, body) != DeserializationError::Ok ||
                !doc.is<JsonObject>() ||
                !doc["id"].is<const char*>() ||
                !doc["type"].is<const char*>() ||
                !doc["variable"].is<const char*>()) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"id, type and variable required"})");
                return;
            }

            const String name = doc["name"] | "";
            if (!name.isEmpty() && !isLatinName(name)) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"name must contain only Latin letters, digits, space, '.', '_' or '-'"})");
                return;
            }

            bool ok = ObjectManager::instance().addObject(body);
            if (ok) RTOSManager::requestDataUpdate();
            req->send(ok ? 200 : 409, "application/json",
                ok ? R"({"status":"ok","msg":"Object added"})"
                   : R"({"status":"error","msg":"addObject failed - duplicate id/variable, unknown type or invalid config"})");
        });


    // ---- POST /api/nocode/objects/delete ------------------------
    server.on("/api/nocode/objects/delete", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
           size_t index, size_t total) {
            String body;
            if (!ncAccum(req, data, len, index, total, body)) return;
            JsonDocument doc;
            if (deserializeJson(doc, body) != DeserializationError::Ok ||
                !doc["id"].is<const char*>()) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"id required"})");
                return;
            }
            bool ok = ObjectManager::instance().removeObject(doc["id"].as<String>());
            if (ok) RTOSManager::requestDataUpdate();
            req->send(ok ? 200 : 404, "application/json",
                ok ? R"({"status":"ok"})"
                   : R"({"status":"error","msg":"not found"})");
        });


    // Замена всех объектов (полная перезапись)
    server.on("/api/nocode/objects/replace", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
        size_t index, size_t total) {
            String body;
            if (!ncAccum(req, data, len, index, total, body)) return;

            // Валидация имён до замены набора: имена вводятся только латиницей.
            {
                JsonDocument doc;
                if (deserializeJson(doc, body) != DeserializationError::Ok ||
                    !doc.is<JsonArray>()) {
                    req->send(400, "application/json",
                              R"({"status":"error","msg":"body must be a JSON array"})");
                    return;
                }
                for (JsonVariantConst v : doc.as<JsonArrayConst>()) {
                    const JsonObjectConst obj = v.as<JsonObjectConst>();
                    const String name = obj["name"] | "";
                    if (!name.isEmpty() && !isLatinName(name)) {
                        req->send(400, "application/json",
                                  R"({"status":"error","msg":"name must contain only Latin letters, digits, space, '.', '_' or '-'"})");
                        return;
                    }
                }
            }

            bool ok = ObjectManager::instance().replaceAll(body);
            if (ok) RTOSManager::requestDataUpdate();

            req->send(ok ? 200 : 400, "application/json",
                ok ? R"({"status":"ok","msg":"Objects replaced"})"
                : R"({"status":"error","msg":"replaceAll failed - invalid JSON or object creation error"})");
        });


    // ---- POST /api/nocode/objects/enable ------------------------
    // Точечное включение/выключение объекта без пересоздания набора.
    // В отличие от /replace не дёргает begin() у остальных объектов.
    server.on("/api/nocode/objects/enable", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
           size_t index, size_t total) {
            String body;
            if (!ncAccum(req, data, len, index, total, body)) return;
            JsonDocument doc;
            if (deserializeJson(doc, body) != DeserializationError::Ok ||
                !doc["id"].is<const char*>() || !doc["enabled"].is<bool>()) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"id and enabled (bool) required"})");
                return;
            }
            const String id    = doc["id"].as<String>();
            const bool enabled = doc["enabled"].as<bool>();
            const auto res = ObjectManager::instance().setObjectEnabled(id, enabled);
            if (res == ObjectManager::EnableResult::Ok) RTOSManager::requestDataUpdate();
            switch (res) {
                case ObjectManager::EnableResult::Ok:
                    req->send(200, "application/json",
                              enabled ? R"({"status":"ok","enabled":true})"
                                      : R"({"status":"ok","enabled":false})");
                    break;
                case ObjectManager::EnableResult::NotFound:
                    req->send(404, "application/json",
                              R"({"status":"error","msg":"object not found"})");
                    break;
                case ObjectManager::EnableResult::Rejected:
                    req->send(409, "application/json",
                              R"({"status":"error","msg":"relay is on; turn it off before disabling"})");
                    break;
                default:
                    req->send(400, "application/json",
                              R"({"status":"error","msg":"object does not support enable/disable"})");
                    break;
            }
        });

    // ---- GET /api/nocode/objects --------------------------------
    server.on("/api/nocode/objects", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            req->send(200, "application/json",
                      ObjectManager::instance().toJSON());
        });


    // ---- POST /api/nocode/variables/refresh ---------------------
    // Внеочередной опрос объектов: UI просит свежие значения, не дожидаясь
    // objectsReadTimeoutMs. Тело запроса не нужно.
    server.on("/api/nocode/variables/refresh", HTTP_POST,
        [](AsyncWebServerRequest* req) {
            RTOSManager::requestDataUpdate();
            req->send(200, "application/json",
                      R"({"status":"ok","msg":"refresh requested"})");
        });

    // ---- GET /api/nocode/variables ------------------------------
    server.on("/api/nocode/variables", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            const bool all = req->hasParam("all");
            req->send(200, "application/json",
                      ObjectManager::instance().getVariablesJSON(all));
        });

    // ---- POST /api/nocode/variables/set -------------------------
    server.on("/api/nocode/variables/set", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
           size_t index, size_t total) {
            String body;
            if (!ncAccum(req, data, len, index, total, body)) return;
            JsonDocument doc;
            if (deserializeJson(doc, body) != DeserializationError::Ok ||
                !doc["variable"].is<const char*>()) {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"variable required"})");
                return;
            }
            String var = doc["variable"].as<String>();
            auto& om = ObjectManager::instance();

            // set пишет действительное значение в объект и кэш.
            // Мок остаётся маской на чтении и НЕ снимается (приоритет мока сохраняется),
            // поэтому успешный ответ под моком помечается флагом mockActive.
            if (!om.hasObject(var)) {
                req->send(404, "application/json",
                          R"({"status":"error","msg":"variable not found"})");
                return;
            }
            if (!om.isWritable(var)) {
                req->send(403, "application/json",
                          R"({"status":"error","msg":"variable not writable"})");
                return;
            }

            bool ok = false;
            if (doc["value"].is<bool>())
                ok = om.setGlobalBool(var, doc["value"].as<bool>());
            else if (doc["value"].is<float>() || doc["value"].is<int>())
                ok = om.setGlobalFloat(var, doc["value"].as<float>());
            else {
                req->send(400, "application/json",
                          R"({"status":"error","msg":"value must be bool or number"})");
                return;
            }

            if (!ok) {
                req->send(500, "application/json",
                          R"({"status":"error","msg":"write failed"})");
                return;
            }

            RTOSManager::requestDataUpdate();
            const bool mockActive = om.isMocked(var);
            req->send(200, "application/json",
                mockActive ? R"({"status":"ok","mockActive":true})"
                           : R"({"status":"ok"})");
        });

    // ---- GET /api/nocode/object-types ---------------------------
    server.on("/api/nocode/object-types", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            JsonDocument doc;
            JsonArray arr = doc.to<JsonArray>();
            for (const auto& t : ObjectRegistry::instance().registeredTypes())
                arr.add(t);
            String out; serializeJson(doc, out);
            req->send(200, "application/json", out);
        });

}
