# HTTP API

## 1. Общие сведения

- Базовый URL: `http://<device-ip>/` (в режиме AP — `http://192.168.4.1/`).
- Формат обмена: JSON (`Content-Type: application/json`).
- API регистрируется в `HttpServer::begin()` модулями `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI`.
- Неизвестный маршрут `/api/*` возвращает `404 {"status":"error","msg":"api route not found"}`.

---

## 2. SystemAPI

| Метод | Маршрут | Назначение |
|---|---|---|
| GET | `/api/system/status` | Состояние устройства |
| GET | `/api/system/files` | Список файлов в корне LittleFS |
| POST | `/api/system/restart` | Перезагрузка |
| GET | `/api/config?section=<section>` | Чтение секции конфигурации |
| POST | `/api/config?section=<section>` | Сохранение секции конфигурации |

### GET /api/system/status

Пример ответа:

```json
{
  "uptime": 123,
  "freeHeap": 210000,
  "heapMin": 190000,
  "maxAllocHeap": 110000,
  "taskCount": 12,
  "chipRev": 2,
  "flashSize": 16777216,
  "cpuFreqMHz": 240,
  "deviceName": "DP_Project",
  "wifi": {
    "connected": false,
    "ssid": "",
    "ip": "0.0.0.0",
    "rssi": 0,
    "apMode": true,
    "apIp": "192.168.4.1"
  },
  "battery": {
    "valid": true,
    "percent": 42,
    "voltage": "3.87"
  }
}
```

- `battery` — оценка заряда (`BatteryMonitor`): `valid` — измерение правдоподобно
  (`2.5…4.6 В`), `percent` — `0..100` (`-1` = нет данных), `voltage` — В строкой
  с двумя знаками (`null`, если данных нет). Опрос АЦП выполняет `oledTask`
  (раз в 5 с), API читает готовое значение.

### GET /api/system/files

Возвращает массив файлов в корне LittleFS:

```json
[{"name":"/index.html","size":1234},{"name":"/bundle.js","size":5678}]
```

### POST /api/system/restart

Ответ `200 {"status":"ok","msg":"restarting"}` отправляется сразу, без блокировки
обработчика. Перезагрузка выполняется отдельной одноразовой задачей FreeRTOS
примерно через 300 мс, поэтому клиент получает ответ без таймаута, а `uptime`
после перезагрузки сбрасывается.

### GET /api/config?section=<section>

Допустимые секции: `wifi`, `device`, `timeouts`, `integrations`, `hardware`.
Возвращает JSON секции. При неизвестной секции — `{"status":"error","msg":"unknown section"}`.

### POST /api/config?section=<section>

Тело — JSON с полями секции. Ответ: `200 {"status":"ok"}` или
`400 {"status":"error","msg":"parse or save failed"}`.

| Секция | Принимаемые поля |
|---|---|
| `wifi` | `ssid`, `password`, `apPassword` (поле `apSsid` не применяется) |
| `device` | `deviceName`, `sendPayloadMode` (поле `isOverridePayloadMode` не применяется) |
| `timeouts` | `objectsReadTimeoutMs`, `wiFiTxIntervalMs` |
| `integrations` | `servers[]` c полями `url`, `token` |
| `hardware` | объект `rs485` с полями `tx`, `rx`, `de`, `re`, `uart`, `baud`, `auto_tx` |

---

## 3. ObjectsAPI

| Метод | Маршрут | Назначение |
|---|---|---|
| GET | `/api/nocode/objects` | Все объекты с конфигурацией |
| POST | `/api/nocode/objects/add` | Добавить объект (JSON) |
| POST | `/api/nocode/objects/delete` | Удалить объект по `id` |
| POST | `/api/nocode/objects/enable` | Включить/выключить объект по `id` (без пересоздания набора) |
| POST | `/api/nocode/objects/replace` | Полностью заменить набор объектов |
| GET | `/api/nocode/variables` | Снимок значений переменных |
| POST | `/api/nocode/variables/set` | Установить значение переменной |
| POST | `/api/nocode/variables/refresh` | Внеочередной опрос объектов (без тела) |
| GET | `/api/nocode/object-types` | Зарегистрированные типы |

### GET /api/nocode/objects

Возвращает массив всех объектов (включая выключенные) с их конфигурацией:

```json
[{"id":"relay1","name":"Test Relay","variable":"relay1","enabled":true,"type":"relay",
  "config":{"pin":5,"active_level":"LOW","initial_state":false}}]
```

### POST /api/nocode/objects/add

Тело — один объект в формате `objects.json`:

```json
{
  "id": "temp2",
  "name": "Second Sensor",
  "type": "var_float",
  "variable": "temperature2",
  "enabled": true,
  "config": { "initial": 0.0, "unit": "C", "description": "Second float variable" }
}
```

Ответ: `200 {"status":"ok","msg":"Object added"}`. Если `id`/`variable` уже существуют,
тип не зарегистрирован или конфигурация некорректна — `409` с описанием ошибки.
Добавленный объект сохраняется в `/config/objects.json`.

Поле `name` должно содержать только латиницу, цифры, пробел, точку, дефис и
подчёркивание: шрифты OLED (Latin-1) не поддерживают кириллицу. Иначе —
`400 {"status":"error","msg":"name must contain only Latin letters, digits, space, '.', '_' or '-'"}`.

### POST /api/nocode/objects/delete

Тело — идентификатор объекта:

```json
{ "id": "relay1" }
```

Ответ: `200 {"status":"ok"}` или `404 {"status":"error","msg":"not found"}`.

### POST /api/nocode/objects/enable

Точечное включение/выключение объекта — без пересоздания набора, в отличие от
`/replace`. Остальные объекты не переинициализируются, их значения в кэше не сбрасываются.

```json
{ "id": "relay1", "enabled": false }
```

Что происходит:

- флаг `enabled` объекта меняется и сохраняется в `/config/objects.json`;
- при выключении значения объекта удаляются из кэша, поэтому он пропадает из
  телеметрии, OLED и `GET /api/nocode/variables` (без `?all=1`);
- при включении вызывается `begin()` объекта и кэш заполняется заново;
- активный мок на переменную сохраняется и снова начнёт применяться после включения.

Ограничение безопасности: выключить **включённое** реле нельзя — вернётся `409`.
Сначала выключите реле через `POST /api/nocode/variables/set`, иначе нагрузка
останется под напряжением без возможности управления из UI.

Ответы:

- `200 {"status":"ok","enabled":true|false}` — состояние установлено (в т.ч. если уже совпадало);
- `400 {"status":"error","msg":"id and enabled (bool) required"}` — нет `id` или `enabled` не bool;
- `400 {"status":"error","msg":"object does not support enable/disable"}` — тип объекта
  не переопределяет `setEnabled()` (или `begin()` не удался при включении);
- `404 {"status":"error","msg":"object not found"}` — объекта с таким `id` нет;
- `409 {"status":"error","msg":"relay is on; turn it off before disabling"}` — попытка
  выключить включённое реле.

### POST /api/nocode/objects/replace

Тело — массив объектов:

```json
[
  {
    "id": "relay1",
    "name": "Test Relay",
    "type": "relay",
    "variable": "relay1",
    "enabled": true,
    "config": { "pin": 5, "active_level": "LOW", "initial_state": false }
  }
]
```

Ответ: `200 {"status":"ok","msg":"Objects replaced"}` или `400` при ошибке JSON/создания.
Перед заменой проверяются имена всех объектов: при нелатинском `name` возвращается
`400 {"status":"error","msg":"name must contain only Latin letters, digits, space, '.', '_' or '-'"}`
и текущий набор объектов не изменяется.

### GET /api/nocode/variables

По умолчанию возвращаются только включённые объекты (`enabled: true`).
С параметром `?all=1` возвращаются все объекты, включая выключенные — это
использует вкладка «Переменные» для управления. Каждый элемент содержит поле
`enabled` и флаг `writable` (принимает ли объект запись через `set`).

Два слоя значений:

| Поле | Смысл |
|---|---|
| `value` | эффективное значение: мок, если он активен, иначе действительное |
| `valid` | есть ли эффективное числовое значение (для `float`) |
| `isMocked` | активна ли маска мока |
| `rawValue` | действительное значение объекта без маски (`null` при отсутствии) |
| `rawValid` | есть ли реальные показания (для `float`; `false` = «нет данных с датчика») |
| `writable` | объект принимает запись (`relay`, `var_float`, `var_bool`); датчики — `false` |

Пример ответа:

```json
[
  {
    "id": "relay1",
    "variable": "relay1",
    "name": "Test Relay",
    "type": "relay",
    "enabled": true,
    "writable": true,
    "isMocked": false,
    "valueType": "bool",
    "value": false,
    "rawValue": false,
    "rawValid": true
  },
  {
    "id": "temp1",
    "variable": "temperature",
    "name": "Test Sensor",
    "type": "var_float",
    "enabled": true,
    "writable": true,
    "isMocked": false,
    "valueType": "float",
    "value": "25.00",
    "valid": true,
    "rawValue": "25.00",
    "rawValid": true,
    "unit": "C",
    "global": true
  }
]
```

### POST /api/nocode/variables/set

```json
{ "variable": "relay1", "value": true }
```

- Для `bool` вызывается `setGlobalBool`.
- Для числа вызывается `setGlobalFloat`.
- `set` пишет **действительное** значение в объект и кэш. Активный мок при этом
  **не снимается**: мок остаётся маской на чтении и по-прежнему приоритетнее.
  Чтобы потребители увидели записанное значение, мок нужно снять через
  `POST /api/testing/mock/clear`.
- Ответы:
  - `200 {"status":"ok"}` — записано, мок не активен;
  - `200 {"status":"ok","mockActive":true}` — записано, но значение скрыто моком;
  - `400 {"status":"error","msg":"variable required"}` — нет поля `variable`;
  - `400 {"status":"error","msg":"value must be bool or number"}` — неверный тип `value`;
  - `403 {"status":"error","msg":"variable not writable"}` — объект существует,
    но выключен или не принимает запись (например, датчик);
  - `404 {"status":"error","msg":"variable not found"}` — переменной нет среди объектов.

### POST /api/nocode/variables/refresh

Тело не требуется. Обработчик вызывает `RTOSManager::requestDataUpdate()` —
`objectReadTask` выполняет внеочередной цикл опроса, не дожидаясь
`objectsReadTimeoutMs` (по умолчанию 15 с).

```json
{ "status": "ok", "msg": "refresh requested" }
```

- Ответ приходит **до** обновления кэша: значения нужно читать через
  `GET /api/nocode/variables` спустя один цикл задачи (~0.3 с).
- Используется кнопкой «↻ Обновить» во вкладке «Переменные» веб-конфигуратора
  и доступен приложению для «ручного» опроса датчиков.
- Побочный эффект: `objectReadTask` после публикации снимка вызывает
  `requestSend()`, поэтому при настроенных интеграциях телеметрия уйдёт
  немедленно (см. [data-pipeline.md](data-pipeline.md) §5).

### GET /api/nocode/object-types

```json
["relay", "var_float", "var_bool", "bh1750"]
```

---

## 4. TestingAPI

| Метод | Маршрут | Назначение |
|---|---|---|
| POST | `/api/testing/mock` | Установить подмену значения |
| POST | `/api/testing/mock/clear` | Снять подмену |
| GET | `/api/testing/overrided-payload/mode` | Текущий режим подмены payload |
| POST | `/api/testing/overrided-payload/mode` | Включить/выключить режим |
| GET | `/api/testing/overrided-payload` | Прочитать файл подмены |
| POST | `/api/testing/overrided-payload` | Записать файл подмены |

### POST /api/testing/mock

```json
{ "key": "temperature", "value": "42.5" }
```

`key` — имя переменной. Ответ: `200 {"status":"ok"}`.

### POST /api/testing/mock/clear

```json
{ "key": "temperature" }
```

Ответ: `200 {"status":"ok"}`.

### GET /api/testing/overrided-payload/mode

```json
{ "mode": false }
```

### POST /api/testing/overrided-payload/mode

```json
{ "mode": true }
```

Сохраняет флаг `device.isOverridePayloadMode` в NVS.

### GET /api/testing/overrided-payload

Возвращает содержимое `/config/overridedPayload.json` или
`404 {"status":"error","msg":"file not found"}`.

### POST /api/testing/overrided-payload

Тело — валидный JSON (объект или массив). Сохраняется в `/config/overridedPayload.json`.
Ответ: `200 {"status":"ok"}`.

---

## 5. TransportAPI

### POST /api/transport/send

Отправляет текущий `gSharedPayload` через доступный транспорт.

```json
{ "transport": "http" }
```

- Поле `transport` в текущей реализации не анализируется: выбор определяется
  `device.sendPayloadMode`.
- Ответ: `200 {"status":"ok"}` или `503 {"status":"error","msg":"transport unavailable or failed"}`.

---

## 6. Формат ошибок

```json
{ "status": "error", "msg": "краткое описание" }
```

Коды: `400` — неверный запрос/JSON, `403` — объект выключен или не принимает запись,
`404` — не найдено, `409` — конфликт состояния (включённое реле, дубликат объекта),
`500` — внутренняя ошибка, `503` — транспорт недоступен.

---

## 7. Ограничения текущей реализации

- Добавление объекта выполняется через `POST /api/nocode/objects/add` (один объект)
  или `POST /api/nocode/objects/replace` (полная замена набора).
- Маршруты `tasks`, `program`, `state`, `preset`, `presets`, упомянутые в комментариях
  заголовка `ObjectsAPI.hpp`, не реализованы.
- `POST /api/config?section=objects` не поддерживается: объекты управляются через ObjectsAPI.
- `POST /api/config?section=wifi` не сохраняет `apSsid`.
- `POST /api/config?section=device` не сохраняет `isOverridePayloadMode`
  (используйте `/api/testing/overrided-payload/mode`).
