# Расширение шаблона

## 1. Новый тип объекта

### Шаг 1. Создать класс

Добавьте заголовок и реализацию в `lib/DeviceObjects`:

```cpp
// lib/DeviceObjects/include/MySensorObject.hpp
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "AbstractDeviceObject.hpp"

class MySensorObject : public AbstractDeviceObject {
public:
    explicit MySensorObject(JsonObjectConst src);

    bool begin() override;
    void read() override;
    void readValues(std::map<String, float>& floats,
                    std::map<String, bool>&  bools,
                    std::map<String, bool>&  valid) const override;

    const String& id()       const override { return _id; }
    const String& name()     const override { return _name; }
    const String& variable() const override { return _variable; }
    bool          enabled()  const override { return _enabled; }
    // Необязательно: разрешает включение/выключение объекта из UI и API.
    // Без override POST /api/nocode/objects/enable вернёт 400.
    bool          setEnabled(bool v) override { _enabled = v; return true; }
    String        typeName() const override { return "my_sensor"; }
    String        unit()     const override { return _unit; }

    void toJSON(JsonObject dst) const override;

private:
    String _id, _name, _variable, _unit;
    bool   _enabled = true;
    float  _value   = 0.0f;
};
```

Реализуйте `begin()` (инициализация пина/шины), `read()` (опрос),
`readValues()` (запись в кэш) и `toJSON()` (сериализация конфигурации).

`setEnabled()` нужен только если объект должен переключаться из UI/API; без него
объект остаётся доступным только для чтения и всегда включённым.

### Шаг 2. Зарегистрировать тип

В `src/main.cpp`, функция `registerObjectTypes()`:

```cpp
reg.registerType("my_sensor", [](JsonObjectConst s) {
    return (AbstractDeviceObject*)new MySensorObject(s);
});
```

### Шаг 3. Добавить объект в конфигурацию

В `data/config/objects.json`:

```json
{
  "id": "sensor1",
  "name": "My Sensor",
  "type": "my_sensor",
  "variable": "my_value",
  "enabled": true,
  "config": { "pin": 4, "unit": "C" }
}
```

### Шаг 4. Прошить файловую систему

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --target uploadfs
```

После перезагрузки `ObjectRegistry` создаст объект, `ObjectManager::initAll()` вызовет `begin()`,
а значение появится в `/api/nocode/variables` и в телеметрии.

---

## 2. Новый API-модуль

### Шаг 1. Заголовок

```cpp
// lib/API/include/MyAPI.hpp
#pragma once
#include <ESPAsyncWebServer.h>

namespace MyAPI {
    void registerRoutes(AsyncWebServer& server);
}
```

### Шаг 2. Реализация

```cpp
// lib/API/src/MyAPI.cpp
#include "MyAPI.hpp"

void MyAPI::registerRoutes(AsyncWebServer& server) {
    server.on("/api/my/hello", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(200, "application/json", R"({"status":"ok","msg":"hello"})");
    });
}
```

### Шаг 3. Подключить в `HttpServer`

В `lib/HttpServer/src/HttpServer.cpp`:

```cpp
#include "MyAPI.hpp"

void HttpServer::begin() {
    ...
    MyAPI::registerRoutes(_server);
    ...
}
```

Порядок регистрации важен: более специфичные маршруты регистрируйте раньше.

---

## 3. Новый транспорт

1. Создайте наследника `ITransport` в `lib/Transports`:

```cpp
class MyTransport : public ITransport {
public:
    bool send(const DevicePayload& payload) override;
    bool isAvailable() const override;
    const String& name() const override { static String n = "my"; return n; }
};
```

2. Реализуйте `send()` и `isAvailable()`.
3. Добавьте задачу отправки в `RTOSManager` или расширьте `httpTelemetryTask`.
4. При необходимости добавьте поля в `AppConfig` и обработку в `SystemAPI`.

---

## 4. Новая секция конфигурации

1. Добавьте структуру в `lib/AppConfig/include/AppConfig.hpp`:

```cpp
struct MyConfig {
    String option = "default";
    static constexpr const char* NVS_KEY = "my";
    static constexpr const char* FILE = "/config/my.json";
    bool load();
    bool save() const;
};
```

2. Реализуйте `load()`/`save()` в `AppConfig.cpp` по образцу существующих секций.
3. Добавьте поле в класс `AppConfig` и вызов `load()` в `loadAll()`.
4. Добавьте секцию в `configSectionToJSON()` и `applyConfigSection()` (`SystemAPI.cpp`).
5. Обновите `frontend/src/config.js` (`CONFIG_SECTIONS`) и добавьте вкладку при необходимости.

---

## 5. Новая вкладка frontend

1. Добавьте пункт меню и блок `tab-content` в `frontend/index.html`.
2. Создайте модуль в `frontend/src/` (при необходимости).
3. Добавьте endpoint в `frontend/src/config.js`.
4. Соберите frontend:

```bash
cd frontend
npm run build
```

5. Загрузите файловую систему на устройство.

---

## 6. Соглашения

- Синглтоны: `instance()`; глобальные экземпляры — только там, где это оправдано (`rtosManager`).
- API-модули — namespace с `registerRoutes(AsyncWebServer&)`.
- Объекты — наследники `AbstractDeviceObject`; регистрация в `ObjectRegistry`.
- Конфигурация — секционные структуры с `FILE`/`NVS_KEY` и `load()`/`save()`.
- Комментарии и документация — на русском; идентификаторы — на английском.
- После изменений обновляйте `docs/` и `lib/*/ReadMe.md`.
