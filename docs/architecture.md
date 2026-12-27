# Архитектура шаблона

## 1. Общая схема

```text
┌────────────────────────── Frontend (Vite + Vanilla JS) ──────────────────────────┐
│  index.html / bundle.js / style.css  →  HTTP API (/api/...)                      │
└───────────────────────────────────────┬──────────────────────────────────────────┘
                                        │ Wi-Fi / HTTP
┌───────────────────────────────────────▼──────────────────────────────────────────┐
│                          ESP32 Firmware (Arduino + FreeRTOS)                     │
│                                                                                  │
│  setup(): BoardPins → OLED → LittleFS → AppConfig → ObjectRegistry               │
│           → ObjectManager → WiFiManager → HttpServer → RTOS tasks                │
│                                                                                  │
│  core 0: httpTelemetryTask, netCheckTask                                         │
│  core 1: objectReadTask, oledTask                                                 │
│                                                                                  │
│  ObjectManager → DevicePayload (gSharedPayload + mutex) → HttpTransport → HTTP   │
└──────────────────────────────────────────────────────────────────────────────────┘
```

## 2. Порядок загрузки (`src/main.cpp`)

| Шаг | Действие |
|---|---|
| 1 | `delay(500)`, `Serial.begin(115200)` |
| 2 | `setCpuFrequencyMhz(POWER_CPU_FREQ_MHZ)` — 80 МГц (энергосбережение) |
| 3 | Настройка `BOOT_KEY` (вход, подтяжка) и `LED_BUILTIN` (выход) |
| 4 | Создание `gPayloadMutex`, `gWifiSendTrigger` и `gObjectReadTrigger` |
| 5 | `Wire1.begin(WIRE1_SDA, WIRE1_SCL)` — шина датчиков |
| 6 | `OledManager::init()` + `displayMcuInit()`, `BatteryMonitor::begin()` |
| 7 | `LittleFS.begin(true)` — монтирование файловой системы |
| 8 | `AppConfig::loadAll()` — загрузка секций из NVS |
| 9 | `OtaManager::begin()` — настройка ArduinoOTA (hostname, пароль, колбэки) |
| 10 | `registerObjectTypes()` — `relay`, `var_float`, `var_bool`, `bh1750` |
| 11 | `ObjectManager::loadFromLittleFS()` + `initAll()` |
| 12 | `WiFiManager::begin()` — STA или AP (с Wi-Fi modem sleep) |
| 13 | `HttpServer::begin()` — маршруты и запуск (включая `OtaAPI`) |
| 14 | `rtosManager.addTask(...)` — пять задач, включая `otaTask` |
| 15 | Вывод `Setup OK` и свободной кучи |

`loop()` пуст: вся работа выполняется в задачах FreeRTOS.

## 3. Модули

| Слой | Модули |
|---|---|
| Инфраструктура | `BoardPins`, `AppConfig`, `NVSStorage`, `TimeSync`, `FlashDebug` (заготовка, не подключён) |
| Сеть | `WiFiManager`, `HttpServer` |
| API | `OtaAPI`, `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI`, `TelemetryAPI` |
| История измерений | `Telemetry` (`TelemetryStore`, `TelemetryReader`) — JSONL-кольцо в разделе `telemetry` |
| OTA | `OtaManager` (HTTP-загрузка образа и ArduinoOTA/espota) |
| Объектная модель | `DeviceObjects` (`AbstractDeviceObject`, `ObjectRegistry`, `RelayObject`, `VarFloatObject`, `VarBoolObject`, `Bh1750Object`), `ObjectManager` |
| Телеметрия | `DevicePayload`, `Transports` (`ITransport`, `HttpTransport`) |
| Задачи и интерфейс | `RTOSManager`, `OledManager`, `DeepSleepManager` (заготовка, не подключён в `src/main.cpp`) |

Подробная карта — в [modules.md](modules.md).

## 4. Модель задач

| Задача | Ядро | Приоритет | Стек | Поведение |
|---|---|---|---|---|
| `objectReadTask` | 1 | 2 | 4096 | Собирает значения объектов в `gSharedPayload`; при изменении числа объектов делает полный снимок, иначе — быстрое обновление. Watchdog: перезагрузка при свободной куче < 20 000 байт. |
| `oledTask` | 1 | 1 | 4096 | Обновляет OLED каждые 50 мс; ротация страниц: системный статус и по одной переменной `ObjectManager` каждые 5 с. Нажатие `BOOT_KEY` (PRG) запускает ровно один цикл страниц с системной, после чего экран гаснет (`startOneCycle()`); удержание дольше 0,8 с показывает IP/SSID или параметры AP; по бездействию дольше `timeouts.displayOffTimeoutMs` экран гаснет и кадры не рисуются. |
| `httpTelemetryTask` | 0 | 2 | 4096 | Ждёт `gWifiSendTrigger` с таймаутом `wiFiTxIntervalMs` или выдерживает интервал; отправляет непустой снимок через `HttpTransport`. |
| `netCheckTask` | 0 | 0 | 4096 | Каждые 30 с вызывает `WiFiManager::checkAndReconnect()`. |
| `otaTask` | 0 | 1 | 6144 | Каждые 20 мс `OtaManager::handle()`: при первом `WL_CONNECTED` поднимает ArduinoOTA (espota, UDP 3232), далее `handle()`; на время передачи прошивки блокируется внутри `_runUpdate()`. HTTP-OTA идёт через async-сервер и этой задачи не касается. |
| `telemetryTask` | 1 | 1 | 4096 | История измерений: первая точка через 10 с после старта (BatteryMonitor набирает окно), далее раз в `telemetry.intervalMs` (по умолчанию 120 000 мс) пишет строку JSONL в раздел `telemetry` (`TelemetryStore::append`). Значения — из `gSharedPayload` под `gPayloadMutex` и `BatteryMonitor`; нет данных → `null`. Выключено (`telemetry.enabled = false`) — не пишет. |

## 5. Поток данных

```text
Объекты (RelayObject, VarFloatObject, VarBoolObject, Bh1750Object)
        │ readValues()
        ▼
ObjectManager: _floatValues / _boolValues / _validFlags (mutex)
        │ toPayload() / updatePayload()
        ▼
DevicePayload snapshot
        │ под gPayloadMutex
        ▼
gSharedPayload ──► httpTelemetryTask ──► HttpTransport ──► POST /api/v1/<token>/telemetry
        │
        └──► TransportAPI (ручная отправка)
```

- `ObjectManager` обновляет кэш при `readAll()`/`flushValuesToCache()`.
- `objectReadTask` вызывает `readAll()` каждый цикл и по триггеру `gObjectReadTrigger`,
собирает снимок (`toPayload()`/`updatePayload()` либо `getOverridedPayload()` при
включённом режиме подмены), копирует его в `gSharedPayload` под мьютексом и
выставляет `gWifiSendTrigger`.
- `HttpTransport` сериализует payload в JSON и отправляет на каждый сервер из `AppConfig::integrations.servers`.
- Ручная отправка доступна через `POST /api/transport/send`.

Детальное описание этапов, моков и текущих ограничений — в [data-pipeline.md](data-pipeline.md).

## 6. HTTP-слой

- `HttpServer` владеет единственным `AsyncWebServer` на порту 80.
- Порядок регистрации: `OtaAPI` → `SystemAPI` → `ObjectsAPI` → `TransportAPI` → `TestingAPI` → `TelemetryAPI`.
- Статика отдаётся из LittleFS; при наличии `.gz`-файла используется сжатая версия.
- Все GET вне `/api/` возвращают `index.html` (SPA fallback).
- Неизвестные `/api/*` возвращают JSON 404.
- `begin()` защищён флагом `_started`, поэтому повторный вызов безопасен.

## 7. Хранение и конфигурация

| Данные | Хранилище |
|---|---|
| Секции конфигурации (`device`, `wifi`, `timeouts`, `telemetry`, `integrations`, `hardware`) | NVS, пространство `config` |
| Объекты | LittleFS, `/config/objects.json` |
| Версия сборки | LittleFS, `/config/version.json` |
| Подмена телеметрии | LittleFS, `/config/overridedPayload.json` |
| История измерений | Отдельный раздел LittleFS `telemetry` (точка монтирования `/tel`), файлы `/seg_00001.jsonl` … |
| Веб-ассеты | LittleFS (раздел `spiffs`): `index.html`, `bundle.js`, `style.css` (+ `.gz`) |

- `AppConfig::loadAll()` загружает секции из NVS; при отсутствии ключей создаёт значения по умолчанию.
- `ObjectManager::loadFromLittleFS()` читает массив объектов и создаёт их через `ObjectRegistry`.
- NVS и LittleFS дополняют друг друга: NVS хранит настройки, LittleFS — объекты и статику.
- Таблица разделов — своя: `partitions/heltec_v4_16mb.csv` (`board_build.partitions`
  в `platformio.ini`): `app0`/`app1` по 2 МБ, `telemetry` 9.875 МБ, `spiffs` 2 МБ,
  `coredump` 64 КБ; `nvs`/`otadata`/`coredump` — на смещениях `default_16MB.csv`.
  `telemetry` и `spiffs` имеют один подтип (0x82), поэтому: в таблице `telemetry`
  идёт **раньше** `spiffs` (PlatformIO берёт последний раздел ФС для `buildfs`), а
  `OtaManager` для `U_SPIFFS` передаёт явную метку `"spiffs"`.
- Смена таблицы разделов по OTA не применяется — нужна прошивка по USB.

## 8. Синхронизация и память

- `gPayloadMutex` защищает `gSharedPayload` (создаётся в `main.cpp`).
- `ObjectManager` использует собственный мьютекс `_mutex` для кэша и вектора объектов.
- `gWifiSendTrigger` — бинарный семафор для внеочередной отправки телеметрии;
  выставляется в `objectReadTask` (`requestSend()`) только при изменении payload
  или явном API-запросе, чтобы не подменять периодический интервал.
- `gObjectReadTrigger` — бинарный семафор немедленного цикла `objectReadTask`;
  выставляется `RTOSManager::requestDataUpdate()` из API при изменении данных,
  моков или режима подмены.
- `goingToSleep` — флаг, переводящий задачи в ожидание перед глубоким сном.
- Watchdog в `objectReadTask` перезагружает устройство при свободной куче < 20 000 байт.
- `updatePayload()` и `update()` переиспользуют строки, чтобы снизить фрагментацию кучи.

## 9. Точки расширения

| Что добавить | Куда |
|---|---|
| Новый тип объекта | Наследник `AbstractDeviceObject` + регистрация в `registerObjectTypes()` |
| Новый API-модуль | Namespace с `registerRoutes()` + вызов в `HttpServer::begin()` |
| Новый транспорт | Реализация `ITransport` + задача отправки |
| Новая секция конфигурации | Структура с `FILE`/`NVS_KEY` + обработка в `SystemAPI` |
| Новая вкладка frontend | `frontend/src/` + сборка `npm run build` |

Подробные инструкции — в [extending.md](extending.md).

## 10. Ограничения каркаса

- Нет автоматических тестов.
- Секция `objects` не входит в `AppConfig`; объекты управляются отдельно.
- Реализован только HTTP-транспорт.
- Код LoRa/LoRaWAN не реализован: build-флаги региона EU868 заданы, но радио
  (`SX1262`, `RadioLib`) в проекте не используется.
- Сборка привязана к плате `heltec_wifi_lora_32_V4` и региону EU868.

## 11. Энергосбережение

Устройство остаётся постоянно онлайн (Wi-Fi + HTTP API), поэтому глубокий сон
(`DeepSleepManager`, заготовка) не используется. Потребление снижают меры,
включённые по умолчанию:

| Мера | Где | Управление |
|---|---|---|
| Wi-Fi modem sleep (`WIFI_PS_MIN_MODEM` по умолчанию) | `WiFiManager::begin()` + `connectSTA()` (`setSleep` после `WiFi.mode`) | `POWER_WIFI_MODEM_SLEEP=0` отключает; `POWER_WIFI_PS_MODE`: 1 = MIN_MODEM, 2 = MAX_MODEM (сон до DTIM), 0 = NONE |
| CPU 80 МГц вместо 240 | `setup()` — `setCpuFrequencyMhz()` | build-флаг `POWER_CPU_FREQ_MHZ=240` возвращает 240 (0 — не трогать) |
| Авто-выключение OLED по бездействию | `OledManager::updateDisplay()` → `sleepDisplay()` | конфиг `timeouts.displayOffTimeoutMs` (0 — экран горит всегда), будит нажатие `BOOT_KEY`; PRG запускает один цикл страниц (`startOneCycle()`) и гасит экран после последней |
| LoRa FEM выключен (GC1109 / KCT8103L) | `setup()` — GPIO7/2/46 = `LOW` (EN LDO, CSD, CPS) | build-флаг `POWER_LORA_FEM_OFF=0` отключает; пины — `LORA_FEM_PIN_*` |

- Флаги `POWER_*` определены в `lib/BoardPins/include/BoardPins.hpp` (значения по
  умолчанию) и продублированы в `platformio.ini` (`build_flags`).
- `POWER_WIFI_PS_MODE` (0/1/2 = `NONE` / `MIN_MODEM` / `MAX_MODEM`) применяется в
  `WiFiManager::connectSTA()` **после** `WiFi.mode(WIFI_STA)` — до этого
  `WiFi.setSleep(wifi_ps_type_t)` в arduino-esp32 2.0.17 ничего не делает.
  `MAX_MODEM` просыпается только на DTIM-маяки (экономнее, если DTIM > 1).
- Цена modem sleep — задержка отклика Wi-Fi +50…100 мс (для опроса датчиков и
  веб-интерфейса некритично). `WiFi.setSleep(false)` (прежнее поведение)
  возвращает максимальную отзывчивость и максимальный ток.
- Экран в погашенном состоянии не потребляет ни свечения, ни I²C-кадров; замер
  батареи при этом продолжается.
- LoRa FEM: прошивка радио не использует, но управляющие пины FEM после сброса
  плавают (замер 2026-12-21: GPIO7 = 2.13 В — выше порога EN LDO, МШУ мог быть
  запитан), поэтому `setup()` явно снимает питание и уводит чип в shutdown.

## 12. OTA (обновление по сети)

Прошивка и файловая система обновляются без USB. Таблица разделов —
`partitions/heltec_v4_16mb.csv`, она OTA-совместима: `otadata` (0xe000),
`app0` (0x10000, 2 МБ), `app1` (0x210000, 2 МБ), `telemetry` (0x410000, 9.875 МБ),
`spiffs` (0xdf0000, 2 МБ; сюда пишется `littlefs.bin`).

| Транспорт | Что обновляет | Как запустить |
|---|---|---|
| HTTP (`OtaAPI` + `OtaManager`) | прошивка (`target=fw`) и ФС (`target=fs`) | вкладка «Обновление» в веб-интерфейсе или `POST /api/system/ota?target=fw\|fs` (см. `api.md` §6) |
| ArduinoOTA (espota, UDP 3232) | только прошивка | `pio run -e heltec_wifi_lora_32_V4_ota -t upload` (среда в `platformio.ini`) |

- **Потоковая запись.** Тело HTTP-запроса приходит чанками в `onBody`
  (`ESPAsyncWebServer`), и каждый чанк сразу уходит в `Update.write()` — в куче
  образ не буферизуется (прошивка ≈ 1.1 МБ, ФС ≈ 3.5 МБ).
  `target=fw` → `Update.begin(size, U_FLASH)` (следующий OTA-раздел),
  `target=fs` → `Update.begin(size, U_SPIFFS, -1, LOW, "spiffs")` — метка
  обязательна: подтип `spiffs` (0x82) есть и у раздела `telemetry`, а без метки
  `U_SPIFFS` берёт первый по адресу.
- **Прогресс.** `OtaManager` выставляет `OledManager::setOtaProgress()`; пока
  прогресс активен, `updateDisplay()` рисует только кадр `FOTA/SOTA` + процент
  (`displayOTAPercent`), ротация и авто-выключение экрана отключены. В Serial —
  `[OTA] HTTP: старт …`, `[OTA] запись завершена …`, `[OTA] ошибка …`.
- **Перезагрузка.** После успеха ответ `200` уходит в сокет, затем одноразовая
  задача `otaRestart` (≈0.7 с) вызывает `ESP.restart()`. ArduinoOTA перезагружает
  плату сам после `Update.end()`.
- **Подтверждение образа.** В arduino-esp32 включён
  `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`: образ после OTA стартует в состоянии
  `PENDING_VERIFY`, а `initArduino()` при старте сам вызывает
  `esp_ota_mark_app_valid_cancel_rollback()` (дефолтная `verifyOta()` возвращает
  `true`). Отдельного кода подтверждения не требуется; авто-откат по
  неработоспособности возможен только через свою `verifyOta()` — не реализовано.
- **Доступ.** `device.otaPassword` (NVS, секция `device`; поле «Пароль OTA» на
  вкладке «Общее»): пусто — OTA открыта для всех в локальной сети; задан — HTTP
  требует `X-OTA-Token`, ArduinoOTA — `--auth` (`upload_flags` в OTA-среде).
  Остальные маршруты API по-прежнему без аутентификации (открытый вопрос).
- **Что не входит:** обновление по внешнему URL (pull), подпись образа, массовое
  обновление, откат по неработоспособности.

## 13. История измерений (раздел `telemetry`)

Отдельный раздел LittleFS (9.875 МБ) — чтобы обновление ФС по OTA (`target=fs`) не
стирало историю: `U_SPIFFS` пишет только раздел `spiffs`.

| Что | Значение |
|---|---|
| Раздел / метка | `telemetry` (подтип `spiffs`, 0x82) |
| Точка монтирования | `/tel` — собственный экземпляр `fs::LittleFSFS`; глобальный `LittleFS` остаётся на `spiffs` |
| Формат | JSONL, строка на снимок: `{"up":…,"boot":…,"epoch":…,"co2":…,"temp":…,"rh":…,"lux":…,"mv":…}` |
| Файлы | `/seg_00001.jsonl` … (ротация по `SEGMENT_BYTES` = 512 КБ ≈ 9.6 суток при периоде 2 мин) |
| Кольцо | при превышении `telemetry.maxBytes` (по умолчанию 2 МБ ≈ 38 суток) удаляется самый старый сегмент |
| Период | `telemetry.intervalMs` (по умолчанию 120 000 мс); `telemetry.enabled` — вкл/выкл |
| Метаданные | не хранятся: при старте `begin()` перечитывает каталог (имена, размеры, число строк) |
| Счётчик загрузок | NVS, namespace `telemetry`, ключ `boot` (+1 на старте) |
| API | `GET /api/telemetry/info`, `GET /api/telemetry?tail=N\|all=1`, `POST /api/telemetry/clear` |

- Запись — `TelemetryStore::append()` из `telemetryTask`: `open("a")` + `print(line)`
  + `close()` на каждую точку (720 записей/сутки; при просадке питания теряется
  максимум последняя строка).
- Мьютекс `_mtx` в `TelemetryStore` защищает список сегментов и счётчики: пишет
  задача, читают и чистят обработчики HTTP.
- Чтение — `TelemetryReader` (chunked-ответ): идёт по сегментам от старых к новым,
  пропускает `skip` строк и отдаёт не больше `limit`.
- `TelemetryStore::begin()` вызывается в `setup()` после `LittleFS.begin()` и
  `AppConfig::loadAll()`; `telemetryTask` добавляется в `RTOSManager` последней.
- Терять историю могут: `POST /api/telemetry/clear`, форматирование раздела
  (`formatOnFail` при сбое монтирования), перепрошивка раздела по USB.
- Время в записи — `up` (uptime), `boot` и `epoch` (UTC-секунды, 0.4.16; `null`,
  если часы не синхронизированы). Абсолютное время даёт `TimeSync`: SNTP
  (`configTime`, серверы `pool.ntp.org`/`time.google.com`/`time.cloudflare.com`,
  ресинк раз в час) когда есть интернет, либо клиент через `POST /api/system/time`
  (`settimeofday`), если сети без интернета. RTC на плате нет — после снятия
  питания время теряется и восстанавливается следующей синхронизацией; системные
  часы платы в UTC, локальное время считает клиент. UI при загрузке, увидев
  `time.synced = false`, отправляет время браузера.
- `LittleFS`/`dir.openNextFile()` отдаёт имена **без ведущего `/`** — `TelemetryStore`
  нормализует путь, иначе `open()`/`remove()` у `FSImpl` склеивают точку
  монтирования с именем и файл не находится (проверено на устройстве).

### Как перейти на таблицу с `telemetry`

1. `pio run -e heltec_wifi_lora_32_V4` и `-t buildfs` → `partitions.bin`,
   `bootloader.bin`, `firmware.bin`, `littlefs.bin` (2 МБ).
2. USB: `-t upload` (загрузчик + таблица + прошивка), затем `-t uploadfs`
   (ФС на новое смещение `0xdf0000`).
3. `nvs` не трогается — конфиг сохраняется; `telemetry` отформатируется при первом
   монтировании; `otadata` переинициализируется (старт с `app0`).
4. Дальше — OTA прошивки и ФС как обычно.
