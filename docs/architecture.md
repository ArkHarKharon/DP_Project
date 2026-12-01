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
| 2 | Настройка `BOOT_KEY` (вход, подтяжка) и `LED_BUILTIN` (выход) |
| 3 | Создание `gPayloadMutex`, `gWifiSendTrigger` и `gObjectReadTrigger` |
| 4 | `Wire1.begin(WIRE1_SDA, WIRE1_SCL)` — шина датчиков |
| 5 | `OledManager::init()` + `displayMcuInit()`, `BatteryMonitor::begin()` |
| 6 | `LittleFS.begin(true)` — монтирование файловой системы |
| 7 | `AppConfig::loadAll()` — загрузка секций из NVS |
| 8 | `registerObjectTypes()` — `relay`, `var_float`, `var_bool`, `bh1750` |
| 9 | `ObjectManager::loadFromLittleFS()` + `initAll()` |
| 10 | `WiFiManager::begin()` — STA или AP |
| 11 | `HttpServer::begin()` — маршруты и запуск |
| 12 | `rtosManager.addTask(...)` — четыре задачи |
| 13 | Вывод `Setup OK` и свободной кучи |

`loop()` пуст: вся работа выполняется в задачах FreeRTOS.

## 3. Модули

| Слой | Модули |
|---|---|
| Инфраструктура | `BoardPins`, `AppConfig`, `NVSStorage`, `FlashDebug` (заготовка, не подключён) |
| Сеть | `WiFiManager`, `HttpServer` |
| API | `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI` |
| Объектная модель | `DeviceObjects` (`AbstractDeviceObject`, `ObjectRegistry`, `RelayObject`, `VarFloatObject`, `VarBoolObject`, `Bh1750Object`), `ObjectManager` |
| Телеметрия | `DevicePayload`, `Transports` (`ITransport`, `HttpTransport`) |
| Задачи и интерфейс | `RTOSManager`, `OledManager`, `DeepSleepManager` (заготовка, не подключён в `src/main.cpp`) |

Подробная карта — в [modules.md](modules.md).

## 4. Модель задач

| Задача | Ядро | Приоритет | Стек | Поведение |
|---|---|---|---|---|
| `objectReadTask` | 1 | 2 | 4096 | Собирает значения объектов в `gSharedPayload`; при изменении числа объектов делает полный снимок, иначе — быстрое обновление. Watchdog: перезагрузка при свободной куче < 20 000 байт. |
| `oledTask` | 1 | 1 | 4096 | Обновляет OLED каждые 50 мс; ротация страниц: системный статус и по одной переменной `ObjectManager` каждые 5 с; при удержании `BOOT_KEY` показывает IP/SSID или параметры AP. |
| `httpTelemetryTask` | 0 | 2 | 4096 | Ждёт `gWifiSendTrigger` с таймаутом `wiFiTxIntervalMs` или выдерживает интервал; отправляет непустой снимок через `HttpTransport`. |
| `netCheckTask` | 0 | 0 | 4096 | Каждые 30 с вызывает `WiFiManager::checkAndReconnect()`. |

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
- Порядок регистрации: `SystemAPI` → `ObjectsAPI` → `TransportAPI` → `TestingAPI`.
- Статика отдаётся из LittleFS; при наличии `.gz`-файла используется сжатая версия.
- Все GET вне `/api/` возвращают `index.html` (SPA fallback).
- Неизвестные `/api/*` возвращают JSON 404.
- `begin()` защищён флагом `_started`, поэтому повторный вызов безопасен.

## 7. Хранение и конфигурация

| Данные | Хранилище |
|---|---|
| Секции конфигурации (`device`, `wifi`, `timeouts`, `integrations`, `hardware`) | NVS, пространство `config` |
| Объекты | LittleFS, `/config/objects.json` |
| Версия сборки | LittleFS, `/config/version.json` |
| Подмена телеметрии | LittleFS, `/config/overridedPayload.json` |
| Веб-ассеты | LittleFS: `index.html`, `bundle.js`, `style.css` (+ `.gz`) |

- `AppConfig::loadAll()` загружает секции из NVS; при отсутствии ключей создаёт значения по умолчанию.
- `ObjectManager::loadFromLittleFS()` читает массив объектов и создаёт их через `ObjectRegistry`.
- NVS и LittleFS дополняют друг друга: NVS хранит настройки, LittleFS — объекты и статику.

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
