#pragma once
#include <ESPAsyncWebServer.h>
#include "DevicePayload.hpp"
#include <ArduinoJson.h>
#include "AppConfig.hpp"

// Описание API:
// api/testing/mock        POST — принудительная подмена значения переменной (Mock)
// api/testing/mock/clear  POST — снятие подмены и возврат к реальным датчикам


namespace TestingAPI {
    void registerRoutes(AsyncWebServer& server);
}