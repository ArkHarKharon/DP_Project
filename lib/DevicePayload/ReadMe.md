# Модуль DevicePayload

## Назначение

**DevicePayload** — контейнер телеметрии «ключ → строковое значение».
`ObjectManager` заполняет его текущими значениями объектов, а транспортные задачи
и `HttpTransport` используют готовый снимок для отправки.

Значения хранятся строками, чтобы один контейнер мог нести разнородные данные
(числа, булевы флаги, строки) и легко сериализоваться в JSON.

---

## Основные составляющие

### Структура `PayloadEntry`

```cpp
struct PayloadEntry {
    String key;
    String value;
};
```

### Класс `DevicePayload`

| Метод | Описание |
|---|---|
| `add(key, value)` | Добавляет запись; если ключ уже есть — заменяет значение. |
| `update(key, value)` | Обновляет значение существующего ключа без лишних аллокаций (горячий путь). |
| `getValue(key)` | Возвращает строковое значение по ключу. |
| `hasKey(key)` | Проверяет наличие ключа. |
| `getFloat(key, out)` / `getInt(key, out)` | Пытается разобрать значение в число. |
| `keys()` | Возвращает список ключей. |
| `forEach(cb)` | Итерирует по всем записям. |
| `size()` | Количество записей. |
| `clear()` | Очищает контейнер. |
| `toJSONString()` | Сериализует в JSON-объект вида `{"key":value,...}`. |
| `getOverridedPayload()` | Читает `/config/overridedPayload.json` и возвращает подменённый набор значений. |
| `getOverridedPayloadPath()` | Возвращает путь к файлу подмены. |

### Глобальные объекты

- `gSharedPayload` — общий снимок телеметрии, доступный задачам.
- `gPayloadMutex` — мьютекс, защищающий `gSharedPayload`.
  **Инициализируется в `main.cpp` до запуска задач.**

---

## Поток данных

1. `RTOSManager::objectReadTask` раз в `objectsReadTimeoutMs` собирает значения из `ObjectManager`.
2. Под `gPayloadMutex` снимок копируется в `gSharedPayload`.
3. `httpTelemetryTask` или `TransportAPI` читает снимок и передаёт его в `HttpTransport`.
4. `HttpTransport` сериализует payload и отправляет POST на настроенные серверы.
Сквозное описание конвейера с ограничениями — в [docs/data-pipeline.md](../../docs/data-pipeline.md).


---

## Особенности

- `update()` переиспользует существующий `String`-буфер, поэтому подходит для частых обновлений.
- `toJSONString()` выводит числа и булевы значения без кавычек, строки — в кавычках.
- Механизм **mock/override** находится не здесь, а в `ObjectManager`
  (`setMock`, `clearMock`, `isMocked`). `DevicePayload` только переносит значения.
- Файл `/config/overridedPayload.json` позволяет заменить весь набор телеметрии
  для отладки без изменения прошивки (активируется флагом `isOverridePayloadMode`).

---

## Зависимости

- `Arduino.h`
- `ArduinoJson`
- `LittleFS`
- `freertos/FreeRTOS.h`, `freertos/semphr.h`
