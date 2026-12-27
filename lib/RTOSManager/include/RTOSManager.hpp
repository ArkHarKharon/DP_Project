#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <map>
#include <string>
#include <vector>

// ================================================================== //
//  RTOSManager — управление FreeRTOS задачами.                       //
//                                                                    //
//  Задачи системы:                                                   //
//  core 0 (WiFi/net):                                                //
//    httpTelemetryTask — HTTP telemetry отправка (trigger + interval) //
//    netCheckTask      — WiFi watchdog (reconnect, AP retry)          //
//    otaTask           — ArduinoOTA (espota, порт 3232); HTTP-OTA     //
//                        идёт через async-сервер и этой задачи не касается
//                                                                    //
//  core 1 (logic/hardware):                                          //
//    objectReadTask    — опрос датчиков + FORCE-режимы               //
//    telemetryTask     — запись истории измерений в раздел telemetry //
//    oledTask          — обновление дисплея                          //
// ================================================================== //

class RTOSManager {
public:
    void addTask(const char* name,
                 TaskFunction_t fn,
                 uint32_t stackSize,
                 void* params,
                 UBaseType_t priority,
                 BaseType_t core);

    void stopTask   (const char* name);
    void restartTask(const char* name,
                     TaskFunction_t fn,
                     uint32_t stackSize,
                     void* params,
                     UBaseType_t priority,
                     BaseType_t core);

    bool hasTask(const char* name) const;

    // ---- Управление приостановкой задач ----
    void suspendAllTasksExcept(const char* taskToKeep);
    void resumeAllTasks();

    // ---- Системные задачи ----------------------------------------
    static void objectReadTask  (void* pvParams);  // core 1
    static void telemetryTask   (void* pvParams);  // core 1: история в раздел telemetry
    static void oledTask        (void* pvParams);  // core 1
    static void httpTelemetryTask(void* pvParams); // core 0
    static void netCheckTask    (void* pvParams);  // core 0
    static void otaTask         (void* pvParams);  // core 0: ArduinoOTA (espota)

    // Немедленный опрос объектов + отправка телеметрии.
    // Вызывать из API после успешного изменения данных/моков.
    static void requestDataUpdate();
    // Только разбудить httpTelemetryTask (gSharedPayload уже актуален).
    static void requestSend();

private:
    std::map<std::string, TaskHandle_t> _tasks;
    std::vector<TaskHandle_t> _suspendedTasks;
};

extern RTOSManager rtosManager;

// Семафоры для триггерной отправки
extern SemaphoreHandle_t gWifiSendTrigger;
// Триггер немедленного цикла objectReadTask (readAll + rebuild/update payload)
extern SemaphoreHandle_t gObjectReadTrigger;
