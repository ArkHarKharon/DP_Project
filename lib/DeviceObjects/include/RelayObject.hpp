#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "AbstractDeviceObject.hpp"

// ================================================================== //
//  RelayObject — управление реле через GPIO                          //
//                                                                    //
//  JSON config:                                                       //
//  {                                                                  //
//    "pin": 42,                                                       //
//    "active_level": "LOW" | "HIGH",  // LOW = реле включается GND  //
//    "initial_state": false            // состояние при старте       //
//  }                                                                  //
// ================================================================== //
class RelayObject : public AbstractDeviceObject {
public:
    explicit RelayObject(JsonObjectConst src);

    // begin() — настраивает GPIO и применяет initial_state.
    // При hot-reload состояние сохраняется (_state не сбрасывается),
    // только переинициализируется GPIO.
    bool begin() override;

    // Для Oled
    std::vector<String> getExportedVariables() const { return { _variable }; }
    String getUnit(const String&) const { return ""; }

    // read() — no-op для реле (состояние меняется через writeBool).
    void read() override {}

    void readValues(std::map<String, float>& floats,
                    std::map<String, bool>&  bools,
                    std::map<String, bool>&  valid) const override;

    // writeBool — установить состояние реле.
    // Вызывается из ObjectManager::setRelay().
    bool writeBool(bool state) override;

    // Реле принимает запись через API (set → writeBool → GPIO).
    bool writable() const override { return true; }

    // Переключение флага enabled. Состояние GPIO не меняется:
    // выключить можно только обесточенное реле (проверка в ObjectManager).
    bool setEnabled(bool v) override { _enabled = v; return true; }

    bool          currentState() const { return _state; }

    const String& id()       const override { return _id;       }
    const String& name()     const override { return _name;     }
    const String& variable() const override { return _variable; }
    bool          enabled()  const override { return _enabled;  }
    String        typeName() const override { return "relay";   }

    void toJSON(JsonObject dst) const override;

private:
    String  _id, _name, _variable;
    bool    _enabled      = true;
    uint8_t _pin          = 0;
    bool    _activeLow    = true;   // LOW = реле включается при LOW на пине
    bool    _initialState = false;
    bool    _state        = false;  // текущее состояние (сохраняется при hot-reload)
    bool    _initialized  = false;  // true после первого begin()

    void applyStateToGpio() const;
};
