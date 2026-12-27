# Changelog

Формат — [Keep a Changelog](https://keepachangelog.com/ru/1.1.0/).
Проект создан из шаблона `DP_Template` **v1.1.0** (2026-10-28); история шаблона
ведётся в его собственном репозитории и здесь не дублируется.

## [0.4.17] — 2026-12-27

### Изменено (вкладка «История» — читаемость)
- Графики напряжения и освещённости: канвасы получили CSS (`width: 100%`) — до
  этого оставались 300×180 при колонке 727 px. На графиках появились границы
  загрузок (красный пунктир) и подписи сегментов `b6`, `b8`, … — подпись рисуется,
  только если сегмент шире 40 px (иначе короткие загрузки давали кашу
  `b9 b10 b11 b12`), с белой обводкой поверх линии. В легендах добавлено среднее
  (`ср. 3.97`).
- Таблица «Последние точки»: колонки строятся по данным — `CO₂`/`T`/`RH`, пока
  таких датчиков нет, не показываются (было 8 колонок, 3 из них всегда `—`);
  числовые колонки выровнены по правому краю, `font-variant-numeric: tabular-nums`,
  полная сетка заменена горизонтальными линиями, зебра и подсветка строки под
  курсором, `—` приглушены. По умолчанию 20 строк, чекбокс «все 50» — все.
- Подсказка сокращена; формат строки и правила графиков — в раскрывающемся блоке
  «Как читать графики и строки».
- `.content` получил нижний отступ 76 px: фиксированная кнопка «Сохранить» больше
  не перекрывает последние строки таблиц.

### Проверено (2026-12-27, `192.168.1.15`)
- `npm run build` — версия `27.12.2026.15.09` (`style.css` 5.37 kB / gzip 1.61,
  `bundle.js` 30.73 kB / gzip 10.12), `buildfs` 2 097 152 Б, ФС залита по HTTP OTA.
- Скриншоты вкладки (headless Chrome, CDP): до — 8 колонок с тремя `—`, канвасы
  300 px, 50 строк; после — 5 колонок, графики во всю ширину, 20 строк, подписи
  `b6/b8/b11` без наложений.
- `tmp/verify/ui_check.mjs`: `jsErrors: none`, `tableRows: 20`, легенды
  «точек: 59, 3.82…4.15 В, ср. 3.97, загрузок: 8» и «…лк, ср. 217.8…».
  Смоук API: **PASS=45, FAIL=0**.

## [0.4.16] — 2026-12-27

### Добавлено
- `lib/TimeSync` — часы реального времени без RTC: SNTP (`configTime`, серверы
  `pool.ntp.org` / `time.google.com` / `time.cloudflare.com`, ресинк раз в час,
  `sntp_set_time_sync_notification_cb` для источника) и ручная установка от
  клиента `POST /api/system/time {"epoch": <unix>}` (`settimeofday`, допустимо
  1700000000…4102444800). Системные часы платы — UTC, локальное время считает
  клиент.
- История измерений: в строку JSONL добавлено поле `epoch` (после `boot`):
  `{"up":…,"boot":9,"epoch":1798372734,"co2":…,"temp":…,"rh":…,"lux":…,"mv":…}`;
  `null`, если часы не синхронизированы (строки старше 0.4.16 поля не содержат).
- `/api/system/status` → блок `time: {synced, source, epoch}`;
  `/api/telemetry/info` → `timeSynced`, `timeSource`, `epoch`.
- Веб-интерфейс: колонка «время» в таблице истории, подписи графиков по реальным
  часам (`дд.мм чч:мм`) с откатом на `uptime (bN)`, строка «Часы платы» в
  карточке «Хранилище»; если `time.synced = false`, UI один раз за сессию
  отправляет время браузера в `POST /api/system/time`.
- `scripts/api_smoke_test.ps1`: негативная проверка `POST /api/system/time`
  (`epoch = 1` → 400), чтобы не переводить источник часов в `client`.

### Проверено (2026-12-27, `192.168.1.15`)
- SNTP поднялся сам: `time = {synced: true, source: "ntp", epoch: 1798372754}` =
  27.12.2026 14:59:14 (UTC+3) через ~20 с после прошивки; после перезагрузки —
  снова `ntp`, расхождение с часами ПК 1 с.
- Новая строка истории: `{"up":11,"boot":9,"epoch":1798372734,…}` (строки до
  0.4.16 — без `epoch`).
- `POST /api/system/time` с epoch от ПК → `200 {"status":"ok","epoch":…}`,
  `time.source` стал `client`; `{"epoch":1}` → `400`; после перезагрузки SNTP
  вернул `source: "ntp"`.
- Headless Chrome (CDP): «Часы платы» = `27.12 15:00:10 (ntp)`, первая строка
  таблицы — `27.12 14:59:51`, легенды «загрузок: 5», **jsErrors: none**.
- Сборки: `npm run build` — версия `27.12.2026.14.56` (`bundle.js` 29.02 kB /
  gzip 9.52); `pio run` — Flash 1 197 477 Б (57.1 %), RAM 51 096 Б; `buildfs`
  2 097 152 Б; прошивка и ФС залиты по HTTP OTA.

### Замечания
- Пока часы не синхронизированы (нет интернета и клиент ещё не открывал UI),
  строки получают `epoch: null`.
- При периоде 2 мин и `maxBytes` = 2 МБ поле `epoch` (+18 Б/строка) сокращает
  кольцо с ~38 до ~32 суток.

## [0.4.15] — 2026-12-27

### Добавлено (веб-интерфейс)
- Вкладка **«История»** (`frontend/index.html`, `main.js`): счётчики раздела
  `telemetry` (`records`, `bytes`, `segments`, `totalBytes`/`usedBytes`, `boot`,
  `lastUp`), форма записи (секция `telemetry`: `enabled`, период в секундах,
  лимит кольца в МБ → `POST /api/config?section=telemetry`), графики напряжения
  и освещённости по последним точкам (`tail=60/200/1000`), таблица последних 50
  точек, «Очистить историю» (`POST /api/telemetry/clear`, с подтверждением).
- `frontend/src/config.js`: секция `telemetry` в `CONFIG_SECTIONS`, маршруты
  `telemetryInfo`/`telemetryLog`/`telemetryClear`; `api.js` — `fetchTelemetryInfo`,
  `fetchTelemetryTail`, `clearTelemetry`, `parseTelemetryLines`.
- «Питание»: график напряжения теперь по истории устройства
  (`/api/telemetry?tail=500`); `localStorage` (`dp_power_history_v1`) остался
  fallback'ом для прошивок без `/api/telemetry` — в этом режиме видна кнопка
  «Очистить локальную историю».
- Графики: `drawPowerChart` разобран на общий `drawSeriesChart` (`ordinal`,
  `xLabel`, `legendText(pts)`, `minSpan`, `decimals`). Ось X — по порядку точек:
  `uptime` сбрасывается на каждой загрузке, и числовая ось давала «зигзаг» на
  границе загрузок; подписи концов — `uptime (boot N)`, в легенде число загрузок.
- `scripts/api_smoke_test.ps1`: добавлены `GET /api/telemetry/info`,
  `GET /api/telemetry?tail=3` и секция `telemetry` в перечне конфигураций
  (41 → 44 проверки).

### Проверено (2026-12-27, `192.168.1.15`)
- `npm run build` — версия `27.12.2026.14.40`: `index.html` 22.93 kB (gzip 5.06),
  `style.css` 4.69 kB (1.43), `bundle.js` 27.84 kB (9.19).
- `pio run -e heltec_wifi_lora_32_V4`: Flash 1 187 629 Б (56.6 %), RAM 51 044 Б;
  `buildfs` — 2 097 152 Б; ФС залита по HTTP OTA (`200`).
- Headless Chrome (CDP, `tmp/verify/ui_check.mjs`): меню содержит «history»,
  `appStatus` = «Конфигурация загружена.», сплэш скрыт; вкладка «История»:
  `mounted: смонтирован`, `records 42`, `bytes 3.1 КБ`, `segments 1`,
  `12.0 КБ / 9.88 МБ`, `boot 8`, `lastUp 11 с (0:00:11)`, легенды
  «точек: 42, 3.82…4.04 В, загрузок: 3» и «25.0…335.0 лк, загрузок: 3»,
  таблица 42 строки, форма `enabled=true / 120 / 2`; «Питание»: легенда
  «точек: 42, 3.82…4.04 В (история устройства, загрузок: 3)», кнопка локальной
  очистки скрыта; **jsErrors: none**.
- Сохранение формы (CDP, `tmp/verify/ui_save_check.mjs`): период 240 с →
  `{"enabled":true,"intervalMs":240000,"maxBytes":2097152}`, возврат 120 с →
  `intervalMs 120000`.
- Смоук API: **PASS=44, FAIL=0**.

### Не проверено
- ротация сегмента и обрезка кольца по `maxBytes` на реальных данных — как и
  раньше, только логика;
- вёрстка вкладки на узких экранах (мобильный вид) — проверялся DOM и текст.

## [0.4.14] — 2026-12-27

### Добавлено
- **История измерений в отдельном разделе LittleFS `telemetry`** (9.875 МБ):
  модуль `lib/Telemetry` (`TelemetryStore`, `TelemetryReader`), задача
  `telemetryTask` (core 1, стек 4096, приоритет 1), секция конфига `telemetry`
  (`enabled`, `intervalMs` = 120 000 мс, `maxBytes` = 2 МБ ≈ 38 суток),
  `TelemetryAPI`: `GET /api/telemetry/info`, `GET /api/telemetry?tail=N|all=1`
  (chunked `application/x-ndjson`), `POST /api/telemetry/clear`.
- Формат — JSONL, строка на снимок всех датчиков:
  `{"up":172800,"boot":3,"co2":612,"temp":21.4,"rh":48.2,"lux":55.3,"mv":3740}`
  (нет данных → `null`). Сегменты `/seg_00001.jsonl` по 512 КБ, кольцо по
  `maxBytes`, метаданных нет — состояние восстанавливается по каталогу.
- Своя таблица разделов `partitions/heltec_v4_16mb.csv`
  (`board_build.partitions`): `app0`/`app1` по 2 МБ, `telemetry` 9.875 МБ,
  `spiffs` 2 МБ, `coredump` 64 КБ; `nvs`/`otadata`/`coredump` — на смещениях
  `default_16MB.csv`.

### Исправлено
- `OtaManager::beginUpdate()`: `Update.begin(size, U_SPIFFS, -1, LOW, "spiffs")` —
  метка обязательна, подтип `spiffs` теперь у двух разделов (`telemetry` идёт в
  таблице раньше, PlatformIO берёт последний раздел ФС для `buildfs`).
- `LittleFS` отдаёт имена файлов без ведущего `/` — `TelemetryStore::scan()`
  нормализует путь (иначе `open()`/`remove()` не находили файл: чтение отдавало
  пустоту, `lastUp` был 0).

### Проверено на железе (2026-12-27, `192.168.1.15`, COM5)
- USB-прошивка (таблицу разделов OTA не меняет): `upload` — SUCCESS 48.18 с,
  `uploadfs` — SUCCESS 35.09 с. Таблица в образе: `app0` 2M @0x10000,
  `app1` 2M @0x210000, `telemetry` 10112K @0x410000, `spiffs` 2M @0xdf0000,
  `coredump` 64K @0xff0000. NVS не тронут — Wi-Fi и конфиг сохранились;
  `telemetry` отформатирован при первом старте (`mounted:true`,
  `totalBytes 10354688`), `freeSketchSpace` = 2 097 152, `fs` 98 304 / 2 097 152.
- OTA прошивки и ФС после смены таблицы: FW 1 188 080 Б → `200`, `app1 → app0`;
  ФС 2 097 152 Б → `200` (образ ФС вдвое меньше прежнего); версия на устройстве
  `27.12.2026.13.19`.
- Запись: `{"up":121,"boot":3,…,"lux":36.7,"mv":3819}` — 72–74 Б на строку;
  `records`/`bytes`/`lastUp` растут; первая точка после старта — через 10 с
  (BatteryMonitor успевает набрать окно, `mv` не `null`).
- Кольцо переживает перезагрузку (склейка сессий по `boot`), OTA прошивки
  (boot 3 → 5) и OTA ФС (boot 5 → 6): `records` и все строки сохраняются.
- `?tail=N` и `?all=1` отдают ndjson, `POST /api/telemetry/clear` → `200`,
  счётчики 0. Смена `intervalMs` действует со следующей итерации задачи.

### Не проверено
- ротация сегмента (512 КБ ≈ 6900 строк) и обрезка кольца по `maxBytes` на
  устройстве не накатывались — только логика подсчёта;
- блока истории в веб-интерфейсе нет (только API).

## [0.4.13] — 2026-12-27

### Добавлено
- Память в `GET /api/system/status`: `heapSize`, `psramSize`, `psramFree`,
  `sketchSize`, `freeSketchSpace` и блок `fs` (`usedBytes`/`totalBytes` по
  LittleFS). Запас heap/PSRAM/ФС теперь виден из API, без Serial-лога; в UI
  поля попадают в сырой JSON вкладки «Питание».
- `docs/api.md` — пример ответа и расшифровка новых полей.

### Проверено на железе (2026-12-27, `192.168.1.15`)
- Сборка: `pio run -e heltec_wifi_lora_32_V4` — `SUCCESS` 92.97 с (холодная,
  `.pio` отсутствовал): Flash 1 162 421 Б (17.7 %), RAM 50 956 Б (15.6 %);
  `buildfs` — `SUCCESS` 14.40 с; артефакты
  `bin/12-2026/27-12-2026/Device_FW|FS_27.12.2026.12.37.bin`.
- `npm ci` + `npm run build` — версия `27.12.2026.12.37` (UI не менялся:
  `index.html` 17.19 kB / gzip 4.10, `style.css` 4.69 kB / 1.43,
  `bundle.js` 21.72 kB / 7.44).
- HTTP OTA: прошивка 1 162 880 Б — `200`, `app1 → app0`; ФС 3 538 944 Б —
  `200`; версия на устройстве `27.12.2026.12.37`.
- Статус после прошивки: `heapSize 351492`, `freeHeap 216640`,
  `heapMin 216632`, `maxAllocHeap 204788`, `sketchSize 1162880`,
  `freeSketchSpace 6553600`, `fs.usedBytes 98304`, `fs.totalBytes 3538944`.

### PSRAM: на модуле отсутствует
- Штатная сборка (sdkconfig `qio_qspi`, quad-режим): `psramSize 0`.
- Проба octal-режима (`memory_type = qio_opi`; в sdkconfig
  `CONFIG_SPIRAM_IGNORE_NOTFOUND=1`, поэтому плата грузится и без PSRAM):
  FW 1 166 320 Б (Flash 1 165 861 Б, 17.8 %) — плата загрузилась штатно,
  `psramSize` по-прежнему `0`.
- Вывод: PSRAM (ни quad, ни octal) у платы нет, включать нечего. Пробная среда
  из `platformio.ini` удалена, на устройство возвращена штатная прошивка.
- Побочное: после удаления пробной среды PlatformIO очистил `.pio/build`
  (включая каталог основной среды) — штатная сборка пересобрана (69.23 с).

### Не проверено
- Вкладка «Питание» в браузере: новых полей в UI нет, они видны только в сыром
  JSON.

## [0.4.12] — 2026-12-22

### Добавлено
- `POWER_WIFI_PS_MODE` (0/1/2 = `WIFI_PS_NONE` / `MIN_MODEM` / `MAX_MODEM`):
  `WiFiManager::connectSTA()` вызывает `WiFi.setSleep(...)` **после**
  `WiFi.mode(WIFI_STA)` (до этого вызов — no-op в arduino-esp32 2.0.17). Нужен
  для A/B по току: `MIN_MODEM` (по умолчанию) против `MAX_MODEM` (сон до
  DTIM-маяка). Фактический режим — `wifi.psMode` в `/api/system/status`.
- `docs/architecture.md` §11, `BoardPins.hpp` — описание флага.

### Замер 6 ч (2026-12-22, 13:17–19:31, 370 точек, `scripts/power_log.py`)
- Экран погашен во всех точках, `psMode min_modem`, `tx 20 дБм`, перезагрузок нет.
- Наклон: 13:17–15:16 `−3.5 п.п./ч` (105 мА — релаксация после заряда),
  15:16–17:16 и 17:16–19:16 — `−2.5 п.п./ч` → **≈75 мА** при 3 А·ч.
- Сходится с мультиметром: 100 мА с экраном = 75 + ~25 (OLED) → ёмкость ~3 А·ч.
- **3 А·ч / 75 мА ≈ 40 ч**; экран и FEM уже не виноваты — остаётся Wi-Fi.

### Полная разрядка (2026-12-22 12:06 → 2026-12-23 23:11, 895 точек)
- Старт: полный заряд `4.16 В` (~96 %) 22.12 12:06; логгер — 13:17 → 22:05
  (521 точка), разрыв 18.7 ч (ПК выключен), 23.12 16:49 → 23:11 (376 точек).
- Наклон в разрыве **−20.8 мВ/ч** — совпал с −20 мВ/ч до разрыва (интерполяция
  корректна, аномалий не было); RSSI −15…−56 на расход не влиял.
- Конец: **23.12 23:11:28, 2.90 В** (median 584 мВ), `uptime 49.34 ч` — ни одной
  перезагрузки; после этого устройство пропало из сети (brownout/защита).
  Последние 11 мин: 3.01 → 2.90 В (−0.6 В/ч) — «колено» разряда.
- **Автономность: 35.1 ч** от полного заряда до отключения (экран погашен,
  `min_modem`, CPU 80 МГц, FEM off). Средний ток: 68 мА (2.5 А·ч), **74 мА
  (2.7 А·ч)**, 82 мА (3 А·ч). Мультиметр (100 мА с экраном = 75 + ~25 OLED)
  указывает на **≈2.7 А·ч**.
- Было ~24 ч до правок (множитель, экран, FEM, 30 с) → стало **~35 ч**.

### Проверено
  1 161 333 Б, RAM 50 956 Б); `buildfs` — `SUCCESS` 9.28 с; артефакты
  `bin/12-2026/22-12-2026/Device_FW|FS_22.12.2026.19.32.bin`.

### Не проверено на железе
- 0.4.12 не заливалась; режим `MAX_MODEM` не измерялся.

## [0.4.11] — 2026-12-22

### Исправлено
- `scripts/power_log.py`: дробные в CSV пишутся с десятичной запятой
  (`--csv-decimal comma`, по умолчанию) — русский Excel больше не принимает
  «4.1», «4.10», «3.6» за даты (дд.мм) и не портит колонку напряжения; для
  машинного разбора — `--csv-decimal dot`.
- XLSX перезаписывается после каждой точки (`--xlsx-every 1` по умолчанию, было
  30): в нём числа типизированы, Excel-импорт CSV не нужен.
- Занятый файл (открыт в Excel) больше не сбивает опрос: `PermissionError` на CSV
  ловится отдельно («CSV занят…»), перезапись XLSX — через `safe_write_xlsx`
  («XLSX занят…»).

### Проверено
- `py_compile` — OK; запуск на устройстве: CSV
  `…;55564;4,1;89;да;826;828;825;828;16;4,96;да;-39;6;min_modem;20;да;80;215144;7,5`,
  XLSX создан после первой точки (`rows: 2`, 20 колонок, числа типизированы).
- Причина «дат» найдена по логу: `[Errno 13] Permission denied` на CSV — файл был
  открыт в Excel (одна точка потерялась); сам CSV в порядке (один BOM, `;`).

### Не проверено
- Открытие новых CSV/XLSX в Excel вручную (структура проверена по XML).

## [0.4.10] — 2026-12-21

### Добавлено
- `scripts/power_log.py` — сбор датапоинтов питания устройства в CSV и XLSX:
  опрашивает `GET /api/system/status` (+ `/api/nocode/variables`) каждые
  `--interval` с (по умолчанию 60), CSV дописывается построчно (utf-8-sig, `;`),
  XLSX перезаписывается каждые `--xlsx-every` точек (30) и при выходе. Колонки:
  время, uptime, V батареи, заряд, медиана/сырой/min/max АЦП, множитель, ключ
  делителя, RSSI, канал, режим Wi-Fi PS, TX, экран погашен, CPU, куча,
  освещённость. Лист «Сводка»: длительность, ΔV, наклон В/ч, заряд по OCV,
  оценка тока при `--capacity` (3.0 А·ч). `--once` — одна точка.
  Причина: телеметрия устройства несёт только значения объектов, а батарея и
  статус — только в `/api/system/status`.
- `docs/development.md` §3: описание утилиты.

### Проверено
- `python -m py_compile scripts/power_log.py` — OK.
- `--once` на устройстве: строка CSV
  `2026-12-21 21:59:14;498;3.6;15;да;726;727;725;727;16;4.96;да;-20;6;min_modem;20.0;да;80;215492;40.0`,
  XLSX создан (7 093 Б).
- Короткий прогон (`--interval 2 --xlsx-every 1`, 9 с): 4 точки в CSV, XLSX
  перезаписан, в книге листы «Данные» и «Сводка» с подписями метрик.

### Не проверено
- Длительный (часы) сбор на реальном разряде — не запускался.

## [0.4.9] — 2026-12-21

### Изменено
- `data/config/objects.json`: удалены тестовые объекты из шаблона — `relay1`
  («Test Relay», `relay`, GPIO 5) и `temp1` (`var_float`, `temperature`); остался
  только датчик освещённости `light1` (`bh1750`, `illuminance`).
- `scripts/api_smoke_test.ps1`: разделы 4–5 больше не зависят от `relay1` и
  `temperature` — скрипт сам создаёт временные `tmp_float` (`var_float`) и
  `tmp_bool` (`var_bool`), прогоняет запись/восстановление/мок/override и удаляет
  их в конце.
- `docs/configuration.md` §3: примечание, что поставляемый `objects.json` содержит
  только `light1`, а примеры `relay`/`var_float`/`var_bool` — форматы для своих
  объектов.

### Проверено
- `npm run build` — версия `21.12.2026.21.49`.
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 8.86 с
  (`[gz] objects.json` пересобран); артефакты
  `bin/12-2026/21-12-2026/Device_FW_21.12.2026.21.49.bin` (прошивка 0.4.7 без
  изменений) и `Device_FS_21.12.2026.21.49.bin` (3 538 944 Б).
- В `data/config/objects.json.gz` и в `.pio/build/.../littlefs.bin` — только
  `light1`, строк `relay1` и `temp1` нет.

### Не проверено на железе
- ФС `21.12.2026.21.49` на устройство не заливалась: на нём пока `objects.json`
  с `relay1`/`temp1` (ФС `21.12.2026.21.34`, прошивка 0.4.7). После заливки ФС
  эти объекты исчезнут из UI и API.

### Проверено на железе (2026-12-21, `192.168.1.139`)
- ФС `21.12.2026.21.49` (0.4.8 + 0.4.9) — HTTP OTA: `200` за 23.6 с, рестарт;
  `GET /api/system/ota` → версия `21.12.2026.21.49`.
- `GET /api/nocode/objects` → только `light1` (`bh1750`); `GET /api/nocode/variables`
  → одна переменная `illuminance` (`58.33 lx`); `relay1` и `temperature` исчезли.
- Устройство отдаёт новую страницу: `index.html` с `placeholder` у поля
  «Отключение экрана», `bundle.js` побайтово совпадает с локальным
  `data/bundle.js` (21 723 Б).
- `timeouts` в NVS: `displayOffTimeoutMs 30000`; `oled.asleep = true` на uptime
  47 с (экран уходит в сон); `battery.voltage 3.60 В / 15 %`, `medianMv 726`,
  `multiplier "4.9600"`.

## [0.4.8] — 2026-12-21

### Исправлено
- UI «Задержки»: пустые/нечисловые поля больше не отправляются как `0`. Раньше
  `Number('') === 0`, и если ключа `displayOffTimeoutMs` в NVS ещё не было (UI
  показывал пустое поле), первое же сохранение записывало `displayOffTimeoutMs = 0`
  — «экран горит всегда». Поймано на устройстве 2026-12-21: в NVS стоял `0`,
  `oled.asleep = false` на 106-й секунде; после возврата `30000` экран ушёл в сон
  (`oled.asleep = true`). Теперь `saveTimeouts()` читает поля через
  `readNumberField()` и не шлёт незаполненные ключи (сервер сохраняет текущие
  значения), у поля появился `placeholder="30000"`.
- Версия ФС `21.12.2026.21.46`; `buildfs` — `SUCCESS` 8.74 с; артефакты
  `Device_FW_21.12.2026.21.46.bin` (прошивка 0.4.7 без изменений) и
  `Device_FS_21.12.2026.21.46.bin`.

### Не проверено на железе
- ФС 0.4.8 на устройство не заливалась отдельно; проверена в составе ФС
  `21.12.2026.21.49` (0.4.8 + 0.4.9) — см. блок «Проверено на железе» в 0.4.9.

## [0.4.7] — 2026-12-21

### Добавлено
- Выключение LoRa FEM (GC1109 / KCT8103L) в `setup()`: GPIO7 (EN LDO питания),
  GPIO2 (CSD), GPIO46 (CPS) переводятся в выход и в `LOW`. Причина: прошивка
  радио не использует, а после сброса эти пины плавают — замер 2026-12-21 показал
  на GPIO7 **2.13 В** (выше порога EN LDO ~1.2 В), то МШУ мог оставаться
  запитанным (лишние десятки мА к измеренным ~100 мА с экраном / пику 140 мА).
- `BoardPins.hpp`: флаг `POWER_LORA_FEM_OFF` (по умолчанию 1), пины
  `LORA_FEM_PIN_POWER` / `_CSD` / `_CPS`; в Serial — `[Power] LoRa FEM off: …`.
- `docs/architecture.md` §11 (мера в таблице), `docs/configuration.md` (примечание
  про пины FEM).

### Проверено
- `npm run build` — версия `21.12.2026.21.34` (UI не менялся).
- `pio run -e heltec_wifi_lora_32_V4` — `SUCCESS` 25.43 с
  (`tmp/verify/build_femoff_20261221.out.log`): Flash 1 161 333 Б (17.7 %),
  RAM 50 956 Б (15.6 %).
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 8.74 с; артефакты
  `bin/12-2026/21-12-2026/Device_FW_21.12.2026.21.34.bin` (1 161 792 Б) и
  `Device_FS_21.12.2026.21.34.bin`.

### Не проверено на железе
- 0.4.7 на устройство не заливалась; эффект гашения FEM по току и уровни на
  GPIO2/46 после прошивки ещё не измерялись.

### Проверено на железе (2026-12-21, `192.168.1.139`)
- ФС `21.12.2026.21.34` — HTTP OTA: `200` за 22.6 с, рестарт; прошивка 0.4.7 —
  espota `SUCCESS` 50.39 с, `Result: OK`, раздел `app0 → app1`.
- `GET /api/system/status` после прошивки: `battery.multiplier "4.9600"`,
  `medianMv 727`, **`voltage 3.60–3.61 В`** при 3.60 В на клеммах по мультиметру,
  `percent 15–16 %` (было 37–39 %) — правка множителя 4.96 подтверждена.
- Обнаружено: в NVS `timeouts.displayOffTimeoutMs = 0` («экран горит всегда») —
  `oled.asleep = false`; вероятная причина — UI-баг с пустым полем (см. 0.4.8).
  После POST `displayOffTimeoutMs = 30000` статус показал `oled.asleep = true`
  на uptime 130 с.
- Не подтверждено мультиметром: GPIO7 после прошивки (ожидание 0 В), эффект
  гашения FEM по току; замер тока после возврата 30 с не выполнялся.

## [0.4.6] — 2026-12-21

### Изменено
- `BAT_ADC_MULTIPLIER`: `4.9` → **`4.96`** — фактическое отношение делителя по
  замерам мультиметром: батарея 3.62 В, GPIO1 0.73 В → 4.96. Медиана АЦП
  (`medianMv` 729–730 мВ) совпала с 0.73 В по мультиметру (расхождение 0.1 %) —
  АЦП и калибровка на `ADC_2_5db` точны. Ожидаемое показание:
  `0.7295 × 4.96 = 3.62 В`, как на мультиметре; процент ~18 % вместо 39–40 %.
- `lib/BatteryMonitor/ReadMe.md`, `docs/troubleshooting.md`, `docs/api.md`
  (пример `"multiplier": "4.9600"`).

### Проверено
- `npm run build` — версия `21.12.2026.20.57` (UI не менялся).
- `pio run -e heltec_wifi_lora_32_V4` — `SUCCESS` 25.42 с
  (`tmp/verify/build_bat496_20261221.out.log`): Flash 1 161 205 Б (17.7 %),
  RAM 50 956 Б (15.6 %); в образе `Device_FW_21.12.2026.20.57.bin` есть float
  `4.96` и нет `4.9`.
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 8.86 с; артефакты
  `bin/12-2026/21-12-2026/Device_FW_21.12.2026.20.57.bin` и
  `Device_FS_21.12.2026.20.57.bin` (3 538 944 Б).

### Не проверено на железе
- Прошивка 0.4.6 на устройство не заливалась; проверено в составе 0.4.7 —
  `battery.voltage 3.60–3.61 В` при 3.60 В по мультиметру (см. 0.4.7).

## [0.4.5] — 2026-12-21

### Изменено
- `BAT_ADC_MULTIPLIER`: `5.1205` (`4.9 × 1.045`) → **`4.9`**. Замер 2026-12-21:
  мультиметр на клеммах батареи 3.62 В, устройство показывало 3.73–3.74 В при
  медиане АЦП 729–730 мВ → эффективное отношение 4.962. Поправка `1.045` взята
  из `meshtastic` `heltec_v4`, где компенсирует их путь чтения; у нас
  `analogReadMilliVolts()` калибрует по eFuse, и поправка только завышала
  (+3.2 % вместо −1.2 % при 4.9). На крутом участке OCV это давало 39–40 %
  вместо реальных ~12–18 %.
- `lib/BatteryMonitor/ReadMe.md`, `docs/troubleshooting.md`, `docs/api.md`
  (пример `"multiplier": "4.9000"`).

### Проверено
- `npm run build` — версия `21.12.2026.20.52` (UI не менялся).
- `pio run -e heltec_wifi_lora_32_V4` — `SUCCESS` 28.87 с
  (`tmp/verify/build_batmult_20261221.out.log`): Flash 1 161 209 Б (17.7 %),
  RAM 50 956 Б (15.6 %).
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 8.64 с; артефакты
  `bin/12-2026/21-12-2026/Device_FW_21.12.2026.20.52.bin` и
  `Device_FS_21.12.2026.20.52.bin` (3 538 944 Б).

### Не проверено на железе
- Прошивка с множителем `4.9` на устройство не заливалась; ожидаемое показание
  при медиане 729 мВ — 3.57–3.58 В против 3.62 В по мультиметру.

## [0.4.4] — 2026-12-21

### Изменено
- Вкладка «Питание»: период автообновления увеличен с 10 с до 1 минуты
  (`POWER_AUTO_REFRESH_MS = 60000`) — реже будим Wi-Fi во время наблюдения.
- Минимальный интервал точки истории — 50 с (`POWER_HISTORY_MIN_GAP_MS = 50000`)
  вместо 60 с: при периоде 60 с разная длительность fetch давала интервал 59,8 с,
  и точка очередной автоитерации молча пропускалась. Ручные нажатия «↻ Обновить»
  чаще раза в 50 с точку по-прежнему не пишут.
- Подписи: тумблер «автообновление 1 мин», подсказка «не чаще раза в 50 с, до 500
  измерений (≈ 8 ч при опросе раз в минуту)»; `docs/configuration.md` §6.

### Проверено
- `npm run build` — версия `21.12.2026.20.16` (`data/index.html` 17.17 kB,
  `style.css` 4.69 kB, `bundle.js` 21.65 kB); в бандле `5e4` (min gap) и `6e4`
  (период).
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 8.87 с; артефакты
  `bin/12-2026/21-12-2026/Device_FW_21.12.2026.20.16.bin` и
  `Device_FS_21.12.2026.20.16.bin` (3 538 944 Б).
- UI-смоук `tmp/uitest/run_ui_smoke.py` — 14/14 PASS (добавлена проверка подписи
  «автообновление 1 мин»).

### Проверено на железе (2026-12-21, `192.168.1.139`)
- ФС `21.12.2026.20.16` (3 538 944 Б) — HTTP OTA `POST /api/system/ota?target=fs`
  (`tmp/ota_fs_upload.py`, `Content-Type: application/octet-stream`): `200` за 26.6 с,
  `{"status":"ok","target":"fs","bytes":3538944,"reboot":true}`; `GET /api/system/ota`
  → версия `21.12.2026.20.16`.
- Устройство отдаёт новую страницу (все ответы в gzip): `/` содержит
  «автообновление 1 мин» (и не содержит «10 с»), `/bundle.js` — `z=5e4` (min gap
  50 с) и `B=6e4` (период 60 с), `/config/version.json` → `21.12.2026.20.16`.
- Headless Chrome с устройства: пункт «Питание», тумблер «автообновление 1 мин»,
  ошибок JS в консоли нет.
- Наблюдение по батарее: `3.88 В / 61 %` (после прошивки 20:12) → `3.69 В / 31 %`
  при `uptime 1215 с` — нужно понять, снимали ли зарядку, или расход выше оценки.

### Не проверено на железе
- Клик по вкладке «Питание» и накопление истории/график в реальном браузере.

## [0.4.3] — 2026-12-21

### Добавлено
- Вкладка «Питание» в веб-конфигураторе (только чтение, `GET /api/system/status`):
  батарея (напряжение, процент, полоса, `rawMv`/`medianMv`/`minMv`/`maxMv`,
  множитель, `dividerOn`), режим энергосбережения (`wifi.psModeName`,
  `wifi.sleepRequested`, `txPowerDbm`, `rssi`, `channel`, `oled.*`, `cpuFreqMHz`),
  значение `displayOffTimeoutMs` из вкладки «Задержки» и сворачиваемый сырой JSON
  статуса.
- «↻ Обновить» (один запрос) и тумблер «автообновление 10 с» (по умолчанию
  выключен, при уходе с вкладки гаснет) — автоопрос сам расходует батарею.
- История напряжения в `localStorage` браузера (`dp_power_history_v1`, до 500
  точек, точка не чаще раза в минуту) и график на canvas без библиотек; кнопка
  «Очистить историю».
- На прошивке старше 0.4.2 поля энергосбережения показываются как
  «— (нужна прошивка 0.4.2+)».

### Изменено
- `docs/configuration.md` §6: список вкладок и описание «Питания»;
  Memory Bank (`techContext.md` §6).

### Проверено
- `npm run build` — версия `21.12.2026.20.04` (`data/index.html` 17.10 kB,
  `style.css` 4.69 kB, `bundle.js` 21.65 kB).
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 9.37 с
  (`tmp/verify/buildfs_powertab_20261221.out.log`); артефакты
  `bin/12-2026/21-12-2026/Device_FW_21.12.2026.20.04.bin` (1 161 664 Б, прошивка
  0.4.2 без изменений) и `Device_FS_21.12.2026.20.04.bin` (3 538 944 Б).
- UI-смоук без устройства (`tmp/uitest/run_ui_smoke.py`: локальный мок `/api/*` +
  headless Chrome `--dump-dom`): вкладка открывается, отрисованы `3.85 В`, `56 %`,
  `min_modem (1)`, `19.5 dBm`, `-44 dBm`, `погашен`, `включён (HIGH)`,
  `30000 мс (30 с)`, сырой JSON, «точек: 1» — 13/13 PASS, ошибок JS в консоли нет
  (дамп DOM — `tmp/verify/uitest_power_dom.html`).

### Проверено на железе (2026-12-21, `192.168.1.139`)
- ФС `21.12.2026.20.04` (3 538 944 Б) — HTTP OTA `POST /api/system/ota?target=fs` →
  `{"status":"ok","target":"fs","bytes":3538944,"reboot":true}`, рестарт; версия в
  `GET /api/system/ota` и на вкладке «Обновление» (`21.12.2026.20.04`).
- Прошивка (0.4.2) — espota `pio run -e heltec_wifi_lora_32_V4_ota -t upload`:
  `SUCCESS` 49.95 с, `Result: OK`, раздел `app1 → app0` (лог
  `tmp/verify/ota_fw_espota_20261221.out.log`).
- `GET /api/system/status` после прошивки: `cpuFreqMHz 80`, `wifi.psMode 1`
  (**`min_modem`**), `sleepRequested true`, `txPowerDbm 20.0`, `channel 6`,
  `rssi -44`, `battery.dividerOn true`, `oled.asleep true` через 30 с (авто-выключение
  экрана работает).
- Страница с устройства в headless Chrome (`tmp/verify/uitest_device_dom.html`):
  пункт «Питание» в меню, вкладка «Обновление» показывает версию
  `21.12.2026.20.04`, ошибок JS в консоли нет.
- Ловушка сборки подтверждена: espota-сборка `_ota`-среды стёрла
  `Device_FS_*.bin` из `bin/12-2026/21-12-2026/` — восстановлен `buildfs`
  основной среды (`SUCCESS` 8.88 с).
- **Вывод по автономности:** modem sleep на устройстве **включён** (`min_modem`),
  значит ~24 ч на 3 Ач — не «Wi-Fi без power save». Дальше: A/B
  `POWER_WIFI_MODEM_SLEEP=0` (контроль), замер мультиметром/логом батареи,
  `WIFI_PS_MAX_MODEM` (вызов после `WiFi.mode()`), снижение `txPower`
  (сейчас 20.0 dBm при RSSI −44 — запас огромный).

### Не проверено на железе
- Клик по вкладке «Питание» и накопление истории в браузере на реальном
  устройстве (логика отрисовки проверена на моке, страница с устройства отдаётся
  без ошибок JS).

## [0.4.2] — 2026-12-21

### Добавлено
- Диагностика энергосбережения в `GET /api/system/status`:
  - `wifi.psMode` / `wifi.psModeName` — фактический режим Wi-Fi power save из
    драйвера (`esp_wifi_get_ps()`: `0` = `none`, `1` = `min_modem`,
    `2` = `max_modem`, `-1` = ошибка), `wifi.sleepRequested` — что запрошено из
    Arduino (`WiFi.getSleep() != WIFI_PS_NONE`), `wifi.txPowerDbm` — мощность
    передатчика (`WiFi.getTxPower() / 4`), `wifi.channel` — канал STA;
  - `battery.dividerOn` — ключ делителя батареи (`BAT_MEAS_EN_PIN`, GPIO37)
    сейчас `HIGH`;
  - блок `oled`: `asleep` (экран погашен), `oneCycle` (идёт показ цикла по PRG),
    `otaProgress` (экран занят прогрессом OTA).
- `WiFiManager::powerSaveMode()` / `WiFiManager::powerSaveName()` — обёртки над
  `esp_wifi_get_ps()`; `BatteryMonitor::dividerEnabled()`.
- Serial после подключения к Wi-Fi:
  `[WiFi] энергосбережение: ps=<код> (<имя>), TX=<дБм> dBm, канал <n>` — по этой
  строке проверяются A/B по потреблению.
- Комментарий в `WiFiManager::begin()`: в arduino-esp32 2.0.17 `setSleep()` до
  `WiFi.mode(WIFI_STA)` — no-op (режим применяется в обработчике события
  `STA_START`), поэтому `WIFI_PS_MAX_MODEM` нужно вызывать ПОСЛЕ `WiFi.mode()`.

### Изменено
- `docs/api.md`: пример ответа `/api/system/status` и описание новых полей.

### Проверено
- `npm run build` — версия `21.12.2026.19.58` (UI не менялся).
- `pio run -e heltec_wifi_lora_32_V4` — `SUCCESS` 26.70 с
  (`tmp/verify/build_apidiag_20261221.out.log`): Flash 1 161 205 Б (17.7 %),
  RAM 50 956 Б (15.6 %).
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 8.87 с
  (`tmp/verify/buildfs_apidiag_20261221.out.log`); артефакты
  `bin/12-2026/21-12-2026/Device_FW_21.12.2026.19.58.bin` (1 161 664 Б) и
  `Device_FS_21.12.2026.19.58.bin` (3 538 944 Б).

### Не проверено на железе
- Новые поля `/api/system/status` и строка `[WiFi] энергосбережение` — нужна
  прошивка (OTA) и снятие статуса.
- Замер автономности (мультиметр/лог `battery.voltage`) не выполнялся.

## [0.4.1] — 2026-12-21

### Изменено
- Карусель OLED по кнопке `BOOT_KEY` (PRG): короткое нажатие запускает
  `OledManager::startOneCycle()` — показ страниц ровно один раз, начиная с
  системной (`1/M`), и выключение экрана после последней. Повторное нажатие
  перезапускает цикл с первой страницы.
- Удержание PRG дольше `PRG_HOLD_INFO_MS` (800 мс, `RTOSManager::oledTask`)
  показывает IP/SSID или параметры AP; короткое нажатие больше не мигает
  служебным экраном. После отпускания цикл стартует заново с системной страницы.
- `OledManager::updateDisplay()`: на время цикла авто-выключение по бездействию
  (`displayOffTimeoutMs`) не срабатывает — экран гасит сам цикл; при
  `displayOffTimeoutMs == 0` («экран горит всегда») после цикла возвращается
  обычная ротация с системной страницы.
- `OledManager::notifyActivity()` сбрасывает и таймер смены страницы
  (`_lastPageChangeMs`); лог `sleepDisplay()` — `[OledManager] экран выключен`.
- Документация: `lib/OledManager/ReadMe.md`, `lib/RTOSManager/ReadMe.md`,
  `docs/architecture.md`, `docs/configuration.md`, `docs/troubleshooting.md`.

### Проверено
- `npm run build` — версия `21.12.2026.19.42` (UI не менялся, обновился
  `data/config/version.json`).
- `pio run -e heltec_wifi_lora_32_V4` — `SUCCESS` 20.03 с
  (`tmp/verify/build_prg_20261221.out.log`): Flash 1 159 473 Б (17.7 %),
  RAM 50 956 Б (15.6 %).
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 9.75 с
  (`tmp/verify/buildfs_prg_20261221.out.log`); артефакты
  `bin/12-2026/21-12-2026/Device_FW_21.12.2026.19.42.bin` (1 159 936 Б) и
  `Device_FS_21.12.2026.19.42.bin` (3 538 944 Б).

### Проверено на железе (2026-12-21, `192.168.1.139`)
- Обновление по OTA с `17.12.2026.21.43` (`app0`) на `21.12.2026.19.42`:
  ФС — HTTP `POST /api/system/ota?target=fs` (3 538 944 Б) → `200`, рестарт,
  `GET /api/system/ota` показывает версию `21.12.2026.19.42`; прошивка — espota
  `pio run -e heltec_wifi_lora_32_V4_ota -t upload` — `SUCCESS` 47.89 с,
  `Result: OK`, раздел `app0 → app1`.
- После перезагрузки: `uptime 26 с`, free heap 215 004 Б, `cpuFreqMHz 80`,
  Wi-Fi `-45 dBm`, батарея `3.84 В / 55 %` (`samples 16`).
- Примечание: сборка `_ota`-среды чистит `bin/<MM-YYYY>/<DD-MM-YYYY>/` и
  перезаписывает `Device_FW_*.bin` своей сборкой (1 159 904 Б), при этом
  `Device_FS_*.bin` пропадает (`littlefs.bin not found`) — восстановлен
  `buildfs` основной среды (`SUCCESS` 8.80 с).

### Не проверено на железе
- Цикл по PRG на устройстве: старт с системной страницы, ровно один круг,
  выключение экрана; удержание (IP/AP) и перезапуск цикла после отпускания;
  поведение при `displayOffTimeoutMs == 0`.

## [0.4.0] — 2026-12-17

### Добавлено
- `OtaManager` (`lib/OtaManager`): обновление прошивки и файловой системы по сети.
  HTTP-канал (`beginUpdate` → `feed` → `finishUpdate`) и ArduinoOTA (espota,
  UDP 3232, `handle()` из новой задачи `otaTask`).
- `OtaAPI` (`lib/API`): `GET /api/system/ota` — состояние, прогресс, версия из
  `/config/version.json`, `runningPartition`/`nextPartition`, `authRequired`;
  `POST /api/system/ota?target=fw|fs` — тело запроса (сам файл,
  `application/octet-stream`) стримится чанками `onBody` прямо в `Update.write`
  без буферизации в куче. `target=fw` → `U_FLASH` (следующий OTA-раздел),
  `target=fs` → `U_SPIFFS` (раздел `spiffs`).
- Перезагрузка после успешной загрузки — одноразовая задача `otaRestart` (≈0.7 с),
  чтобы ответ `200` успел уйти в сокет.
- `device.otaPassword` (секция `device`, NVS, поле «Пароль OTA» на вкладке
  «Общее»): пусто — без пароля; задан — HTTP требует `X-OTA-Token`, ArduinoOTA —
  `--auth`.
- `OledManager::setOtaProgress()` / `clearOtaProgress()`: на время OTA экран
  показывает только `FOTA`/`SOTA` + процент (`displayOTAPercent`), ротация и
  авто-выключение отключены.
- Среда `[env:heltec_wifi_lora_32_V4_ota]` в `platformio.ini`: та же сборка,
  `upload_protocol = espota`, `upload_port = 192.168.1.139`.
- Frontend: вкладка «Обновление» — текущая версия, загрузка `Device_FW_*.bin` и
  `Device_FS_*.bin` с прогрессом (XHR), ожидание перезагрузки и перечитывание
  страницы; поле «Пароль OTA» на вкладке «Общее». Версия сборки `17.12.2026.21.43`.
- Патч `scripts/patches/patch_asyncwebserver_plainpost.py`: предохранитель разбора
  тела как формы в `ESPAsyncWebServer` (не более 64 параметров, затем обрыв
  соединения). Найдено на железе: `curl --data-binary` без
  `-H "Content-Type: application/octet-stream"` шлёт
  `application/x-www-form-urlencoded`, сервер разбирал 1.2 МБ образа в тысячи
  параметров (`_parsePlainPostChar` → `operator new`), куча кончалась и плата
  падала с `abort()`.

### Изменено
- `AppConfig::DeviceConfig` — новое поле `otaPassword` (load/save, `POST
  /api/config?section=device`).
- `HttpServer::begin()` — регистрация `OtaAPI` (первым).
- `RTOSManager` — задача `otaTask` (`RTOSManager::otaTask`, core 0, стек 6144,
  шаг 20 мс), запускается из `setup()`.
- `src/main.cpp` — `OtaManager::begin()` после `AppConfig::loadAll()`.
- **Внимание:** `pio run` / `pio run -t upload` без `-e` теперь действуют на обе
  среды (`heltec_wifi_lora_32_V4` и `..._ota`); среду указывайте явно.
- Документация: `docs/api.md` (§6 OtaAPI), `docs/architecture.md` (§12 OTA,
  задача `otaTask`), `docs/development.md` (§2.4.1), `docs/configuration.md`,
  `docs/troubleshooting.md` (§6), `docs/modules.md`, `README.md`,
  `lib/OtaManager/ReadMe.md`, `lib/OledManager/ReadMe.md`, `lib/RTOSManager/ReadMe.md`.

### Проверено
- `pio run` (первая сборка, обе среды) — `SUCCESS`: `heltec_wifi_lora_32_V4`
  60.41 с, `heltec_wifi_lora_32_V4_ota` 83.66 с (`tmp/verify/build_ota_20261217.log`).
- `pio run` после правки `abortUpdate` (обрыв загрузки) — `SUCCESS`: 28.05 с /
  27.38 с (`tmp/verify/build_ota2_20261217.log`).
- `npm run build` — версия `17.12.2026.21.43`.
- `pio run -e heltec_wifi_lora_32_V4 -t buildfs` — `SUCCESS` 9.51 с
  (`tmp/verify/buildfs_ota_20261217.log`), повторно после правки — 10.49 с
  (`tmp/verify/buildfs_ota2_20261217.log`).
- Прошивка 1 159 536 байт (было 1 108 272; +51 КБ — ArduinoOTA, Update, OtaManager),
  ФС 3 538 944 байт, раздел `app` — 6.25 МБ.

### Проверено на железе (2026-12-17, COM5, `192.168.1.139`)
- USB: `upload` — `SUCCESS` 40.17 с (FW 1 159 568 Б), `uploadfs` — `SUCCESS` 43.47 с.
- Старт: `[Power] CPU 80 MHz`, `[OTA] ArduinoOTA слушает UDP 3232 (192.168.1.139)`,
  `Setup OK`, free heap 221 464 Б; `GET /api/system/status` — `cpuFreqMHz 80`,
  батарея `3.61 В / 17 %` (`medianMv 707`, окно `706..708`, `samples 16`).
- HTTP OTA прошивки: `200 {"status":"ok","target":"fw","bytes":1159568,"reboot":true}`
  за 11.6 с; Serial: `[OTA] HTTP: старт — прошивка (U_FLASH)…` → `запись завершена`
  → `перезагрузка`; раздел `app0 → app1`, версия та же.
- HTTP OTA ФС (3 538 944 Б): `200 {"status":"ok","target":"fs",…}`; Serial:
  `[OTA] HTTP: старт — ФС (U_SPIFFS)` → `запись завершена` → перезагрузка; UI
  отдаётся (`index.html` 12 315 Б, вкладка «Обновление» на месте).
- espota: `pio run -e heltec_wifi_lora_32_V4_ota -t upload` — `SUCCESS` 42.58 с,
  100 %; Serial: `[OTA] ArduinoOTA: старт приёма прошивки` → `готово (1159552 байт)`
  → перезагрузка; раздел `app1 → app0`.
- Негативные: без `target` → `400 query param target=fw|fs required`; мусорный
  образ (`version.json`) в `target=fw` → `500 Wrong Magic Byte`, раздел не
  меняется; `device.otaPassword=secret` → `authRequired:true`, без токена
  `401 bad X-OTA-Token`, с `X-OTA-Token` авторизация пройдена; после сброса
  пароля OTA снова открыта.
- Патч plain-post: тот же запрос без `-H Content-Type` теперь обрывается
  (curl exit 56), устройство отвечает `200` на `/api/system/status`
  (до патча — `abort()` → перезагрузка).

### Не проверено на железе
- Вкладка «Обновление» из браузера (проверены API и отдача UI, XHR-прогресс — нет).
- Визуально экран `FOTA/SOTA` (поля прогресса выставляются, экран не снимали).
- `upload_flags = --auth=…` для espota при заданном `device.otaPassword`.

## [0.3.0] — 2026-12-17

### Добавлено
- `BatteryMonitor` v2: замер **окном** — один отсчёт раз в `BAT_SAMPLE_STEP_MS`
  (200 мс, 4 быстрых чтения `analogReadMilliVolts`), окно из `BAT_WINDOW_SAMPLES`
  (16, ≈3.2 с) → **медиана** окна (не сдвигается провалами Wi-Fi TX и выбросами
  шума) → **EMA** (`BAT_FILTER_ALPHA=0.25`). Окно набирается по одному отсчёту за
  вызов `update()`, задача UI не блокируется.
- Уточнённая OCV-кривая `voltageToPercent()`: 19 точек от 4.20 В (100 %) до
  3.30 В (0 %) вместо 9.
- Диагностика батареи в `GET /api/system/status` → `battery`: `rawMv`, `medianMv`,
  `minMv`, `maxMv`, `samples`, `multiplier` (плюс прежние `valid`/`percent`/`voltage`) —
  для калибровки множителя делителя по мультиметру.
- Периодический лог медианы окна в Serial (`BAT_LOG_WINDOWS=10`, ≈ раз в 32 с).
- `TimeOutsConfig::displayOffTimeoutMs` (NVS, по умолчанию `30000` мс; `0` — экран
  не выключается) + поле «Отключение экрана по бездействию» на вкладке «Задержки».
- `OledManager::notifyActivity()` / `sleepDisplay()` / `wakeDisplay()` /
  `isDisplayAsleep()`: экран гаснет по бездействию (SSD1306 `DISPLAYOFF`,
  содержимое GDDRAM сохраняется), кадры в этот момент не рисуются и не уходят по
  I2C; будит нажатие `BOOT_KEY` (PRG). Замер батареи при погашенном экране идёт.
- Флаги энергосбережения `POWER_WIFI_MODEM_SLEEP` (по умолчанию `1`) и
  `POWER_CPU_FREQ_MHZ` (по умолчанию `80`) в `BoardPins.hpp` и `platformio.ini`.

### Изменено
- `WiFiManager::begin()`: `WiFi.setSleep(true)` (WIFI_PS_MIN_MODEM) вместо
  принудительного `WiFi.setSleep(false)` — минус десятки мА среднего тока,
  цена — +50…100 мс к отклику HTTP. Отключается `-D POWER_WIFI_MODEM_SLEEP=0`.
- `setup()`: `setCpuFrequencyMhz(80)` вместо 240 МГц (`-D POWER_CPU_FREQ_MHZ=240`
  возвращает 240, `0` — не трогать).
- `RTOSManager::oledTask`: нажатие `BOOT_KEY` вызывает `OledManager::notifyActivity()`.
- Frontend пересобран: версия `17.12.2026.21.19`.

### Проверено
- `pio run` — `SUCCESS`, 49.59 с (`tmp/verify/build_20261217.log`).
- `npm run build` — `SUCCESS` (`tmp/verify/npm_build_20261217.log`).
- `pio run -t buildfs` — `SUCCESS`, 11.02 с (`tmp/verify/buildfs_20261217.log`);
  артефакты `bin/12-2026/17-12-2026/Device_FW_17.12.2026.21.19.bin` и
  `Device_FS_17.12.2026.21.19.bin`.

### Не проверено на железе
- Плата не была подключена (COM-портов нет): прошивка, поведение экрана
  (авто-выключение/пробуждение), реальные значения и калибровка множителя,
  замер потребления до/после — за следующими шагами.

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
