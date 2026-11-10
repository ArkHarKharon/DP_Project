#include "RelayObject.hpp"

RelayObject::RelayObject(JsonObjectConst src) {
    _id       = src["id"]       | "";
    _name     = src["name"]     | "";
    _variable = src["variable"] | "";
    _enabled  = src["enabled"]  | true;

    JsonObjectConst cfg = src["config"];
    _pin          = cfg["pin"]           | 0;
    _activeLow    = (strcmp(cfg["active_level"] | "LOW", "LOW") == 0);
    _initialState = cfg["initial_state"] | false;

    // Инициализируем _state от initial_state.
    // При hot-reload ObjectManager вызывает writeBool() с сохранённым
    // значением ДО begin(), поэтому состояние будет восстановлено.
    _state = _initialState;
}

bool RelayObject::begin() {
    if (_pin == 0) {
        Serial.printf("[RelayObject] '%s': пин не задан\n", _variable.c_str());
        return false;
    }
    pinMode(_pin, OUTPUT);
    applyStateToGpio();
    _initialized = true;
    Serial.printf("[RelayObject] '%s' пин=%u active=%s state=%s\n",
                  _variable.c_str(), _pin,
                  _activeLow ? "LOW" : "HIGH",
                  _state ? "ВКЛ" : "ВЫКЛ");
    return true;
}

bool RelayObject::writeBool(bool state) {
    _state = state;
    if (_initialized) applyStateToGpio();
    return true;
}

void RelayObject::applyStateToGpio() const {
    // activeLow: HIGH = выключено, LOW = включено
    // activeHigh: LOW = выключено, HIGH = включено
    digitalWrite(_pin, _activeLow ? !_state : _state);
}

void RelayObject::readValues(std::map<String, float>& floats,
                             std::map<String, bool>&  bools,
                             std::map<String, bool>&  valid) const {
    (void)floats;
    bools[_variable] = _state;
    valid[_variable] = true;
}

void RelayObject::toJSON(JsonObject dst) const {
    dst["id"]       = _id;
    dst["name"]     = _name;
    dst["variable"] = _variable;
    dst["enabled"]  = _enabled;
    dst["type"]     = typeName();

    JsonObject cfg = dst["config"].to<JsonObject>();
    cfg["pin"]           = _pin;
    cfg["active_level"]  = _activeLow ? "LOW" : "HIGH";
    cfg["initial_state"] = _initialState;
}
