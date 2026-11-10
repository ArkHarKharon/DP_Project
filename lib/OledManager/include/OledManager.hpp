#pragma once
#include "HT_SSD1306Wire.h"
#include "BoardPins.hpp"
#include <vector>

extern RTC_DATA_ATTR SSD1306Wire display;

enum OTA_TYPE {
    FOTA,
    SOTA
};

// ================================================================== //
//  OledPageItem — кэш МЕТАДАННЫХ одной переменной для страницы OLED.  //
//                                                                    //
//  Хранится в OledManager и перестраивается только при изменении     //
//  состава объектов (ObjectManager::structureVersion()). Значения    //
//  НЕ кэшируются — читаются вживую каждый кадр через getFloat/getBool.//
// ================================================================== //
struct OledPageItem {
    String variable;   // ключ для getFloat/getBool
    String name;       // человекочитаемое имя
    String unit;       // единица измерения
    String type;       // typeName(): "relay", "var_float", "var_bool", ...
    bool   isBool = false;
};

class OledManager {
public:
    // Singleton
    static OledManager& instance();

    void init();
    void displayOn();
    void displayOff();
    void displayClear();
    void displayMcuInit();
    void displayWiFiConnecting();
    void displayWiFiWaiting(int x, char symbol);
    void displayJoining();
    void displaySending();
    void displayOTAPercent(uint8_t percent, OTA_TYPE otaType);
    void displayIpOnPrgButton(String ip, String host);
    void displayWiFiAPOnPrgButton(String ssidAP, String passwordAP, String ip);

    // v3: отображение переменных из ObjectManager
    // Вызывать из oledTask вместо displaySensorInfo.
    // Ротация: системная страница → переменная 1 → переменная 2 → ... (каждые 5 с).
    void updateDisplay();

private:
    // Кэш метаданных страниц. Индекс 0 — системная страница, 1..N — переменные.
    std::vector<OledPageItem> _pages;
    uint32_t _pagesVersion = 0;
    bool     _pagesReady   = false;

    size_t        _currentPage       = 0;
    unsigned long _lastPageChangeMs  = 0;
    bool          _rotationTimerStarted = false;

    static constexpr unsigned long PAGE_ROTATE_MS = 5000;

    size_t pageCount() const { return _pages.size() + 1; }

    void rebuildPages();
    void renderSystemPage();
    void renderVariablePage(const OledPageItem& item);
    void drawFooter(const String& left, size_t pageNumber);
};
