#pragma once
#include <ESPAsyncWebServer.h>

// ================================================================== //
//  OtaAPI — HTTP-доступ к OTA (логика — lib/OtaManager).             //
//                                                                    //
//  GET  /api/system/ota                 — состояние и прогресс       //
//  POST /api/system/ota?target=fw|fs    — загрузка образа            //
//       тело: файл целиком (application/octet-stream); чанки пишутся  //
//       сразу в Update, в кучу образ не буферизуется;                 //
//       заголовок X-OTA-Token — если задан device.otaPassword.        //
//                                                                    //
//  Ответ POST: 200 {"status":"ok","target":"fw","bytes":N,"reboot":true}
//  и отложенная перезагрузка; ошибки — {"status":"error","msg":…} с   //
//  кодом 400 (нет target / пустое тело), 401 (токен), 409 (занято),   //
//  500 (ошибка Update).                                              //
// ================================================================== //

namespace OtaAPI {
    void registerRoutes(AsyncWebServer& server);
}
