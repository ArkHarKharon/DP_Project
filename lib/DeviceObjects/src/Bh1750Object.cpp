#include "Bh1750Object.hpp"
#include <Wire.h>
#include "BoardPins.hpp"

Bh1750Object::Bh1750Object(JsonObjectConst src) {
    _id       = src["id"]       | "";
    _name     = src["name"]     | "";
    _variable = src["variable"] | "";
    _enabled  = src["enabled"]  | true;

    JsonObjectConst cfg = src["config"];
    _address = (uint8_t)(cfg["address"] | 0x23);
    _unit    = cfg["unit"] | "lx";
}

// Скан текущей конфигурации Wire1: печатает найденные адреса.
static bool scanCurrentBus() {
    bool found = false;
    for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
        Wire1.beginTransmission(addr);
        if (Wire1.endTransmission() == 0) {
            Serial.printf(" 0x%02X", (unsigned)addr);
            found = true;
        }
    }
    return found;
}

void Bh1750Object::scanBus() {
    // 1. Самопроверка метода сканирования: на шине дисплея (Wire, 17/18)
    //    обязан отвечать SSD1306 по адресу 0x3C.
    Wire.beginTransmission(0x3C);
    const bool oledAck = (Wire.endTransmission() == 0);
    Serial.printf("[Bh1750Object] самопроверка: дисплей 0x3C на Wire — %s\n",
                  oledAck ? "отвечает" : "нет ответа");

    // 2. Штатная шина датчиков: Wire1 (SDA 4 / SCL 3).
    Serial.print("[Bh1750Object] скан Wire1 (SDA 4 / SCL 3):");
    const bool foundNormal = scanCurrentBus();
    if (!foundNormal) Serial.print(" устройств нет");
    Serial.println();

    if (foundNormal) return;

    // 3. Проверка на перепутанные линии: тот же скан с SDA 3 / SCL 4.
    Wire1.end();
    const bool swappedOk = Wire1.begin(WIRE1_SCL, WIRE1_SDA);
    if (swappedOk) {
        Serial.print("[Bh1750Object] скан Wire1 (SDA 3 / SCL 4):");
        const bool foundSwapped = scanCurrentBus();
        if (!foundSwapped) Serial.print(" устройств нет");
        Serial.println();
        if (foundSwapped) {
            Serial.println("[Bh1750Object] ВНИМАНИЕ: SDA/SCL перепутаны местами");
        }
    } else {
        Serial.println("[Bh1750Object] не удалось поднять Wire1 с SDA 3 / SCL 4");
    }

    // Вернуть штатную конфигурацию шины для остальных объектов.
    Wire1.end();
    Wire1.begin(WIRE1_SDA, WIRE1_SCL);
}

bool Bh1750Object::writeCommand(uint8_t cmd) {
    Wire1.beginTransmission(_address);
    Wire1.write(cmd);
    return Wire1.endTransmission() == 0;   // 0 = ACK от датчика
}

bool Bh1750Object::initDriver() {
    // Шина Wire1 поднята в setup(): здесь только команды конкретному датчику.
    if (!writeCommand(CMD_POWER_ON)) return false;
    delay(10);                              // выход из power-down (даташит)
    if (!writeCommand(CMD_CONTINUOUS_HIGH_RES)) return false;
    _lastReadMs = millis();                 // измерение готово через ~120 мс
    return true;
}

bool Bh1750Object::readLux(float& lux) {
    if (Wire1.requestFrom(_address, (uint8_t)2) != 2) return false;

    const int msb = Wire1.read();
    const int lsb = Wire1.read();
    if (msb < 0 || lsb < 0) return false;

    // Сырое значение → люксы: коэффициент 1.2 из даташита (стр. 2).
    lux = ((float)(((uint16_t)msb << 8) | (uint16_t)lsb)) / 1.2f;
    return true;
}

bool Bh1750Object::begin() {
    _lastInitAttemptMs = millis();
    _initialized = initDriver();
    _valid       = false;

    if (!_initialized) {
        // NACK по адресу: модуль не подключён,
        // не запитана периферия (Vext) или неверно задан ADDR.
        Serial.printf("[Bh1750Object] '%s': нет ответа на 0x%02X\n",
                      _variable.c_str(), (unsigned)_address);
        scanBus();
        return false;
    }

    Serial.printf("[Bh1750Object] '%s': BH1750 на 0x%02X (continuous high-res)\n",
                  _variable.c_str(), (unsigned)_address);
    return true;
}

void Bh1750Object::read() {
    if (!_initialized) {
        // Датчик, подключённый после старта, подхватывается не чаще,
        // чем раз в REINIT_INTERVAL_MS: без лишней нагрузки на шину.
        const uint32_t now = millis();
        if ((now - _lastInitAttemptMs) < REINIT_INTERVAL_MS) return;
        _lastInitAttemptMs = now;

        if (!initDriver()) { _valid = false; return; }

        _initialized = true;
        Serial.printf("[Bh1750Object] '%s': датчик найден на 0x%02X\n",
                      _variable.c_str(), (unsigned)_address);
        return;   // первое измерение будет готово на следующем цикле
    }

    if ((millis() - _lastReadMs) < MEASURE_TIME_MS) return;

    _lastReadMs = millis();
    float lux = 0.0f;
    if (!readLux(lux)) {
        if (_valid) {
            Serial.printf("[Bh1750Object] '%s': ошибка чтения I2C\n",
                          _variable.c_str());
        }
        _valid = false;
        return;
    }

    _value = lux;
    _valid = true;
}

void Bh1750Object::readValues(std::map<String, float>& floats,
                              std::map<String, bool>&  bools,
                              std::map<String, bool>&  valid) const {
    (void)bools;
    // NaN вместо мусора: ObjectManager не кладёт NaN в payload,
    // а API отдаёт value=null, valid=false и rawValid=false.
    floats[_variable] = _valid ? _value : NAN;
    valid[_variable]  = _valid;
}

void Bh1750Object::toJSON(JsonObject dst) const {
    dst["id"]       = _id;
    dst["name"]     = _name;
    dst["variable"] = _variable;
    dst["enabled"]  = _enabled;
    dst["type"]     = typeName();

    JsonObject cfg = dst["config"].to<JsonObject>();
    cfg["address"] = _address;
    cfg["unit"]    = _unit;
}
