# Модуль ObjectManager

## Назначение

**ObjectManager** — центральный владелец всех объектов устройства
(датчиков, реле, переменных, приводов и т.п.). Отвечает за:

- загрузку и сохранение описаний объектов из `/config/objects.json`;
- создание объектов через `ObjectRegistry` и вызов `begin()`;
- периодический опрос (`readAll`) и обслуживание (`tickAll`);
- кэширование значений (`float`/`bool`) с потокобезопасным доступом;
- формирование снимка телеметрии для `DevicePayload`;
- CRUD-операции над объектами через HTTP API.

---

## Основные методы

| Метод | Описание |
|---|---|
| `loadFromLittleFS(path)` / `saveToLittleFS(path)` | Загрузка/сохранение JSON-массива объектов. |
| `loadFromJSON(json)` | Загрузка из строки JSON. |
| `toJSON()` | Сериализация текущего набора объектов. |
| `initAll()` | Создание объектов, вызов `begin()`, первичное заполнение кэша. |
| `readAll()` | Опрос всех объектов и обновление кэшированных значений. |
| `tickAll()` | Вызов `tick()` у объектов, которым нужно периодическое обслуживание. |
| `toPayload(payload)` | Полное заполнение `DevicePayload` текущими значениями. |
| `updatePayload(payload)` | Быстрое обновление значений без пересоздания ключей. |
| `getFloat(var, def)` / `getBool(var, def)` | Чтение значения по имени переменной. |
| `isValid(var)` / `hasVariable(var)` | Проверка валидности/наличия переменной. |
| `setRelay(var, state)` | Установка состояния реле. |
| `setGlobalFloat(var, val)` / `setGlobalBool(var, val)` | Установка значения переменной. |
| `addObject(json)` / `removeObject(id)` / `replaceAll(jsonArray)` | CRUD-операции; изменения сохраняются в LittleFS. |
| `getObject(var)` | Указатель на объект по имени переменной. |
| `getVariablesJSON()` | JSON-снимок всех переменных для API. |
| `countEnabled()` | Количество включённых объектов. |
| `objects()` | Доступ к вектору объектов только для чтения. |

### Mock-механизм

| Метод | Описание |
|---|---|
| `setMock(variable, value)` | Подменяет значение переменной строкой. |
| `clearMock(variable)` | Снимает подмену. |
| `isMocked(variable)` | Проверяет, активна ли подмена. |

---

## Взаимодействие с другими модулями

- **ObjectRegistry** — фабрика объектов по строковому типу (`relay`, `var_float`, `var_bool`).
- **AbstractDeviceObject** — базовый интерфейс всех объектов.
- **DevicePayload** — получает значения через `toPayload`/`updatePayload`.
- **LittleFS** — хранение `/config/objects.json`.
- **FreeRTOS** — мьютекс `_mutex` защищает кэш и вектор объектов.

---

## Зависимости

- `Arduino.h`, `ArduinoJson`, `LittleFS`
- `AbstractDeviceObject`, `ObjectRegistry`, `DevicePayload`
- `freertos/FreeRTOS.h`, `freertos/semphr.h`

---

## Особенности

- Объекты хранятся в `std::vector<std::unique_ptr<AbstractDeviceObject>>` —
  ручное удаление не требуется, утечек нет.
- Кэш значений построен на `std::map`: доступ O(log N), аллокации только при появлении новых ключей.
- `updatePayload()` оптимизирован для горячего цикла: не создаёт новые ключи в `DevicePayload`.
- Все операции чтения/записи защищены мьютексом.
- `tickAll()` в текущем шаблоне не вызывается из задач; метод оставлен для объектов,
  которым нужно периодическое обслуживание (например, шаговые приводы).
