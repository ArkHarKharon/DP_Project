# Модуль AppConfig

## Назначение

**AppConfig** — центральное хранилище конфигурации устройства.
Агрегирует настройки в виде независимых секций. По умолчанию каждая секция
сохраняется в NVS (пространство `config`) как JSON-строка; утилиты модуля также
умеют работать с отдельными JSON-файлами LittleFS, но текущие `load()`/`save()`
используют режим NVS.

---

## Состав

### Класс `AppConfig` (синглтон)

Поля-секции:

```cpp
TimeOutsConfig     timeouts;
DeviceConfig       device;
WiFiConfig         wifi;
IntegrationsConfig integrations;
HardwareConfig     hardware;
```

Методы:

| Метод | Описание |
|---|---|
| `instance()` | Доступ к единственному экземпляру. |
| `loadAll()` | Загружает все секции (вызывать после `LittleFS.begin()`). |
| `ensureConfigDir()` | Создаёт каталог `/config` в LittleFS (для файлового режима). |
| `loadJSON(nvs_key, path, doc, NVS)` | Читает секцию из NVS (`NVS=true`) или файла (`NVS=false`). |
| `saveJSON(nvs_key, path, doc, NVS)` | Сохраняет секцию в NVS или файл. |

### Секции конфигурации

| Секция | NVS-ключ | Резервный файл | Поля |
|---|---|---|---|
| `device` | `device` | `/config/device.json` | `deviceName`, `sendPayloadMode`, `isOverridePayloadMode` |
| `wifi` | `wifi` | `/config/wifi.json` | `ssid`, `password`, `apSsid`, `apPassword` |
| `timeouts` | `timeouts` | `/config/timeouts.json` | `objectsReadTimeoutMs`, `wiFiTxIntervalMs` |
| `integrations` | `integrations` | `/config/integrations.json` | массив `servers[]` с полями `url`, `token` |
| `hardware` | `hardware` | `/config/hardware.json` | параметры RS485: `tx`, `rx`, `de`, `re`, `uart`, `baud`, `auto_tx` |

Значения по умолчанию:

- `deviceName = "DP_Project"`, `sendPayloadMode = HTTP`.
- `objectsReadTimeoutMs = 15000`, `wiFiTxIntervalMs = 30000`.
- `apSsid = "DP_Project-AP"`, `apPassword = "12345678"`.
- RS485: TX 47, RX 48, DE 45, RE 46, UART 2, 9600 бод, `auto_tx = false`.

---

## Взаимодействие с API

Модуль не регистрирует собственные маршруты, но обслуживает:

- `GET /api/config?section=<section>` — вернуть JSON секции.
- `POST /api/config?section=<section>` — применить и сохранить JSON секции.

Допустимые значения `section`: `wifi`, `device`, `timeouts`, `integrations`, `hardware`.

---

## Зависимости

- `ArduinoJson`
- `LittleFS`
- `NVSStorage`

---

## Примечания

- При первом запуске отсутствующие секции создаются со значениями по умолчанию и сохраняются в NVS.
- Порядок загрузки в `loadAll()`: `timeouts`, `device`, `wifi`, `integrations`, `hardware`.
- `FILE` в каждой секции — путь для файлового режима; текущие вызовы `load()`/`save()`
  передают `NVS=true`, поэтому JSON-файлы в `/config/` не создаются автоматически.
- Добавление новой секции требует структуры с `FILE`/`NVS_KEY` и методами `load()`/`save()`,
  а также обработки в `SystemAPI`.
- Секции `objects` в `AppConfig` нет: объекты хранятся отдельно в `ObjectManager`.
