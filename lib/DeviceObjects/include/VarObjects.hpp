#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "AbstractDeviceObject.hpp"

// ================================================================== //
//  VarFloatObject — глобальная float-переменная                      //
//                                                                    //
//  Видна во вкладке "Объекты", доступна всем LogicTask через         //
//  ObjectManager. Значение сохраняется в RAM.                        //
//                                                                    //
//  JSON config: {"initial": 0.0, "unit": "°C", "description": "..."}//
// ================================================================== //
class VarFloatObject : public AbstractDeviceObject {
public:
    explicit VarFloatObject(JsonObjectConst src) {
        _id       = src["id"]       | "";
        _name     = src["name"]     | "";
        _variable = src["variable"] | "";
        _enabled  = src["enabled"]  | true;
        JsonObjectConst cfg = src["config"];
        _value       = cfg["initial"]     | 0.0f;
        _unit        = cfg["unit"]        | "";
        _description = cfg["description"] | "";
    }

    bool begin() override { return true; }
    void read()  override {}

    std::vector<String> getExportedVariables() const { return { _variable }; }
    String getUnit(const String&) const { return unit(); }

    void readValues(std::map<String, float>& floats,
                    std::map<String, bool>&  bools,
                    std::map<String, bool>&  valid) const override {
        (void)bools;
        floats[_variable] = _value;
        valid [_variable] = true;
    }

    bool writeFloat(float v) override { _value = v; return true; }
    bool writable() const override { return true; }
    bool setEnabled(bool v) override { _enabled = v; return true; }

    const String& id()       const override { return _id;       }
    const String& name()     const override { return _name;     }
    const String& variable() const override { return _variable; }
    bool          enabled()  const override { return _enabled;  }
    String        typeName() const override { return "var_float"; }
    String unit() const override { return _unit; }

    void toJSON(JsonObject dst) const override {
        dst["id"] = _id; dst["name"] = _name;
        dst["variable"] = _variable; dst["enabled"] = _enabled;
        dst["type"] = typeName();
        JsonObject cfg = dst["config"].to<JsonObject>();
        cfg["initial"]     = _value;
        cfg["unit"]        = _unit;
        cfg["description"] = _description;
    }

private:
    String _id, _name, _variable;
    bool   _enabled = true;
    float  _value   = 0.0f;
    String _unit, _description;
};

// ================================================================== //
//  VarBoolObject — глобальная bool-переменная                        //
// ================================================================== //
class VarBoolObject : public AbstractDeviceObject {
public:
    explicit VarBoolObject(JsonObjectConst src) {
        _id       = src["id"]       | "";
        _name     = src["name"]     | "";
        _variable = src["variable"] | "";
        _enabled  = src["enabled"]  | true;
        JsonObjectConst cfg = src["config"];
        _value       = cfg["initial"]     | false;
        _description = cfg["description"] | "";
    }

    bool begin() override { return true; }
    void read()  override {}

    std::vector<String> getExportedVariables() const { return { _variable }; }
    String getUnit(const String&) const { return ""; }

    void readValues(std::map<String, float>& floats,
                    std::map<String, bool>&  bools,
                    std::map<String, bool>&  valid) const override {
        (void)floats;
        bools[_variable] = _value;
        valid[_variable] = true;
    }

    bool writeBool(bool v) override { _value = v; return true; }
    bool writable() const override { return true; }
    bool setEnabled(bool v) override { _enabled = v; return true; }

    const String& id()       const override { return _id;       }
    const String& name()     const override { return _name;     }
    const String& variable() const override { return _variable; }
    bool          enabled()  const override { return _enabled;  }
    String        typeName() const override { return "var_bool"; }

    void toJSON(JsonObject dst) const override {
        dst["id"] = _id; dst["name"] = _name;
        dst["variable"] = _variable; dst["enabled"] = _enabled;
        dst["type"] = typeName();
        JsonObject cfg = dst["config"].to<JsonObject>();
        cfg["initial"]     = _value;
        cfg["description"] = _description;
    }

private:
    String _id, _name, _variable;
    bool   _enabled = true;
    bool   _value   = false;
    String _description;
};
