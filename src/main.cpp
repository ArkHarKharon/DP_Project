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
#include "OtaManager.hpp"
#include "RTOSManager.hpp"
#include "ObjectManager.hpp"
#include "ObjectRegistry.hpp"
#include "RelayObject.hpp"
#include "VarObjects.hpp"
#include "Bh1750Object.hpp"
#include "DevicePayload.hpp"
#include "HttpTransport.hpp"
#include "TelemetryStore.hpp"
#include "TimeSync.hpp"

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

    // ---- Энергосбережение: частота CPU --------------------------
    // 80 МГц вместо 240: в простое заметно дешевле, а Wi-Fi, AsyncTCP и
    // задачи проекта на 80 МГц работают. POWER_CPU_FREQ_MHZ=0 — не трогать.
    if (POWER_CPU_FREQ_MHZ > 0 && ESP.getCpuFreqMHz() != (uint32_t)POWER_CPU_FREQ_MHZ) {
        setCpuFrequencyMhz(POWER_CPU_FREQ_MHZ);
        Serial.printf("[Power] CPU %u MHz\n", (unsigned)ESP.getCpuFreqMHz());
    }

    // ---- Пины ---------------------------------------------------
    pinMode(BOOT_KEY, INPUT_PULLUP);
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);

    // ---- LoRa FEM выключен --------------------------------------
    // LoRa в прошивке не используется; управляющие пины внешнего FEM
    // (GC1109/KCT8103L) после сброса плавают — на GPIO7 висело 2.13 В, выше
    // порога EN LDO, и МШУ мог оставаться запитанным. Снимаем питание LDO и
    // уводим чип в shutdown. POWER_LORA_FEM_OFF=0 — не трогать.
#if POWER_LORA_FEM_OFF
    pinMode(LORA_FEM_PIN_POWER, OUTPUT);
    digitalWrite(LORA_FEM_PIN_POWER, LOW);   // LORA_PA_POWER: LDO FEM выключен
    pinMode(LORA_FEM_PIN_CSD, OUTPUT);
    digitalWrite(LORA_FEM_PIN_CSD, LOW);     // CSD: shutdown чипа FEM
    pinMode(LORA_FEM_PIN_CPS, OUTPUT);
    digitalWrite(LORA_FEM_PIN_CPS, LOW);     // CPS/CTX: PA выключен
    Serial.printf("[Power] LoRa FEM off: GPIO%d/%d/%d = LOW\n",
                  LORA_FEM_PIN_POWER, LORA_FEM_PIN_CSD, LORA_FEM_PIN_CPS);
#endif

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

    // ---- История измерений --------------------------------------
    // Отдельный раздел LittleFS `telemetry` (см. partitions/heltec_v4_16mb.csv):
    // монтируется своим экземпляром FS в /tel, глобальный LittleFS остаётся
    // на разделе spiffs. Счётчик загрузок (boot) растёт в NVS.
    TelemetryStore::instance().begin();

    // ---- OTA -----------------------------------------------------
    // Настройка ArduinoOTA (hostname, пароль, колбэки). Сеть не нужна:
    // espota поднимется в otaTask при первом подключении к Wi-Fi.
    OtaManager::instance().begin();

    // ---- Объекты ------------------------------------------------
    registerObjectTypes();
    ObjectManager::instance().loadFromLittleFS();
    ObjectManager::instance().initAll();

    // ---- WiFi ---------------------------------------------------
    WiFiManager::instance().begin();

    // ---- Часы реального времени ---------------------------------
    // RTC на плате нет: время приходит по SNTP, когда есть интернет (или его
    // выставляет клиент через POST /api/system/time). Нужно для epoch в
    // истории измерений.
    TimeSync::instance().begin();

    // ---- HTTP ---------------------------------------------------
    HttpServer::instance().begin();

    // ---- RTOS задачи --------------------------------------------
    rtosManager.addTask("objectReadTask", RTOSManager::objectReadTask, 4096, nullptr, 2, 1);
    rtosManager.addTask("oledTask", RTOSManager::oledTask, 4096, nullptr, 1, 1);
    rtosManager.addTask("httpTelemetryTask", RTOSManager::httpTelemetryTask, 4096, nullptr, 2, 0);
    rtosManager.addTask("netCheckTask", RTOSManager::netCheckTask, 4096, nullptr, 0, 0);
    rtosManager.addTask("otaTask", RTOSManager::otaTask, 6144, nullptr, 1, 0);
    rtosManager.addTask("telemetryTask", RTOSManager::telemetryTask, 4096, nullptr, 1, 1);

    Serial.println("\n====  Setup OK  ====\n");
    Serial.printf("Free heap: %u bytes\n", ESP.getFreeHeap());
}

void loop() {
}
