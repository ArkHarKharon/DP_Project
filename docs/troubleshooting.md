# Диагностика и типовые проблемы

## 1. Сборка и прошивка

### `pio` не найден

Используйте полный путь:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run
```

Либо добавьте PlatformIO в `PATH`.

### Патчи не применяются

- Удалите `.pio/libdeps` и пересоберите проект.
- Проверьте вывод `scripts/apply_all_patches.py`.
- Убедитесь, что `extra_scripts` не отключены в `platformio.ini`.

### `UnicodeEncodeError` при сборке

- Обновите шаблон: `scripts/gzip_data.py` выводит размеры в ASCII (`kB`, `->`).
- Либо задайте `PYTHONIOENCODING=utf-8`.

### Плата не прошивается

- Проверьте USB-драйвер и порт (`pio device list`).
- Переведите плату в режим загрузчика: удерживайте `BOOT`, нажмите `RST`.
- Проверьте кабель и питание.

### После прошивки нет веб-интерфейса

- Соберите frontend (`npm run build`) **до** `buildfs`/`uploadfs`.
- Повторно загрузите файловую систему (`uploadfs`).
- Проверьте наличие `/index.html` и `/index.html.gz` через `GET /api/system/files`.
- Если файлов нет, LittleFS не загружена или образ собран без `data/`.

## 2. Сеть

### Точка доступа не появляется

- Проверьте Serial: сообщения `[WiFi] ...` и `[WiFi-AP] ...`.
- Убедитесь, что `ssid` пуст или сохранённые credentials не подходят — тогда включается AP.
- Проверьте питание и антенну.

### Устройство не подключается к Wi-Fi

- Проверьте `ssid`/`password` через `GET /api/config?section=wifi`.
- Помните: `POST /api/config?section=wifi` не сохраняет `apSsid`.
- После смены Wi-Fi может потребоваться перезагрузка.

### Потеря соединения

- `netCheckTask` каждые 30 с вызывает `checkAndReconnect()`.
- После 3 неудачных проверок интернета выполняется принудительное переподключение.
- В режиме AP раз в 15 минут выполняется попытка перейти в STA.

## 3. API и конфигурация

### 404 на `/api/...`

- Проверьте точный маршрут в [api.md](api.md).
- Убедитесь, что API-модуль зарегистрирован в `HttpServer::begin()`.
- Неизвестные `/api/*` всегда возвращают JSON 404.

### `POST /api/config?section=...` возвращает 400

- Тело должно быть валидным JSON.
- Имя секции должно быть одним из: `wifi`, `device`, `timeouts`, `integrations`, `hardware`.
- Поля должны соответствовать секции (см. [configuration.md](configuration.md)).
- `section=objects` не поддерживается.

### Настройки не сохраняются

- Секции хранятся в NVS; проверьте `GET /api/config?section=...` после сохранения.
- Некоторые поля не применяются: `apSsid` (wifi), `isOverridePayloadMode` (device).
  Используйте `/api/testing/overrided-payload/mode` для флага подмены.

### Объекты не загружаются

- Проверьте `data/config/objects.json` на валидность JSON.
- Тип объекта должен быть зарегистрирован в `registerObjectTypes()`.
- Смотрите Serial: `ObjectRegistry` печатает «тип не зарегистрирован».
- После изменения `objects.json` загрузите FS или используйте `/api/nocode/objects/replace`.

### Датчик освещённости не отвечает

- Serial: `[Bh1750Object] 'illuminance': нет ответа на 0x23` — датчик не отвечает по I2C.
  Проверьте питание модуля (в т. ч. `Vext`, GPIO 36), подтяжку `Wire1` (SDA 4 / SCL 3)
  и адрес: `ADDR` на GND → `35` (`0x23`), на VCC → `92` (`0x5C`) в `config.address`.
- Значение `null` в `/api/nocode/variables` при живом датчике — ошибка чтения
  (проверьте пайку и длину проводов шины).
- Внешний драйвер `BH1750` не подключайте: пакет `Heltec ESP32 Dev-Boards` уже
  содержит класс `BH1750` (на `Wire`), при линковке двух драйверов сборка падает
  с `multiple definition`.

### JSON не разбирается

- Лимит вложенности ArduinoJson — 20 (`ARDUINOJSON_DEFAULT_NESTING_LIMIT=20`).
- Проверьте отсутствие комментариев и висячих запятых.

## 4. Телеметрия

### Данные не отправляются

- Проверьте `GET /api/config?section=integrations`: массив `servers` не должен быть пустым.
- Убедитесь, что Wi-Fi подключён (`/api/system/status`).
- Проверьте `sendPayloadMode = 0` (HTTP).
- Ручная отправка: `POST /api/transport/send` с телом `{"transport":"http"}`.

### HTTP-приёмник не получает запрос

- `HttpTransport` отправляет POST на `/api/v1/<token>/telemetry`.
- Проверьте `url` (схема, хост, порт) и `token`.
- Для HTTPS используется `WiFiClientSecure` с `setInsecure()`; сертификат не проверяется.
- Успех — коды 200/201.

### Устройство перезагружается

- Watchdog в `objectReadTask` перезагружает при свободной куче < 20 000 байт.
- Уменьшите число объектов/строк, проверьте утечки и размер payload.
- Смотрите Serial: `[WATCHDOG] Heap ... restarting`.

## 5. OLED

### Экран пуст

- Проверьте питание `Vext` и пины `SDA_OLED`/`SCL_OLED`.
- Убедитесь, что `OledManager::init()` вызывается в `setup()`.
- Проверьте адрес SSD1306 и ориентацию.

### На системной странице `--` вместо заряда батареи

- `--` = нет правдоподобного измерения (вне `2.5…4.6 В`): батарея не подключена,
  заряда нет в отсеке, либо неверны параметры делителя.
- Проверьте Serial: `[BatteryMonitor] ADC GPIO1 ×5.12, делитель включается GPIO37=HIGH`
  и сообщение `нет данных (x.xx V)`.
- Параметры взяты из variant Meshtastic `heltec_v4`: `ADC GPIO1`, `ADC_CTRL 37`
  (`HIGH`), множитель `4.9 × 1.045`, аттенюация `ADC_2_5db`; переопределяются
  build-флагами `-D BAT_ADC_PIN`, `-D BAT_ADC_MULTIPLIER`, `-D BAT_ADC_ATTEN`,
  `-D BAT_MEAS_EN_PIN`, `-D BAT_MEAS_EN_ENABLED=0`.
- Процент оценочный: под нагрузкой Wi-Fi напряжение проседает, у заряженной
  батареи значение завышено.

## 6. Диагностические команды

```powershell
# Список портов
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" device list

# Монитор
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" device monitor -b 115200

# Чистая сборка
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --target clean

# Стереть flash (удалит NVS и LittleFS)
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --target erase
```

## 7. Полезные проверки через API

```bash
curl "http://192.168.4.1/api/system/status"
curl "http://192.168.4.1/api/system/files"
curl "http://192.168.4.1/api/nocode/objects"
curl "http://192.168.4.1/api/nocode/variables"
curl "http://192.168.4.1/api/config?section=device"
```

## 8. Известные ограничения

- Нет автоматических тестов.
- Реализован только HTTP-транспорт.
- `section=objects` не поддерживается в `SystemAPI`.
- `apSsid` не применяется через `POST /api/config?section=wifi`.
- `isOverridePayloadMode` не сохраняется через `POST /api/config?section=device` —
  используйте `POST /api/testing/overrided-payload/mode`.
- `ObjectsAPI.hpp` содержит комментарии о маршрутах `tasks`, `program`, `state`, `preset`,
  которые не реализованы.
- Адаптивная вёрстка минимальна: есть `@media (max-width: 768px)` для меню;
  hamburger скрыт CSS и не имеет обработчика.
