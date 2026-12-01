#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "AbstractDeviceObject.hpp"

// ================================================================== //
//  Bh1750Object — датчик освещённости GA302 (BH1750)                 //
//                                                                    //
//  I2C-шина датчиков — Wire1 (SDA 4 / SCL 3), инициализируется в     //
//  main.cpp до создания объектов. Адрес модуля задаётся перемычкой: //
//    ADDR = GND → 0x23 (35), ADDR = VCC → 0x5C (92)                  //
//                                                                    //
//  Объект read-only: writable() не переопределяется (false),         //
//  writeFloat/Bool остаются no-op. setEnabled() поддержан, чтобы     //
//  датчик можно было отключать из UI/API.                            //
//                                                                    //
//  JSON config:                                                      //
//  {                                                                  //
//    "address": 35,      // 35 = 0x23, 92 = 0x5C                      //
//    "unit": "lx"        // необязательно, по умолчанию "lx"          //
//  }                                                                  //
// ================================================================== //
class Bh1750Object : public AbstractDeviceObject {
public:
    explicit Bh1750Object(JsonObjectConst src);

    // begin() — переводит BH1750 в режим continuous high-res (1 lx, ~120 мс).
    // Возвращает false, если датчик не отвечает (NACK на шине).
    bool begin() override;

    // read() — читает освещённость, когда измерение готово.
    // Если датчик не был найден при старте, пробует инициализироваться
    // повторно не чаще REINIT_INTERVAL_MS (поддержка hot-plug).
    void read() override;

    // Для Oled
    std::vector<String> getExportedVariables() const override { return { _variable }; }
    String getUnit(const String& variable) const override { (void)variable; return _unit; }

    void readValues(std::map<String, float>& floats,
                    std::map<String, bool>&  bools,
                    std::map<String, bool>&  valid) const override;

    // Датчик можно включать/выключать из UI и API.
    bool setEnabled(bool v) override { _enabled = v; return true; }

    // true, если драйвер сконфигурирован (датчик отвечает на шине).
    bool hasSensor() const { return _initialized; }

    const String& id()       const override { return _id;       }
    const String& name()     const override { return _name;     }
    const String& variable() const override { return _variable; }
    bool          enabled()  const override { return _enabled;  }
    String        typeName() const override { return "bh1750";  }
    String        unit()     const override { return _unit;     }

    void toJSON(JsonObject dst) const override;

private:
    // Минимальный драйвер BH1750FVI на Wire1. Внешняя библиотека не подключается:
    // пакет Heltec содержит собственный глобальный класс `BH1750` (жёстко на Wire),
    // из-за чего любой сторонний драйвер даёт duplicate symbol при линковке.
    bool writeCommand(uint8_t cmd);   // true при ACK от датчика
    bool initDriver();                // power-on + режим измерения
    bool readLux(float& lux);         // два байта данных → люксы

    // Диагностика монтажа: печатает адреса, которые отвечают на Wire1.
    // Вызывается только при неудачном begin(), чтобы не шуметь в логе.
    static void scanBus();

    String  _id, _name, _variable;
    String  _unit        = "lx";
    bool    _enabled     = true;
    uint8_t _address     = 0x23;
    bool    _initialized = false;   // датчик сконфигурирован
    bool    _valid       = false;   // последнее чтение успешно
    float   _value       = NAN;     // последняя освещённость, lx
    uint32_t _lastInitAttemptMs = 0;
    uint32_t _lastReadMs        = 0;

    // Пауза между попытками найти датчик, которого не было при старте.
    static constexpr uint32_t REINIT_INTERVAL_MS = 5000;
    // Типичное время измерения в режиме continuous high-res, мс.
    static constexpr uint32_t MEASURE_TIME_MS = 120;
    // Команды BH1750FVI (даташит, стр. 5).
    static constexpr uint8_t  CMD_POWER_ON            = 0x01;
    static constexpr uint8_t  CMD_CONTINUOUS_HIGH_RES = 0x10;
};
