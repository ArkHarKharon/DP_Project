#include "DeepSleepManager.hpp"

bool deepSleepON = false;
volatile bool goingToSleep = false;

uint64_t sleepDurationUS = DEEP_SLEEP_DURATION_US_DEFAULT;

static constexpr gpio_num_t PIN_LED   = GPIO_NUM_35;
static constexpr gpio_num_t PIN_VEXT  = GPIO_NUM_36;
static constexpr gpio_num_t PIN_PA_EN = GPIO_NUM_7;   // RTC ✓
static constexpr gpio_num_t PIN_GPIO2 = GPIO_NUM_2;   // RTC ✓

void DeepSleepManager::sleepAfterTx() {
    if (!deepSleepON) return;

    Serial.println("[DeepSleep] Подготовка ко сну...");
    Serial.flush();

    // 1. Выключаем OLED
    OledManager::instance().displayOff();

    // 2. Сигналим задачам — пора вставать на паузу
    goingToSleep = true;
    delay(500);

    // 3. WiFi off
    WiFi.disconnect(false);
    WiFi.mode(WIFI_OFF);
    delay(100);

    // 4. Radio Sleep (только для LoRa режимов)
    bool radioInited = false; // v3: LoRa останавливается через RTOSManager
    if (radioInited) {
        Radio.Sleep();
        delay(20);
    }

    // 5. Завершаем SPI шину
    SPI.end();

    // 6. VEXT HIGH = выкл (на Heltec V4: HIGH = выкл, LOW = вкл)
    pinMode(PIN_VEXT, OUTPUT);
    digitalWrite(PIN_VEXT, HIGH);

    // 7. GPIO2 — hold + isolate
    pinMode(PIN_GPIO2, OUTPUT);
    digitalWrite(PIN_GPIO2, LOW);
    rtc_gpio_hold_en(PIN_GPIO2);
    rtc_gpio_isolate(PIN_GPIO2);

    // 8. GPIO7 (PA/VFEM) — hold + isolate
    //    Обязательно даже в WiFi режиме — SX1262 физически на плате!
    pinMode(PIN_PA_EN, OUTPUT);
    digitalWrite(PIN_PA_EN, LOW);
    rtc_gpio_hold_en(PIN_PA_EN);
    rtc_gpio_isolate(PIN_PA_EN);

    // 9. Все SPI/радио пины → ANALOG (минимальная утечка)
    pinMode(RADIO_DIO_1, ANALOG);
    pinMode(RADIO_NSS,   ANALOG);
    pinMode(RADIO_RESET, ANALOG);
    pinMode(RADIO_BUSY,  ANALOG);
    pinMode(LORA_CLK,    ANALOG);
    pinMode(LORA_MISO,   ANALOG);
    pinMode(LORA_MOSI,   ANALOG);

    // 10. LED выкл
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, LOW);

    // 11. Уходим в сон
    Serial.printf("[DeepSleep] Сон на %llu с. Спокойной ночи!\n",
                  sleepDurationUS / 1000000ULL);
    Serial.flush();
    delay(200);

    esp_sleep_enable_timer_wakeup(sleepDurationUS);
    esp_deep_sleep_start();
}

void DeepSleepManager::printWakeupReason() {
    // Снимаем hold после пробуждения
    rtc_gpio_hold_dis(PIN_GPIO2);
    rtc_gpio_hold_dis(PIN_PA_EN);

    esp_sleep_wakeup_cause_t reason = esp_sleep_get_wakeup_cause();
    switch (reason) {
        case ESP_SLEEP_WAKEUP_TIMER:
            Serial.println("[DeepSleep] Пробуждение: таймер");                 break;
        case ESP_SLEEP_WAKEUP_EXT0:
            Serial.println("[DeepSleep] Пробуждение: внешний EXT0");           break;
        case ESP_SLEEP_WAKEUP_EXT1:
            Serial.println("[DeepSleep] Пробуждение: внешний EXT1");           break;
        default:
            Serial.printf("[DeepSleep] Первый запуск / сброс (причина: %d)\n", reason);
            break;
    }

    Serial.println();
}