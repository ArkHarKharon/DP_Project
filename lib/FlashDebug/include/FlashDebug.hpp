#pragma once
#include <Arduino.h>
#include <esp_flash.h>
#include <esp_ota_ops.h>

// Singleton
class FlashDebug {
public:
    static FlashDebug& instance();

    // Дамп конкретного участка памяти в виде шестнадцатеричного кода
    static void dumpFlashPage(uint32_t addr, const size_t CHUNK = 4096);

    // Отпечаток всей памяти с промежутком по умолчанию в 4096 байта
    static void flashFingerprint(const size_t CHUNK = 4096);
};