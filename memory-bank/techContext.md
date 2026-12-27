# Tech Context

## 1. Технологический стек

| Уровень | Технологии |
|---|---|
| Прошивка | Arduino framework (arduino-esp32 2.0.17, стандарт `gnu++11`), FreeRTOS |
| Сборка | PlatformIO Core 6.2.0, платформа `espressif32` 7.0.1 |
| Целевая плата | Heltec WiFi LoRa 32 V4 (ESP32-S3, 16 MB flash, SX1262) |
| Файловая система | LittleFS |
| Конфигурация | NVS (Preferences), JSON |
| HTTP | ESPAsyncWebServer, AsyncTCP (форк `mathieucarbou`, LGPL-3.0) |
| OLED | SSD1306 128×64, драйвер `HT_SSD1306Wire` (пакет Heltec) |
| Frontend | Vanilla JS (ES-модули), Vite |
| Скрипты | Python 3, Node.js / npm, Git |

## 1.1. Доменное железо проекта (план)

| Компонент | Интерфейс | Шина / пины | Статус |
|---|---|---|---|
| `SCD40` (CO₂, Sensirion) | I2C | `Wire1`: SDA 4 / SCL 3, адрес `0x62` | не подключён, драйвер не добавлен |
| `SHT40` (T/RH, Sensirion) | I2C | `Wire1`, адрес `0x44` | не подключён |
| `GA302` (модуль на `BH1750`, освещённость) | I2C | `Wire1`, адрес `0x23` / `0x5C` | проверен на железе: отвечает на `0x23`, значения в API (7.5–35 lx) |
| Внешний OLED-модуль (SSD1306 128×64) | I2C | уточнить: `Wire` (SDA 17 / SCL 18, RST 21) или `Wire1` | каркас `OledManager` работает с `Wire`; внешний модуль не проверен |
| Питание | — | батарея (тип, ёмкость, зарядка — уточнить); контроль заряда — `BatteryMonitor` (ADC GPIO1, аттенюация 2.5 dB, множитель `4.9×1.045`, включение GPIO37) | индикация заряда в OLED и `/api/system/status`; замер окном 16×200 мс → медиана → EMA, диагностика `rawMv/medianMv/minMv/maxMv` в API; калибровка множителя по мультиметру — не выполнена |

- Шины: `Wire` — OLED (каркас); `Wire1` — датчики (`Wire1.begin(WIRE1_SDA, WIRE1_SCL)`
  в `setup()`). Адреса датчиков не конфликтуют с OLED (`0x3C`).
- OLED — внешний модуль: шину и пины подключения подтвердить при монтаже.
- Питание: от батареи; периферия — через `VEXT_PIN` = 36 (алиас `Vext` из `pins_arduino.h`).
- Адреса и подтяжка шины — ожидаемые, подтвердить при монтаже.

## 2. Конфигурация сборки (`platformio.ini`)

- Платформа `espressif32` (версия не запинена; фактически собрано на 7.0.1), плата `heltec_wifi_lora_32_V4`.
- Flash 16 MB, LittleFS, CPU 240 MHz. Оптимизация — по умолчанию платформы;
  флаг `-O2` не задан.
- Стандарт C++ явно не задан, используется значение платформы (`-std=gnu++11`);
  лимит вложенности ArduinoJson — 20.
- `lib_ldf_mode = deep+`; параметр `lib_archive` не задан.
- `extra_scripts`: `scripts/apply_all_patches.py`, `scripts/gzip_data.py`,
  `scripts/copy_bins.py`.
- `build_flags` задаются в `platformio.ini`; патчи библиотек — в `include/`
  и `scripts/patches/`.
- Флаги энергосбережения в `build_flags`: `POWER_WIFI_MODEM_SLEEP=1`,
  `POWER_CPU_FREQ_MHZ=80` (значения по умолчанию продублированы в `BoardPins.hpp`).
- Две среды: `heltec_wifi_lora_32_V4` (USB) и `heltec_wifi_lora_32_V4_ota`
  (`extends` первой, `upload_protocol = espota`, `upload_port = 192.168.1.139`).
  `pio run` без `-e` собирает/шьёт **обе** — среду указывать явно.
- Таблица разделов — своя: `partitions/heltec_v4_16mb.csv`
  (`board_build.partitions`): `app0`/`app1` по 2 МБ, `telemetry` 9.875 МБ
  (история), `spiffs` 2 МБ (UI + `/config`), `coredump` 64 КБ; `nvs`/`otadata`/
  `coredump` — на смещениях `default_16MB.csv`, поэтому конфиг переживает
  переход. Смена таблицы — только USB-прошивкой (`upload` + `uploadfs`).
  Подтип `telemetry` — тоже `spiffs` (0x82): `OtaManager` для `U_SPIFFS` передаёт
  метку `"spiffs"`, а в CSV `telemetry` идёт раньше `spiffs` (PlatformIO берёт
  последний раздел ФС для `buildfs`). Комментарии в CSV — только ASCII:
  платформа читает его в cp1251. OTA-библиотеки (`Update`, `ArduinoOTA`) входят в
  arduino-esp32, в `lib_deps` не добавлялись.
- Память (замер на устройстве 2026-12-27): `heapSize` 351 492 Б, свободно
  ~216 КБ, `maxAllocHeap` 204 788; образ 1.18 МБ из 2 МБ слота; `spiffs` занята
  на ~4.6 % (98 304 из 2 097 152), `telemetry` — 10 354 688 Б под историю.
  **PSRAM на модуле нет** — `psramSize 0` и в штатном `qio_qspi`, и в пробном
  `qio_opi` (`CONFIG_SPIRAM_IGNORE_NOTFOUND=1`, без PSRAM плата грузится
  штатно). Диагностика — поля `heapSize`, `psramSize`, `psramFree`, `sketchSize`,
  `freeSketchSpace`, `fs.*` в `/api/system/status`.

## 3. Ключевые зависимости (`lib_deps`)

Прямые зависимости (`platformio.ini`, `lib_deps` — точные версии, без `^`-диапазонов):

| Пакет | Версия | Лицензия | Примечание |
|---|---|---|---|
| `heltecautomation/Heltec ESP32 Dev-Boards` | 2.1.7 | MIT | пакет платы: драйвер `HT_SSD1306Wire`, LoRaWAN-стек |
| `bblanchon/ArduinoJson` | 7.4.3 | MIT | JSON |
| `mathieucarbou/ESPAsyncWebServer` | 3.6.0 | LGPL-3.0 | HTTP-сервер |
| `adafruit/Adafruit ADS1X15` | 2.6.2 | BSD | заготовка: установлен, в текущем коде не используется |

Планируемые зависимости (для датчиков микроклимата):

| Пакет (план) | Назначение | Примечание |
|---|---|---|
| `Sensirion I2C SCD4x` | `SCD40`: CO₂ | версию выбрать при добавлении |
| `Sensirion I2C SHT4x` | `SHT40`: T/RH | версию выбрать при добавлении |
| драйвер `BH1750` | `GA302`: освещённость | **не добавляется**: внешний драйвер конфликтует с глобальным классом `BH1750` из пакета `Heltec ESP32 Dev-Boards` (`multiple definition` при линковке); минимальный драйвер реализован в `Bh1750Object.cpp` |

Транзитивные зависимости (ставятся PlatformIO автоматически):

| Пакет | Версия | Лицензия |
|---|---|---|
| `AsyncTCP` (`mathieucarbou`) | 3.3.2 | LGPL-3.0 |
| `Adafruit BusIO` | 1.17.4 | MIT |
| `Adafruit GFX Library` | 1.13.0 | BSD |
| `heltec-eink-modules` (`todd-herbert`) | 4.5.0 | лицензия не указана в метаданных и в upstream-репозитории |

`U8g2`, `RadioLib` и `PubSubClient` в сборке отсутствуют и не используются:
OLED работает через `HT_SSD1306Wire`, код LoRa/Radio не реализован (см. §7).

## 4. Патчи сторонних библиотек

- Патчи хранятся в `include/` и `scripts/patches/`; применяются скриптом
  `scripts/apply_all_patches.py` до компиляции. Скрипт идемпотентен и пропускает
  уже применённые патчи.
- `scripts/patches/patch_asyncwebserver_plainpost.py` (2026-12-17): предохранитель
  `ESPAsyncWebServer::_parsePlainPostChar` — не более 64 параметров формы, затем
  обрыв соединения. Найдено на железе: `curl --data-binary` без
  `-H "Content-Type: application/octet-stream"` шлёт `x-www-form-urlencoded`,
  сервер парсит 1.2 МБ образа как форму, куча кончается → `std::terminate` →
  `abort()` и перезагрузка (бэктрейс: `WebRequest.cpp:365` → `operator new`).
- Утилита `scripts/patches/patch_ads1x15.py` позволяет применять/откатывать патч вручную
  (`--list`, `--dry-run`, `--revert`).
- Подробности — в `docs/development.md` §3 «Скрипты и патчи»; файл `include/README` —
  служебная заглушка PlatformIO и патчей не описывает.

## 5. Артефакты сборки

- Прошивка: `.pio/build/heltec_wifi_lora_32_V4/firmware.bin`.
- Файловая система: `.pio/build/heltec_wifi_lora_32_V4/littlefs.bin`.
- Версия берётся из `data/config/version.json`; скрипт `copy_bins.py` складывает
  артефакты в `bin/<MM-YYYY>/<DD-MM-YYYY>/` и переименовывает их в `Device_FW_<version>.bin`
  и `Device_FS_<version>.bin`.

## 6. Frontend

- Исходный код: `frontend/src/`, сборка Vite → `data/`.
- Ассеты сжимаются в `.gz` скриптом `gzip_data.py` после `npm run build`.
- Вкладки: Wi-Fi, Задержки, Питание, Интеграции, Объекты, Общее, Переменные,
  Обновление, Пример.
- «Питание» (2026-12-21, только чтение): батарея + режим энергосбережения из
  `GET /api/system/status`, сырой JSON; тумблер «автообновление 1 мин» (по умолчанию
  выкл., гаснет при уходе с вкладки) и график напряжения по истории в `localStorage`
  браузера (ключ `dp_power_history_v1`, до 500 точек, точка не чаще раза в 50 с).
- «Переменные» показывает **все** объекты (реле, `var_float`, `var_bool`, датчики);
  управление («Задание») доступно только при `writable = true`, у датчиков — «—».
  «Объекты» — JSON-дамп конфигурации только для чтения.
- Кнопка «↻ Обновить» на вкладке «Переменные» (выровнена по правому краю заголовка)
  вызывает `POST /api/nocode/variables/refresh` (внеочередной опрос на устройстве),
  ждёт 300 мс и перечитывает таблицу.
- API-вызовы через `frontend/src/config.js` (маршруты) и `frontend/src/api.js`
  (`fetchWithTimeout`, обёртки над `fetch`).

## 7. Ограничения

- Команды оболочки в рабочей среде принудительно прерываются примерно через 30 с.
  Длительные операции (`run --target upload`, `uploadfs`, `erase`, полная сборка)
  нужно запускать в фоне с записью в лог и опросом статуса; это ограничение
  инструмента, а не дефект проекта. Пример: `upload` был прерван на 73 %, при
  повторном фоновом запуске завершился успешно за 34 с.
- Автоматических тестов в репозитории нет.
- Секреты и реальные конфигурации в репозиторий не попадают.
- Патчи применяются только при сборке через PlatformIO; ручная сборка без `extra_scripts`
  не поддерживается.
- Реализован только HTTP-транспорт телеметрии.
- Код LoRa/Radio не реализован: build-флаги EU868 заданы (`REGION_EU868`), но
  `RadioLib` не установлен и модуль SX1262 в проекте не используется.
- BLE/Bluetooth-стека нет: связь с Android-приложением возможна только по Wi-Fi/HTTP.
- API без аутентификации; RTC/NTP не используются (доступен только `uptime`).
- Драйверы датчиков микроклимата: `SCD40` и `SHT40` в `lib_deps` отсутствуют,
  их типов объектов нет. `GA302`/`BH1750` реализован без внешней библиотеки
  (свой минимальный драйвер в `Bh1750Object`); на реальном датчике не проверен.
- Питание от батареи: контроль напряжения реализован (`BatteryMonitor`, индикация
  в OLED), калибровка множителя делителя по мультиметру не выполнена.
- Энергосбережение (2026-12-17): Wi-Fi modem sleep (`POWER_WIFI_MODEM_SLEEP=1`),
  CPU 80 МГц (`POWER_CPU_FREQ_MHZ=80`), авто-выключение OLED по
  `timeouts.displayOffTimeoutMs` (30 000 мс). DeepSleep не используется — устройство
  постоянно онлайн; целевое время автономности не задано, потребление не измерялось.
- Заряд через USB по напряжению не детектируется (пина статуса заряда нет).
- Память: PSRAM на модуле нет (проверено 2026-12-27 в quad- и octal-режиме).
  Под данные есть раздел `telemetry` (9.875 МБ, история измерений), `spiffs`
  2 МБ (UI + конфиги, занято ~4.6 %) и heap (~216 КБ свободно, крупнейший блок
  ~205 КБ). `freeSketchSpace` в статусе — размер OTA-слота (2 097 152 Б), а не
  остаток.
- OTA: `POST /api/system/ota?target=fw|fs` и ArduinoOTA (espota, UDP 3232)
  реализованы и проверены на железе 2026-12-17 (HTTP FW/ФС, espota, `app0` ↔ `app1`,
  пароль, негатив). Ограничения: нет подписи образа, нет pull-обновления по URL,
  нет авто-отката по неработоспособности (`verifyOta()` не переопределена — образ
  подтверждается сразу); авторизация только для OTA (`device.otaPassword`),
  остальные маршруты API открыты.

## 8. Версии

- PlatformIO Core 6.2.0; платформа `espressif32` — версия не запинена, резолвится
  установленная (фактически 7.0.1); прямой зависимости от конкретной ревизии платформы нет.
- Версия прошивки и frontend фиксируется в `data/config/version.json`
  и отображается в веб-интерфейсе.
