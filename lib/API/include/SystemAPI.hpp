#pragma once
#include <ESPAsyncWebServer.h>

// /api/system/status         GET  — uptime, heap, WiFi, IP
// /api/system/restart        POST — перезагрузить
// /api/config/{section}      GET  — прочитать секцию конфига
// /api/config/{section}      POST — сохранить секцию конфига
// Секции: wifi, integrations, lora, lorawan, hardware, device

namespace SystemAPI {
    void registerRoutes(AsyncWebServer& server);
}
