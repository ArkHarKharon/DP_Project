# Конфигурация

## 1. Где что хранится

| Данные | Хранилище | Путь/ключ |
|---|---|---|
| Секции `device`, `wifi`, `timeouts`, `integrations`, `hardware` | NVS | пространство `config`, ключ = имя секции |
| Объекты | LittleFS | `/config/objects.json` |
| Версия сборки | LittleFS | `/config/version.json` |
| Подмена телеметрии | LittleFS | `/config/overridedPayload.json` |

- `AppConfig` по умолчанию читает и пишет NVS. Утилиты `loadJSON`/`saveJSON` поддерживают
  файловый режим (`NVS=false`), но текущие `load()`/`save()` его не используют.
- NVS переживает форматирование LittleFS; объекты и статика — нет.
- Полный сброс: стереть flash и прошить FW+FS заново.

## 2. Секции AppConfig

### device

```json
{
  "deviceName": "DP_Project",
  "sendPayloadMode": 0,
  "isOverridePayloadMode": false
}
```

- `sendPayloadMode`: 0 = HTTP.
- `isOverridePayloadMode`: флаг режима подмены телеметрии. При `true`
  `objectReadTask` берёт данные из `/config/overridedPayload.json` через
  `getOverridedPayload()`; при отсутствии или пустоте файла — fallback на живые
  данные. См. [data-pipeline.md](data-pipeline.md), раздел 5.

### wifi

```json
{
  "ssid": "",
  "password": "",
  "apSsid": "DP_Project-AP",
  "apPassword": "12345678"
}
```

- Если `ssid` пуст — устройство сразу поднимает AP.
- `POST /api/config?section=wifi` принимает `ssid`, `password`, `apPassword`;
  поле `apSsid` текущей реализацией не применяется.

### timeouts

```json
{
  "objectsReadTimeoutMs": 15000,
  "wiFiTxIntervalMs": 30000
}
```

### integrations

```json
{
  "servers": [
    { "url": "http://192.168.1.100:8080", "token": "device-token" }
  ]
}
```

- `HttpTransport` отправляет POST на `/api/v1/<token>/telemetry` по адресу из `url`.

### hardware

```json
{
  "rs485": {
    "tx": 47, "rx": 48, "de": 45, "re": 46,
    "uart": 2, "baud": 9600, "auto_tx": false
  }
}
```

## 3. objects.json

Формат — массив объектов. Общие поля:

| Поле | Тип | Обязательно | Описание |
|---|---|---|---|
| `id` | string | да | Уникальный идентификатор |
| `name` | string | да | Отображаемое имя |
| `type` | string | да | Тип, зарегистрированный в `ObjectRegistry` |
| `variable` | string | да | Имя переменной для API и телеметрии |
| `enabled` | bool | нет (по умолчанию `true`) | Участвует ли объект в опросе. Меняется в рантайме через `POST /api/nocode/objects/enable` |
| `config` | object | зависит от типа | Параметры объекта |

### relay

```json
{
  "id": "relay1",
  "name": "Test Relay",
  "type": "relay",
  "variable": "relay1",
  "enabled": true,
  "config": { "pin": 5, "active_level": "LOW", "initial_state": false }
}
```

> Пин должен быть доступен в variant `heltec_V4`: GPIO 25 на этой плате недоступен,
> в примере используется GPIO 5 — сверьте с фактической распайкой.

### var_float

```json
{
  "id": "temp1",
  "name": "Test Sensor",
  "type": "var_float",
  "variable": "temperature",
  "enabled": true,
  "config": { "initial": 25.0, "unit": "C", "description": "Example float variable" }
}
```

### var_bool

```json
{
  "id": "flag1",
  "name": "Flag",
  "type": "var_bool",
  "variable": "flag",
  "enabled": true,
  "config": { "initial": false, "description": "Example bool variable" }
}
```

- Файл загружается `ObjectManager::loadFromLittleFS()` при старте.
- Изменения — через `/api/nocode/objects/replace`, `/api/nocode/objects/delete`
  или редактирование файла с последующей перезагрузкой.
- При неизвестном типе `ObjectRegistry` пишет в Serial «тип не зарегистрирован».

## 4. version.json

```json
{ "version": "23.10.2026.15.01" }
```

- Формат `DD.MM.YYYY.HH.MM`.
- Обновляется Vite-плагином при `npm run build`.
- Используется `scripts/copy_bins.py` для имён `Device_FW_<version>.bin` и `Device_FS_<version>.bin`.

## 5. overridedPayload.json

- JSON-объект или массив. `DevicePayload::getOverridedPayload()` превращает его в набор «ключ → значение».
- Активируется флагом `device.isOverridePayloadMode` через Testing API;
  изменение флага или файла вызывает `RTOSManager::requestDataUpdate()`, поэтому
  применяется без перезагрузки.
- Предназначен для отладки без реальных датчиков.

## 6. Изменение конфигурации

### Через API

```bash
curl "http://192.168.4.1/api/config?section=device"
curl -X POST "http://192.168.4.1/api/config?section=device" \
  -H "Content-Type: application/json" \
  -d '{"deviceName":"MyDevice","sendPayloadMode":0}'
```

### Через веб-интерфейс

Вкладки Wi-Fi, Задержки, Интеграции, Объекты, Общее, Переменные, Пример.

### Через файлы

`objects.json` можно заменить в `data/config/` и загрузить `pio run --target uploadfs`.
Для секций NVS файлового импорта нет — используйте API или NVS.

## 7. Сброс

- Стереть flash: `pio run --target erase`, затем прошить FW и FS.
- Это удалит NVS и LittleFS; после старта создадутся значения по умолчанию,
  объекты восстановятся из `data/config/objects.json`.
