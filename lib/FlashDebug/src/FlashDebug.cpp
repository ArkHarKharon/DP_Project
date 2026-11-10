#include "FlashDebug.hpp"

// Singleton
FlashDebug& FlashDebug::instance() {
    static FlashDebug inst;
    return inst;
}

void FlashDebug::dumpFlashPage(uint32_t addr, const size_t CHUNK) {
    uint8_t buf[CHUNK];
    if (esp_flash_read(NULL, buf, addr, CHUNK) != ESP_OK) {
        Serial.println("Read error");
        return;
    }
    
    Serial.printf("=== PAGE 0x%06X ===\n", addr);
    for (int i = 0; i < CHUNK; i++) {
        if (buf[i] < 0x10) Serial.print("0");
        Serial.print(buf[i], HEX);
        Serial.print(" ");
        if ((i + 1) % 32 == 0) Serial.println();
    }
    Serial.println("====================");
}


void FlashDebug::flashFingerprint(const size_t CHUNK) {
    const esp_partition_t* app = esp_ota_get_running_partition();
    uint32_t appStart = app->address;
    uint32_t appEnd = app->address + app->size;
    
    uint32_t flashSize = 0;
    esp_flash_get_size(NULL, &flashSize);
    
    uint8_t* buf = (uint8_t*)malloc(CHUNK);
    
    Serial.println("=== FLASH FINGERPRINT ===");
    
    for (size_t addr = 0; addr < flashSize; addr += CHUNK) {
        if (addr >= appStart && addr < appEnd) continue;
        if (esp_flash_read(NULL, buf, addr, CHUNK) != ESP_OK) continue;
        
        // Пропускаем пустые страницы (все FF)
        bool allFF = true;
        for (int i = 0; i < CHUNK && allFF; i++) {
            if (buf[i] != 0xFF) allFF = false;
        }
        if (allFF) continue;
        
        // CRC32 каждой непустой страницы
        uint32_t crc = 0xFFFFFFFF;
        for (int i = 0; i < CHUNK; i++) {
            crc ^= buf[i];
            for (int j = 0; j < 8; j++)
                crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
        }
        crc ^= 0xFFFFFFFF;
        
        Serial.printf("0x%06X crc=%08X\n", addr, crc);
    }
    
    free(buf);
    Serial.println("=========================");
}


