# Конвейер данных (Data Pipeline)

Документ описывает путь данных в шаблоне: от состояния объектов (`relay`, `var_float`,
`var_bool`) до JSON-снимка, который отправляется на внешний сервер. Здесь же — точки
вмешательства (моки, подмена payload), правила потокобезопасности и известные ограничения.

---

## 1. Назначение и границы

Конвейер отвечает за три задачи:

1. **Сбор состояния** — получить актуальные значения всех включённых объектов.
2. **Формирование снимка** — упаковать значения в `DevicePayload` («ключ → строка»).
3. **Доставка** — отправить JSON по HTTP на серверы из `AppConfig::integrations.servers`.

Конвейер **не** отвечает за:

- хранение конфигурации и состава объектов (это `AppConfig` и `ObjectManager::saveToLittleFS()`);
- приём команд от сервера (шаблон работает по модели «устройство → сервер»);
- бизнес-логику датчиков (её реализует конкретный класс объекта).

---

## 2. Участники

| Компонент | Роль в конвейере | Где находится |
|---|---|---|
| `ObjectManager` | Владелец объектов и кэша значений, применяет моки, собирает снимок | `lib/ObjectManager` |
| `AbstractDeviceObject` и наследники | Источник значений (`readValues`), приёмник команд (`writeFloat`/`writeBool`) | `lib/DeviceObjects` |
| `DevicePayload` | Контейнер «ключ → строковое значение», сериализация в JSON | `lib/DevicePayload` |
| `gSharedPayload` | Глобальный снимок, общий для задач | `lib/DevicePayload/src/DevicePayload.cpp` |
| `gPayloadMutex` | Мьютекс доступа к `gSharedPayload` | создаётся в `src/main.cpp` |
| `gWifiSendTrigger` | Бинарный семафор внеочередной отправки | создаётся в `src/main.cpp` |
| `RTOSManager::objectReadTask` | Обновляет `gSharedPayload` с заданным интервалом | `lib/RTOSManager` |
| `RTOSManager::httpTelemetryTask` | Читает снимок и вызывает транспорт | `lib/RTOSManager` |
| `HttpTransport` | Формирует и отправляет POST-запрос | `lib/Transports` |
| `TransportAPI` | Ручная отправка текущего снимка по запросу | `lib/API` |

---

## 3. Схема потока

```text
   Объекты (RelayObject, VarFloatObject, VarBoolObject)
        │  readValues()  +  моки из _mocks (ObjectManager)
        ▼
   ObjectManager: _floatValues / _boolValues / _validFlags   (под _mutex)
        │  toPayload()  — полный снимок при изменении числа объектов
        │  updatePayload() — горячее обновление на месте
        ▼
   DevicePayload (локальный snap в objectReadTask)
        │  копирование под gPayloadMutex (таймаут 20 мс)
        ▼
   gSharedPayload ──────────────────────────────────────────────┐
        │                                                        │
        │  httpTelemetryTask (core 0)                            │  TransportAPI
        │  ждёт gWifiSendTrigger / интервал wiFiTxIntervalMs      │  POST /api/transport/send
        ▼                                                        ▼
   HttpTransport::send(snapshot)
        │  toJSONString()
        ▼
   POST http(s)://<host>:<port>/api/v1/<token>/telemetry
```

---

## 4. Этапы конвейера

### 4.1. Формирование состояния

- Каждый включённый объект отдаёт значения через `readValues(...)`.
- `ObjectManager::flushValuesToCache()` обходит объекты и пишет значения в
  `_floatValues`, `_boolValues`, `_validFlags` под собственным мьютексом `_mutex`.
  Запись идёт напрямую в `std::map`, поэтому после первого цикла аллокаций нет.
- Вызывается при `initAll()`, после CRUD-операций и из `readAll()`.
- `objectReadTask` вызывает `readAll()` в начале каждого цикла, поэтому датчики
  опрашиваются и по таймеру, и по внешнему триггеру `gObjectReadTrigger`
  (его выставляет `RTOSManager::requestDataUpdate()` из API).

### 4.2. Моки и приоритет значений

- `ObjectManager::setMock(variable, value)` кладёт строку в `_mocks`, `clearMock()` —
  удаляет ключ (полная очистка, а не запись пустой строки).
- Приоритет мока над реальным значением реализован единообразно через
  `ObjectManager::resolveFloatLocked()` / `resolveBoolLocked()`; их используют
  и `toPayload()`, и `updatePayload()`, и `getFloat()`/`getBool()`.
  - `float`: числовая строка мока → `toFloat()`; булевоподобная (`true/false/on/off`)
    или пустая строка → `NAN`, и переменная не попадает во float-часть.
  - `bool`: `true` для `true`, `1`, `on`; остальные значения → `false`.
- `toPayload()` (полный снимок при изменении числа объектов) применяет моки так же,
  как `updatePayload()`, поэтому смена состава объектов не даёт цикла без подмены.
- `isValid(var)` возвращает `true` для любой замоканной переменной, независимо от `NaN`.
- Моки живут только в RAM: в `objects.json` не сохраняются и теряются при перезагрузке.
- **Инвариант слоёв.** Мок — маска на чтении, а не запись в объект:
  - `set` (`setGlobalFloat`/`setGlobalBool`) пишет действительное значение в объект и кэш;
  - мок при этом не снимается и не блокирует запись — он остаётся приоритетнее;
  - снятие мока возвращает действительное значение, включая записанное под моком;
  - API отдаёт оба слоя: `value` (эффективное, с моком) и `rawValue` (действительное).
- Запись под активным моком **невидима потребителям** (телеметрия, OLED, `getFloat`/`getBool`)
  до снятия маски; для реле это означает, что GPIO переключится, а отчёты продолжат
  показывать мок-состояние.

### 4.3. Сборка снимка (`toPayload` / `updatePayload`)

| Метод | Когда используется | Поведение |
|---|---|---|
| `toPayload(payload)` | `_structureDirty` или число включённых объектов изменилось | `payload.add(...)` для всех float (кроме `NaN`) и bool, моки применяются |
| `updatePayload(payload)` | Состав объектов не менялся | `payload.update(...)` на месте, без переаллокации ключей, моки применяются |

- Выбор режима делает `objectReadTask`: `consumeStructureDirty()` (флаг выставляют
  `initAll`, `addObject`, `removeObject`, `setObjectEnabled`, `replaceAll`) плюс
  сравнение `countEnabled()`
  с предыдущим значением (`lastObjectCount`).
- `DevicePayload::add()` заменяет значение при совпадении ключа; `update()`
  переиспользует существующий `String`-буфер и предназначен для горячего пути.

### 4.4. Публикация общего снимка

- `objectReadTask` (core 1, приоритет 2, стек 4096) копирует локальный снимок в
  `gSharedPayload` под `gPayloadMutex` (таймаут 20 мс).
- Если мьютекс не взят за 20 мс, итерация пропускается — данные не теряются,
  следующий цикл повторит попытку.
- После публикации `RTOSManager::requestSend()` вызывается только при реальном
  изменении payload (структура, число объектов, режим подмены) или при явном
  API-запросе (`requestDataUpdate()`); `httpTelemetryTask` просыпается сразу, не
  дожидаясь `wiFiTxIntervalMs`. Плановые обновления значений датчиков уходят по
  периодическому интервалу `wiFiTxIntervalMs`.
- Пауза между итерациями — `AppConfig::timeouts.objectsReadTimeoutMs`
  (по умолчанию 15 000 мс), но её прерывает `gObjectReadTrigger`.
- Watchdog: при свободной куче < 20 000 байт задача перезагружает устройство.

### 4.5. Передача

Автоматическая отправка — `httpTelemetryTask` (core 0, приоритет 2):

1. Ждёт `gWifiSendTrigger` с таймаутом `AppConfig::timeouts.wiFiTxIntervalMs`
   (по умолчанию 30 000 мс) либо просто выдерживает интервал, если семафор не создан.
2. Копирует `gSharedPayload` под `gPayloadMutex` (таймаут 100 мс).
3. Пропускает отправку, если снимок пуст.
4. Вызывает `HttpTransport::instance().send(snapshot)`.

Ручная отправка — `POST /api/transport/send` (`TransportAPI`):

1. Читает `gSharedPayload` под мьютексом (таймаут 100 мс).
2. Проверяет `device.sendPayloadMode`; сейчас поддерживается только `HTTP`.
3. Возвращает `200` при успехе и `503` при недоступном транспорте или ошибке.

### 4.6. Сериализация и HTTP

- `DevicePayload::toJSONString()` собирает объект `{"key":value,...}`:
  числа и `true`/`false` — без кавычек, остальные строки — в кавычках.
- `HttpTransport` проверяет доступность (Wi-Fi подключён и список серверов не пуст),
  разбирает URL, формирует POST на `/api/v1/<token>/telemetry`, поддерживает HTTP и
  HTTPS (`WiFiClientSecure`, `setInsecure()`).
- Таймаут подключения 10 с, ожидание ответа 5 с; успех — коды 200/201.
- Успех хотя бы на одном сервере делает результат `send()` истинным.

---

## 5. Подмена payload для отладки

- `/config/overridedPayload.json` хранит JSON-объект или массив; путь доступен через
  `DevicePayload::getOverridedPayloadPath()`.
- `DevicePayload::getOverridedPayload()` читает файл и превращает его в набор
  «ключ → значение».
- Включается флагом `device.isOverridePayloadMode` через Testing API:
  `GET/POST /api/testing/overrided-payload/mode`.
- Файл читается и записывается через `GET/POST /api/testing/overrided-payload`.

> **Реализовано:** при `isOverridePayloadMode == true` `objectReadTask` подставляет
> `DevicePayload::getOverridedPayload()` вместо живых данных. Если файл отсутствует или
> пуст, используется fallback на `toPayload()` — пустой payload не отправляется.
> Переключение режима и запись файла через Testing API вызывают
> `RTOSManager::requestDataUpdate()`, поэтому изменения применяются без перезагрузки.

---

## 6. Периодичность и триггеры

| Событие | Что происходит |
|---|---|
| Истечение `objectsReadTimeoutMs` | `objectReadTask` обновляет кэш и публикует снимок |
| `gObjectReadTrigger` (`requestDataUpdate()`) | Немедленный внеочередной цикл `objectReadTask` |
| Изменение payload или явный API-запрос | `requestSend()` выставляет `gWifiSendTrigger` |
| Истечение `wiFiTxIntervalMs` | `httpTelemetryTask` отправляет снимок |
| `POST /api/transport/send` | Немедленная отправка текущего `gSharedPayload` |
| API меняет данные/моки/режим подмены | `RTOSManager::requestDataUpdate()` → опрос и внеочередная отправка |

> **Важно:** `objectReadTask` не вызывает `requestSend()` безусловно на каждом цикле.
> Иначе периодический темп задавался бы опросом объектов (`objectsReadTimeoutMs`), а не
> `wiFiTxIntervalMs`. Внеочередная отправка допустима только при реальном изменении
> снимка или явном запросе из API.
>
> `gObjectReadTrigger` и `gWifiSendTrigger` создаются в `main.cpp`. Вызовы
> `RTOSManager::requestDataUpdate()` добавлены в `ObjectsAPI` (add/delete/replaceAll/set)
> и `TestingAPI` (mock/set/clear, режим и файл overrided payload).

---

## 7. Потокобезопасность и память

- `gPayloadMutex` защищает `gSharedPayload`; создаётся в `main.cpp` до запуска задач.
- `ObjectManager::_mutex` защищает объекты, кэш значений и `_mocks`.
- Два мьютекса не вложены: `toPayload()`/`updatePayload()` берут `_mutex`, затем
  `objectReadTask` берёт `gPayloadMutex`. Порядок фиксирован, дедлока нет.
- `updatePayload()` и `update()` переиспользуют строки, чтобы снизить фрагментацию кучи.
- Watchdog в `objectReadTask` перезагружает устройство при свободной куче < 20 000 байт.
- `goingToSleep` переводит задачи в бесконечное ожидание перед глубоким сном; отправка
  в этом состоянии не выполняется.

---

## 8. Диагностика

| Что проверить | Как |
|---|---|
| Содержимое снимка | Serial-лог `[DevicePayload] HTTP send: {...}` в `httpTelemetryTask` |
| Доступность транспорта | Serial-логи `[HttpTransport] host=..., port=..., path=...`, `HTTP код: N` |
| Ответ сервера | Коды 200/201 — успех; иначе `[HttpTransport] Ошибка` |
| Состав переменных | `GET /api/nocode/variables?all=1` |
| Значение и мок | `POST /api/nocode/variables/set`, `POST /api/testing/mock` |
| Ручная отправка | `POST /api/transport/send` с телом `{"transport":"http"}` |

---

## 9. Известные ограничения

1. Реализован только HTTP-транспорт; `sendPayloadMode` поддерживает единственное значение `0`.
2. Отправка выполняется синхронно в задаче и блокирует её до 10 с на каждый сервер.
3. Пустой или отсутствующий `overridedPayload.json` при включённом режиме подмены
   приводит к fallback на живые данные; намеренно пустой payload отправить нельзя.
4. Моки живут только в RAM и теряются при перезагрузке (см. раздел 4.2).
5. Запись через `set` под активным моком меняет действительное значение, но
   потребители видят мок; для реле возможна ситуация «GPIO переключён, отчёт
   показывает мок» — до снятия мока (см. раздел 4.2).
6. `set` различает исходы кодами `404` (нет переменной), `403` (объект выключен или
   не принимает запись), `400` (неверный тип значения); успешная запись под моком
   возвращает `200` с флагом `mockActive`.

---

## 10. Связанные документы

- [architecture.md](architecture.md) — общая архитектура и модель задач.
- [configuration.md](configuration.md) — секции конфигурации и файлы LittleFS.
- [api.md](api.md) — маршруты управления переменными и ручной отправки.
- [modules.md](modules.md) — карта модулей `lib/`.
- ReadMe модулей: [DevicePayload](../lib/DevicePayload/ReadMe.md),
  [ObjectManager](../lib/ObjectManager/ReadMe.md),
  [RTOSManager](../lib/RTOSManager/ReadMe.md).
