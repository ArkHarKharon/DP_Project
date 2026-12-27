#include "TelemetryAPI.hpp"
#include "TelemetryStore.hpp"
#include "TimeSync.hpp"
#include "AppConfig.hpp"
#include <ArduinoJson.h>
#include <memory>

namespace TelemetryAPI {

static void telSendError(AsyncWebServerRequest* req, int code, const char* msg) {
    JsonDocument doc;
    doc["status"] = "error";
    doc["msg"]    = msg;
    String out;
    serializeJson(doc, out);
    req->send(code, "application/json", out);
}

void registerRoutes(AsyncWebServer& server) {

    // ---- GET /api/telemetry/info ----------------------------------
    // Состояние кольца (сколько записей/байт/сегментов, размер раздела) и
    // текущие настройки секции telemetry.
    server.on("/api/telemetry/info", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            const TelemetryConfig& cfg = AppConfig::instance().telemetry;
            TelemetryInfo i = TelemetryStore::instance().info();

            JsonDocument doc;
            doc["mounted"]    = i.mounted;
            doc["enabled"]    = cfg.enabled;
            doc["intervalMs"] = cfg.intervalMs;
            doc["maxBytes"]   = cfg.maxBytes;
            doc["records"]    = i.records;
            doc["bytes"]      = i.bytes;
            doc["segments"]   = i.segments;
            doc["totalBytes"] = i.totalBytes;
            doc["usedBytes"]  = i.usedBytes;
            doc["boot"]       = i.boot;
            doc["lastUp"]     = i.lastUp;

            // Часы платы: от них зависит, будет ли у новых строк epoch.
            const TimeSync& ts = TimeSync::instance();
            doc["timeSynced"] = ts.synced();
            doc["timeSource"] = ts.source();
            if (ts.synced()) doc["epoch"] = ts.epoch();
            else             doc["epoch"] = nullptr;

            String out;
            serializeJson(doc, out);
            req->send(200, "application/json", out);
        });

    // ---- GET /api/telemetry?tail=N | ?all=1 -----------------------
    // Отдаём строки как есть (application/x-ndjson) chunked-ответом: файлы
    // читаются по кускам через TelemetryReader, в кучу лог не собирается.
    // tail=N (по умолчанию 200, максимум 1000) — последние N строк;
    // all=1 — весь лог, старые → новые.
    server.on("/api/telemetry", HTTP_GET,
        [](AsyncWebServerRequest* req) {
            TelemetryStore& store = TelemetryStore::instance();
            if (!store.mounted()) {
                telSendError(req, 503, "telemetry partition not mounted");
                return;
            }

            const bool all = req->hasParam("all") && req->getParam("all")->value() != "0";
            uint32_t limit = 200;
            if (!all && req->hasParam("tail")) {
                const long v = req->getParam("tail")->value().toInt();
                if (v > 0) limit = (uint32_t)v;
            }
            if (!all && limit > 1000) limit = 1000;

            uint32_t skip = 0;
            if (!all) {
                const uint32_t total = store.info().records;
                skip = (total > limit) ? (total - limit) : 0;
            }

            // Читатель живёт в shared_ptr внутри обработчика ответа: сервер
            // тянет из него данные, пока не отдаст всё.
            auto reader = std::make_shared<TelemetryReader>();
            reader->begin(skip, all ? 0 : limit);

            AsyncWebServerResponse* res = req->beginChunkedResponse(
                "application/x-ndjson",
                [reader](uint8_t* buf, size_t maxLen, size_t) -> size_t {
                    return reader->read(buf, maxLen);
                });
            res->addHeader("Cache-Control", "no-store");
            req->send(res);
        });

    // ---- POST /api/telemetry/clear --------------------------------
    server.on("/api/telemetry/clear", HTTP_POST,
        [](AsyncWebServerRequest* req) {
            const bool ok = TelemetryStore::instance().clear();
            req->send(ok ? 200 : 500, "application/json",
                      ok ? R"({"status":"ok"})"
                         : R"({"status":"error","msg":"clear failed"})");
        });
}

} // namespace TelemetryAPI
