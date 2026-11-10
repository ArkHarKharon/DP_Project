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

## 3. Ключевые зависимости (`lib_deps`)

Прямые зависимости (`platformio.ini`, `lib_deps` — точные версии, без `^`-диапазонов):

| Пакет | Версия | Лицензия | Примечание |
|---|---|---|---|
| `heltecautomation/Heltec ESP32 Dev-Boards` | 2.1.7 | MIT | пакет платы: драйвер `HT_SSD1306Wire`, LoRaWAN-стек |
| `bblanchon/ArduinoJson` | 7.4.3 | MIT | JSON |
| `mathieucarbou/ESPAsyncWebServer` | 3.6.0 | LGPL-3.0 | HTTP-сервер |
| `adafruit/Adafruit ADS1X15` | 2.6.2 | BSD | заготовка: установлен, в текущем коде не используется |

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
- Вкладки: Wi-Fi, Задержки, Интеграции, Объекты, Общее, Переменные, Пример.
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

## 8. Версии

- PlatformIO Core 6.2.0; платформа `espressif32` — версия не запинена, резолвится
  установленная (фактически 7.0.1); прямой зависимости от конкретной ревизии платформы нет.
- Версия прошивки и frontend фиксируется в `data/config/version.json`
  и отображается в веб-интерфейсе.
