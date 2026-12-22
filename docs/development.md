# Разработка и сборка

## 1. Требования

- PlatformIO Core 6.x.
- Node.js 20.19+ или 22.12+ и npm (требование Vite 8, установленного в `frontend/`).
- Python 3 (используется сборочными скриптами).
- Плата Heltec WiFi LoRa 32 V4, 16 MB flash, USB-кабель.

> На рабочей машине PlatformIO установлен в `%USERPROFILE%\.platformio\penv\Scripts\platformio.exe`
> и отсутствует в `PATH`. Команды ниже можно запускать по полному пути.

## 2. Порядок сборки

Frontend собирается **до** прошивки и файловой системы: ассеты попадают в `data/`,
а затем упаковываются в образ LittleFS.

### 2.1. Frontend

```bash
cd frontend
npm ci
npm run build
```

- Vite собирает `bundle.js` и `style.css` в `data/`.
- `frontend/package-lock.json` хранится в репозитории: `npm ci` даёт воспроизводимую
  установку (точная версия Vite); `npm install` тоже учитывает lock-файл.
- Плагин `update-version` обновляет `data/config/version.json`.
- `emptyOutDir: false`, поэтому `data/config/*.json` не удаляются.

### 2.2. Прошивка

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run
```

### 2.3. Загрузка прошивки

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --target upload
```

### 2.4. Файловая система

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --target buildfs
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --target uploadfs
```

### 2.4.1. Обновление по Wi-Fi (OTA)

В `platformio.ini` есть вторая среда `heltec_wifi_lora_32_V4_ota`: та же сборка,
но `upload_protocol = espota` (ArduinoOTA, UDP 3232), `upload_port = 192.168.1.139`.

> Важно: после появления второй среды `pio run` и `pio run -t upload` **без `-e`**
> применяются ко всем средам сразу. Для USB-прошивки указывайте
> `-e heltec_wifi_lora_32_V4`, для OTA — `-e heltec_wifi_lora_32_V4_ota`.

```powershell
# прошивка по Wi-Fi (espota), IP можно переопределить
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e heltec_wifi_lora_32_V4_ota -t upload
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e heltec_wifi_lora_32_V4_ota -t upload --upload-port 192.168.1.200
```

Если в устройстве задан `device.otaPassword`, в OTA-среде нужно раскомментировать
`upload_flags = --auth=<пароль>`.

Файловая система через espota не обновляется — она и прошивка льются по HTTP
(вкладка «Обновление» веб-интерфейса или `curl.exe`):

```powershell
curl.exe -X POST -H "Content-Type: application/octet-stream" `
  --data-binary "@bin/12-2026/17-12-2026/Device_FW_17.12.2026.21.43.bin" `
  "http://192.168.1.139/api/system/ota?target=fw"
curl.exe -X POST -H "Content-Type: application/octet-stream" `
  --data-binary "@bin/12-2026/17-12-2026/Device_FS_17.12.2026.21.43.bin" `
  "http://192.168.1.139/api/system/ota?target=fs"
# с паролем OTA добавьте: -H "X-OTA-Token: <device.otaPassword>"
```

> `-H "Content-Type: application/octet-stream"` обязателен: без него `curl
> --data-binary` подставляет `application/x-www-form-urlencoded`, сервер
> разбирает образ как форму и соединение обрывается (патч библиотеки
> `patch_asyncwebserver_plainpost`).

Устройство перезагружается само; прогресс виден на OLED (`FOTA`/`SOTA` + %),
в веб-интерфейсе и в `GET /api/system/ota`.


### 2.5. Монитор порта

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" device monitor -b 115200
```

В `platformio.ini` заданы `monitor_dtr = 0` и `monitor_rts = 0`.

### 2.6. Полный деплой с замером времени

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\deploy_measure.ps1
```

Скрипт выполняет полный цикл (frontend → прошивка → файловая система), замеряет
каждый этап через `Stopwatch` и по завершении пишет отчёты в
`tmp/deploy/<yyyyMMdd-HHmmss>/`:

| Файл | Назначение |
|---|---|
| `timings.md` | сводка по этапам в Markdown |
| `timings.json` | машинночитаемый отчёт (длительности, коды, версии) |
| `deploy.log` | полный транскрипт запуска |
| `<NN>_<stage>.log` | вывод конкретного этапа |

Параметры: `-UploadPort COM5` (по умолчанию COM5), `-NoUpload` (только сборка без
загрузки), `-SkipFrontend` (не пересобирать frontend), `-OutDir` (каталог отчётов).

Побочные действия PlatformIO (патчи библиотек, gzip ассетов, копирование бинарников)
выполняются как pre/post-action внутри целей `pio` и входят в длительность
соответствующего этапа. Скрипт не стирает flash и не меняет NVS.

Пример прогона (исторический; 2026-10-28, COM5, версия `28.10.2026.12.20`):

| Этап | Длительность, с |
|---|---:|
| frontend build | 0.55 |
| firmware build | 19.90 |
| firmware upload | 34.68 |
| filesystem build | 7.59 |
| filesystem upload | 40.58 |
| **Сумма по этапам** | **103.30** |
| **Полное время запуска** | **103.84** |

Отчёт: `tmp/deploy/20261028-122014/timings.md`. После прошивки smoke-тест API —
`PASS=30 FAIL=0` (`tmp/verify/smoke_after_1220.log`); после расширения smoke-скрипта
пятью проверками валидации имён актуальный прогон даёт `PASS=35 FAIL=0`.


## 3. Скрипты и патчи

`extra_scripts` в `platformio.ini` автоматически запускает:

| Скрипт | Когда | Что делает |
|---|---|---|
| `scripts/apply_all_patches.py` | перед сборкой | Применяет патчи к сторонним библиотекам |
| `scripts/gzip_data.py` | перед `buildfs`/`uploadfs` | Сжимает `.html`, `.css`, `.js`, `.json` в `.gz` |
| `scripts/copy_bins.py` | после сборки/загрузки | Копирует бинарники в `bin/<MM-YYYY>/<DD-MM-YYYY>/` и переименовывает |

Патчи:

- `scripts/patches/PatchForADS1X15.txt`, `scripts/patches/patch_ads1x15.py` — исправления ADS1X15
  (библиотека установлена как заготовка и в текущем коде не используется).
- `include/PatchForLoRaMAC.txt`, `scripts/patches/patch_region_eu868.py` — регион EU868.
- `scripts/patches/patch_asyncwebserver_plainpost.py` — предохранитель
  `ESPAsyncWebServer`: в `_parsePlainPostChar` (разбор тела как формы,
  `application/x-www-form-urlencoded`/`text/plain`) список параметров ограничен
  64 записями, дальше соединение обрывается. Без патча большой бинарный POST
  (например, образ OTA, отправленный `curl --data-binary` без `-H Content-Type`)
  разбирается в тысячи параметров, исчерпывает кучу и роняет устройство
  (`std::terminate` → `abort()`). JSON- и октетные тела, multipart не затрагиваются.

Если патчи не применяются — удалите `.pio/libdeps` и пересоберите проект.

Отдельные утилиты (в `extra_scripts` не входят):

- `scripts/power_log.py` — сбор датапоинтов питания в CSV и XLSX: опрашивает
  `GET /api/system/status` (и `/api/nocode/variables`) с интервалом `--interval`
  (по умолчанию 60 с). CSV дописывается сразу (utf-8-sig, `;`, дробные с запятой
  `--csv-decimal comma` — иначе русский Excel читает «4.1»/«3.6» как даты;
  `--csv-decimal dot` — для машинного разбора). XLSX перезаписывается после
  каждой точки (`--xlsx-every`, по умолчанию 1) — числа в нём типизированы, его
  и лучше открывать в Excel. Лист «Сводка»: длительность, ΔV, наклон В/ч, заряд
  по OCV-кривой и оценка тока при `--capacity` (по умолчанию 3 А·ч). `--once` —
  один замер, `Ctrl+C` — стоп. Нужен пакет `xlsxwriter` (без него пишется только
  CSV). Пример: `python scripts/power_log.py --interval 60 --out tmp/power_log`.

## 4. Версионирование и артефакты

- Версия шаблона фиксируется в `CHANGELOG.md` (текущая — `1.1.0`).
- Версия сборки формируется Vite при `npm run build` в формате `DD.MM.YYYY.HH.MM`
  и записывается в `data/config/version.json`.
- `scripts/copy_bins.py` складывает артефакты в `bin/<MM-YYYY>/<DD-MM-YYYY>/`:
  - `firmware.bin` → `Device_FW_<version>.bin`;
  - `littlefs.bin` → `Device_FS_<version>.bin`;
  - также копируются `bootloader.bin` и `partitions.bin`.
- Каталог `bin/` в git не попадает.

## 5. Git и структура репозитория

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

`.gitignore` исключает:

- `.pio`, `.vscode` (5 правил), `bin/`, `tmp/`;
- `*.log`, `*.log.*`, `build.log`;
- `*.zip`, `*.rar`;
- `frontend/node_modules`;
- сгенерированные ассеты `data/*`, кроме `data/config/*.json` и без `*.gz`;
- `scripts/patches/__pycache__`.

`frontend/package-lock.json` **хранится в репозитории** (с 2026-11-03), поэтому сборка
frontend воспроизводима через `npm ci`.

### Удалённый репозиторий (GitHub)

- Публичный репозиторий: <https://github.com/ArkHarKharon/DP_Project> (ветка по умолчанию — `main`).
- `remote origin` = `git@github.com:ArkHarKharon/DP_Project.git` (SSH-ключ).
- Ветка `main` отслеживает `origin/main`: изменения пушим туда — `git push`
  (первый push в новом клоне — `git push -u origin main`).
- Порядок: значимое изменение → коммит (ASCII-сообщение, стиль `feat(...)`/`docs(...)`/`fix(...)`)
  → `git push`; рабочее дерево оставляем чистым.

## 6. Чеклист создания проекта

Проект создан из шаблона 2026-11-10; отмеченные пункты выполнены при создании.

- [x] Скопировать шаблон в новую папку без `.git` и выполнить `git init`.
- [x] Переименовать папку проекта и обновить название в `README.md`.
- [x] Изменить `name` в `frontend/package.json`, `<title>` и логотип в `frontend/index.html`.
- [x] Изменить значения по умолчанию в `lib/AppConfig/include/AppConfig.hpp`:
  `deviceName` (`DP_Project`) и `apSsid` (`DP_Project-AP`).
- [x] Обновить `CHANGELOG.md` под новую версию.
- [ ] Проверить пины в `lib/BoardPins/include/BoardPins.hpp`.
- [ ] Обновить `data/config/objects.json` под свои объекты.
- [ ] Собрать frontend и прошить прошивку + ФС.
- [ ] Проверить старт AP и веб-интерфейс.

## 7. Проверка после прошивки

1. В Serial должно появиться `Setup OK` и строка со свободной кучей.
2. Устройство поднимает AP `DP_Project-AP` (по умолчанию) с адресом `192.168.4.1`.
3. `GET /api/system/status` возвращает JSON со статусом.
4. Веб-интерфейс открывается по `http://192.168.4.1/`.
5. `GET /api/nocode/objects` возвращает объекты из `objects.json`.

## 8. Полезные команды

```powershell
# Полная очистка сборки
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --target clean

# Стереть flash (удалит NVS и LittleFS)
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --target erase
```

## 9. Диагностика

Типовые проблемы и решения — в [troubleshooting.md](troubleshooting.md).

## 10. Лицензия и сторонние компоненты

Код шаблона (прошивка, `lib/`, `scripts/`, frontend) распространяется по лицензии
**MIT** (см. [LICENSE](../LICENSE)). Лицензия разрешает коммерческое использование,
изменение и распространение при сохранении текста лицензии и уведомления об
авторских правах.

Зависимости подключаются PlatformIO и в репозиторий не копируются, поэтому их
лицензии не распространяются на код шаблона:

| Компонент | Лицензия |
|---|---|
| Heltec ESP32 Dev-Boards (`heltecautomation/Heltec ESP32 Dev-Boards`) | MIT |
| ArduinoJson (`bblanchon/ArduinoJson`) | MIT |
| Adafruit BusIO (транзитивная) | MIT |
| Adafruit ADS1X15 (`adafruit/Adafruit ADS1X15`) | BSD |
| Adafruit GFX Library (транзитивная) | BSD |
| ESPAsyncWebServer (`mathieucarbou/ESPAsyncWebServer`) | LGPL-3.0 |
| AsyncTCP (`mathieucarbou/AsyncTCP`, транзитивная) | LGPL-3.0 |
| heltec-eink-modules (`todd-herbert`, транзитивная) | лицензия не указана в метаданных и в upstream-репозитории |
| Ядро Arduino для ESP32 (arduino-esp32 2.0.17) | LGPL-2.1 |
| ESP-IDF | Apache-2.0 |

Прямые зависимости фиксируются точными версиями в `platformio.ini` (`lib_deps`); транзитивные
зависимости видны в `.pio/libdeps` и в git не попадают.

Практические следствия:

- **Исходники в репозитории.** Код шаблона остаётся под MIT; копилефт LGPL-зависимостей
  на него не переносится, пока библиотеки не изменяются и не копируются в репозиторий.
- **Патчи.** `include/PatchForLoRaMAC.txt` и `scripts/patches/PatchForADS1X15.txt`
  применяются к апстримам автоматически при сборке; сами патчи распространяются
  на условиях MIT вместе с шаблоном, изменённые файлы библиотек остаются под
  лицензиями апстримов.
- **Бинарные релизы.** Если в GitHub Release прикладывать `Device_FW_*.bin` /
  `Device_FS_*.bin`, внутри слинкованы LGPL-библиотеки: к релизу нужно приложить
  ссылку на исходники (этот репозиторий) и указание версий зависимостей, чтобы
  получатель мог пересобрать прошивку.
- **Документация и Memory Bank** входят в репозиторий и распространяются по MIT
  вместе с кодом; отдельная лицензия для `docs/` не требуется.

## 11. Процедура релиза

Релиз шаблона — это версия, которую можно передать в новый проект: код, документация
и Memory Bank согласованы, артефакты собраны из закоммиченного состояния.

**Предусловия**

- [ ] `git status` чистый, `main` синхронизирован с `origin/main`.
- [ ] Smoke-тест API на устройстве — `FAIL=0` (см. `scripts/api_smoke_test.ps1`).
- [ ] `CHANGELOG.md` содержит датированную секцию версии; Memory Bank отражает
      фактическое состояние кода.
- [ ] Версия в `data/config/version.json` совпадает с версией в именах артефактов.

**Порядок**

1. **Заморозка кода.** Прекратить правки, закрыть известные дефекты или внести их
   в раздел «Известные ограничения» релизных заметок.
2. **Сборка и прошивка.** Выполнить `scripts/deploy_measure.ps1` (полный цикл
   frontend build → `pio run` → upload FW → buildfs → uploadfs). Версия сборки
   обновится автоматически при `npm run build`.
3. **Проверка на устройстве.** Smoke-тест API (`FAIL=0`), проверка веб-интерфейса,
   OLED и сценария `POST /api/system/restart` (ответ `200` без таймаута).
4. **Документация.** Обновить `CHANGELOG.md` (закрыть `[Unreleased]`, добавить
   датированную секцию), `README.md`, `docs/` и Memory Bank под выпускаемую версию.
5. **Коммит и тег.** Закоммитить изменения (стиль репозитория:
   `feat: ...; verify <версия>`), выполнить `git push origin main`, затем
   `git tag -a vX.Y.Z -m "..."` и `git push origin vX.Y.Z`.
6. **GitHub Release.** Создать релиз с артефактами `Device_FW_*.bin` / `Device_FS_*.bin`,
   описанием изменений и разделом «Известные ограничения». Для бинарных релизов
   приложить ссылку на исходники (требование LGPL, §10).

**Автоматический релиз (GitHub Actions)**

`.github/workflows/release.yml` запускается при пуше тега `v*` или вручную
(`workflow_dispatch` с указанием существующего тега) и выполняет:

1. `npm install` + `npm run build` в `frontend/` — генерирует ассеты в `data/`;
2. установку PlatformIO и сборку `pio run` + `pio run -t buildfs`;
3. сбор артефактов из `bin/<MM-YYYY>/<DD-MM-YYYY>/`;
4. извлечение секции `CHANGELOG.md` для указанного тега;
5. создание GitHub Release с вложениями `Device_FW_*` / `Device_FS_*`
   (права `contents: write`, встроенный `GITHUB_TOKEN`).

Версия внутри артефактов — `data/config/version.json`, обновляемая Vite при сборке
(формат `DD.MM.YYYY.HH.MM`); тег релиза и версия сборки указываются в релизных заметках.

**Известные ограничения для релизных заметок**

- API без аутентификации; `GET /api/config?section=wifi` отдаёт `password` и
  `apPassword` в открытом виде.
- Нет автоматических тестов; проверка выполняется smoke-скриптом.
- Реализован только HTTP-транспорт телеметрии.
- Мобильное меню (hamburger) скрыто CSS и не имеет обработчика; адаптивная вёрстка
  минимальна — есть `@media (max-width: 768px)` для меню.
- Глобальная кнопка «Сохранить все» показывает общий успех даже при сбое отдельной
  секции.
