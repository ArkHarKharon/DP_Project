# System Patterns

## 1. Общая архитектура

```text
Frontend (Vite + Vanilla JS)
        │ HTTP /api/...
        ▼
ESP32 Firmware (Arduino + FreeRTOS)
  setup() → BoardPins → OLED → LittleFS → AppConfig → ObjectRegistry
          → ObjectManager → WiFiManager → HttpServer → RTOS tasks
  core 0: httpTelemetryTask, netCheckTask, otaTask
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
7a. `OtaManager::begin()` — настройка ArduinoOTA (hostname, пароль, колбэки; сеть не нужна).
8. `registerObjectTypes()` — `relay`, `var_float`, `var_bool`.
9. `ObjectManager::loadFromLittleFS()`, `initAll()`.
10. `WiFiManager::begin()` — STA или AP; запускает `HttpServer`.
11. `HttpServer::begin()` — повторный вызов защищён `_started`.
12. Создание пяти задач через `rtosManager.addTask()` (включая `otaTask`).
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
- Регистрация (в порядке вызова): `OtaAPI`, `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI`.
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
- Энергосбережение экрана (2026-12-17): без нажатий дольше
  `timeouts.displayOffTimeoutMs` (по умолчанию 30 000 мс, `0` — никогда)
  `updateDisplay()` гасит экран (`displayOff()`, содержимое GDDRAM сохраняется)
  и перестаёт рисовать кадры/гонять I2C. Будит нажатие `BOOT_KEY` из `oledTask`;
  ротация на погашенном экране не тикает, при пробуждении сбрасывается. Замер
  батареи при погашенном экране продолжается.
- Кнопка PRG (2026-12-21): короткое нажатие — `startOneCycle()`: показ ровно одного
  цикла страниц с системной (0) по `PAGE_ROTATE_MS` и `sleepDisplay()` после
  последней (кольцо не замыкается); на время цикла авто-выключение по бездействию
  отключено. Удержание ≥ 800 мс (`PRG_HOLD_INFO_MS` в `RTOSManager::oledTask`) —
  IP/SSID или параметры AP; отпускание перезапускает цикл с системной.
  `displayOffTimeoutMs == 0` → после цикла экран не гаснет (обычная ротация).
  `notifyActivity()` сбрасывает `_lastActivityMs` и `_lastPageChangeMs`.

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
- `Vext` (`GPIO36`, active LOW) на V4 питает OLED и усилитель антенны LoRa;
  прошивка его не включает (пин в высокоимпедансном состоянии).
- Замер окном (2026-12-17): `update()` вызывается из `oledTask`
  (`OledManager::updateDisplay()`) каждые 50 мс, берёт один отсчёт раз в
  `BAT_SAMPLE_STEP_MS` (200 мс; среднее `BAT_FAST_SAMPLES` = 4 быстрых чтений) и
  кладёт в кольцевой буфер. Окно `BAT_WINDOW_SAMPLES` (16, ≈3.2 с) → **медиана**
  (её не сдвигают провалы Wi-Fi TX и выбросы шума) → `Vbat = медиана/1000 ×
  множитель` → **EMA** (`BAT_FILTER_ALPHA` 0.25) → `voltage()`. Задача UI не
  блокируется: работа идёт по одному отсчёту за вызов.
- Правдоподобность: `2.5 … 4.6 В`. Вне диапазона (нет батареи, неверный множитель,
  делитель не включён) — `valid() == false`, `percent() == -1`, на OLED `--`,
  EMA сбрасывается и стартует заново с первого валидного окна.
- Процент — линейная интерполяция OCV-кривой из 19 точек (`4.20 → 100 %`,
  `3.90 → 64 %`, `3.80 → 50 %`, `3.70 → 33 %`, `3.60 → 15 %`, `3.30 → 0 %`);
  под нагрузкой и при заряде значение смещается, поэтому процент оценочный.
- Все параметры (пин ADC, множитель, пин включения, шаг/окно отсчётов, EMA, лог,
  границы) переопределяются build-флагами `BAT_*` в `platformio.ini`.
- Диагностика в `GET /api/system/status` → `battery`: `valid`, `percent`,
  `voltage`, `rawMv`, `medianMv`, `minMv`, `maxMv`, `samples`, `multiplier`;
  замер делает `oledTask`, API читает кэш и АЦП не опрашивает. В Serial медиана
  окна печатается каждые `BAT_LOG_WINDOWS` (10) окон — для калибровки множителя
  по мультиметру.
- Состояние заряда (USB/батарея) по напряжению не определяется — отдельного пина
  статуса в проекте нет; контроль заряда и DeepSleep остаются задачами.

## 12. Энергосбережение (2026-12-17)

Устройство остаётся онлайн (Wi-Fi + HTTP API), глубокий сон не используется.

| Мера | Где | Управление |
|---|---|---|
| Wi-Fi modem sleep (`WIFI_PS_MIN_MODEM`) | `WiFiManager::begin()` — `WiFi.setSleep(POWER_WIFI_MODEM_SLEEP != 0)` | build-флаг `POWER_WIFI_MODEM_SLEEP` (по умолчанию 1) |
| CPU 80 МГц | `setup()` — `setCpuFrequencyMhz(POWER_CPU_FREQ_MHZ)` | build-флаг `POWER_CPU_FREQ_MHZ` (по умолчанию 80; 0 — не трогать) |
| Авто-выключение OLED | `OledManager::updateDisplay()` → `sleepDisplay()` | `timeouts.displayOffTimeoutMs` (0 — экран всегда включён), будит `BOOT_KEY` |

- Флаги `POWER_*` — `lib/BoardPins/include/BoardPins.hpp` (значения по умолчанию)
  и `platformio.ini` (`build_flags`), там же комментарии.
- Прежняя строка `if (!deepSleepON) WiFi.setSleep(false)` принудительно выключала
  modem sleep и держала радио на полном токе постоянно — заменена.
- Цена modem sleep — +50…100 мс к отклику Wi-Fi; потребление до/после на железе
  ещё не измерялось.
- Диагностика (2026-12-21): `WiFiManager::powerSaveMode()`/`powerSaveName()`
  (обёртка над `esp_wifi_get_ps()`) → `GET /api/system/status` →
  `wifi.psMode`/`psModeName`, `wifi.sleepRequested` (`WiFi.getSleep()`),
  `wifi.txPowerDbm` (`getTxPower()/4`), `wifi.channel`; `battery.dividerOn` (ключ
  делителя `BAT_MEAS_EN_PIN` = `HIGH`); блок `oled` (`asleep`, `oneCycle`,
  `otaProgress`). В Serial после подключения — строка
  `[WiFi] энергосбережение: ps=… (…), TX=… dBm, канал …`.
- Ловушка arduino-esp32 2.0.17 (`WiFiGeneric.cpp::setSleep`): `esp_wifi_set_ps()`
  вызывается только при уже активном STA, а при совпадении с `_sleepEnabled` (для
  ESP32-S3 по умолчанию `MIN_MODEM`) вызов вообще no-op; сам режим применяется в
  обработчике `ARDUINO_EVENT_WIFI_STA_START`. Поэтому `WiFi.setSleep(WIFI_PS_MAX_MODEM)`
  — только ПОСЛЕ `WiFi.mode(WIFI_STA)`, а `WiFi.setTxPower()` (требует запущенного
  STA/AP) — после подключения; до этого вызовы молча возвращают `false`/no-op.

## 13. OTA (2026-12-17)

Таблица разделов `default_16MB.csv` уже OTA-совместима (`otadata`, `app0`,
`app1`, `spiffs`) — менять её и загрузчик не нужно.

| Транспорт | Что | Где |
|---|---|---|
| HTTP | прошивка (`target=fw`, `U_FLASH`) и ФС (`target=fs`, `U_SPIFFS`) | `OtaAPI` (`/api/system/ota`) + `OtaManager` |
| ArduinoOTA (espota, UDP 3232) | только прошивка | `OtaManager::handle()` из `otaTask`; среда `heltec_wifi_lora_32_V4_ota` в `platformio.ini` |

- HTTP тело стримится `ESPAsyncWebServer` чанками в `onBody` → сразу
  `Update.write()` (в куче образ не буферизуется); `onRequest` вызывает
  `finishUpdate()` (`Update.end(true)`), отвечает `200` и планирует перезагрузку
  (`scheduleRestart(700)` — ответ должен уйти в сокет раньше `ESP.restart()`).
- `Update.begin` получает `total` из `Content-Length` (если его нет —
  `UPDATE_SIZE_UNKNOWN`); `U_SPIFFS` пишет в раздел `spiffs`, поэтому
  `littlefs.bin` (ровно размер раздела) ложится без изменений.
- OTA-прогресс: `OledManager::setOtaProgress(percent, FOTA|SOTA)` /
  `clearOtaProgress()`; `updateDisplay()` в этом режиме рисует только
  `displayOTAPercent()` (ротация и авто-выключение экрана выключены).
- Доступ: `device.otaPassword` (секция `device`, NVS). Пусто — OTA без пароля;
  задан — HTTP требует `X-OTA-Token`, espota — `--auth` (`upload_flags`).
  ArduinoOTA читает пароль один раз в `OtaManager::begin()` (в `setup()`).
- Подтверждение образа: в arduino-esp32 2.0.17 `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`,
  `initArduino()` сам вызывает `esp_ota_mark_app_valid_cancel_rollback()`
  (дефолтная `verifyOta()` → `true`) — своего кода подтверждения не нужно,
  авто-откат по неработоспособности не реализован.
- Не сделано: pull-обновление по URL, подпись образа, массовое обновление.
- Патч `scripts/patches/patch_asyncwebserver_plainpost.py`: `_parsePlainPostChar`
  ограничен 64 параметрами формы, дальше обрыв соединения. Иначе бинарный POST с
  `Content-Type: application/x-www-form-urlencoded` (`curl --data-binary` без
  `-H`) разбирается в тысячи параметров и роняет плату (`std::terminate` →
  `abort()`, проверено на железе 2026-12-17). Клиентам обязателен
  `Content-Type: application/octet-stream`.
- Проверено на железе: HTTP OTA FW (11.6 с, `app0 → app1`), ФС 3.54 МБ
  (`U_SPIFFS`), espota (42.58 с, `app1 → app0`), негатив 400/500/401, сброс пароля.
- Ловушка сборки: две среды в `platformio.ini`, поэтому `pio run` / `pio run -t upload`
  без `-e` действуют на обе — среду указывать явно.
