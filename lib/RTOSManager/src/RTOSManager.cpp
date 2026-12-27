#include "RTOSManager.hpp"
#include "ObjectManager.hpp"
#include "DevicePayload.hpp"
#include "HttpTransport.hpp"
#include "WiFiManager.hpp"
#include "OledManager.hpp"
#include "OtaManager.hpp"
#include "BatteryMonitor.hpp"
#include "TelemetryStore.hpp"
#include "TimeSync.hpp"
#include "AppConfig.hpp"
#include "BoardPins.hpp"

RTOSManager rtosManager;

void RTOSManager::addTask(const char* name,
                          TaskFunction_t fn,
                          uint32_t stackSize,
                          void* params,
                          UBaseType_t priority,
                          BaseType_t core) {
    TaskHandle_t handle = nullptr;
    xTaskCreatePinnedToCore(fn, name, stackSize, params, priority, &handle, core);
    _tasks[name] = handle;
}

void RTOSManager::stopTask(const char* name) {
    auto it = _tasks.find(name);
    if (it != _tasks.end() && it->second != nullptr) {
        vTaskDelete(it->second);
        _tasks.erase(it);
    }
}

void RTOSManager::restartTask(const char* name,
                              TaskFunction_t fn,
                              uint32_t stackSize,
                              void* params,
                              UBaseType_t priority,
                              BaseType_t core) {
    stopTask(name);
    addTask(name, fn, stackSize, params, priority, core);
}

bool RTOSManager::hasTask(const char* name) const {
    return _tasks.find(name) != _tasks.end();
}

void RTOSManager::suspendAllTasksExcept(const char* taskToKeep) {
    _suspendedTasks.clear();
    for (auto& [name, handle] : _tasks) {
        if (name != taskToKeep && handle != nullptr) {
            vTaskSuspend(handle);
            _suspendedTasks.push_back(handle);
        }
    }
}

void RTOSManager::resumeAllTasks() {
    for (auto handle : _suspendedTasks) {
        if (handle != nullptr) {
            vTaskResume(handle);
        }
    }
    _suspendedTasks.clear();
}

void RTOSManager::requestDataUpdate() {
    if (gObjectReadTrigger) xSemaphoreGive(gObjectReadTrigger);
}

void RTOSManager::requestSend() {
    if (gWifiSendTrigger) xSemaphoreGive(gWifiSendTrigger);
}

// ================================================================== //
//  objectReadTask  (core 1)                                          //
// ================================================================== //
void RTOSManager::objectReadTask(void* pvParams) {
    static size_t lastObjectCount = 0;
    static bool lastOverrideMode = false;
    bool immediateRequest = true;   // первый проход — публикуем и отправляем сразу
    for (;;) {
        if (goingToSleep) { vTaskDelay(portMAX_DELAY); }

        // 1. Снять реальные значения датчиков в кэш ObjectManager.
        auto& om = ObjectManager::instance();
        om.readAll();

        // 2. Источник данных: режим подмены (overridedPayload.json) или живые объекты.
        DevicePayload snap;
        const size_t currentCount = om.countEnabled();
        const bool structureDirty = om.consumeStructureDirty();
        const bool overrideMode = AppConfig::instance().device.isOverridePayloadMode;
        const bool overrideChanged = (overrideMode != lastOverrideMode);
        lastOverrideMode = overrideMode;

        // Изменилась ли структура/режим payload. Значения датчиков обновляются
        // в updatePayload() и уходят по периодическому интервалу httpTelemetryTask.
        const bool payloadChanged = structureDirty || (currentCount != lastObjectCount) || overrideChanged;

        if (overrideMode) {
            snap = DevicePayload::getOverridedPayload();
            // Если файла нет — fallback на живые данные, чтобы не отправлять пустоту.
            if (snap.size() == 0) {
                snap.clear();
                om.toPayload(snap);
            }
            lastObjectCount = currentCount;
        } else if (structureDirty || currentCount != lastObjectCount) {
            snap.clear();
            om.toPayload(snap);
            lastObjectCount = currentCount;
        } else {
            om.updatePayload(snap);
        }

        // 3. Публикация снапшота и немедленный триггер отправки.
        bool published = false;
        if (xSemaphoreTake(gPayloadMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            gSharedPayload = snap;
            xSemaphoreGive(gPayloadMutex);
            published = true;
        }
        // Немедленная отправка — только при реальном изменении payload или явном
        // запросе API (requestDataUpdate). Иначе шлём по wiFiTxIntervalMs.
        if (published && (payloadChanged || immediateRequest)) requestSend();
        immediateRequest = false;

        if (ESP.getFreeHeap() < 20000) {
            Serial.printf("[WATCHDOG] Heap %u bytes — restarting\n", ESP.getFreeHeap());
            vTaskDelay(pdMS_TO_TICKS(500));
            ESP.restart();
        }

        // Ждём таймаут или немедленный запрос от API (requestDataUpdate).
        const uint32_t readIntervalMs = AppConfig::instance().timeouts.objectsReadTimeoutMs;
        bool triggered = false;
        if (gObjectReadTrigger) {
            triggered = (xSemaphoreTake(gObjectReadTrigger, pdMS_TO_TICKS(readIntervalMs)) == pdTRUE);
        } else {
            vTaskDelay(pdMS_TO_TICKS(readIntervalMs));
        }
        // Следующий проход выполняется сразу после API-запроса — шлём немедленно.
        immediateRequest = triggered;
    }
}

// ================================================================== //
//  httpTelemetryTask  (core 0)                                       //
// ================================================================== //
void RTOSManager::httpTelemetryTask(void* pvParams) {
    vTaskDelay(pdMS_TO_TICKS(AppConfig::instance().timeouts.objectsReadTimeoutMs));
    const uint32_t intervalMs = AppConfig::instance().timeouts.wiFiTxIntervalMs;
    for (;;) {
        if (goingToSleep) { vTaskDelay(portMAX_DELAY); }

        if (gWifiSendTrigger) {
            xSemaphoreTake(gWifiSendTrigger, pdMS_TO_TICKS(intervalMs));
        } else {
            vTaskDelay(pdMS_TO_TICKS(intervalMs));
        }

        static DevicePayload snapshot;
        snapshot.clear();
        if (xSemaphoreTake(gPayloadMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            snapshot = gSharedPayload;
            xSemaphoreGive(gPayloadMutex);
        }

        if (snapshot.size() == 0) continue;

        Serial.println("[DevicePayload] HTTP send: " + snapshot.toJSONString());
        HttpTransport::instance().send(snapshot);
    }
}

// ================================================================== //
//  telemetryTask  (core 1)                                           //
//                                                                    //
//  История измерений: раз в intervalMs (секция telemetry, по          //
//  умолчанию 2 минуты) пишет в раздел `telemetry` строку JSONL:       //
//    {"up":172800,"boot":3,"co2":612,"temp":21.4,"rh":48.2,          //
//     "lux":55.3,"mv":3740}                                          //
//  Нет данных от датчика → null. Значения берутся из gSharedPayload   //
//  (как в httpTelemetryTask) и BatteryMonitor.                       //
// ================================================================== //
static String telNum(bool ok, float v, int decimals) {
    return ok ? String(v, decimals) : String("null");
}

void RTOSManager::telemetryTask(void* pvParams) {
    // Первая точка — не сразу после старта: BatteryMonitor набирает окно
    // 16 × 200 мс (≈3.2 с), иначе в первой строке mv = null.
    vTaskDelay(pdMS_TO_TICKS(10000));

    for (;;) {
        if (goingToSleep) { vTaskDelay(portMAX_DELAY); }

        const TelemetryConfig& cfg = AppConfig::instance().telemetry;
        const uint32_t intervalMs = (cfg.intervalMs < 5000) ? 5000 : cfg.intervalMs;

        if (cfg.enabled && TelemetryStore::instance().mounted()) {
            static DevicePayload snap;
            snap.clear();
            if (xSemaphoreTake(gPayloadMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                snap = gSharedPayload;
                xSemaphoreGive(gPayloadMutex);
            }

            float co2 = 0, temp = 0, rh = 0, lux = 0;
            const bool hasCo2  = snap.getFloat("co2", co2);
            const bool hasTemp = snap.getFloat("temperature", temp);
            const bool hasRh   = snap.getFloat("humidity", rh);
            const bool hasLux  = snap.getFloat("illuminance", lux);

            const BatteryMonitor& bat = BatteryMonitor::instance();
            const String mv = bat.valid()
                                ? String((int)(bat.voltage() * 1000.0f + 0.5f))
                                : String("null");

            String line = String("{\"up\":") + String(millis() / 1000UL)
                        + ",\"boot\":" + String(TelemetryStore::instance().boot())
                        + ",\"epoch\":" + (TimeSync::instance().synced()
                                              ? String(TimeSync::instance().epoch())
                                              : String("null"))
                        + ",\"co2\":"  + telNum(hasCo2,  co2,  0)
                        + ",\"temp\":" + telNum(hasTemp, temp, 1)
                        + ",\"rh\":"   + telNum(hasRh,   rh,   1)
                        + ",\"lux\":"  + telNum(hasLux,  lux,  1)
                        + ",\"mv\":"   + mv
                        + "}";

            TelemetryStore::instance().append(line, cfg.maxBytes);
        }

        vTaskDelay(pdMS_TO_TICKS(intervalMs));
    }
}

// ================================================================== //
//  netCheckTask  (core 0)                                            //
// ================================================================== //
void RTOSManager::netCheckTask(void* pvParams) {
    for (;;) {
        if (goingToSleep) { vTaskDelay(portMAX_DELAY); }
        WiFiManager::instance().checkAndReconnect();
        vTaskDelay(pdMS_TO_TICKS(30000));
    }
}

// ================================================================== //
//  oledTask  (core 1)                                                //
//                                                                    //
//  Кнопка PRG (BOOT_KEY):                                            //
//    короткое нажатие (< PRG_HOLD_INFO_MS, отпущена) — один цикл      //
//      страниц с системной и выключение экрана (startOneCycle);      //
//    удержание дольше — пока кнопка нажата, на экране IP/SSID или    //
//      параметры AP; после отпускания цикл начинается заново с       //
//      системной страницы.                                           //
// ================================================================== //
static constexpr unsigned long PRG_HOLD_INFO_MS = 800;   // порог «удержание → IP/AP»

void RTOSManager::oledTask(void* pvParams) {
    bool buttonWasDown = false;         // кнопка была нажата на прошлой итерации
    unsigned long buttonDownAtMs = 0;   // момент нажатия (для порога удержания)

    for (;;) {
        if (goingToSleep) { vTaskDelay(portMAX_DELAY); }

        const bool buttonDown = (digitalRead(BOOT_KEY) == LOW);

        if (buttonDown) {
            if (!buttonWasDown) {
                // Фронт нажатия: включаем экран и начинаем показ с системной страницы.
                buttonWasDown  = true;
                buttonDownAtMs = millis();
                OledManager::instance().startOneCycle();
            }

            if (millis() - buttonDownAtMs >= PRG_HOLD_INFO_MS) {
                // Удержание: пока кнопка нажата, на экране IP/SSID или параметры AP.
                OledManager::instance().notifyActivity();
                if (WiFi.status() == WL_CONNECTED) {
                    OledManager::instance().displayIpOnPrgButton(WiFi.localIP().toString(), WiFi.SSID());
                } else {
                    OledManager::instance().displayWiFiAPOnPrgButton(
                        AppConfig::instance().wifi.apSsid,
                        AppConfig::instance().wifi.apPassword,
                        WiFi.softAPIP().toString());
                }
                vTaskDelay(pdMS_TO_TICKS(200));
                continue;
            }

            // Короткое нажатие: тур уже идёт — просто рисуем его текущую страницу.
            OledManager::instance().updateDisplay();
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        if (buttonWasDown) {
            // Отпускание: цикл стартует заново с системной страницы — она, как и
            // после показа IP/AP, держится полные PAGE_ROTATE_MS.
            buttonWasDown = false;
            OledManager::instance().startOneCycle();
        }

        OledManager::instance().updateDisplay();
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// ================================================================== //
//  otaTask  (core 0)                                                 //
//                                                                    //
//  Обслуживает ArduinoOTA (espota, порт 3232): handle() опрашивает   //
//  UDP-сокет, а на время передачи прошивки блокируется внутри — для  //
//  отдельной задачи это нормально. Прогресс на OLED рисует oledTask  //
//  по полям OledManager, выставляемым из колбэков ArduinoOTA.        //
// ================================================================== //
void RTOSManager::otaTask(void* pvParams) {
    for (;;) {
        if (goingToSleep) { vTaskDelay(portMAX_DELAY); }
        OtaManager::instance().handle();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
