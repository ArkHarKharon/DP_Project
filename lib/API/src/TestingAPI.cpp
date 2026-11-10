#include "TestingAPI.hpp"
#include "DevicePayload.hpp"
#include <ArduinoJson.h>
#include <ObjectManager.hpp>
#include "RTOSManager.hpp"


static bool testAccumBody(AsyncWebServerRequest* req,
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


void TestingAPI::registerRoutes(AsyncWebServer& server) {

    // ВАЖНО: порядок регистрации имеет значение.
    // AsyncCallbackWebHandler::canHandle() считает маршрут совпавшим, если URL
    // запроса равен URI или начинается с "<URI>/". Поэтому "/api/testing/mock"
    // перехватывает "/api/testing/mock/clear", если зарегистрирован раньше.
    // Подмаршруты обязаны регистрироваться ДО своих префиксов.

    // ---- POST /api/testing/mock/clear --------------------------
    server.on("/api/testing/mock/clear", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            
            if (index == 0) {
                char* buf = (char*)malloc(total + 1);
                if (!buf) { req->send(500); return; }
                req->_tempObject = buf;
            }
            if (!req->_tempObject) return;
            char* buf = (char*)req->_tempObject;
            memcpy(buf + index, data, len);
            if (index + len < total) return;
            buf[total] = '\0';
            String body = String(buf);
            free(req->_tempObject);
            req->_tempObject = nullptr;

            JsonDocument doc;
            if (deserializeJson(doc, body) != DeserializationError::Ok) {
                req->send(400, "application/json", R"({"status":"error","msg":"json error"})");
                return;
            }

            String key = doc["key"] | "";

            if (key.isEmpty()) {
                req->send(400, "application/json", R"({"status":"error","msg":"key is missing"})");
                return;
            }

            // Очищаем мок в ObjectManager
            ObjectManager::instance().clearMock(key);
            RTOSManager::requestDataUpdate();

            Serial.printf("[TestingAPI] Снят мок в ObjectManager с ключа: %s\n", key.c_str());
            req->send(200, "application/json", R"({"status":"ok"})");
        });


    // ---- POST /api/testing/mock --------------------------------
    server.on("/api/testing/mock", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            
            if (index == 0) {
                char* buf = (char*)malloc(total + 1);
                if (!buf) { req->send(500); return; }
                req->_tempObject = buf;
            }
            if (!req->_tempObject) return;
            char* buf = (char*)req->_tempObject;
            memcpy(buf + index, data, len);
            if (index + len < total) return;
            buf[total] = '\0';
            String body = String(buf);
            free(req->_tempObject);
            req->_tempObject = nullptr;

            JsonDocument doc;
            if (deserializeJson(doc, body) != DeserializationError::Ok) {
                req->send(400, "application/json", R"({"status":"error","msg":"json error"})");
                return;
            }

            String key = doc["key"] | "";
            String val = doc["value"] | "";

            if (key.isEmpty()) {
                req->send(400, "application/json", R"({"status":"error","msg":"key is missing"})");
                return;
            }

            // Передаем значение напрямую в ObjectManager (он сам захватит свой мьютекс)
            ObjectManager::instance().setMock(key, val);
            RTOSManager::requestDataUpdate();
            
            Serial.printf("[TestingAPI] Установлен мок в ObjectManager: %s = %s\n", key.c_str(), val.c_str());
            req->send(200, "application/json", R"({"status":"ok"})");
        });

    // Overrided Payload Mode
    server.on("/api/testing/overrided-payload/mode", HTTP_GET, [](AsyncWebServerRequest* req) {
        bool mode = AppConfig::instance().device.isOverridePayloadMode;
        String response = "{\"mode\":" + String(mode ? "true" : "false") + "}";
        req->send(200, "application/json", response);
    });

    server.on("/api/testing/overrided-payload/mode", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
        
        String body;
        if (!testAccumBody(req, data, len, index, total, body)) return;

        JsonDocument doc;
        if (deserializeJson(doc, body) != DeserializationError::Ok) {
            req->send(400, "application/json", R"({"status":"error","msg":"invalid json"})");
            return;
        }

        // Проверяем наличие ключа (без deprecated containsKey)
        if (doc["mode"].isNull() || !doc["mode"].is<bool>()) {
            req->send(400, "application/json", R"({"status":"error","msg":"key \"mode\" is missing/not bool"})");
            return;
        }

        AppConfig::instance().device.isOverridePayloadMode = doc["mode"].as<bool>();
        AppConfig::instance().device.save();
        RTOSManager::requestDataUpdate();

        req->send(200, "application/json", R"({"status":"overrided mode changed"})");
    });  


    // ---- GET /api/testing/overrided-payload -------------------------
    server.on("/api/testing/overrided-payload", HTTP_GET, [](AsyncWebServerRequest* req) {
        const char* path = DevicePayload::getOverridedPayloadPath();
        if (!LittleFS.exists(path)) {
            req->send(404, "application/json", R"({"status":"error","msg":"file not found"})");
            return;
        }
        req->send(LittleFS, path, "application/json");
    });

    // ---- POST /api/testing/overrided-payload -------------------------
    server.on("/api/testing/overrided-payload", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            
            if (index == 0) {
                char* buf = (char*)malloc(total + 1);
                if (!buf) { req->send(500); return; }
                req->_tempObject = buf;
            }
            if (!req->_tempObject) return;
            char* buf = (char*)req->_tempObject;
            memcpy(buf + index, data, len);
            if (index + len < total) return;
            buf[total] = '\0';
            String body = String(buf);
            free(req->_tempObject);
            req->_tempObject = nullptr;

            // Проверяем, что тело — валидный JSON
            JsonDocument doc;
            if (deserializeJson(doc, body) != DeserializationError::Ok) {
                req->send(400, "application/json", R"({"status":"error","msg":"invalid json"})");
                return;
            }

            // Сохраняем в файл
            const char* path = DevicePayload::getOverridedPayloadPath();
            File file = LittleFS.open(path, "w");
            if (!file) {
                req->send(500, "application/json", R"({"status":"error","msg":"cannot write file"})");
                return;
            }
            // Сериализуем обратно в файл с форматированием (опционально)
            if (serializeJson(doc, file) == 0) {
                file.close();
                req->send(500, "application/json", R"({"status":"error","msg":"serialization failed"})");
                return;
            }
            file.close();
            RTOSManager::requestDataUpdate();
            Serial.println("[TestingAPI] overridedPayload.json обновлён");
            req->send(200, "application/json", R"({"status":"ok"})");
        }
    );
    
}