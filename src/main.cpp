//  DP Project
//  Heltec WiFi LoRa 32 V4
//  Проект на базе шаблона DP_Template v1.1.0

#include <Arduino.h>
#include <LittleFS.h>
#include <Wire.h>

#include "BoardPins.hpp"
#include "NVSStorage.hpp"
#include "AppConfig.hpp"
#include "WiFiManager.hpp"
#include "HttpServer.hpp"
#include "OledManager.hpp"
#include "BatteryMonitor.hpp"
#include "RTOSManager.hpp"
#include "ObjectManager.hpp"
#include "ObjectRegistry.hpp"
#include "RelayObject.hpp"
#include "VarObjects.hpp"
#include "Bh1750Object.hpp"
#include "DevicePayload.hpp"
#include "HttpTransport.hpp"

// Глобальные объекты синхронизации
SemaphoreHandle_t gWifiSendTrigger  = nullptr;
SemaphoreHandle_t gObjectReadTrigger = nullptr;

static void registerObjectTypes() {
    auto& reg = ObjectRegistry::instance();
    reg.registerType("relay", [](JsonObjectConst s) { return (AbstractDeviceObject*)new RelayObject(s); });
    reg.registerType("var_float", [](JsonObjectConst s) { return (AbstractDeviceObject*)new VarFloatObject(s); });
    reg.registerType("var_bool", [](JsonObjectConst s) { return (AbstractDeviceObject*)new VarBoolObject(s); });
    reg.registerType("bh1750", [](JsonObjectConst s) { return (AbstractDeviceObject*)new Bh1750Object(s); });
}

void setup() {
    delay(500);
    Serial.begin(115200);
    Serial.println("\n\n====  DP Project  ====\n");

    // ---- Пины ---------------------------------------------------
    pinMode(BOOT_KEY, INPUT_PULLUP);
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);

    // ---- Семафоры -----------------------------------------------
    gPayloadMutex     = xSemaphoreCreateMutex();
    gWifiSendTrigger  = xSemaphoreCreateBinary();
    gObjectReadTrigger = xSemaphoreCreateBinary();
    configASSERT(gPayloadMutex);
    configASSERT(gWifiSendTrigger);
    configASSERT(gObjectReadTrigger);

    // ---- I2C ----------------------------------------------------
    if (Wire1.begin(WIRE1_SDA, WIRE1_SCL)) {
        Serial.println("[I2C] Wire1(sensors) OK");
    }

    // ---- OLED ---------------------------------------------------
    OledManager::instance().init();
    OledManager::instance().displayMcuInit();

    // ---- Контроль батареи ---------------------------------------
    // Настройка ADC и пина включения делителя; первый замер сделает
    // oledTask в updateDisplay().
    BatteryMonitor::instance().begin();

    // ---- LittleFS -----------------------------------------------
    if (!LittleFS.begin(true)) {
        Serial.println("[FS] LittleFS mount failed");
    } else {
        Serial.println("[FS] LittleFS mounted");
    }

    // ---- Конфигурация -------------------------------------------
    AppConfig::instance().loadAll();

    // ---- Объекты ------------------------------------------------
    registerObjectTypes();
    ObjectManager::instance().loadFromLittleFS();
    ObjectManager::instance().initAll();

    // ---- WiFi ---------------------------------------------------
    WiFiManager::instance().begin();

    // ---- HTTP ---------------------------------------------------
    HttpServer::instance().begin();

    // ---- RTOS задачи --------------------------------------------
    rtosManager.addTask("objectReadTask", RTOSManager::objectReadTask, 4096, nullptr, 2, 1);
    rtosManager.addTask("oledTask", RTOSManager::oledTask, 4096, nullptr, 1, 1);
    rtosManager.addTask("httpTelemetryTask", RTOSManager::httpTelemetryTask, 4096, nullptr, 2, 0);
    rtosManager.addTask("netCheckTask", RTOSManager::netCheckTask, 4096, nullptr, 0, 0);

    Serial.println("\n====  Setup OK  ====\n");
    Serial.printf("Free heap: %u bytes\n", ESP.getFreeHeap());
}

void loop() {
}
