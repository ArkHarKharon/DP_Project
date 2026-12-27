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
  "isOverridePayloadMode": false,
  "otaPassword": ""
}
```

- `sendPayloadMode`: 0 = HTTP.
- `isOverridePayloadMode`: флаг режима подмены телеметрии. При `true`
  `objectReadTask` берёт данные из `/config/overridedPayload.json` через
  `getOverridedPayload()`; при отсутствии или пустоте файла — fallback на живые
  данные. См. [data-pipeline.md](data-pipeline.md), раздел 5.
- `otaPassword`: пароль OTA. Пусто — обновление по сети (`POST /api/system/ota`,
  ArduinoOTA) без пароля. Задан — HTTP требует заголовок `X-OTA-Token`, а
  ArduinoOTA — `--auth=<пароль>` (`upload_flags` в OTA-среде `platformio.ini`).
  Поле «Пароль OTA» на вкладке «Общее»; ArduinoOTA читает пароль один раз при
  `OtaManager::begin()` в `setup()`, поэтому после смены пароля — перезагрузка.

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
  "wiFiTxIntervalMs": 30000,
  "displayOffTimeoutMs": 30000
}
```

- `displayOffTimeoutMs` — авто-выключение OLED по бездействию (энергосбережение),
  мс. `0` — экран горит всегда. Будит нажатие `BOOT_KEY` (PRG): короткое нажатие
  показывает один цикл страниц (системная → переменные) и выключает экран; при
  `0` экран после цикла не гаснет и возвращается обычная ротация. Если ключа в
  сохранённом конфиге нет, применяется значение по умолчанию `30000`.
  Поле редактируется во вкладке «Задержки» веб-интерфейса.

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

> Поставляемый `data/config/objects.json` теперь содержит только `light1` (`bh1750`):
> тестовые `relay1` («Test Relay», GPIO 5) и `temp1` (`temperature`) из шаблона
> убраны в 0.4.9. Примеры ниже — форматы для добавления своих объектов через UI
> («Переменные» → «Добавить переменную») или `POST /api/nocode/objects/add`.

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
> **Важно для V4.3:** GPIO 5 занят управлением FEM (`KCT8103L_PA_CTX`), GPIO 2 —
> `CSD`, GPIO 46 — режим PA, GPIO 7 — питание FEM (см. variant Meshtastic
> `heltec_v4`). Если радио планируется использовать, реле лучше перенести на
> свободный пин, например 6. В текущей прошивке (0.4.7+, радио не используется)
> GPIO 7/2/46 переводятся в выход и в `LOW` — FEM выключен (`POWER_LORA_FEM_OFF`).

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

### bh1750

```json
{
  "id": "light1",
  "name": "Illuminance",
  "type": "bh1750",
  "variable": "illuminance",
  "enabled": true,
  "config": { "address": 35, "unit": "lx" }
}
```

- Датчик освещённости GA302 на `BH1750FVI`, шина `Wire1` (SDA 4 / SCL 3).
- `address`: `35` (`0x23`) при `ADDR` = GND, `92` (`0x5C`) при `ADDR` = VCC.
  JSON не поддерживает hex-литералы, поэтому адрес пишется десятичным числом.
- `unit` — необязательное, по умолчанию `lx` (единица отдаётся в API и на OLED).
- Объект read-only: `writable` = `false`; `enabled` переключается через
  `POST /api/nocode/objects/enable`.
- При ошибке I2C или отсутствии датчика значение помечается недействительным
  (`value: null`, `valid: false`, `rawValid: false`) — мусор в телеметрию не попадает.
  Если датчик подключён после старта, объект переинициализируется не чаще раза в 5 с.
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

Вкладки: Wi-Fi, Задержки, Питание, История, Интеграции, Объекты, Общее,
Переменные, Обновление, Пример.

**«Питание»** (только чтение, данные из `GET /api/system/status`) — батарея
(напряжение, процент, `rawMv`/`medianMv`/`minMv`/`maxMv`, множитель, `dividerOn`),
режим энергосбережения (`wifi.psModeName`, `sleepRequested`, `txPowerDbm`, `rssi`,
`channel`, `oled.asleep`/`oneCycle`/`otaProgress`, `cpuFreqMHz`) и сырой JSON статуса.
Ток устройство не измеряет — «мА» на вкладке нет. Кнопка «↻ Обновить» делает один
запрос; тумблер «автообновление 1 мин» опрашивает устройство периодически и **сам
расходует батарею** — по умолчанию выключен и гаснет при уходе с вкладки.
График напряжения строится по истории измерений на устройстве
(`GET /api/telemetry?tail=500`, до 500 последних точек; ось — порядок точек, подписи
концов `uptime (boot N)`, в легенде число загрузок). Если истории на устройстве нет
(прошивка старше 0.4.14), график берётся из `localStorage` браузера (ключ
`dp_power_history_v1`, до 500 точек, не чаще раза в 50 с) — тогда появляется кнопка
«Очистить локальную историю». На прошивке старше 0.4.2 поля энергосбережения
показываются как «— (нужна прошивка 0.4.2+)».

**«История»** (прошивка 0.4.14+, `GET /api/telemetry/*`) — кольцо истории в разделе
LittleFS `telemetry`: счётчики (`records`, `bytes`, `segments`, `totalBytes`/`usedBytes`,
`boot`, `lastUp`, `Часы платы`), форма записи (секция `telemetry`: `enabled`, период в
секундах, лимит кольца в МБ → `POST /api/config?section=telemetry`), графики напряжения и
освещённости по последним точкам (`tail=60/200/1000`; ось X — время по `epoch` с
сеткой на круглых отметках, красный пунктир — границы загрузок с подписями `bN`,
серая зона «≈ время до синхронизации» — строки без `epoch`, где время оценено
назад с шагом периода записи), таблица последних точек (по умолчанию 20 строк, чекбокс
«все 50» — все; колонки строятся по данным: пустые `CO₂`/`T`/`RH` скрываются,
числа по правому краю) и «Очистить историю» (`POST /api/telemetry/clear`, с
подтверждением). Время в записях — `epoch` (UTC-секунды), если часы платы
синхронизированы; источник — SNTP по сети или `POST /api/system/time` от браузера
(UI отправляет своё время, если увидел `time.synced = false`). До синхронизации в
строках `epoch: null` / поля нет, и таблица с графиками опираются на `uptime` + `boot`.

### Через файлы

`objects.json` можно заменить в `data/config/` и загрузить `pio run --target uploadfs`.
Для секций NVS файлового импорта нет — используйте API или NVS.

## 7. Сброс

- Стереть flash: `pio run --target erase`, затем прошить FW и FS.
- Это удалит NVS и LittleFS; после старта создадутся значения по умолчанию,
  объекты восстановятся из `data/config/objects.json`.
