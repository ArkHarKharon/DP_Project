#pragma once
#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>

// ================================================================== //
//  HttpServer — ESPAsyncWebServer на порту 80.                       //
//                                                                    //
//  Отвечает за:                                                      //
//    1. Раздачу SPA из LittleFS (/data)                             //
//    2. Регистрацию API-роутов (через registerRoutes)               //
//    3. Одна точка владения AsyncWebServer объектом                 //
//                                                                    //
//  API-роуты добавляются из отдельных модулей:                      //
//    SystemAPI::registerRoutes(HttpServer::instance().server());     //
//    ObjectsAPI::registerRoutes(HttpServer::instance().server());    //
//    TransportAPI::registerRoutes(HttpServer::instance().server());  //
// ================================================================== //
class HttpServer {
public:
    static HttpServer& instance();

    // Вызвать после WiFi up (один раз)
    void begin();

    // Доступ к серверу для регистрации роутов
    AsyncWebServer& server() { return _server; }

private:
    HttpServer() : _server(80) {}

    void setupStaticFiles();
    void setupFallback();

    AsyncWebServer _server;
    bool           _started = false;
};
