#include "OtaAPI.hpp"
#include "OtaManager.hpp"
#include <ArduinoJson.h>
#include <Arduino.h>

// target в query: fw (прошивка) | fs (файловая система).
static OtaTarget otaParseTarget(AsyncWebServerRequest* req) {
    if (!req->hasParam("target")) return OtaTarget::None;
    const String t = req->getParam("target")->value();
    if (t == "fw" || t == "firmware" || t == "app")    return OtaTarget::Firmware;
    if (t == "fs" || t == "littlefs" || t == "spiffs") return OtaTarget::Filesystem;
    return OtaTarget::None;
}

// Токен доступа: заголовок X-OTA-Token (сверяется с device.otaPassword).
static String otaRequestToken(AsyncWebServerRequest* req) {
    if (req->hasHeader("X-OTA-Token")) return req->getHeader("X-OTA-Token")->value();
    return String();
}

static void otaSendError(AsyncWebServerRequest* req, int code, const String& msg) {
    JsonDocument doc;
    doc["status"] = "error";
    doc["msg"]    = msg;
    String out;
    serializeJson(doc, out);
    req->send(code, "application/json", out);
}

void OtaAPI::registerRoutes(AsyncWebServer& server) {

    // ---- GET /api/system/ota — состояние и прогресс ---------------
    server.on("/api/system/ota", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            req->send(200, "application/json", OtaManager::instance().statusJSON());
        });

    // ---- POST /api/system/ota?target=fw|fs — загрузка образа ------
    // Тело — образ целиком (Device_FW_*.bin / Device_FS_*.bin),
    // Content-Type: application/octet-stream. Чанки тела пишутся сразу в
    // Update (без буферизации): 1.1 МБ прошивки и 3.5 МБ ФС в кучу не лезут.
    server.on("/api/system/ota", HTTP_POST,
        // onRequest — тело принято целиком, здесь только ответ
        [](AsyncWebServerRequest* req) {
            OtaManager& ota = OtaManager::instance();

            if (ota.state() == OtaState::Receiving) {
                if (ota.finishUpdate()) {
                    JsonDocument doc;
                    doc["status"] = "ok";
                    doc["target"] = (ota.target() == OtaTarget::Filesystem) ? "fs" : "fw";
                    doc["bytes"]  = ota.bytes();
                    doc["reboot"] = true;
                    String out;
                    serializeJson(doc, out);
                    req->send(200, "application/json", out);
                    ota.resetResult();
                    ota.scheduleRestart(700);   // ответ должен уйти в сокет
                    return;
                }
            }

            const int code = ota.errorCode() ? ota.errorCode() : 400;
            const String msg = ota.error().length()
                                 ? ota.error()
                                 : String("empty body: образ должен быть в теле запроса");
            otaSendError(req, code, msg);
            ota.resetResult();
        },
        nullptr,
        // onBody — чанки тела: первый запускает Update, остальные пишутся сразу
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len,
           size_t index, size_t total) {
            OtaManager& ota = OtaManager::instance();
            if (index == 0) {
                ota.beginUpdate(otaParseTarget(req), total, otaRequestToken(req));
                // Обрыв соединения посреди тела: клиент уже не получит ответ,
                // а Update остался бы «в работе» — освобождаем его и экран.
                // Если тело дошло до конца, onRequest успевает сбросить
                // состояние раньше, и здесь state() уже не Receiving.
                req->onDisconnect([]() {
                    OtaManager& o = OtaManager::instance();
                    if (o.state() == OtaState::Receiving) {
                        o.abortUpdate("connection lost mid-upload");
                        o.resetResult();
                    }
                });
            }
            ota.feed(data, len);
        });
}
