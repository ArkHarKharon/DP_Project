# Карта модулей

Все модули находятся в `lib/`. Ниже — назначение, ключевые зависимости и ссылка на ReadMe.

## Инфраструктура

| Модуль | Путь | Назначение | ReadMe |
|---|---|---|---|
| BoardPins | `lib/BoardPins` | Алиасы пинов платы, RS485, Vext, флаги `POWER_*` | описан здесь |
| BatteryMonitor | `lib/BatteryMonitor` | Напряжение и заряд батареи (ADC GPIO1) | [ReadMe](../lib/BatteryMonitor/ReadMe.md) |
| AppConfig | `lib/AppConfig` | Секции конфигурации, NVS/LittleFS | [ReadMe](../lib/AppConfig/ReadMe.md) |
| NVSStorage | `lib/NVSStorage` | Обёртка над `Preferences` | [ReadMe](../lib/NVSStorage/ReadMe.md) |
| TimeSync | `lib/TimeSync` | Часы реального времени: SNTP по Wi-Fi + установка от клиента (`POST /api/system/time`), RTC на плате нет | описан здесь |
| OtaManager | `lib/OtaManager` | OTA: HTTP-загрузка образа (прошивка/ФС) и ArduinoOTA (espota) | [ReadMe](../lib/OtaManager/ReadMe.md) |
| FlashDebug | `lib/FlashDebug` | Дамп Flash, CRC32-отпечаток (заготовка, не подключён) | [ReadMe](../lib/FlashDebug/ReadMe.md) |

## Сеть и HTTP

| Модуль | Путь | Назначение | ReadMe |
|---|---|---|---|
| WiFiManager | `lib/WiFiManager` | STA/AP, переподключение, AP watchdog | [ReadMe](../lib/WiFiManager/ReadMe.md) |
| HttpServer | `lib/HttpServer` | `AsyncWebServer`, SPA, регистрация API | [ReadMe](../lib/HttpServer/ReadMe.md) |

## API

| Модуль | Namespace | Маршруты | Документация |
|---|---|---|---|
| OtaAPI | `OtaAPI` | `/api/system/ota` | [api.md](api.md) §6 |
| SystemAPI | `SystemAPI` | `/api/system/*`, `/api/config` | [api.md](api.md) |
| ObjectsAPI | `ObjectsAPI` | `/api/nocode/*` | [api.md](api.md) |
| TransportAPI | `TransportAPI` | `/api/transport/send` | [api.md](api.md) |
| TestingAPI | `TestingAPI` | `/api/testing/*` | [api.md](api.md) |
| TelemetryAPI | `TelemetryAPI` | `/api/telemetry/*` | [api.md](api.md) §7 |

## Объектная модель

| Модуль | Назначение | ReadMe |
|---|---|---|
| DeviceObjects | `AbstractDeviceObject`, `ObjectRegistry`, `RelayObject`, `VarFloatObject`, `VarBoolObject`, `Bh1750Object` | описан здесь |
| ObjectManager | Владелец объектов, кэш, моки, CRUD | [ReadMe](../lib/ObjectManager/ReadMe.md) |

### Типы объектов

| Тип | Класс | Поля `config` |
|---|---|---|
| `relay` | `RelayObject` | `pin`, `active_level` (`LOW`/`HIGH`), `initial_state` |
| `var_float` | `VarFloatObject` | `initial`, `unit`, `description` |
| `var_bool` | `VarBoolObject` | `initial`, `description` |
| `bh1750` | `Bh1750Object` | `address` (`35` = `0x23`, `92` = `0x5C`), `unit` |

`bh1750` — датчик освещённости GA302 (`BH1750FVI`) на шине `Wire1` (SDA 4 / SCL 3);
переменная `illuminance`, единица `lx`. Объект read-only: `writable()` = `false`,
`setEnabled()` поддерживается.

Capability-методы `AbstractDeviceObject`: `writable()` — принимает ли объект запись
через `POST /api/nocode/variables/set`; `setEnabled()` — поддерживает ли переключение
флага `enabled`. У `relay`, `var_float`, `var_bool` оба метода возвращают `true`;
у `bh1750` — только `setEnabled()`.
Подробнее — в [extending.md](extending.md).

Регистрация типов — в `src/main.cpp`, функция `registerObjectTypes()`:

```cpp
auto& reg = ObjectRegistry::instance();
reg.registerType("relay", [](JsonObjectConst s) { return (AbstractDeviceObject*)new RelayObject(s); });
reg.registerType("var_float", [](JsonObjectConst s) { return (AbstractDeviceObject*)new VarFloatObject(s); });
reg.registerType("var_bool", [](JsonObjectConst s) { return (AbstractDeviceObject*)new VarBoolObject(s); });
reg.registerType("bh1750", [](JsonObjectConst s) { return (AbstractDeviceObject*)new Bh1750Object(s); });
```

## Телеметрия и транспорт

| Модуль | Назначение | ReadMe |
|---|---|---|
| DevicePayload | Контейнер «ключ → значение», `gSharedPayload` | [ReadMe](../lib/DevicePayload/ReadMe.md) |
| Telemetry | `TelemetryStore`, `TelemetryReader` — JSONL-история в разделе `telemetry` (кольцо по сегментам) | описан в [architecture.md](architecture.md) §13 |
| — | Сквозной поток данных (сбор → снимок → отправка) | [data-pipeline.md](data-pipeline.md) |
| Transports | `ITransport`, `HttpTransport` | описан здесь |

### HttpTransport

- Проверяет доступность: Wi-Fi подключён и `integrations.servers` не пуст.
- Формирует POST на `http(s)://<host>:<port>/api/v1/<token>/telemetry`.
- Поддерживает HTTP и HTTPS (`WiFiClientSecure`, `setInsecure()`).
- Таймаут соединения 10 с, ожидание ответа 5 с.
- Успех — коды 200/201.

## Задачи и интерфейс

| Модуль | Назначение | ReadMe |
|---|---|---|
| RTOSManager | Реестр задач, системные задачи | [ReadMe](../lib/RTOSManager/ReadMe.md) |
| OledManager | SSD1306 128×64 | [ReadMe](../lib/OledManager/ReadMe.md) |
| DeepSleepManager | Глубокий сон и пробуждение (заготовка, не подключён в `src/main.cpp`) | описан здесь |

### DeepSleepManager

- `sleepAfterTx()` — выключает OLED, поднимает `goingToSleep`, отключает Wi-Fi и SPI,
  удерживает GPIO, запускает таймер и вызывает `esp_deep_sleep_start()`.
- `printWakeupReason()` — снимает hold и печатает причину пробуждения.
- Глобальные флаги: `deepSleepON` (по умолчанию `false`), `goingToSleep`, `sleepDurationUS`
  (по умолчанию 60 с).

## Полный список каталогов `lib/`

`API`, `AppConfig`, `BoardPins`, `DeepSleepManager`, `DeviceObjects`, `DevicePayload`,
`FlashDebug`, `HttpServer`, `NVSStorage`, `ObjectManager`, `OledManager`, `OtaManager`,
`RTOSManager`, `Telemetry`, `TimeSync`, `Transports`, `WiFiManager`.
