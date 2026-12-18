# DP Project — Heltec WiFi LoRa 32 V4

Проект на базе шаблона **`DP_Template` v1.1.0** (релиз 2026-10-28). В основе — каркас
прошивки ESP32 и веб-конфигуратора; доменная логика проекта добавляется в `lib/`
и `frontend/`, состав объектов задаётся JSON-конфигурацией.

**Репозиторий:** <https://github.com/ArkHarKharon/DP_Project> (ветка `main`).
Изменения пушим на GitHub: `git push` (remote `origin` = `git@github.com:ArkHarKharon/DP_Project.git`, SSH).

## Документация

- [`docs/`](docs/README.md) — подробное описание архитектуры, API, конфигурации, сборки и расширения.
- [`memory-bank/`](memory-bank/) — рабочий контекст разработки проекта.
- `lib/*/ReadMe.md` — документация модулей.

## Что внутри

- **Инфраструктура**: `BoardPins`, `NVSStorage`, `AppConfig`; `FlashDebug` — заготовка (не подключён в `src/main.cpp`).
- **Сеть**: `WiFiManager`, `HttpServer` (ESPAsyncWebServer).
- **OTA**: `OtaManager` + `OtaAPI` — обновление прошивки и файловой системы по Wi-Fi (HTTP `POST /api/system/ota` и ArduinoOTA/espota, порт 3232).
- **Объектная модель**: `ObjectManager`, `DeviceObjects` (`AbstractDeviceObject`, `ObjectRegistry`, `RelayObject`, `VarFloatObject`, `VarBoolObject`), `DevicePayload`.
- **Транспорт**: `ITransport`, `HttpTransport`.
- **Задачи**: `RTOSManager` (FreeRTOS: `objectReadTask`, `oledTask`, `httpTelemetryTask`, `netCheckTask`, `otaTask`), `OledManager`; `DeepSleepManager` — заготовка (не подключён в `src/main.cpp`).
- **API**: `OtaAPI`, `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI`.
- **Сборка**: `platformio.ini` (среды `heltec_wifi_lora_32_V4` и `heltec_wifi_lora_32_V4_ota`), `boards/`, `variants/`, `scripts/` (патчи, gzip, копирование бинарников).
- **Frontend**: каркас на Vite (Vanilla JS); вкладки: Общее, Wi-Fi, Задержки, Интеграции, Объекты, Переменные, Обновление, Пример; включение/выключение объектов из UI, загрузка прошивки/ФС по Wi-Fi.
- **Данные**: `data/config/objects.json` (пример: реле + датчик), `data/config/version.json`.
- **Документация**: `docs/` (архитектура, API, конфигурация, разработка, расширение, диагностика) и `memory-bank/` (контекст разработки проекта).

## Требования

- PlatformIO Core 6.x (проверено на 6.2.0); версия платформы `espressif32` не запинена — используется установленная (фактически 7.0.1).
- Node.js 20.19+ или 22.12+ и npm (требование Vite 8; проверено на 24.18.1).
- Плата Heltec WiFi LoRa 32 V4, 16 MB flash, LittleFS.

## Быстрый старт

1. Скопируйте шаблон в новую папку без служебного каталога `.git`.
2. Переименуйте проект (см. чеклист ниже).
3. Соберите frontend (ассеты попадут в `data/`):
   ```bash
   cd frontend
   npm install        # или npm ci: package-lock.json хранится в репозитории
   npm run build
   ```
   > Frontend собирается **до** прошивки и файловой системы, иначе ассеты не попадут в образ LittleFS.
4. Соберите прошивку:
   ```bash
   pio run -e heltec_wifi_lora_32_V4
   ```
5. Прошейте плату:
   ```bash
   pio run -e heltec_wifi_lora_32_V4 --target upload
   ```
6. Соберите и загрузите файловую систему:
   ```bash
   pio run -e heltec_wifi_lora_32_V4 --target buildfs
   pio run -e heltec_wifi_lora_32_V4 --target uploadfs
   ```

> В `platformio.ini` две среды: `heltec_wifi_lora_32_V4` (USB) и
> `heltec_wifi_lora_32_V4_ota` (OTA по Wi-Fi, espota). Команда без `-e`
> применяется к обеим средам сразу, поэтому среду указывайте явно.
> Обновление по Wi-Fi без USB (прошивка и ФС) — вкладка «Обновление» в
> веб-интерфейсе или [docs/development.md §2.4.1](docs/development.md#241-обновление-по-wifi-ota).

> Если `pio` отсутствует в `PATH`, используйте полный путь, например
> `%USERPROFILE%\.platformio\penv\Scripts\platformio.exe run`.

7. Полный цикл с замером времени каждого этапа:
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\scripts\deploy_measure.ps1
   ```
   Отчёты пишутся в `tmp/deploy/<timestamp>/` (`timings.md`, `timings.json`, `deploy.log`).
   Параметры: `-UploadPort`, `-NoUpload`, `-SkipFrontend`, `-OutDir`
   (подробности — в [docs/development.md](docs/development.md#26-полный-деплой-с-замером-времени)).

## Конфигурация и хранение

| Данные | Где хранится | Комментарий |
|---|---|---|
| Секции `device`, `wifi`, `timeouts`, `integrations`, `hardware` | NVS, пространство `config` | Создаются прошивкой при первом старте; доступны через `GET/POST /api/config?section=...`. |
| Объекты устройства | LittleFS, `/config/objects.json` | Загружаются `ObjectManager`; сохраняются при изменении набора объектов. |
| Версия сборки | LittleFS, `/config/version.json` | Обновляется при сборке frontend; используется `scripts/copy_bins.py` для имён артефактов. |
| Подмена телеметрии (отладка) | LittleFS, `/config/overridedPayload.json` | Создаётся через `TestingAPI`; активируется флагом `isOverridePayloadMode`. |

Стартовые примеры лежат в `data/config/`: `objects.json` (реле + датчик) и `version.json`.
Секреты (пароли WiFi, токены) в git не попадают. Сброс к заводским настройкам очищает NVS; объекты и версия остаются в LittleFS до перезаписи файловой системы.

## Версионирование и артефакты сборки

- Версия сборки формируется автоматически при `npm run build` (плагин `update-version` в `frontend/vite.config.js`) в формате `DD.MM.YYYY.HH.MM` и записывается в `data/config/version.json`. Файл обновляется при каждой сборке frontend, поэтому его изменения в git ожидаемы.
- Версия самого шаблона фиксируется в `CHANGELOG.md` (текущая — `1.1.0`).
- При выпуске новой версии шаблона обновите `CHANGELOG.md`; версия сборки прошивки
  обновляется автоматически. Версия в `frontend/package.json` — служебная и не связана
  с версией шаблона.
- После сборки `scripts/copy_bins.py` складывает артефакты в `bin/<MM-YYYY>/<DD-MM-YYYY>/` и переименовывает:
  - `firmware.bin` → `Device_FW_<version>.bin`;
  - `littlefs.bin` → `Device_FS_<version>.bin`.
- Каталог `bin/` в git не попадает — это локальный архив прошивок.
- Пошаговая процедура выпуска версии (предусловия, сборка, проверка, тег, GitHub Release) — в [`docs/development.md` §11](docs/development.md#11-процедура-релиза).

## Чеклист создания проекта

Проект создан из шаблона 2026-11-10; отмеченные пункты выполнены при создании.

- [x] Скопировать шаблон в новую папку без `.git` и выполнить `git init`.
- [x] Переименовать папку проекта и обновить название в `README.md`.
- [x] Изменить `name` в `frontend/package.json`, заголовок `<title>` и логотип `.logo` в `frontend/index.html`.
- [x] Изменить стартовые значения в `lib/AppConfig/include/AppConfig.hpp`: `DeviceConfig::deviceName` (`DP_Project`) и `WiFiConfig::apSsid` (`DP_Project-AP`).
- [x] Обновить `CHANGELOG.md` под новую версию проекта.
- [ ] Задать имя устройства при первом запуске через веб-интерфейс (сохраняется в NVS).
- [ ] Подключить WiFi через веб-интерфейс (сохраняется в NVS).
- [ ] Настроить интеграции через веб-интерфейс (сохраняется в NVS).
- [ ] Проверить пины в `lib/BoardPins/include/BoardPins.hpp`.
- [ ] Обновить `data/config/objects.json` под свои объекты.
- [x] Собрать frontend (`npm ci` + `npm run build`) и файловую систему (`buildfs`).
- [ ] Прошить прошивку + ФС и проверить старт AP + веб-интерфейс и API.

## Структура

```text
DP_Project/
├── .gitignore
├── .github/          # workflow автоматического релиза
├── LICENSE
├── README.md
├── CHANGELOG.md
├── platformio.ini
├── boards/
├── variants/
├── include/
├── src/
├── lib/
├── scripts/
├── data/
│   └── config/
├── docs/
├── memory-bank/
├── frontend/
├── bin/              # генерируется: артефакты сборки (в git не попадает)
└── tmp/              # генерируется: логи и отчёты прогонов (в git не попадает)
```

## Патчи и сборка

Скрипты `scripts/apply_all_patches.py`, `scripts/gzip_data.py`, `scripts/copy_bins.py` запускаются автоматически через `extra_scripts`. Патчи для сторонних библиотек находятся в `include/` и `scripts/patches/`.

## Troubleshooting

- `pio` не найден — используйте полный путь `%USERPROFILE%\.platformio\penv\Scripts\platformio.exe` или добавьте PlatformIO в `PATH`.
- После прошивки нет веб-интерфейса — соберите frontend (`npm run build`) до `buildfs`/`uploadfs` и повторно загрузите файловую систему.
- `UnicodeEncodeError` при сборке — обновите шаблон (в `scripts/gzip_data.py` вывод переведён на ASCII) или задайте `PYTHONIOENCODING=utf-8`.
- Патчи не применяются — удалите `.pio/libdeps` и пересоберите; проверьте вывод `scripts/apply_all_patches.py`.
- Плата не прошивается — проверьте USB-драйвер и порт, переведите плату в режим загрузчика (удерживайте `BOOT`, нажмите `RST`).

## Лицензия

Проект распространяется по лицензии **MIT** — полный текст в [LICENSE](LICENSE).

Шаблон можно свободно использовать в личных и коммерческих проектах, изменять,
распространять и продавать копии; условие — сохранить текст лицензии и уведомление
об авторских правах. Программа предоставляется «как есть», без гарантий.

Сторонние библиотеки распространяются под собственными лицензиями — список и
требования к релизным артефактам приведены в
[docs/development.md §10](docs/development.md#10-лицензия-и-сторонние-компоненты).
