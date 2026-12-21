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

    // ---- Энергосбережение экрана ---------------------------------
    // Без нажатий дольше AppConfig::timeouts.displayOffTimeoutMs экран
    // гасится (SSD1306 sleep, содержимое GDDRAM сохраняется), и кадры
    // больше не рисуются; будит notifyActivity() — кнопка BOOT. При
    // displayOffTimeoutMs == 0 экран горит всегда.
    void notifyActivity();                 // сбросить таймеры бездействия и смены страницы
    void sleepDisplay();                   // погасить экран сейчас
    void wakeDisplay();                    // включить экран, если он погашен
    bool isDisplayAsleep() const { return _asleep; }

    // ---- Показ по кнопке PRG -------------------------------------
    // Один цикл страниц: системная → переменная 1 → … → переменная N,
    // после чего экран гаснет. Запускается из oledTask нажатием BOOT.
    // Пока цикл идёт, авто-выключение по бездействию не срабатывает;
    // при displayOffTimeoutMs == 0 экран не гаснет — после цикла
    // возвращается обычная ротация.
    void startOneCycle();
    bool oneCycleActive() const { return _oneCycleActive; }

    // ---- Прогресс OTA -------------------------------------------
    // Пока активен, updateDisplay() рисует только кадр «FOTA/SOTA + %»
    // (displayOTAPercent): ротация страниц и авто-выключение не работают.
    void setOtaProgress(uint8_t percent, OTA_TYPE otaType);
    void clearOtaProgress();
    bool otaProgressActive() const { return _otaActive; }

private:
    // Кэш метаданных страниц. Индекс 0 — системная страница, 1..N — переменные.
    std::vector<OledPageItem> _pages;
    uint32_t _pagesVersion = 0;
    bool     _pagesReady   = false;

    size_t        _currentPage       = 0;
    unsigned long _lastPageChangeMs  = 0;
    bool          _rotationTimerStarted = false;

    bool          _asleep            = false;  // экран погашен (энергосбережение)
    unsigned long _lastActivityMs    = 0;      // последняя активность (кнопка, старт)

    bool          _oneCycleActive    = false;  // идёт показ одного цикла по кнопке PRG

    bool          _otaActive         = false;  // экран занят прогрессом OTA
    uint8_t       _otaPercent        = 0;
    OTA_TYPE      _otaType           = FOTA;

    static constexpr unsigned long PAGE_ROTATE_MS = 5000;

    size_t pageCount() const { return _pages.size() + 1; }

    void rebuildPages();
    void renderSystemPage();
    void renderVariablePage(const OledPageItem& item);
    void drawFooter(const String& left, size_t pageNumber);
};
