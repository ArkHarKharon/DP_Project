#include "DevicePayload.hpp"
#include "ObjectManager.hpp"
#include <memory>

// ================================================================== //
//  Singleton                                                          //
// ================================================================== //

// ================================================================== //
//  Mock resolution — единая логика для toPayload/updatePayload         //
// ================================================================== //
bool ObjectManager::hasMockLocked(const String& var) const {
    return _mocks.find(var) != _mocks.end();
}

float ObjectManager::resolveFloatLocked(const String& var, float raw) const {
    auto it = _mocks.find(var);
    if (it == _mocks.end()) return raw;
    const String& val = it->second;
    // Булев мок не применяется к float-ветке: значение уходит в getBool().
    if (val.equalsIgnoreCase("true") || val.equalsIgnoreCase("false") ||
        val.equalsIgnoreCase("on")   || val.equalsIgnoreCase("off")   ||
        val.isEmpty()) {
        return NAN;
    }
    return val.toFloat();
}

bool ObjectManager::resolveBoolLocked(const String& var, bool raw) const {
    auto it = _mocks.find(var);
    if (it == _mocks.end()) return raw;
    const String& val = it->second;
    return val.equalsIgnoreCase("true") || val == "1" || val.equalsIgnoreCase("on");
}

void ObjectManager::markStructureDirty() {
    if (!lock(pdMS_TO_TICKS(20))) return;
    _structureDirty = true;
    ++_structureVersion;   // сигнал кэшам UI: состав объектов изменился
    unlock();
}

uint32_t ObjectManager::structureVersion() const {
    if (!lock(pdMS_TO_TICKS(20))) return 0;
    uint32_t v = _structureVersion;
    unlock();
    return v;
}

bool ObjectManager::consumeStructureDirty() {
    if (!lock(pdMS_TO_TICKS(20))) return false;
    bool dirty = _structureDirty;
    _structureDirty = false;
    unlock();
    return dirty;
}

void ObjectManager::toPayload(DevicePayload& payload) const {
    if (!lock(pdMS_TO_TICKS(50))) return;
    for (const auto& kv : _floatValues) {
        float val = resolveFloatLocked(kv.first, kv.second);
        if (!isnan(val)) payload.add(kv.first, val);
    }
    for (const auto& kv : _boolValues)
        payload.add(kv.first, resolveBoolLocked(kv.first, kv.second));
    unlock();
}

void ObjectManager::updatePayload(DevicePayload& payload) const {
    // Горячий путь: обновляет значения на месте без alloc/dealloc ключей.
    if (!lock(pdMS_TO_TICKS(50))) return;

    // 1. Обновляем float-переменные
    for (const auto& kv : _floatValues) {
        const String& var = kv.first;
        float val = kv.second;

        // Прямая проверка мока внутри удерживаемого мьютекса
        val = resolveFloatLocked(var, val);

        // Записываем в payload, если итоговое значение (реальное или мок) не NaN
        if (!isnan(val)) {
            payload.update(var, val);
        }
    }

    // 2. Обновляем bool-переменные
    for (const auto& kv : _boolValues) {
        const String& var = kv.first;
        bool val = kv.second;

        val = resolveBoolLocked(var, val);

        payload.update(var, val);
    }

    unlock();
}

size_t ObjectManager::countEnabled() const {
    if (!lock(pdMS_TO_TICKS(20))) return 0;
    size_t n = 0;
    for (const auto& obj : _objects) if (obj->enabled()) n++;
    unlock();
    return n;
}

// ================================================================== //
//  Снимок метаданных для UI (OLED)                                    //
//                                                                    //
//  ВАЖНО: под _mutex копируются ТОЛЬКО строки/флаги. Значения      //
//  (getFloat/getBool) здесь не читаются — они сами берут _mutex,     //
//  а мьютекс НЕ рекурсивный. Порядок «сначала снимок, потом         //
//  значения по ключам» исключает deadlock.                          //
// ================================================================== //
std::vector<ObjectVariableMeta> ObjectManager::getVariablesSnapshot(bool includeDisabled) const {
    std::vector<ObjectVariableMeta> out;
    if (!lock(pdMS_TO_TICKS(50))) return out;

    out.reserve(_objects.size());
    for (const auto& obj : _objects) {
        if (!obj) continue;
        if (!includeDisabled && !obj->enabled()) continue;

        ObjectVariableMeta meta;
        meta.id       = obj->id();
        meta.variable = obj->variable();
        meta.name     = obj->name();
        meta.unit     = obj->unit();
        meta.type     = obj->typeName();
        meta.enabled  = obj->enabled();
        const String& tn = meta.type;
        meta.isBool   = (tn == "relay" || tn == "var_bool");
        out.push_back(meta);
    }

    unlock();
    return out;
}


ObjectManager& ObjectManager::instance() {
    static ObjectManager inst;
    return inst;
}

ObjectManager::ObjectManager() {
    _mutex = xSemaphoreCreateMutex();
    configASSERT(_mutex);
}

ObjectManager::~ObjectManager() {
    // unique_ptr в _objects автоматически удаляет объекты при разрушении вектора
    if (_mutex) vSemaphoreDelete(_mutex);
}

// ================================================================== //
//  Загрузка / сохранение                                             //
// ================================================================== //
bool ObjectManager::loadFromLittleFS(const char* path) {
    if (!LittleFS.exists(path)) {
        Serial.printf("[ObjectManager] %s не найден\n", path);
        return true;  // не ошибка — просто пусто
    }
    File f = LittleFS.open(path, "r");
    if (!f) return false;
    String json = f.readString();
    f.close();
    return loadFromJSON(json);
}

bool ObjectManager::saveToLittleFS(const char* path) {
    File f = LittleFS.open(path, "w");
    if (!f) return false;
    f.print(_rawJSON);
    f.close();
    Serial.printf("[ObjectManager] Сохранено → %s (%u байт)\n",
                  path, _rawJSON.length());
    return true;
}

bool ObjectManager::loadFromJSON(const String& json) {
    JsonDocument doc;
    auto err = deserializeJson(doc, json);
    if (err != DeserializationError::Ok || !doc.is<JsonArray>()) {
        Serial.printf("[ObjectManager] Ошибка парсинга: %s\n", err.c_str());
        return false;
    }
    _rawJSON = json;
    Serial.printf("[ObjectManager] JSON загружен (%u байт)\n", json.length());
    return true;
}

String ObjectManager::toJSON() const {
    if (!lock(pdMS_TO_TICKS(50))) return "[]";
    // Пересериализуем из живых объектов (может отличаться после writeFloat)
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (const auto& obj : _objects)
        obj->toJSON(arr.add<JsonObject>());
    String out;
    serializeJson(doc, out);
    unlock();
    return out;
}

// ================================================================== //
//  initAll                                                           //
// ================================================================== //
bool ObjectManager::initAll() {
    Serial.println("[ObjectManager] initAll...");

    // 1. Снимаем snapshot текущих значений (hot-reload: сохранить состояния)
    std::map<String, float> savedFloats;
    std::map<String, bool>  savedBools;
    if (lock(pdMS_TO_TICKS(100))) {
        savedFloats = _floatValues;
        savedBools  = _boolValues;
        unlock();
    }

    // 2. Пересоздаём объекты из хранимого JSON
    // Защищаем _objects от конкурентного readAll() на core 1.
    if (!lock(pdMS_TO_TICKS(200))) {
        Serial.println("[ObjectManager] initAll: lock timeout");
        return false;
    }
    _objects.clear();

    // Сбрасываем кэш: после rebuild набор ключей может измениться.
    // Следующий flushValuesToCache() создаст ключи заново (1 alloc на ключ).
    _floatValues.clear();
    _boolValues.clear();
    _validFlags.clear();

    if (!_rawJSON.isEmpty()) {
        JsonDocument doc;
        if (deserializeJson(doc, _rawJSON) == DeserializationError::Ok
            && doc.is<JsonArray>()) {
            rebuildFromParsed(doc.as<JsonArrayConst>());
        }
    }

    // 3. begin() на каждом объекте
    bool ok = true;
    for (const auto& obj : _objects) {
        if (!obj->enabled()) continue;
        if (!obj->begin()) {
            Serial.printf("[ObjectManager] begin() failed: '%s'\n",
                          obj->variable().c_str());
            ok = false;
        }
    }

    // 4. Восстанавливаем состояния (relay → writeBool, var → writeFloat/Bool)
    for (const auto& obj : _objects) {
        if (!obj->enabled()) continue;
        const String& var = obj->variable();
        // Relay и VarBool
        if (savedBools.count(var)) obj->writeBool(savedBools.at(var));
        // VarFloat (и датчики — просто проигнорируют writeFloat)
        if (savedFloats.count(var) && !isnan(savedFloats.at(var)))
            obj->writeFloat(savedFloats.at(var));
    }

    _structureDirty = true;
    unlock();

    // 5. Первое чтение значений в кэш
    flushValuesToCache();

    Serial.printf("[ObjectManager] initAll %s, объектов: %u\n",
                  ok ? "OK" : "с ошибками",
                  (unsigned)_objects.size());
    // Состав объектов пересобран — следующий objectReadTask сделает полный toPayload().
    markStructureDirty();

    return ok;
}

// ================================================================== //
//  Опрос датчиков                                                    //
// ================================================================== //
void ObjectManager::readAll() {
    static int callCount = 0;
    callCount++;
    if (callCount % 10 == 0) {
        //Serial.printf("[HEAP] before readAll: %u\n", ESP.getFreeHeap());
    }
    // Мьютекс защищает _objects от конкурентного add/remove/replace из API.
    if (!lock(pdMS_TO_TICKS(100))) return;
    for (const auto& obj : _objects) {
        if (!obj->enabled()) continue;
        obj->read();
        if (callCount % 10 == 0) {
            //Serial.printf("[HEAP] after %s: %u\n", obj->variable().c_str(), ESP.getFreeHeap());
        }
    }
    unlock();
    flushValuesToCache();
    if (callCount % 10 == 0) {
        //Serial.printf("[HEAP] after flushValuesToCache: %u\n", ESP.getFreeHeap());
    }
}

void ObjectManager::tickAll() {
    if (!lock(pdMS_TO_TICKS(10))) return;
    for (const auto& obj : _objects) {
        if (obj->enabled()) obj->tick();
    }
    unlock();
}

void ObjectManager::flushValuesToCache() {
    // ------------------------------------------------------------------ //
    // Ключевая оптимизация: пишем НАПРЯМУЮ в _floatValues/_boolValues.   //
    //                                                                    //
    // std::map::operator[]() поведение:                                  //
    //   - ключ ОТСУТСТВУЕТ → создаёт новый узел (1 alloc, только 1 раз) //
    //   - ключ СУЩЕСТВУЕТ  → возвращает ссылку, 0 аллокаций             //
    //                                                                    //
    // Итог: после первого цикла — НОЛЬ аллокаций/деаллокаций.           //
    // Старый подход с temp maps: 42 alloc + 42 free каждые 500 мс.      //
    // ------------------------------------------------------------------ //
    if (!lock(pdMS_TO_TICKS(20))) return;

    for (const auto& obj : _objects) {
        if (!obj->enabled()) continue;
        obj->readValues(_floatValues, _boolValues, _validFlags);
    }

    unlock();
}

// ================================================================== //
//  Mocking API                                                       //
// ================================================================== //
void ObjectManager::setMock(const String& variable, const String& value) {
    if (!lock()) return;
    _mocks[variable] = value;
    unlock();
}

void ObjectManager::clearMock(const String& key) {
    if (!lock(pdMS_TO_TICKS(50))) return;
    // Обязательно полная очистка ключа из map, а не присвоение ""
    _mocks.erase(key);
    unlock();
}

bool ObjectManager::isMocked(const String& variable) const {
    if (!lock(pdMS_TO_TICKS(10))) return false;
    bool exists = (_mocks.count(variable) > 0);
    unlock();
    return exists;
}


// ================================================================== //
//  Чтение (thread-safe)                                              //
// ================================================================== //
float ObjectManager::getFloat(const String& var, float def) const {
    if (!lock(pdMS_TO_TICKS(50))) return def;

    // 1. Проверка Mock — через единый resolveFloatLocked.
    // Булев/пустой мок даёт NAN: getFloat возвращает def, отрисовка уходит в getBool().
    if (hasMockLocked(var)) {
        float mockVal = resolveFloatLocked(var, def);
        unlock();
        return isnan(mockVal) ? def : mockVal;
    }

    // 2. Чтение реального float
    auto it = _floatValues.find(var);
    float v = (it == _floatValues.end() || isnan(it->second)) ? def : it->second;

    unlock();
    return v;
}

bool ObjectManager::getBool(const String& var, bool def) const {
    if (!lock(pdMS_TO_TICKS(50))) return def;

    // 1. Проверка Mock — через единый resolveBoolLocked.
    if (hasMockLocked(var)) {
        bool mockVal = resolveBoolLocked(var, def);
        unlock();
        return mockVal;
    }

    // 2. Чтение реального bool
    auto it = _boolValues.find(var);
    bool v = (it == _boolValues.end()) ? def : it->second;

    unlock();
    return v;
}

bool ObjectManager::isValid(const String& var) const {
    if (!lock(pdMS_TO_TICKS(50))) return false;

    // Если есть мок — значение всегда валидно
    if (_mocks.find(var) != _mocks.end()) {
        unlock();
        return true;
    }

    // Проверка реального float
    auto floatIt = _floatValues.find(var);
    if (floatIt != _floatValues.end()) {
        bool valid = !isnan(floatIt->second);
        unlock();
        return valid;
    }

    // Проверка реального bool
    auto boolIt = _boolValues.find(var);
    if (boolIt != _boolValues.end()) {
        unlock();
        return true;
    }

    unlock();
    return false;
}

bool ObjectManager::hasVariable(const String& var) const {
    if (!lock(pdMS_TO_TICKS(50))) return false;
    bool has = _floatValues.count(var) || _boolValues.count(var);
    unlock();
    return has;
}

// Поиск по списку объектов: авторитетный ответ на «есть ли такая переменная»,
// в отличие от hasVariable(), которая смотрит только кэш значений.
bool ObjectManager::hasObject(const String& var) const {
    if (!lock(pdMS_TO_TICKS(50))) return false;
    bool found = false;
    for (const auto& obj : _objects) {
        if (obj->variable() == var) { found = true; break; }
    }
    unlock();
    return found;
}

// Объект существует, включён и принимает запись (capability writable()).
// Нужно, чтобы API различал 404 (нет переменной) и 403 (писать нельзя).
bool ObjectManager::isWritable(const String& var) const {
    if (!lock(pdMS_TO_TICKS(50))) return false;
    bool writable = false;
    for (const auto& obj : _objects) {
        if (obj->variable() == var) {
            writable = obj->enabled() && obj->writable();
            break;
        }
    }
    unlock();
    return writable;
}

// Действительное значение без подстановки мока.
bool ObjectManager::getRawFloat(const String& var, float& out) const {
    if (!lock(pdMS_TO_TICKS(50))) return false;
    auto it = _floatValues.find(var);
    bool found = (it != _floatValues.end());
    if (found) out = it->second;
    unlock();
    return found;
}

bool ObjectManager::getRawBool(const String& var, bool& out) const {
    if (!lock(pdMS_TO_TICKS(50))) return false;
    auto it = _boolValues.find(var);
    bool found = (it != _boolValues.end());
    if (found) out = it->second;
    unlock();
    return found;
}

// ================================================================== //
//  Запись                                                            //
// ================================================================== //
bool ObjectManager::setRelay(const String& var, bool state) {
    for (const auto& obj : _objects) {
        if (obj->variable() != var || !obj->enabled()) continue;
        if (obj->typeName() != "relay") continue;
        bool changed = true;
        if (lock(pdMS_TO_TICKS(20))) {
            auto it = _boolValues.find(var);
            if (it != _boolValues.end() && it->second == state) changed = false;
            unlock();
        }
        if (!changed) return true;
        obj->writeBool(state);
        if (lock(pdMS_TO_TICKS(20))) {
            _boolValues[var] = state;
            _validFlags[var] = true;
            unlock();
        }
        Serial.printf("[ObjectManager] %s → %s\n", var.c_str(), state ? "ВКЛ" : "ВЫКЛ");
        return true;
    }
    return false;
}

bool ObjectManager::setGlobalFloat(const String& var, float val) {
    if (!lock(pdMS_TO_TICKS(20))) return false;
    for (const auto& obj : _objects) {
        if (obj->variable() != var || !obj->enabled()) continue;
        if (!obj->writeFloat(val)) { unlock(); return false; }
        _floatValues[var] = val;
        _validFlags [var] = true;
        unlock();
        return true;
    }
    unlock();
    return false;
}

bool ObjectManager::setGlobalBool(const String& var, bool val) {
    if (!lock(pdMS_TO_TICKS(20))) return false;
    for (const auto& obj : _objects) {
        if (obj->variable() != var || !obj->enabled()) continue;
        if (!obj->writeBool(val)) { unlock(); return false; }
        _boolValues[var] = val;
        _validFlags[var] = true;
        unlock();
        return true;
    }
    unlock();
    return false;
}

// ================================================================== //
//  CRUD                                                              //
// ================================================================== //
bool ObjectManager::addObject(const String& objectJSON) {
    JsonDocument doc;
    if (deserializeJson(doc, objectJSON) != DeserializationError::Ok) return false;

    String newId  = doc["id"]       | "";
    String newVar = doc["variable"] | "";
    if (!lock(pdMS_TO_TICKS(20))) return false;
    for (const auto& o : _objects) {
        if (o->id() == newId || o->variable() == newVar) {
            Serial.printf("[ObjectManager] addObject: дублирование '%s'\n",
                          newId.c_str());
            unlock();
            return false;
        }
    }

    AbstractDeviceObject* raw = ObjectRegistry::instance().create(doc.as<JsonObjectConst>());
    if (!raw) { unlock(); return false; }

    _objects.emplace_back(raw);  // unique_ptr берёт владение
    AbstractDeviceObject* obj = _objects.back().get();
    const bool enabled = obj->enabled();
    // begin() вызываем ПОД мьютексом: иначе параллельный removeObject
    // успеет уничтожить объект до инициализации (use-after-free).
    if (enabled) obj->begin();
    unlock();

    // Обновляем _rawJSON
    _rawJSON = toJSON();
    saveToLittleFS();

    if (enabled) flushValuesToCache();  // сам берёт мьютекс
    markStructureDirty();
    return true;
}

bool ObjectManager::removeObject(const String& id) {
    if (!lock(pdMS_TO_TICKS(20))) return false;
    for (auto it = _objects.begin(); it != _objects.end(); ++it) {
        if ((*it)->id() != id) continue;
        const String var = (*it)->variable();
        _objects.erase(it);
        unlock();
        if (lock(pdMS_TO_TICKS(20))) {
            _floatValues.erase(var);
            _boolValues .erase(var);
            _validFlags .erase(var);
            _mocks      .erase(var);
            unlock();
        }
        _rawJSON = toJSON();
        saveToLittleFS();
        markStructureDirty();
        return true;
    }
    unlock();
    return false;
}

ObjectManager::EnableResult ObjectManager::setObjectEnabled(const String& id, bool enabled) {
    if (!lock(pdMS_TO_TICKS(50))) return EnableResult::NotFound;

    AbstractDeviceObject* target = nullptr;
    for (const auto& obj : _objects) {
        if (obj->id() == id) { target = obj.get(); break; }
    }
    if (!target) { unlock(); return EnableResult::NotFound; }
    if (target->enabled() == enabled) { unlock(); return EnableResult::Ok; }

    // Безопасность: включённое реле нельзя убрать из пайплайна — нагрузка
    // осталась бы под напряжением без возможности управления из UI.
    // Сначала пользователь выключает реле через set, затем снимает «Вкл.».
    if (!enabled && target->typeName() == "relay") {
        std::map<String, float> f;
        std::map<String, bool>  b;
        std::map<String, bool>  v;
        target->readValues(f, b, v);
        auto it = b.find(target->variable());
        if (it != b.end() && it->second) { unlock(); return EnableResult::Rejected; }
    }

    if (!target->setEnabled(enabled)) { unlock(); return EnableResult::Unsupported; }

    // begin() под мьютексом — как в addObject: параллельный removeObject иначе
    // уничтожит объект до инициализации (use-after-free).
    if (enabled && !target->begin()) {
        target->setEnabled(false);   // откат флага
        unlock();
        return EnableResult::Unsupported;
    }

    const String var = target->variable();
    unlock();

    if (enabled) {
        flushValuesToCache();  // сам берёт мьютекс
    } else if (lock(pdMS_TO_TICKS(50))) {
        // Убираем значения выключенного объекта из кэша: flushValuesToCache()
        // не чистит карты, и toPayload() иначе продолжит их публиковать.
        _floatValues.erase(var);
        _boolValues .erase(var);
        _validFlags .erase(var);
        unlock();
    }

    _rawJSON = toJSON();
    saveToLittleFS();
    markStructureDirty();
    return EnableResult::Ok;
}

bool ObjectManager::replaceAll(const String& jsonArray) {
    // Загружаем JSON и сохраняем в файл
    if (!loadFromJSON(jsonArray)) return false;
    saveToLittleFS();
    
    // Пересоздаём объекты, но не возвращаем результат initAll()
    // initAll() уже вызывается внутри и печатает ошибки в Serial,
    // но не должна блокировать успешный ответ клиенту.
    initAll();
    return true;  // всегда true, если JSON был валидным
}

// Получить объект
AbstractDeviceObject* ObjectManager::getObject(const String& variable) const {
    if (!lock(pdMS_TO_TICKS(50))) return nullptr;
    for (const auto& obj : _objects) {
        if (obj->variable() == variable) {
            Serial.printf("[ObjectManager] getObject found: %s\n", variable.c_str());
            unlock();
            return obj.get();
        }
    }
    unlock();
    Serial.printf("[ObjectManager] getObject NOT found: %s\n", variable.c_str());
    return nullptr;
}

// ================================================================== //
//  Variables snapshot (для API)                                      //
// ================================================================== //
String ObjectManager::getVariablesJSON(bool includeDisabled) const {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();

    for (const auto& obj : _objects) {
        if (!includeDisabled && !obj->enabled()) continue;
        JsonObject v = arr.add<JsonObject>();
        v["id"]       = obj->id();
        v["variable"] = obj->variable();
        v["name"]     = obj->name();
        v["type"]     = obj->typeName();
        v["enabled"]  = obj->enabled();
        v["writable"] = obj->writable();

        const String& tn     = obj->typeName();
        const String& varKey = obj->variable();

        // Проверяем мок прямо в ObjectManager
        bool mocked = isMocked(varKey);
        v["isMocked"] = mocked;

        if (tn == "relay" || tn == "var_bool") {
            v["valueType"] = "bool";
            if (tn == "var_bool") v["global"] = true;
            v["value"]     = getBool(varKey); // эффективное: мок, если он есть

            // Действительное состояние объекта без маски мока.
            bool rawBool = false;
            bool hasRaw  = getRawBool(varKey, rawBool);
            if (hasRaw) v["rawValue"] = rawBool;
            else        v["rawValue"] = nullptr;
            v["rawValid"] = hasRaw;
            v["valid"]    = true;             // bool всегда имеет значение
        } else {
            v["valueType"] = "float";
            if (tn == "var_float") v["global"] = true;

            float val = getFloat(varKey, NAN); // Сам вызовет мок!
            
            if (isnan(val)) {
                v["value"] = nullptr;
                v["valid"] = false;
            } else {
                v["value"] = serialized(String(val, 2));
                v["valid"] = true;
            }

            // Действительное значение без подстановки мока.
            float rawFloat = NAN;
            bool  hasRaw   = getRawFloat(varKey, rawFloat);
            bool  rawValid = hasRaw && !isnan(rawFloat);
            if (rawValid) v["rawValue"] = serialized(String(rawFloat, 2));
            else          v["rawValue"] = nullptr;
            v["rawValid"] = rawValid;

            v["unit"] = obj->unit();
        }
    }

    String out;
    serializeJson(doc, out);
    return out;
}

// ================================================================== //
//  Вспомогательные                                                   //
// ================================================================== //
// clearObjects() удалён: _objects.clear() через unique_ptr освобождает память автоматически

void ObjectManager::rebuildFromParsed(JsonArrayConst arr) {
    auto& reg = ObjectRegistry::instance();
    for (JsonObjectConst src : arr) {
        // unique_ptr: если create() вернул nullptr, push_back не вызывается
        AbstractDeviceObject* raw = reg.create(src);
        if (raw) _objects.emplace_back(raw);
    }
    Serial.printf("[ObjectManager] Пересоздано объектов: %u\n",
                  (unsigned)_objects.size());
}