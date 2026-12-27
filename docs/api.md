# HTTP API

## 1. Общие сведения

- Базовый URL: `http://<device-ip>/` (в режиме AP — `http://192.168.4.1/`).
- Формат обмена: JSON (`Content-Type: application/json`).
- API регистрируется в `HttpServer::begin()` модулями `OtaAPI`, `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI`.
- Исключение по формату — загрузка образа OTA: тело `POST /api/system/ota` это сам файл
  (`application/octet-stream`), а не JSON.
- Неизвестный маршрут `/api/*` возвращает `404 {"status":"error","msg":"api route not found"}`.

---

## 2. SystemAPI

| Метод | Маршрут | Назначение |
|---|---|---|
| GET | `/api/system/status` | Состояние устройства |
| GET | `/api/system/files` | Список файлов в корне LittleFS |
| POST | `/api/system/restart` | Перезагрузка |
| POST | `/api/system/time` | Установка часов платы от клиента |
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
  "cpuFreqMHz": 80,
  "deviceName": "DP_Project",
  "heapSize": 351460,
  "psramSize": 0,
  "psramFree": 0,
  "sketchSize": 1162880,
  "freeSketchSpace": 6553600,
  "fs": {
    "usedBytes": 98304,
    "totalBytes": 3538944
  },
  "wifi": {
    "connected": true,
    "ssid": "SNR-CPE-94F7",
    "ip": "192.168.1.139",
    "rssi": -44,
    "apMode": false,
    "apIp": "192.168.4.1",
    "psMode": 1,
    "psModeName": "min_modem",
    "sleepRequested": true,
    "txPowerDbm": "19.5",
    "channel": 6
  },
  "battery": {
    "valid": true,
    "percent": 42,
    "voltage": "3.87",
    "rawMv": 751,
    "medianMv": 751,
    "minMv": 750,
    "maxMv": 751,
    "samples": 16,
    "multiplier": "4.9600",
    "dividerOn": true
  },
  "oled": {
    "asleep": true,
    "oneCycle": false,
    "otaProgress": false
  },
  "time": {
    "synced": true,
    "source": "ntp",
    "epoch": 1798372754
  }
}
```

- Память (2026-12-27): `heapSize` — весь heap (`ESP.getHeapSize()`), `freeHeap` /
  `heapMin` / `maxAllocHeap` — свободно сейчас, минимум за всё время и самый
  крупный непрерывный блок; `psramSize` / `psramFree` — PSRAM. **У платы PSRAM
  нет** (`psramSize = 0` в обоих режимах sdkconfig — `qio_qspi` и `qio_opi`,
  проверено 2026-12-27), поэтому поле лишь подтверждает отсутствие.
  `sketchSize` — размер образа прошивки, `freeSketchSpace` — размер следующего
  OTA-раздела, доступный под образ (6 553 600 Б, а не «остаток»).
  `fs.usedBytes` / `fs.totalBytes` — занято/всего в разделе LittleFS
  (`2 097 152 Б` = 2 МБ после перехода на `partitions/heltec_v4_16mb.csv`;
  занято ~96 КБ, т.е. ~4.6 % — веб-ассеты и `config`; значение меняется на
  блок после перезаписи ФС). История измерений в этот раздел не входит — она
  в разделе `telemetry` (`GET /api/telemetry/info`).
- Диагностика энергосбережения — блок `wifi`: `psMode` — фактический режим
  Wi-Fi power save из драйвера (`esp_wifi_get_ps()`: `0` = `none`,
  `1` = `min_modem`, `2` = `max_modem`, `-1` = ошибка вызова), `psModeName` — то же
  строкой; `sleepRequested` — что запросила Arduino-обёртка
  (`WiFi.getSleep() != WIFI_PS_NONE`). Значения расходятся, если `setSleep()`
  вызван до `WiFi.mode(WIFI_STA)` — в arduino-esp32 2.0.17 это no-op; `psMode = 0`
  при `sleepRequested = true` означает, что сон не применился. `txPowerDbm` —
  мощность передатчика (`WiFi.getTxPower() / 4`, по умолчанию `19.5`), `channel` —
  канал точки доступа.
- `battery.dividerOn` — ключ делителя (`BAT_MEAS_EN_PIN`, GPIO37) сейчас `HIGH`:
  делитель включён и потребляет микроамперы постоянно (в текущей прошивке ключ не
  выключается между замерами).
- `oled`: `asleep` — экран погашен по бездействию (`displayOffTimeoutMs`),
  `oneCycle` — идёт показ одного цикла страниц по кнопке PRG, `otaProgress` — экран
  занят прогрессом OTA.
- `time` (0.4.16): часы платы. RTC у ESP32-S3 нет, поэтому время приходит по SNTP,
  когда есть интернет (`source: "ntp"`, повторная синхронизация раз в час), либо
  выставляется клиентом через `POST /api/system/time` (`source: "client"`).
  `epoch` — UTC-секунды (`null`, если часы не выставлены), `synced` — достоверны ли
  они. После снятия питания время теряется и восстанавливается следующей
  синхронизацией. Часовой пояс плата не хранит: системные часы в UTC, локальное
  время считает клиент.
- По этим полям проверяется влияние настроек энергосбережения: A/B-опыты делаются
  с одним изменением в `build_flags` за раз (`POWER_WIFI_MODEM_SLEEP`,
  `POWER_CPU_FREQ_MHZ`) и сверкой `wifi.psMode` / `cpuFreqMHz` до и после.
- `battery` — оценка заряда (`BatteryMonitor`): `valid` — измерение правдоподобно
  (`2.5…4.6 В`), `percent` — `0..100` (`-1` = нет данных), `voltage` — В строкой
  с двумя знаками (`null`, если данных нет). Опрос АЦП выполняет `oledTask`
  (окно 16 отсчётов по 200 мс → медиана → EMA), API читает готовое значение.
- Диагностика для калибровки множителя в том же блоке: `rawMv` (последний
  отсчёт, мВ), `medianMv` (медиана последнего окна), `minMv`/`maxMv` (границы
  окна), `samples` (сколько отсчётов в окне), `multiplier` (множитель делителя
  из прошивки). Сравните `voltage` с мультиметром на клеммах батареи: если
  расходится — поправьте `-D BAT_ADC_MULTIPLIER`.

### POST /api/system/time

Ручная установка часов — нужна в сетях без интернета, где SNTP недоступен.
Тело — `{"epoch": 1798372754}` (UTC-секунды, допустимо 1700000000…4102444800):

```json
{"status": "ok", "epoch": 1798372754}
```

- `400 {"status":"error","msg":"body must be {\"epoch\": <unix seconds>}"}` — тело
  не JSON или в нём нет числового `epoch`;
- `400 {"status":"error","msg":"epoch out of range"}` — значение вне границ.

Установка переводит `time.source` в `client` до следующей синхронизации по NTP.
Веб-интерфейс отправляет сюда время браузера, если при открытии увидел
`time.synced = false`.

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

Допустимые секции: `wifi`, `device`, `timeouts`, `telemetry`, `integrations`,
`hardware`.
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
| `telemetry` | `enabled`, `intervalMs` (не меньше 5000), `maxBytes` (`0` — без обрезки) |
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

## 6. OtaAPI

Обновление прошивки и файловой системы по Wi-Fi (логика — `lib/OtaManager`).
Отдельного включения не требует: маршруты активны, когда поднят HTTP-сервер
(STA или AP).

| Метод | Маршрут | Назначение |
|---|---|---|
| GET | `/api/system/ota` | Состояние OTA, прогресс, версия, активный раздел |
| POST | `/api/system/ota?target=fw\|fs` | Загрузка образа (тело — файл целиком) |

### GET /api/system/ota

```json
{
  "state": "idle",
  "target": "none",
  "percent": 0,
  "bytes": 0,
  "total": 0,
  "error": "",
  "authRequired": false,
  "version": "17.12.2026.21.43",
  "runningPartition": "app0",
  "nextPartition": "app1"
}
```

- `state` — `idle` (простоя) | `receiving` (приём) | `done` (образ принят, идёт
  перезагрузка) | `error`; `target` — `none` | `fw` | `fs`; `percent/bytes/total` —
  прогресс; `error` — текст последней ошибки; `authRequired` — задан ли
  `device.otaPassword`; `version` — содержимое `/config/version.json` (из ФС);
  `runningPartition`/`nextPartition` — какой раздел выполняется и куда ляжет образ.

### POST /api/system/ota?target=fw|fs

- `target=fw` (синонимы `firmware`, `app`) — образ прошивки `Device_FW_*.bin`
  (он же `firmware.bin`), пишется в следующий OTA-раздел (`U_FLASH`);
  `target=fs` (синонимы `littlefs`, `spiffs`) — образ файловой системы
  `Device_FS_*.bin` (`littlefs.bin`), пишется в раздел `spiffs` (`U_SPIFFS`).
- Тело запроса — **сам файл**, `Content-Type: application/octet-stream`
  (не JSON и не multipart). Обязателен `Content-Length`: по нему считается
  прогресс и проверяется, влезет ли образ в раздел.
  Заголовок `Content-Type` важен: `curl --data-binary` без `-H` подставляет
  `application/x-www-form-urlencoded`, и `ESPAsyncWebServer` разбирает тело как
  форму (`_parsePlainPostChar`) вместо потоковой отдачи в `onBody`. Патч
  библиотеки (`scripts/patches/patch_asyncwebserver_plainpost.py`) обрывает
  соединение после 64 параметров формы, поэтому устройство не падает от такого
  запроса, но и образ не примет — отвечайте за заголовок.
- Авторизация: если в конфиге задан `device.otaPassword`, нужен заголовок
  `X-OTA-Token: <пароль>`; при пустом пароле доступ открыт.
- Тело обрабатывается потоково: чанки сразу уходят в `Update.write()`, в куче
  образ не буферизуется (прошивка ≈ 1.1 МБ, ФС ≈ 3.5 МБ).
- Успех: `200 {"status":"ok","target":"fw","bytes":1108272,"reboot":true}`,
  затем устройство перезагружается примерно через 0.7 с.
- Ошибки: `400` — нет `target` / пустое тело; `401` — неверный `X-OTA-Token`;
  `409` — уже идёт другой приём; `500` — ошибка `Update` (не хватает места,
  битый образ, обрыв). Формат — `{"status":"error","msg":"…"}`.

Примеры:

```powershell
# прошивка
curl.exe -X POST -H "Content-Type: application/octet-stream" `
  --data-binary "@bin/12-2026/17-12-2026/Device_FW_17.12.2026.21.43.bin" `
  "http://192.168.1.139/api/system/ota?target=fw"

# файловая система
curl.exe -X POST -H "Content-Type: application/octet-stream" `
  --data-binary "@bin/12-2026/17-12-2026/Device_FS_17.12.2026.21.43.bin" `
  "http://192.168.1.139/api/system/ota?target=fs"

# с паролем OTA
curl.exe -X POST -H "Content-Type: application/octet-stream" -H "X-OTA-Token: secret" `
  --data-binary "@firmware.bin" "http://192.168.1.139/api/system/ota?target=fw"
```

---

## 7. TelemetryAPI

История измерений — отдельный раздел LittleFS `telemetry` (см.
`partitions/heltec_v4_16mb.csv`, `docs/architecture.md` §13). Формат строк —
JSONL, одна строка на снимок:

```json
{"up":172800,"boot":3,"epoch":1798372754,"co2":612,"temp":21.4,"rh":48.2,"lux":55.3,"mv":3740}
```

`up` — `uptime`, с; `boot` — номер загрузки (счётчик в NVS, растёт на 1 при
старте); `epoch` — UTC-секунды (0.4.16; `null`, если часы платы не
синхронизированы, а в строках старше 0.4.16 поля нет вовсе);
`co2`/`temp`/`rh`/`lux` — переменные `co2`/`temperature`/`humidity`/
`illuminance`; `mv` — напряжение батареи, мВ. Нет данных — `null` (ключ
остаётся). Ключи и их порядок фиксированы.

| Метод | Маршрут | Назначение |
|---|---|---|
| GET | `/api/telemetry/info` | Состояние кольца и настройки секции `telemetry` |
| GET | `/api/telemetry?tail=N` | Последние N строк (`application/x-ndjson`, chunked) |
| GET | `/api/telemetry?all=1` | Весь лог, старые → новые (chunked) |
| POST | `/api/telemetry/clear` | Удалить все сегменты |

### GET /api/telemetry/info

```json
{
  "mounted": true,
  "enabled": true,
  "intervalMs": 120000,
  "maxBytes": 2097152,
  "records": 42,
  "bytes": 3080,
  "segments": 1,
  "totalBytes": 10354688,
  "usedBytes": 8192,
  "boot": 6,
  "lastUp": 5031,
  "timeSynced": true,
  "timeSource": "ntp",
  "epoch": 1798372754
}
```

- `mounted` — раздел смонтирован (`false` — дальше поля нулевые);
- `enabled`, `intervalMs`, `maxBytes` — текущие значения секции `telemetry`;
- `records` / `bytes` / `segments` — строк и байт в кольце, число сегментов;
- `totalBytes` / `usedBytes` — размер раздела `telemetry` и занятое LittleFS;
- `boot` — номер текущей загрузки, `lastUp` — `up` последней записи (`0` — записей нет).
- `timeSynced` / `timeSource` / `epoch` (0.4.16) — часы платы (то же, что блок
  `time` в `/api/system/status`): пока `timeSynced = false`, новые строки получают
  `epoch: null`; веб-интерфейс в этом случае сам выставляет время браузера через
  `POST /api/system/time`.

`intervalMs` применяется со следующей итерации задачи `telemetryTask` (текущий
сон не прерывается).

### GET /api/telemetry

- `tail=N` — последние N строк (по умолчанию 200, максимум 1000);
- `all=1` — весь лог от старых файлов к новым (прерывает `tail`).

Ответ отдаётся chunked (`TelemetryReader` читает сегменты по частям, лог в кучу
не собирается), `Content-Type: application/x-ndjson`, `Cache-Control: no-store`.
Раздел не смонтирован — `503 {"status":"error","msg":"telemetry partition not mounted"}`.

### POST /api/telemetry/clear

`200 {"status":"ok"}` — все сегменты удалены, счётчики сброшены.
`500 {"status":"error","msg":"clear failed"}` — не удалось удалить файл.

---

## 8. Формат ошибок

```json
{ "status": "error", "msg": "краткое описание" }
```

Коды: `400` — неверный запрос/JSON, `401` — неверный токен OTA, `403` — объект
выключен или не принимает запись, `404` — не найдено, `409` — конфликт состояния
(включённое реле, дубликат объекта, идущая загрузка OTA), `500` — внутренняя
ошибка, `503` — транспорт недоступен.

---

## 9. Ограничения текущей реализации

- Добавление объекта выполняется через `POST /api/nocode/objects/add` (один объект)
  или `POST /api/nocode/objects/replace` (полная замена набора).
- Маршруты `tasks`, `program`, `state`, `preset`, `presets`, упомянутые в комментариях
  заголовка `ObjectsAPI.hpp`, не реализованы.
- `POST /api/config?section=objects` не поддерживается: объекты управляются через ObjectsAPI.
- `POST /api/config?section=wifi` не сохраняет `apSsid`.
- `POST /api/config?section=device` не сохраняет `isOverridePayloadMode`
  (используйте `/api/testing/overrided-payload/mode`).
