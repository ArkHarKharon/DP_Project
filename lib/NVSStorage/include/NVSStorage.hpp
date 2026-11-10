#pragma once
#include <Arduino.h>
#include <Preferences.h>

// ================================================================== //
//  NVSStorage — тонкая типизированная обёртка над Preferences.       //
//                                                                    //
//  В новой архитектуре NVS используется ТОЛЬКО для данных,          //
//  которые должны пережить форматирование LittleFS:                  //
//    - Heltec license key (ключ активации платы)                     //
//    - WiFi credentials как экстренный fallback                      //
//                                                                    //
//  Весь остальной конфиг живёт в LittleFS JSON-файлах               //
//  и управляется через AppConfig.                                    //
// ================================================================== //
class NVSStorage {
public:
    static NVSStorage& instance();

    // Строки
    String getString(const char* ns, const char* key, const String& def = "") const;
    bool   putString(const char* ns, const char* key, const String& val);

    // Целые
    int    getInt (const char* ns, const char* key, int  def = 0) const;
    bool   putInt (const char* ns, const char* key, int  val);

    // Дробные
    float    getFloat (const char* ns, const char* key, float  def = 0) const;
    bool   putFloat (const char* ns, const char* key, int  val);

    // Булевы
    bool   getBool(const char* ns, const char* key, bool def = false) const;
    bool   putBool(const char* ns, const char* key, bool val);

    // Бинарные данные (для LoRaWAN ключей если понадобится)
    size_t getBytes(const char* ns, const char* key, void* out, size_t maxLen) const;
    bool   putBytes(const char* ns, const char* key, const void* data, size_t len);

    void   remove  (const char* ns, const char* key);
    void   clearNS (const char* ns);
    bool   isKeyExists(const char* ns, const char* key);

private:
    NVSStorage() = default;
};

