# Changelog

Формат — [Keep a Changelog](https://keepachangelog.com/ru/1.1.0/).
Проект создан из шаблона `DP_Template` **v1.1.0** (2026-10-28); история шаблона
ведётся в его собственном репозитории и здесь не дублируется.

## [0.2.0] — 2026-11-30

### Добавлено
- `Bh1750Object` (`lib/DeviceObjects`): тип объекта `bh1750` — датчик освещённости
  GA302 (`BH1750FVI`) на шине `Wire1` (SDA 4 / SCL 3), переменная `illuminance` (lx).
  Объект read-only (`writable` = `false`), `setEnabled()` поддержан; при ошибке I2C
  или отсутствии датчика значение помечается недействительным, повторная
  инициализация — не чаще раза в 5 с (hot-plug).
- Минимальный драйвер BH1750FVI в `Bh1750Object.cpp` (power-on, continuous high-res,
  чтение 2 байт, `lux = raw / 1.2`). Внешняя библиотека драйвера **не** подключена:
  пакет `Heltec ESP32 Dev-Boards` содержит собственный глобальный класс `BH1750`
  (жёстко на `Wire`), и линковка двух драйверов даёт `multiple definition`.
- Регистрация типа `bh1750` в `src/main.cpp::registerObjectTypes()`.
- Объект `light1` (`variable` = `illuminance`, `address` = `35` / `0x23`) в
  `data/config/objects.json`.
- `BatteryMonitor` (`lib/BatteryMonitor`): напряжение и заряд батареи по ADC GPIO1
  (делитель ×4.9, измерение включается GPIO37 = HIGH — по примеру Heltec),
  усреднение 16 отсчётов раз в 5 с, кривая разряда 1S Li-ion,
  `valid()` / `voltage()` / `percent()`; настройки переопределяются build-флагами.
- Индикатор заряда на системной странице OLED: процент и иконка батареи в правом
  верхнем углу, при отсутствии данных — `--`; имя устройства обрезается по
  свободной ширине. `BatteryMonitor::begin()` вызывается в `setup()`,
  опрос — из `OledManager::updateDisplay()`.
- `GET /api/system/status`: блок `battery` (`valid`, `percent`, `voltage`) —
  API читает кэш `BatteryMonitor`, АЦП в async-обработчике не опрашивается.
- Диагностика на месте: скан `Wire1` при неудачном `begin()` датчика, первый замер
  батареи в Serial, сравнение `EN=LOW` / `EN=HIGH` в `BatteryMonitor::begin()`.
- `POST /api/nocode/variables/refresh` (без тела): внеочередной опрос объектов через
  `RTOSManager::requestDataUpdate()` — устройства не нужно ждать `objectsReadTimeoutMs`.
- Frontend: кнопка «↻ Обновить» на вкладке «Переменные» — вызывает `refresh`,
  ждёт цикл `objectReadTask` (300 мс) и перечитывает таблицу; во время запроса
  кнопка блокируется и показывает «Обновление…».

### Изменено
- Frontend, вкладка «Переменные»: показываются **все** объекты, включая датчики
  (`bh1750`) — убран фильтр по `var_float`/`var_bool`/`relay`; у read-only объектов
  колонка «Задание» = «—», значения и моки работают как раньше. Обновлена подсказка
  на вкладке. Пересборка: версия `01.12.2026.23.33`.
- Документация: тип `bh1750` в `docs/modules.md`, `docs/architecture.md`,
  `docs/configuration.md`, `docs/api.md` (`/api/nocode/object-types`).

### Проверено
- `pio run` — `SUCCESS`, 38.91 с (`tmp/verify/build_20261130_b2.log`).
- `pio run -t buildfs` — `SUCCESS`, 7.57 с (`tmp/verify/buildfs_20261130.log`).
- `pio run` после добавления `BatteryMonitor` — `SUCCESS`, 27.06 с
  (`tmp/verify/build_20261130_bat2.log`); `buildfs` — `tmp/verify/buildfs_20261201.log`.

### Проверено на железе (2026-12-01, COM5, Heltec WiFi LoRa 32 V4)
- Прошивка и FS залиты; устройство стартует, Wi-Fi STA, API `192.168.1.139`.
- `BH1750` (GA302) отвечает на `0x23`, `illuminance` в API: `7.50 → 35.00 lx`,
  `valid=true`, `unit=lx`.
- Батарея: делитель включается `GPIO37` (`EN=LOW ~0 мВ` → `EN=HIGH ~750 мВ`),
  калибровка по variant Meshtastic `heltec_v4` (`ADC_2_5db`, `×4.9×1.045`) —
  `3.81 В / 46 %` при заряде; значение доступно в `GET /api/system/status`.

---

## [0.1.0] — 2026-11-10

### Добавлено
- Проект **DP Project** создан из шаблона `DP_Template` v1.1.0: каркас прошивки
  (`lib/`, `src/`), frontend (`frontend/`), сборочные скрипты (`scripts/`),
  документация (`docs/`) и Memory Bank (`memory-bank/`).
- Memory Bank инициализирован под проект: `index.md` (манифест), уровни L0
  (`activeContext.md`, `plan.md`), L1 (`systemPatterns.md`, `techContext.md`),
  L2 (`progress.md`, `projectbrief.md`, `productContext.md`).
- Репозиторий инициализирован (`git init`), первый коммит — чистая база шаблона.

### Изменено
- Идентичность проекта отделена от шаблона: `README.md`, `docs/README.md`,
  `docs/development.md` описывают проект на базе шаблона, а не сам шаблон.
- `lib/AppConfig/include/AppConfig.hpp`: `DeviceConfig::deviceName` —
  `DP_Project`, `WiFiConfig::apSsid` — `DP_Project-AP`.
- Frontend: `name` в `frontend/package.json` и `frontend/package-lock.json` —
  `dp-project-frontend`; `<title>` и логотип в `frontend/index.html` — `DP Project`.
- `src/main.cpp`: заголовок файла и баннер в Serial — `DP Project`.
- `lib/HttpServer`: fallback-страница без собранного frontend — `DP Project - ...`.
- `docs/api.md`, `docs/configuration.md`, `lib/AppConfig/ReadMe.md`,
  `docs/development.md`: значения по умолчанию `DP_Project` / `DP_Project-AP`.
- `docs/testing-report.md` переименован в отчёт по тестированию базового шаблона.

### Удалено
- Артефакты аудита и истории шаблона, не относящиеся к проекту:
  `memory-bank/reports/` (`audit_2026-11-02`, `audit_2026-11-03`,
  `state_assessment_2026-11-03`) и `memory-bank/plan-archive.md`.
- Служебные каталоги шаблона `.git/`, `.pio/`, `bin/`, `tmp/`,
  `frontend/node_modules/` в новый проект не переносились.
