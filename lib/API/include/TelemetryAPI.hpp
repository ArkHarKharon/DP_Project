#pragma once
#include <ESPAsyncWebServer.h>

// ================================================================== //
//  TelemetryAPI — HTTP-доступ к истории измерений.                   //
//  Логика и хранилище — lib/Telemetry (TelemetryStore).              //
//                                                                    //
//  GET  /api/telemetry/info        — состояние кольца и настройки    //
//  GET  /api/telemetry?tail=N      — последние N строк (ndjson)      //
//  GET  /api/telemetry?all=1       — весь лог, старые → новые        //
//  POST /api/telemetry/clear       — удалить все сегменты            //
//                                                                    //
//  Формат строки: {"up":172800,"boot":3,"co2":612,"temp":21.4,       //
//  "rh":48.2,"lux":55.3,"mv":3740}; нет данных → null.               //
// ================================================================== //

namespace TelemetryAPI {
    void registerRoutes(AsyncWebServer& server);
}
