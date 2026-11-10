#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include "driver/rtc_io.h"
#include "esp_sleep.h"
#include "LoRaWan_APP.h"
#include "OledManager.hpp"

#define DEEP_SLEEP_DURATION_US_DEFAULT  (60ULL * 1000000ULL)

extern uint64_t sleepDurationUS;
extern bool deepSleepON;
extern volatile bool goingToSleep;

class DeepSleepManager {
public:
    static void sleepAfterTx();
    static void printWakeupReason();
};