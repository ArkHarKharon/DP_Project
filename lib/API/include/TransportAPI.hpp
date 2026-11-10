#pragma once
#include <ESPAsyncWebServer.h>

// /api/transport/status     GET  — статус всех транспортов
// /api/transport/send       POST — ручная отправка через конкретный транспорт

namespace TransportAPI {
    void registerRoutes(AsyncWebServer& server);
}
