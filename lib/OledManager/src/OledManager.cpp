#include "OledManager.hpp"
#include "ObjectManager.hpp"
#include "AppConfig.hpp"
#include "BatteryMonitor.hpp"
#include <WiFi.h>

// Singleton realisation
OledManager& OledManager::instance() {
    static OledManager inst;
    return inst;
}

void OledManager::init() {
    display.init();
    display.flipScreenVertically();
    display.setFont(ArialMT_Plain_10);
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.clear();
    display.display();
}

void OledManager::displayOn() {
    display.displayOn();
}

void OledManager::displayOff() {
    display.displayOff();
}

void OledManager::displayClear() {
    display.clear();
    display.display();
}

void OledManager::displayMcuInit() {
    display.clear();
    display.drawString(0, 0, "MCU Init...");
    display.display();
}

void OledManager::displayWiFiConnecting() {
    display.clear();
    display.drawString(0, 0, "WiFi Connecting...");
    display.display();
}

void OledManager::displayWiFiWaiting(int x, char symbol) {
    display.clear();
    display.drawString(0, 0, "WiFi Waiting");
    display.drawString(x, 20, String(symbol));
    display.display();
}

void OledManager::displayJoining() {
    display.clear();
    display.drawString(0, 0, "Joining...");
    display.display();
}

void OledManager::displaySending() {
    display.clear();
    display.drawString(0, 0, "Sending...");
    display.display();
}

void OledManager::displayOTAPercent(uint8_t percent, OTA_TYPE otaType) {
    display.setFont(ArialMT_Plain_10);
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.clear();
    display.drawString(0, 0, otaType == FOTA ? "FOTA" : "SOTA");
    display.drawString(0, 20, String(percent) + "%");
    display.display();
}

// ================================================================== //
//  Прогресс OTA: пока активен, updateDisplay() рисует только его.    //
//  Вызывается из OtaManager (другая задача) — меняются только поля,   //
//  вывод на экран делает oledTask в updateDisplay().                  //
// ================================================================== //
void OledManager::setOtaProgress(uint8_t percent, OTA_TYPE otaType) {
    _otaPercent = (percent > 100) ? 100 : percent;
    _otaType    = otaType;
    _otaActive  = true;
}

void OledManager::clearOtaProgress() {
    _otaActive = false;
}

void OledManager::displayIpOnPrgButton(String ip, String host) {
    display.clear();
    display.drawString(0, 0, "IP: " + ip);
    display.drawString(0, 12, "Host: " + host);
    display.display();
}

void OledManager::displayWiFiAPOnPrgButton(String ssidAP, String passwordAP, String ip) {
    display.clear();
    display.drawString(0, 0, "AP: " + ssidAP);
    display.drawString(0, 12, "Pass: " + passwordAP);
    display.drawString(0, 24, "IP: " + ip);
    display.display();
}

// ================================================================== //
//  Энергосбережение экрана: авто-выключение по бездействию            //
//                                                                    //
//  Погашенный экран — это не только снятое свечение OLED, но и        //
//  остановленный поток кадров (display.display() каждые 50 мс = ~20    //
//  I2C-транзакций по 1 КБ в секунду). Содержимое GDDRAM при переходе  //
//  в SSD1306 sleep сохраняется, поэтому после displayOn() кадр         //
//  перерисовывается ближайшим updateDisplay() без спецподготовки.     //
// ================================================================== //
void OledManager::notifyActivity() {
    _lastActivityMs   = millis();
    _lastPageChangeMs = millis();   // активность (кнопка) сдвигает и смену страницы
    wakeDisplay();
}

void OledManager::sleepDisplay() {
    if (_asleep) return;
    _asleep = true;
    display.displayOff();
    Serial.println("[OledManager] экран выключен");
}

void OledManager::wakeDisplay() {
    if (!_asleep) return;
    _asleep = false;
    display.displayOn();
    _lastActivityMs   = millis();
    _lastPageChangeMs = millis();   // ротация начинается заново, без прыжка страницы
    Serial.println("[OledManager] экран включён");
}

// ================================================================== //
//  Показ одного цикла страниц по кнопке PRG                          //
//                                                                    //
//  Нажатие PRG перезапускает карусель с системной страницы и ведёт   //
//  её ровно один круг: системная → переменная 1 → … → переменная N.  //
//  После последней страницы экран гаснет (если он не переведён в     //
//  режим «горит всегда», displayOffTimeoutMs == 0).                  //
// ================================================================== //
void OledManager::startOneCycle() {
    if (_otaActive) return;   // экран занят прогрессом OTA — не мешаем

    wakeDisplay();            // displayOn(), если экран был погашен

    const unsigned long now = millis();
    _currentPage          = 0;      // всегда с системной страницы
    _oneCycleActive       = true;
    _lastActivityMs       = now;
    _lastPageChangeMs     = now;
    _rotationTimerStarted = true;   // таймеры уже взведены — не переинициализировать

    Serial.println("[OledManager] цикл страниц PRG: старт с системной страницы");
}

// ================================================================== //
//  Кэш страниц: перестраивается только при изменении состава объектов  //
// ================================================================== //
void OledManager::rebuildPages() {
    const uint32_t version = ObjectManager::instance().structureVersion();

    if (_pagesReady && version == _pagesVersion) return;

    // getVariablesSnapshot() копирует метаданные под мьютексом и НЕ читает
    // значения → безопасно вызывать из oledTask, не блокируя надолго.
    const std::vector<ObjectVariableMeta> vars =
        ObjectManager::instance().getVariablesSnapshot(false);

    // Снимок не удался (мьютекс занят) → не затираем текущий кэш и пробуем
    // снова на следующем кадре. Пустой список при countEnabled()==0 — легитимен.
    if (vars.empty() && ObjectManager::instance().countEnabled() > 0) return;

    _pages.clear();
    _pages.reserve(vars.size());
    for (const auto& v : vars) {
        if (v.variable.isEmpty()) continue;
        OledPageItem item;
        item.variable = v.variable;
        item.name     = v.name;
        item.unit     = v.unit;
        item.type     = v.type;
        item.isBool   = v.isBool;
        _pages.push_back(item);
    }

    _pagesVersion = version;
    _pagesReady   = true;

    // После перестройки индекс страницы мог выйти за новые границы.
    if (_currentPage >= pageCount()) _currentPage = 0;

    Serial.printf("[OledManager] Страниц переменных: %u (version=%u)\n",
                  (unsigned)_pages.size(), (unsigned)_pagesVersion);
}

// ================================================================== //
//  Нижняя строка: единица измерения слева + индикатор страницы справа  //
// ================================================================== //
void OledManager::drawFooter(const String& left, size_t pageNumber) {
    display.setFont(ArialMT_Plain_10);

    display.setTextAlignment(TEXT_ALIGN_LEFT);
    if (!left.isEmpty()) display.drawString(0, 50, left);

    display.setTextAlignment(TEXT_ALIGN_RIGHT);
    display.drawString(display.width(), 50,
                       String(pageNumber) + "/" + String(pageCount()));

    display.setTextAlignment(TEXT_ALIGN_LEFT);
}

// ================================================================== //
//  Индикатор заряда батареи: «87%» + иконка в правом верхнем углу    //
//  системной страницы. Нет данных (нет батареи / нет ответа делителя) //
//  — «--» и пустой корпус.                                           //
// ================================================================== //
// drawFitted() определён ниже (рядом со страницей переменной) — здесь
// нужно объявление, чтобы использовать его на системной странице.
static void drawFitted(int16_t x, int16_t y, const String& text, uint16_t maxWidth);

static constexpr int16_t BAT_ICON_W = 16;   // корпус
static constexpr int16_t BAT_ICON_H = 9;
static constexpr int16_t BAT_TIP_W  = 2;    // контакт справа
static constexpr int16_t BAT_GAP    = 3;    // процент ↔ иконка

// Ширина блока «процент + иконка» при текущем шрифте (ArialMT_Plain_10).
static int16_t batteryBlockWidth(int percent) {
    const String text = (percent < 0) ? String("--") : String(percent) + "%";
    return (int16_t)display.getStringWidth(text) + BAT_GAP + BAT_ICON_W + BAT_TIP_W;
}

// rightX — правый край блока (внешний край контакта иконки).
static void drawBatteryIndicator(int16_t rightX, int16_t y, int percent) {
    const String text = (percent < 0) ? String("--") : String(percent) + "%";
    const int16_t iconX = rightX - BAT_ICON_W - BAT_TIP_W;

    display.setTextAlignment(TEXT_ALIGN_RIGHT);
    display.drawString(iconX - BAT_GAP, y, text);

    display.drawRect(iconX, y + 1, BAT_ICON_W, BAT_ICON_H);
    display.fillRect(iconX + BAT_ICON_W, y + 3, BAT_TIP_W, BAT_ICON_H - 4);

    if (percent < 0) {
        // Нет данных: две черты внутри корпуса.
        display.drawLine(iconX + 5, y + 4, iconX + 10, y + 4);
        display.drawLine(iconX + 5, y + 6, iconX + 10, y + 6);
    } else {
        const int16_t innerW = BAT_ICON_W - 4;   // 12 px полезной ширины
        int16_t fill = (int16_t)((innerW * constrain(percent, 0, 100) + 50) / 100);
        if (percent > 0 && fill < 1) fill = 1;   // «не пусто» при малом заряде
        if (fill > 0) display.fillRect(iconX + 2, y + 3, fill, BAT_ICON_H - 4);
    }

    display.setTextAlignment(TEXT_ALIGN_LEFT);
}

// ================================================================== //
//  Страница 1: системный статус                                       //
// ================================================================== //
void OledManager::renderSystemPage() {
    display.setFont(ArialMT_Plain_10);
    display.setTextAlignment(TEXT_ALIGN_LEFT);

    // Заряд батареи — справа в первой строке; имя устройства обрезается
    // по оставшейся ширине, чтобы не наезжать на индикатор.
    const int pct = BatteryMonitor::instance().percent();
    const int16_t batW = batteryBlockWidth(pct);
    drawFitted(0, 0, AppConfig::instance().device.deviceName,
               (uint16_t)(display.width() - batW - 4));
    drawBatteryIndicator(display.width() - 1, 0, pct);

    unsigned long uptime = millis() / 1000;
    display.drawString(0, 12, "Up: " + String(uptime) + "s");
    display.drawString(0, 24, "Heap: " + String(ESP.getFreeHeap()));

    if (WiFi.status() == WL_CONNECTED) {
        display.drawString(0, 36, "IP: " + WiFi.localIP().toString());
    } else {
        display.drawString(0, 36, "WiFi: Disconnected");
    }

    drawFooter("SYSTEM", _currentPage + 1);
}

// ================================================================== //
//  Страница переменной: одно значение на страницу                     //
//  Значение читается ВЖИВУЮ каждый кадр (50 мс), метаданные — из кэша. //
// ================================================================== //
// Имена переменных вводятся только латиницей: шрифты ArialMT содержат глифы
// 32..255 (Latin-1) и не поддерживают кириллицу. Транслитерация не выполняется;
// устаревшие имена с не-ASCII байтами заменяются ключом переменной, чтобы
// на экране не появлялись мусорные глифы.
static bool hasNonAscii(const String& s) {
    for (size_t i = 0; i < s.length(); ++i) {
        if ((uint8_t)s[i] >= 0x80) return true;
    }
    return false;
}

// Рисует однострочный текст, обрезая его по ширине maxWidth с ASCII-суффиксом
// "..". Вызывающий код должен заранее выставить нужный шрифт.
// Быстрый путь не создаёт копий строки: аллокация только при переполнении.
static void drawFitted(int16_t x, int16_t y, const String& text, uint16_t maxWidth) {
    if (display.getStringWidth(text) <= maxWidth) {
        display.drawString(x, y, text);
        return;
    }

    String candidate = text;
    while (candidate.length() > 0 &&
           display.getStringWidth(candidate + "..") > maxWidth) {
        candidate.remove(candidate.length() - 1);
    }
    display.drawString(x, y, candidate + "..");
}

// Шрифт единицы измерения — чуть меньше цифр значения (ArialMT_Plain_24).
// Если Plain_16 покажется крупным, заменить на ArialMT_Plain_10.
static const uint8_t* const UNIT_FONT = ArialMT_Plain_16;

static constexpr uint16_t VALUE_BLOCK_Y = 20;  // верх блока значения
static constexpr uint16_t VALUE_BLOCK_H = 28;  // высота ArialMT_Plain_24
static constexpr uint16_t UNIT_FONT_H   = 19;  // высота ArialMT_Plain_16
static constexpr uint16_t UNIT_GAP      = 4;   // отступ значение → unit

void OledManager::renderVariablePage(const OledPageItem& item) {
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_10);

    // 1. Имя переменной — как задано (ввод только латиницей).
    String title = item.name.isEmpty() ? item.variable : item.name;
    if (hasNonAscii(title)) title = item.variable;  // защита от старых данных
    drawFitted(0, 0, title, display.width());

    // 2. Значение — крупным шрифтом (ArialMT_Plain_24 высотой 28 px)
    String valueText;
    if (item.isBool) {
        valueText = ObjectManager::instance().getBool(item.variable, false)
                        ? "ON" : "OFF";
    } else {
        const float val = ObjectManager::instance().getFloat(item.variable, NAN);
        valueText = isnan(val) ? String("--") : String(val, 2);
    }

    display.setFont(ArialMT_Plain_24);
    const uint16_t valueW = display.getStringWidth(valueText);

    // 3. Единица измерения — сразу после значения, шрифтом меньше.
    uint16_t unitW = 0;
    if (!item.unit.isEmpty()) {
        display.setFont(UNIT_FONT);
        unitW = display.getStringWidth(item.unit);
    }

    const bool inlineUnit =
        !item.unit.isEmpty() &&
        (uint16_t)(valueW + UNIT_GAP + unitW) <= display.width();

    display.setFont(ArialMT_Plain_24);
    // y=20: 20+28=48, футер начинается с 50 — ничего не перекрывается.
    // Для очень длинных значений текст обрезается по ширине экрана.
    drawFitted(0, VALUE_BLOCK_Y, valueText, display.width());

    if (inlineUnit) {
        display.setFont(UNIT_FONT);
        // Выравнивание по низу блока значения: 20 + 28 = 48; 48 - 19 = 29.
        display.drawString(valueW + UNIT_GAP,
                          VALUE_BLOCK_Y + (VALUE_BLOCK_H - UNIT_FONT_H),
                          item.unit);
        drawFooter("", _currentPage + 1);
    } else {
        // Не влезает в строку — unit остаётся в футере (прежнее поведение).
        drawFooter(item.unit, _currentPage + 1);
    }
}

// ================================================================== //
//  updateDisplay — вызывается oledTask каждые 50 мс                   //
//                                                                    //
//  Ротация: System → Variable 1 → Variable 2 → ... каждые 5000 мс.   //
//  Тур по PRG (_oneCycleActive): шаг тот же, но без кольца — после    //
//  последней страницы экран гаснет.                                   //
//  Значения обновляются каждый кадр, страница меняется по таймеру.    //
// ================================================================== //
void OledManager::updateDisplay() {
    // 0. Напряжение батареи: окно замера живёт и при погашенном экране
    //    (внутри — шаг BAT_SAMPLE_STEP_MS).
    BatteryMonitor::instance().update();

    // 0.05 Идёт OTA: экран занят прогрессом (FOTA/SOTA + %). Ротация и
    //      авто-выключение на это время отключены; спящий экран будим.
    if (_otaActive) {
        if (_asleep) wakeDisplay();
        displayOTAPercent(_otaPercent, _otaType);
        return;
    }

    // 0.1 Авто-выключение экрана по бездействию. Первый кадр запускает
    //     и отсчёт бездействия, и таймер ротации.
    const unsigned long now = millis();
    if (!_rotationTimerStarted) {
        _lastActivityMs       = now;
        _lastPageChangeMs     = now;
        _rotationTimerStarted = true;
    } else {
        const uint32_t timeoutMs = AppConfig::instance().timeouts.displayOffTimeoutMs;
        // Во время тура по кнопке PRG экран гасит сам тур, а не бездействие.
        if (timeoutMs > 0 && !_oneCycleActive && !_asleep &&
            (now - _lastActivityMs) >= timeoutMs) {
            sleepDisplay();
        }
    }

    // Экран погашен: кадры не рисуем и не отправляем по I2C.
    if (_asleep) return;

    // 1. Актуализируем кэш метаданных при изменении состава объектов
    rebuildPages();

    // 2. Таймер ротации
    if (now - _lastPageChangeMs >= PAGE_ROTATE_MS) {
        _lastPageChangeMs = now;
        if (_oneCycleActive) {
            // Тур по кнопке PRG: по одной странице, после последней — экран гаснет.
            if (_currentPage + 1 < pageCount()) {
                _currentPage++;
            } else {
                _oneCycleActive = false;
                Serial.println("[OledManager] цикл страниц PRG завершён");
                if (AppConfig::instance().timeouts.displayOffTimeoutMs > 0) {
                    sleepDisplay();
                    return;   // кадр не рисуем — экран уже погашен
                }
                // displayOffTimeoutMs == 0 («экран горит всегда») — не гасим,
                // а возвращаемся к обычной ротации с системной страницы.
                _currentPage = 0;
            }
        } else {
            _currentPage = (_currentPage + 1) % pageCount();
        }
    }

    // 3. Отрисовка текущей страницы
    display.clear();
    display.setFont(ArialMT_Plain_10);
    display.setTextAlignment(TEXT_ALIGN_LEFT);

    if (_currentPage == 0 || _pages.empty()) {
        renderSystemPage();
    } else {
        const size_t idx = _currentPage - 1;
        if (idx < _pages.size()) {
            renderVariablePage(_pages[idx]);
        } else {
            _currentPage = 0;
            renderSystemPage();
        }
    }

    display.display();
}
