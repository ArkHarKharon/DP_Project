# Модуль OtaManager

## Назначение

**OtaManager** — обновление прошивки и файловой системы по сети, без USB и
PlatformIO-кабеля. Логика одна, транспорта два:

| Транспорт | Что обновляет | Кто запускает |
|---|---|---|
| HTTP (`OtaAPI`) | прошивка (`target=fw`) и файловая система (`target=fs`) | вкладка «Обновление» в веб-интерфейсе, `curl.exe`, Android-приложение |
| ArduinoOTA (espota, UDP 3232) | только прошивка | `pio run -e heltec_wifi_lora_32_V4_ota -t upload`, Arduino IDE |

## Разделы и образы

Таблица разделов уже OTA-совместима (`platformio.ini` → `default_16MB.csv`):
`otadata` (0xe000), `app0` (0x10000, 6.25 МБ), `app1` (0x650000, 6.25 МБ),
`spiffs` (0xc90000, 3.56 МБ). Менять таблицу и перепрошивать загрузчик не нужно.

| Файл | Куда пишется | `Update.begin` |
|---|---|---|
| `Device_FW_<версия>.bin` (он же `firmware.bin`) | следующий OTA-раздел (`app0` ↔ `app1`) | `U_FLASH` |
| `Device_FS_<версия>.bin` (он же `littlefs.bin`) | раздел `spiffs` | `U_SPIFFS` |

После успешной записи образ стартует в состоянии `PENDING_VERIFY` и
подтверждается фреймворком в `initArduino()` (`esp_ota_mark_app_valid_cancel_rollback`):
в arduino-esp32 2.0.17 включён `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`, дефолтная
`verifyOta()` возвращает `true`, поэтому дополнительный код подтверждения не нужен.

## HTTP-канал

- `OtaAPI` регистрирует `GET /api/system/ota` (статус) и `POST /api/system/ota`.
- Тело POST — сам файл (`application/octet-stream`). `ESPAsyncWebServer`
  отдаёт его чанками в `onBody`: первый чанк вызывает `beginUpdate()`
  (`Update.begin`), остальные — `feed()` (`Update.write`). В куче образ не
  буферизуется (прошивка ≈ 1.1 МБ, ФС ≈ 3.5 МБ).
- После последнего чанка `onRequest` вызывает `finishUpdate()` (`Update.end(true)`),
  отвечает `200` и планирует перезагрузку (`scheduleRestart(700)` — ответ должен
  уйти в сокет раньше, чем `ESP.restart()`).
- Ошибки: `400` — нет `target`/пустое тело, `401` — неверный `X-OTA-Token`,
  `409` — приём уже идёт, `500` — ошибка `Update` (текст из `Update.errorString()`).

## ArduinoOTA (espota)

- `begin()` (вызывается в `setup()` после `AppConfig::loadAll()`): hostname из
  `device.deviceName` (символы кроме `[A-Za-z0-9-_]` заменяются на `-`), пароль из
  `device.otaPassword`, mDNS отключён (`setMdnsEnabled(false)`), колбэки
  `onStart/onProgress/onEnd/onError`.
- `begin()` самой ArduinoOTA — ленивая: из `handle()` при первом `WL_CONNECTED`
  (в режиме AP espota не поднимается). Порт 3232.
- `handle()` вызывается из `otaTask` каждые 20 мс; на время передачи прошивки он
  блокируется внутри `_runUpdate()` — для отдельной задачи это нормально.

## Прогресс на OLED

`OtaManager` вызывает `OledManager::setOtaProgress(percent, FOTA|SOTA)`;
`updateDisplay()` в это время рисует только кадр `FOTA`/`SOTA` + процент и не
выполняет ни ротацию, ни авто-выключение экрана. При ошибке или сбросе результата
вызывается `clearOtaProgress()`, и экран возвращается к обычной ротации.

## Доступ

`device.otaPassword` (NVS, секция `device`, вкладка «Общее»):

- пусто — HTTP OTA и espota доступны без пароля (локальная сеть);
- задан — HTTP требует заголовок `X-OTA-Token`, ArduinoOTA — `--auth=<пароль>`
  (`upload_flags` в OTA-среде `platformio.ini`).

ArduinoOTA читает пароль один раз при `OtaManager::begin()` в `setup()`, поэтому
после смены пароля нужна перезагрузка устройства. Остальные маршруты API
по-прежнему без аутентификации.

## API

| Метод | Описание |
|---|---|
| `instance()` | Синглтон. |
| `begin()` | Настройка ArduinoOTA (hostname, пароль, колбэки); сеть не нужна. |
| `handle()` | Из `otaTask`: ленивая `ArduinoOTA.begin()` + `ArduinoOTA.handle()`. |
| `beginUpdate(target, total, token)` | Старт HTTP-приёма: проверка target/пароля, `Update.begin`. |
| `feed(data, len)` | Запись очередного чанка тела в `Update.write`. |
| `finishUpdate()` | `Update.end(true)`; `true` — образ принят (`state() == Done`). |
| `resetResult()` | `Done`/`Error` → `Idle` (чтобы следующий запрос не видел чужое состояние). |
| `scheduleRestart(delayMs)` | Одноразовая задача перезагрузки вне потока async-сервера. |
| `statusJSON()` | JSON для `GET /api/system/ota`. |
| `state()`, `target()`, `percent()`, `bytes()`, `total()`, `errorCode()`, `error()` | Текущее состояние. |

## Взаимодействие

- **OtaAPI** — HTTP-маршруты `/api/system/ota`.
- **RTOSManager** — `otaTask` (core 0, стек 6144, шаг 20 мс) вызывает `handle()`.
- **OledManager** — `setOtaProgress` / `clearOtaProgress`.
- **AppConfig** — `device.deviceName`, `device.otaPassword`.
- **WiFi** — условие запуска espota (`WL_CONNECTED`).

## Зависимости

- `Update.h`, `ArduinoOTA.h`, `esp_ota_ops.h` (arduino-esp32, без `lib_deps`)
- `ArduinoJson.h`, `LittleFS.h`, `WiFi.h`
- `OledManager.hpp`, `AppConfig.hpp`
