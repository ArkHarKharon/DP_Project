#include "HttpServer.hpp"
#include "OtaAPI.hpp"
#include "SystemAPI.hpp"
#include "ObjectsAPI.hpp"
#include "TransportAPI.hpp"
#include "TestingAPI.hpp"
#include "TelemetryAPI.hpp"

HttpServer& HttpServer::instance() {
    static HttpServer inst;
    return inst;
}

void HttpServer::begin() {
    if (_started) return;

    // Регистрируем API роуты (порядок важен — более специфичные раньше)
    OtaAPI::registerRoutes(_server);
    SystemAPI::registerRoutes(_server);
    ObjectsAPI::registerRoutes(_server);
    TransportAPI::registerRoutes(_server);
    TestingAPI::registerRoutes(_server);
    TelemetryAPI::registerRoutes(_server);


    // Статика SPA (Vite build → data/)
    setupStaticFiles();

    // SPA fallback: всё что не /api/* → index.html
    setupFallback();

    _server.begin();
    _started = true;
    Serial.println("[HttpServer] Запущен на порту 80");
}

// Отдаём index.html (gzip при наличии). no-cache: браузер обязан перепроверять
// ETag/Last-Modified, иначе после прошивки UI сутки показывает старый bundle.js.
static void sendIndex(AsyncWebServerRequest* req, int missingStatus) {
    if (LittleFS.exists("/index.html.gz")) {
        AsyncWebServerResponse* r = req->beginResponse(LittleFS, "/index.html.gz", "text/html");
        r->addHeader("Content-Encoding", "gzip");
        r->addHeader("Cache-Control", "no-cache");
        req->send(r);
    } else if (LittleFS.exists("/index.html")) {
        AsyncWebServerResponse* r = req->beginResponse(LittleFS, "/index.html", "text/html");
        r->addHeader("Cache-Control", "no-cache");
        req->send(r);
    } else {
        req->send(missingStatus, "text/plain",
                  missingStatus == 200 ? "DP Project - No frontend built yet" : "Not found");
    }
}

void HttpServer::setupStaticFiles() {
    // Gzip-сжатые файлы (если есть .gz версия — отдаём её).
    // no-cache вместо max-age=86400: обновление прошивки должно сразу
    // подхватываться браузером (иначе старый bundle.js живёт до 24 часов).
    _server.serveStatic("/", LittleFS, "/").setCacheControl("no-cache");

    // Явные маршруты для index
    _server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
        sendIndex(req, 200);
    });
}

void HttpServer::setupFallback() {
    // SPA: любой GET не на /api/ → index.html (react-router поддержка)
    _server.onNotFound([](AsyncWebServerRequest* req) {
        if (req->method() != HTTP_GET) {
            req->send(404, "application/json", R"({"status":"error","msg":"not found"})");
            return;
        }
        if (req->url().startsWith("/api/")) {
            req->send(404, "application/json", R"({"status":"error","msg":"api route not found"})");
            return;
        }
        sendIndex(req, 404);
    });
}
