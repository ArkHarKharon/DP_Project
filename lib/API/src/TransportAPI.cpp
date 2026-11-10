#include "TransportAPI.hpp"
#include "ITransport.hpp"
#include "DevicePayload.hpp"
#include "AppConfig.hpp"
#include "HttpTransport.hpp"
#include <ArduinoJson.h>

void TransportAPI::registerRoutes(AsyncWebServer& server) {

    // ---- POST /api/transport/send --------------------------------
    // Body: {"transport":"http"} — отправить текущий payload
    server.on("/api/transport/send", HTTP_POST,
        [](AsyncWebServerRequest*) {}, nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
           size_t index, size_t total) {
            // Накапливаем body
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
                req->send(400, "application/json",
                          R"({"status":"error","msg":"json error"})");
                return;
            }

            // Берём snapshot payload
            DevicePayload snapshot;
            if (xSemaphoreTake(gPayloadMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                snapshot = gSharedPayload;
                xSemaphoreGive(gPayloadMutex);
            }

            bool ok = false;
            if (AppConfig::instance().device.sendPayloadMode == SendPayloadMode::HTTP_sendPayloadMode) {
                ok = HttpTransport::instance().send(snapshot);
                Serial.println("[TransportAPI] Отправка по HTTP");
            } else {
                Serial.println("[TransportAPI] Режим отправки не поддерживается в шаблоне");
            }

            req->send(ok ? 200 : 503, "application/json",
                ok ? R"({"status":"ok"})"
                   : R"({"status":"error","msg":"transport unavailable or failed"})");
        });
}
