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

### Экран погас и не включается сам

- Это штатное энергосбережение: через `timeouts.displayOffTimeoutMs` (по умолчанию
  30 000 мс) без нажатий OLED гаснет. Короткое нажатие `BOOT_KEY` (кнопка PRG)
  включает экран и запускает один цикл страниц с системной: после последней
  страницы экран снова гаснет (`[OledManager] цикл страниц PRG завершён`).
  Удержание кнопки дольше 0,8 с показывает IP/SSID или параметры AP; после
  отпускания цикл начинается заново с системной страницы.
- Нужен постоянно горящий экран (отладка от USB) — задайте `displayOffTimeoutMs: 0`
  в `POST /api/config?section=timeouts` или во вкладке «Задержки» (в этом режиме
  после цикла по PRG экран не гаснет).
- В Serial должно быть `[OledManager] экран выключен` / `экран включён`.

### На системной странице `--` вместо заряда батареи

- `--` = нет правдоподобного измерения (вне `2.5…4.6 В`): батарея не подключена,
  заряда нет в отсеке, либо неверны параметры делителя.
- Проверьте Serial: `[BatteryMonitor] ADC GPIO1 ×5.12, делитель включается GPIO37=HIGH`
  и сообщение `нет данных (Vbat=… V, медиана … мВ, окно …)`.
- Параметры взяты из variant Meshtastic `heltec_v4`: `ADC GPIO1`, `ADC_CTRL 37`
  (`HIGH`), множитель `4.9 × 1.045`, аттенюация `ADC_2_5db`; переопределяются
  build-флагами `-D BAT_ADC_PIN`, `-D BAT_ADC_MULTIPLIER`, `-D BAT_ADC_ATTEN`,
  `-D BAT_MEAS_EN_PIN`, `-D BAT_MEAS_EN_ENABLED=0`.
- Процент оценочный: под нагрузкой Wi-Fi напряжение проседает, у заряженной
  батареи значение завышено.

### Процент заряда расходится с реальным

- Замер идёт окном (16 отсчётов по 200 мс → медиана → EMA), поэтому короткие
  провалы Wi-Fi TX на цифру не влияют; систематическая ошибка — от множителя
  делителя или от того, что батарея под нагрузкой/зарядом.
- Сверьте `battery.voltage` в `GET /api/system/status` с мультиметром на клеммах
  батареи. Рядом в ответе — `medianMv`, `minMv`, `maxMv`, `rawMv`, `multiplier`.
- Если расхождение стабильное (например, показывает 3.84 В при реальных 4.02 В),
  поправьте множитель: `-D BAT_ADC_MULTIPLIER=<измерено_В / (medianMv/1000)>` в
  `platformio.ini` → `build_flags` и перепрошейте.
- При зарядке через USB делитель видит напряжение зарядника (~4.2 В), поэтому
  процент завышен; пина статуса заряда на плате нет — программно это не различить.

## 6. OTA (обновление по Wi-Fi)

### `POST /api/system/ota` вернул 400

- Не указан `target` или тело пустое. Нужен `?target=fw` (прошивка,
  `Device_FW_*.bin`) или `?target=fs` (ФС, `Device_FS_*.bin`), тело —
  сам файл (`--data-binary "@file.bin"` у curl, `application/octet-stream` у XHR).
- `400`/`500` с текстом `Invalid image` / `Not Enough Space` — перепутаны файлы
  (образ ФС вместо прошивки или наоборот) либо образ больше раздела.

### Устройство перезагрузилось во время `POST /api/system/ota`

- Проверьте заголовок: `curl --data-binary` без `-H "Content-Type: application/octet-stream"`
  отправляет `application/x-www-form-urlencoded`, сервер разбирает образ как форму.
  С патчем `patch_asyncwebserver_plainpost` такой запрос просто обрывается
  (curl exit 56, устройство живо); без патча плата падала с `abort()`.
- В Serial признак — `abort() was called at PC …` и бэктрейс с
  `AsyncWebServerRequest::_parsePlainPostChar` / `operator new`.

### `POST /api/system/ota` вернул 401

- В конфиге задан `device.otaPassword`, а заголовок `X-OTA-Token` не совпал.
  Пароль в веб-интерфейсе берётся из поля на вкладке «Общее» — сохраните его
  (`POST /api/config?section=device`) или передайте `-H "X-OTA-Token: …"`.

### ArduinoOTA / `pio run -e …_ota -t upload` не находит плату

- espota работает только когда устройство подключено к Wi-Fi (STA), в режиме AP
  порт 3232 не поднимается — используйте HTTP OTA по адресу AP (`192.168.4.1`).
- Проверьте IP: `GET /api/system/ota` → `state`, и `upload_port` /
  `--upload-port` в команде. В Serial при старте должно быть
  `[OTA] ArduinoOTA слушает UDP 3232 (<ip>)`.
- Если задан `device.otaPassword`, без `--auth=<пароль>` (или без
  `upload_flags` в OTA-среде) будет `Authentication Failed`.

### После OTA устройство не поднялось / «вернулось» к старой прошивке

- Убедитесь, что образ — именно `Device_FW_*.bin` (а не объединённый дамп с
  адреса `0x0`). Неверный образ не подтверждается, и загрузчик остаётся на
  предыдущем разделе.
- В Serial после OTA ищите строку `[OTA] запись завершена: N байт — устройство
  перезагрузится`; при ошибке — `[OTA] ошибка (…)`.
- `GET /api/system/ota` показывает `runningPartition`/`nextPartition`: после
  успешной OTA активный раздел меняется (`app0` ↔ `app1`).

### Экран показывает `FOTA 42%` и не возвращается к страницам

- Идёт загрузка прошивки (или её оборвали: соединение закрылось до конца
  образа). Обрыв → `Update.end()` не подтверждает образ, `OledManager` получает
  `clearOtaProgress()` и экран возвращается к обычной ротации; при
  необходимости — `POST /api/system/restart`.

### Вкладка «Обновление» в старом веб-интерфейсе не появилась

- Новый HTML/JS лежит в файловой системе: залейте `Device_FS_*.bin` (USB
  `uploadfs` или HTTP OTA `?target=fs`) — прошивка одна не обновит UI.

## 7. Диагностические команды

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

## 8. Полезные проверки через API

```bash
curl "http://192.168.4.1/api/system/status"
curl "http://192.168.4.1/api/system/files"
curl "http://192.168.4.1/api/system/ota"
curl "http://192.168.4.1/api/nocode/objects"
curl "http://192.168.4.1/api/nocode/variables"
curl "http://192.168.4.1/api/config?section=device"
```

## 9. Известные ограничения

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
