# System Patterns

## 1. Общая архитектура

```text
Frontend (Vite + Vanilla JS)
        │ HTTP /api/...
        ▼
ESP32 Firmware (Arduino + FreeRTOS)
  setup() → BoardPins → OLED → LittleFS → AppConfig → ObjectRegistry
          → ObjectManager → WiFiManager → HttpServer → RTOS tasks
  core 0: httpTelemetryTask, netCheckTask
  core 1: objectReadTask, oledTask
  ObjectManager → DevicePayload (gSharedPayload + mutex) → HttpTransport → HTTP servers
```

Домен проекта: датчики микроклимата на шине `Wire1` → объекты `ObjectManager` →
кэш значений → OLED, HTTP API и телеметрия. Android-приложение получает показания
по HTTP API и ведёт статистику с ИИ-анализом на своей стороне (см. §10).

## 2. Порядок инициализации

1. `delay(500)`, `Serial.begin(115200)`.
2. Настройка `BOOT_KEY` и `LED_BUILTIN`.
3. Создание `gPayloadMutex`, `gWifiSendTrigger` и `gObjectReadTrigger`.
4. `Wire1.begin(WIRE1_SDA, WIRE1_SCL)`.
5. `OledManager::init()`, `displayMcuInit()`, `BatteryMonitor::begin()`.
6. `LittleFS.begin(true)`.
7. `AppConfig::loadAll()` — секции из NVS.
8. `registerObjectTypes()` — `relay`, `var_float`, `var_bool`.
9. `ObjectManager::loadFromLittleFS()`, `initAll()`.
10. `WiFiManager::begin()` — STA или AP; запускает `HttpServer`.
11. `HttpServer::begin()` — повторный вызов защищён `_started`.
12. Создание четырёх задач через `rtosManager.addTask()`.
13. Вывод `Setup OK` и свободной кучи.

`loop()` пуст.

## 3. Объектная модель

- `AbstractDeviceObject` — базовый интерфейс: `begin`, `read`, `readValues`, `writeFloat`, `writeBool`,
  метаданные (`id`, `name`, `variable`, `enabled`, `typeName`, `unit`), `toJSON`.
- `ObjectRegistry` — фабрика по строковому `type`; регистрация в `main.cpp`.
- `RelayObject` — GPIO-реле (`pin`, `active_level`, `initial_state`).
- `VarFloatObject` / `VarBoolObject` — глобальные переменные (`initial`, `unit`, `description`).
- `ObjectManager` — владеет вектором `unique_ptr`, кэшем значений, моками и мьютексом.
- `AbstractDeviceObject::writable()` — capability-флаг: принимает ли объект запись через API.
  По умолчанию `false` (датчики read-only); `true` у `relay`, `var_float`, `var_bool`.
  Отдаётся полем `writable` в `GET /api/nocode/variables`.
- `AbstractDeviceObject::setEnabled()` — capability-метод переключения участия объекта
  в опросе. По умолчанию `false`; `true` у `relay`, `var_float`, `var_bool`.
  `ObjectManager::setObjectEnabled()` меняет флаг и сохраняет `objects.json`; при
  выключении значения объекта удаляются из кэша (иначе `toPayload()` продолжал бы
  их публиковать), при включении вызывается `begin()` и `flushValuesToCache()`.
  Выключить включённое реле нельзя — API возвращает `409`.
- Имена объектов валидируются на сервере (`isLatinName` в `ObjectsAPI.cpp`):
  разрешены латиница, цифры, пробел, `.`, `_`, `-`; кириллица и прочие
  многобайтовые символы отклоняются с `400`. Причина — шрифты OLED (Latin-1)
  не содержат кириллицы. Та же проверка применяется в `add` и `replace`.

### 3.1. Слой записи vs маска чтения

Два независимых механизма, которые нельзя смешивать:

| | `set` (`POST /api/nocode/variables/set`) | мок (`POST /api/testing/mock`) |
|---|---|---|
| Что делает | пишет в объект и кэш значений | кладёт строку в `_mocks` |
| Влияние на железо | да (`relay` → `digitalWrite`) | нет |
| Приоритет при чтении | ниже | **выше** (маска) |
| Где применяется | `setGlobalFloat/Bool` | `resolveFloatLocked` / `resolveBoolLocked` |

- Потребители (`toPayload`, `updatePayload`, `getFloat/getBool`, `getVariablesJSON`)
  идут через `resolve*Locked`, поэтому видят мок, а не действительное значение.
- `set` мок не снимает и не проверяет: запись выполняется, но остаётся невидимой
  до `POST /api/testing/mock/clear`. API сообщает об этом полем `mockActive`.
- Для прозрачности `getVariablesJSON` отдаёт оба слоя: `value` (эффективное)
  и `rawValue` (действительное, без маски).

## 4. Поток телеметрии

1. `objectReadTask` вызывает `ObjectManager::readAll()` каждый цикл и по
   `gObjectReadTrigger` (внеочередной опрос после API-изменений).
2. Снимок собирается `toPayload()`/`updatePayload()` под `_mutex` и копируется
   в `gSharedPayload` под `gPayloadMutex`; после публикации выставляется
   `gWifiSendTrigger` — немедленная отправка без ожидания интервала.
3. `httpTelemetryTask` отправляет снимок по `wiFiTxIntervalMs`; `TransportAPI` —
   по явному запросу.
4. `HttpTransport` отправляет POST на каждый сервер из `integrations.servers`
   по пути `/api/v1/<token>/telemetry`.

## 5. HTTP-слой

- `HttpServer` — единственный `AsyncWebServer` на порту 80.
- Регистрация: `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI`.
- Статика из LittleFS, gzip при наличии `.gz`.
- SPA fallback на `index.html`; неизвестные `/api/*` → JSON 404.
- Долгие действия не выполняются в async-обработчике: `POST /api/system/restart`
  отправляет `200` и запускает одноразовую задачу FreeRTOS `sysRestartTask`,
  которая через 300 мс вызывает `ESP.restart()`. Блокирующий `delay()` в
  обработчике недопустим — ответ не успевает уйти в сокет, клиент получает таймаут.

## 6. Хранение

- **NVS** (пространство `config`): секции `device`, `wifi`, `timeouts`, `integrations`, `hardware`.
- **LittleFS**: `/config/objects.json`, `/config/version.json`, `/config/overridedPayload.json`,
  веб-ассеты.
- `AppConfig` по умолчанию сохраняет секции в NVS; файловый режим поддерживается утилитами,
  но не используется текущими `load()`/`save()`.

## 7. Синхронизация и память

- `gPayloadMutex` защищает `gSharedPayload`; создаётся в `main.cpp`.
- `ObjectManager::_mutex` защищает кэш и вектор объектов.
- `ObjectManager::getVariablesSnapshot()` копирует метаданные переменных под мьютексом
  и не читает значения — безопасно для UI-потока (`oledTask`).
- `ObjectManager::_structureVersion` инкрементируется в `markStructureDirty()`.
  `OledManager` кэширует метаданные страниц и перестраивает их только при смене версии.
- `gWifiSendTrigger` — бинарный семафор внеочередной отправки.
- `gObjectReadTrigger` — бинарный семафор внеочередного цикла `objectReadTask`;
  выставляется `RTOSManager::requestDataUpdate()` после API-изменений.
- `goingToSleep` — флаг остановки задач перед сном.
- Watchdog `objectReadTask`: перезагрузка при свободной куче < 20 000 байт.
- `updatePayload()`/`update()` переиспользуют строки для снижения фрагментации.

## 8. Точки расширения

| Что | Куда |
|---|---|
| Новый тип объекта | Наследник `AbstractDeviceObject` + `registerType()` |
| Новый API | Namespace `registerRoutes()` + вызов в `HttpServer::begin()` |
| Новый транспорт | Реализация `ITransport` + задача отправки |
| Новая секция конфига | Структура + обработка в `SystemAPI` |
| Новая вкладка | `frontend/src/` + `npm run build` |

## 9. OLED-страница переменной

- Ротация: системная страница и по одной переменной `ObjectManager` каждые 5 с
  (`PAGE_ROTATE_MS = 5000`).
- Метаданные страниц кэшируются в `OledManager::_pages` и перестраиваются только при
  изменении `ObjectManager::structureVersion()`; значения читаются вживую.
- Заголовок — человекочитаемое имя переменной; не-ASCII имя заменяется ключом
  переменной (транслитерация удалена).
- Значение — `ArialMT_Plain_24` с y=20; unit выводится сразу после значения
  `ArialMT_Plain_16`. При переполнении строки unit переносится в футер.
- Длинные имена и значения обрезаются с суффиксом `..`, а не переносятся поверх
  значения. Индикатор страницы — в футере.
- Системная страница (индекс 0) дополнительно показывает заряд батареи: процент
  (`87%`) и иконку 16×9 в правом верхнем углу, при отсутствии данных — `--`.
  Имя устройства обрезается `drawFitted()` по свободной ширине; ширина блока
  батареи считается по текущему шрифту, поэтому текст не перекрывается.

## 10. Доменная модель микроклимата (план, не реализовано)

### 10.1. Железо и шины

| Устройство | Шина | Адрес (ожидаемый) | Величины |
|---|---|---|---|
| `SCD40` | `Wire1` (SDA 4 / SCL 3) | `0x62` | CO₂ (ppm); также T/RH |
| `SHT40` | `Wire1` | `0x44` | температура (°C), влажность (%) |
| `GA302` (`BH1750`) | `Wire1` | `0x23` / `0x5C` | освещённость (lx) |
| Внешний OLED-модуль (SSD1306) | уточнить: `Wire` (SDA 17 / SCL 18, RST 21) или `Wire1` | `0x3C` | отображение |

`Wire1.begin(WIRE1_SDA, WIRE1_SCL)` уже вызывается в `setup()`; каркас инициализирует
OLED на отдельной шине `Wire`, поэтому датчики и дисплей не конфликтуют по адресам.
Дисплей — **внешний модуль** (не встроенный в плату): при подключении к `Wire1` адрес
`0x3C` не конфликтует с датчиками (`0x62`, `0x44`, `0x23`/`0x5C`), но шину и пины нужно
подтвердить при монтаже. Питание устройства — от батареи (см. `techContext.md` §1.1).

### 10.2. Планируемые типы объектов

| Тип | Класс (план) | Переменные (`getExportedVariables`) | Единицы |
|---|---|---|---|
| `scd40` | `Scd40Object` | `co2` | `ppm` |
| `sht40` | `Sht40Object` | `temperature`, `humidity` | `°C`, `%` |
| `bh1750` | `Bh1750Object` (реализован) | `illuminance` | `lx` |

- Объект может экспортировать несколько переменных: `readValues()` заполняет
  `floats`/`valid` по каждой из `getExportedVariables()`, `getUnit(variable)`
  отдаёт единицу для конкретной переменной.
- Сенсоры read-only: `writable()` не переопределяется (`false`), `writeFloat/Bool`
  остаются no-op; `setEnabled()` переопределяется, чтобы объект можно было
  отключать из UI/API.
- `read()` вызывается из `objectReadTask` по `objectsReadTimeoutMs`; при ошибке I2C
  значение помечается недействительным (`valid[...] = false`), а не публикуется мусор.
- `SCD40` тоже отдаёт T/RH, но основным источником считается `SHT40`; значения
  `SCD40` по T/RH не публикуются (решение зафиксировано в `plan.md` §1, п. 11).

#### Реализация `bh1750` (2026-11-30)

- `Bh1750Object` работает на `Wire1` напрямую: `begin()` отправляет `0x01`
  (power on) + `0x10` (continuous high-res), `read()` читает 2 байта не чаще
  раза в 120 мс и считает `lux = raw / 1.2` (коэффициент из даташита).
- Внешняя библиотека драйвера не подключена: пакет `Heltec ESP32 Dev-Boards`
  содержит собственный глобальный класс `BH1750` (жёстко на `Wire`, со своим
  `RST`), из-за чего линковка двух драйверов даёт `multiple definition`.
- Адрес — `config.address` (`35` = `0x23`, `92` = `0x5C`). При NACK или ошибке
  чтения `readValues()` пишет `NAN`, поэтому значение не попадает в payload,
  а API отдаёт `value: null`, `valid: false`, `rawValid: false`.
- Если датчик не найден при старте, `read()` повторяет инициализацию не чаще
  раза в 5 с (hot-plug); время измерения и настройки переживают это без сброса
  состояния остальных объектов.

### 10.3. Отображение и API

- OLED-ротация подхватывает новые переменные автоматически: страницы строятся из
  `ObjectManager::getVariablesSnapshot()`, метаданные кэшируются по `structureVersion()`.
- Для Android-приложения доступны `GET /api/nocode/variables` (значения, `writable`,
  `rawValue`, `rawValid`), `GET /api/nocode/objects`, `GET /api/system/status`.
- Ограничения контракта: API без аутентификации, истории измерений на устройстве нет,
  меток времени (RTC/NTP) нет — время присваивает приложение при получении пакета.
- BLE-стека в прошивке нет: связь с приложением предполагается по Wi-Fi/HTTP.

## 11. Контроль батареи

- `BatteryMonitor` (`lib/BatteryMonitor`, синглтон) — оценка напряжения и заряда
  батареи 1S Li-ion/LiPo.
- Железо (variant Meshtastic `heltec_v4`, совпадает с официальным примером Heltec):
  ADC `GPIO1`, `ADC_CTRL` = `GPIO37` (`HIGH` включает делитель), множитель
  `4.9 × 1.045 = 5.1205`, аттенюация `ADC_2_5db` (делитель высокоомный).
  Формула: `Vbat = mean(analogReadMilliVolts(1)) / 1000 × 5.1205`.
- `Vext` (`GPIO36`, active LOW) на V4 питает OLED и усилитель антенны LoRa;
  прошивка его не включает (пин в высокоимпедансном состоянии).
- Замер: 16 отсчётов, не чаще `BAT_SAMPLE_INTERVAL_MS` (5 с); вызывается из
  `oledTask` (`OledManager::updateDisplay()`), поэтому цикл UI не блокируется.
- Правдоподобность: `2.5 … 4.6 В`. Вне диапазона (нет батареи, неверный множитель,
  делитель не включён) — `valid() == false`, `percent() == -1`, на OLED `--`.
- Процент — линейная интерполяция типовой кривой Li-ion по напряжению покоя
  (`4.20 → 100 %`, `3.90 → 65 %`, `3.70 → 25 %`, `3.30 → 0 %`); под нагрузкой и
  при заряде значение смещается, поэтому процент оценочный.
- Все параметры (пин ADC, множитель, пин включения, период, число отсчётов,
  границы) переопределяются build-флагами `BAT_*` в `platformio.ini`.
- Значение доступно в `GET /api/system/status` (`battery.valid/percent/voltage`);
  замер делает `oledTask`, API читает кэш и АЦП не опрашивает.
- Состояние заряда (USB/батарея) по напряжению не определяется — отдельного пина
  статуса в проекте нет; контроль заряда и DeepSleep остаются задачами.
