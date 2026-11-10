#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <memory>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <map>
#include <vector>
#include "AbstractDeviceObject.hpp"
#include "ObjectRegistry.hpp"
#include "DevicePayload.hpp"

static constexpr const char* OM_FILE = "/config/objects.json";

// ================================================================== //
//  ObjectVariableMeta — снимок метаданных переменной для UI (OLED).  //
//                                                                    //
//  Копия строк, а не ссылки на живые объекты: снимок безопасно      //
//  использовать после освобождения мьютекса ObjectManager.           //
// ================================================================== //
struct ObjectVariableMeta {
    String id;
    String variable;   // ключ переменной (используется в getFloat/getBool)
    String name;       // человекочитаемое имя
    String unit;       // единица измерения ("°C", "%", "" ...)
    String type;       // typeName(): "relay", "var_float", "var_bool", ...
    bool   enabled = true;
    bool   isBool  = false;  // true → bool-ветка, false → float-ветка
};

// ================================================================== //
//  ObjectManager — синглтон, владелец всех объектов устройства       //
//                                                                    //
//  _objects: vector<unique_ptr<AbstractDeviceObject>>                //
//  unique_ptr — нулевой overhead, удаляет объект автоматически       //
//  при erase() или clear(). Нет ручного delete, нет утечек.          //
// ================================================================== //
class ObjectManager {
public:
    static ObjectManager& instance();

    bool   loadFromLittleFS(const char* path = OM_FILE);
    bool   saveToLittleFS  (const char* path = OM_FILE);
    bool   loadFromJSON    (const String& json);
    String toJSON          () const;

    bool initAll();
    void readAll();
    void tickAll();

    // Mocking
    void setMock(const String& variable, const String& value);
    void clearMock(const String& variable);
    bool isMocked(const String& variable) const;

    float  getFloat  (const String& var, float def = NAN)  const;
    bool   getBool   (const String& var, bool  def = false) const;
    bool   isValid   (const String& var) const;
    bool   hasVariable(const String& var) const;

    // Поиск по списку объектов (а не по кэшу значений).
    bool   hasObject  (const String& var) const;
    // Объект существует, включён и принимает запись (capability writable()).
    bool   isWritable (const String& var) const;

    // Действительные значения без подстановки мока (для поля rawValue в API).
    // Возвращают false, если ключа нет в кэше.
    bool   getRawFloat(const String& var, float& out) const;
    bool   getRawBool (const String& var, bool&  out) const;

    bool   setRelay      (const String& var, bool  state);
    bool   setGlobalFloat(const String& var, float val);
    bool   setGlobalBool (const String& var, bool  val);

    // Результат переключения флага enabled у объекта.
    enum class EnableResult : uint8_t {
        Ok = 0,        // состояние изменено (или уже совпадало)
        NotFound,      // объект с таким id не найден
        Unsupported,   // тип объекта не поддерживает переключение
        Rejected       // отказ по безопасности (включённое реле)
    };

    // Включить/выключить объект по id без пересоздания набора.
    // При выключении значения объекта удаляются из кэша (иначе toPayload()
    // продолжит их публиковать); при включении вызывается begin() и кэш
    // заполняется заново. Изменение сохраняется в /config/objects.json.
    EnableResult setObjectEnabled(const String& id, bool enabled);

    bool   addObject   (const String& objectJSON);
    bool   removeObject(const String& id);
    bool   replaceAll  (const String& jsonArray);
    AbstractDeviceObject* getObject(const String& variable) const;

    // Полный rebuild (первый запуск / изменение набора объектов)
    void toPayload    (DevicePayload& payload) const;

    // Горячий путь: обновляет только VALUES, ключи не трогает
    // → нет alloc/dealloc String ключей каждые 500 мс
    void updatePayload(DevicePayload& payload) const;

    // includeDisabled=false — только активные объекты (для телеметрии/снимка).
    // includeDisabled=true  — все объекты, включая выключенные (для UI-управления).
    String getVariablesJSON(bool includeDisabled = false) const;
    size_t countEnabled()     const;

    // Потокобезопасный снимок МЕТАДАННЫХ переменных (без чтения значений).
    // Копирует строки под _mutex → пригоден для UI-потока (oledTask).
    // Значения читать отдельно через getFloat()/getBool() — они берут мьютекс сами.
    std::vector<ObjectVariableMeta> getVariablesSnapshot(bool includeDisabled = false) const;

    // Монотонный счётчик изменений состава объектов (add/remove/replace/initAll).
    // UI сравнивает его со своим кэшем, чтобы не перестраивать страницы зря.
    uint32_t structureVersion() const;

    // Флаг изменения состава объектов: RTOSManager по нему выбирает
    // полный toPayload() или горячий updatePayload().
    void markStructureDirty();
    bool consumeStructureDirty();

    // unique_ptr: объект жив пока ObjectManager жив
    const std::vector<std::unique_ptr<AbstractDeviceObject>>& objects() const { return _objects; }

private:
    ObjectManager();
    ~ObjectManager();  // unique_ptr освобождает объекты сам
    ObjectManager(const ObjectManager&)            = delete;
    ObjectManager& operator=(const ObjectManager&) = delete;

    // unique_ptr — явное владение, нет ручного delete
    std::vector<std::unique_ptr<AbstractDeviceObject>> _objects;

    // Хранилище подмененых переменных
    std::map<String, String> _mocks; 

    std::map<String, float> _floatValues;
    std::map<String, bool>  _boolValues;
    std::map<String, bool>  _validFlags;

    String _rawJSON;
    SemaphoreHandle_t _mutex = nullptr;

    // Флаг изменения состава объектов (add/remove/replace/initAll).
    // objectReadTask по нему решает: полный toPayload() или горячий updatePayload().
    bool _structureDirty = true;

    // Счётчик изменений состава объектов. Увеличивается в markStructureDirty().
    // Позволяет потребителям (OledManager) кэшировать метаданные и обновлять
    // их только при реальном изменении набора переменных.
    uint32_t _structureVersion = 0;

    void rebuildFromParsed(JsonArrayConst arr);
    void flushValuesToCache();

    // Единая точка применения моков. Все методы вызываются ПОД _mutex.
    bool  hasMockLocked     (const String& var) const;
    float resolveFloatLocked(const String& var, float raw) const;
    bool  resolveBoolLocked (const String& var, bool  raw) const;

    bool lock  (TickType_t timeout = portMAX_DELAY) const {
        return xSemaphoreTake(_mutex, timeout) == pdTRUE;
    }
    void unlock() const { xSemaphoreGive(_mutex); }
};