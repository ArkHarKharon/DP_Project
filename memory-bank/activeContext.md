# Active Context — DP Project

**Дата:** 2026-11-10

## 1. Текущий фокус

Создание самостоятельного проекта: 2026-11-10 из шаблона `DP_Template` **v1.1.0**
развёрнут проект **DP_Project**. Прежнее содержимое папки `DP_Project` (проект
«SioTech Firmware» от 2026-08-03) удалено по подтверждению пользователя; из шаблона
перенесены только отслеживаемые git файлы (101 файл) — без `.git`, `.pio`, `bin`,
`tmp`, `frontend/node_modules`.

Состояние на 2026-11-10:

- Идентичность проекта отделена от шаблона: `README.md`, `docs/README.md`,
  `docs/development.md`; `DeviceConfig::deviceName` = `DP_Project`,
  `WiFiConfig::apSsid` = `DP_Project-AP`; frontend (`package.json`, `package-lock.json`,
  `<title>`, логотип) — `dp-project-frontend` / `DP Project`; `src/main.cpp`
  (заголовок и баннер Serial); fallback-страница `HttpServer`.
- Memory Bank пересоздан под проект (`index.md` + L0/L1/L2); `memory-bank/reports/`
  и `plan-archive.md` шаблона не переносились. `CHANGELOG.md` — версия `0.1.0`.
- `pio run` — `SUCCESS` (68.70 с; лог `tmp/verify/build_20261110.log`);
  предупреждения `GPIO_PIN_COUNT redefined` унаследованы от build-флагов шаблона
  и не являются ошибками.
- Frontend: `npm ci` (Node.js v24.18.1, npm 11.16.0) и `npm run build` — успешно;
  ассеты в `data/` (`index.html`, `style.css`, `bundle.js`), `.gz`-сжатие выполнено
  при `buildfs`.
- `pio run -t buildfs` — `SUCCESS` (8.08 с); артефакты в `bin/11-2026/10-11-2026/`:
  `Device_FW_10.11.2026.12.02.bin`, `Device_FS_10.11.2026.12.02.bin`.
- Версия сборки в `data/config/version.json` — `10.11.2026.12.02`
  (обновляется автоматически при `npm run build`).
- Git: ветка `main`, первый коммит `61d53f8` (каркас + переименование).
- Прошивка платы не выполнялась — требует отдельного подтверждения.

## 2. Открытые вопросы

1. Доменная логика проекта не определена: какие объекты, вкладки UI и интеграции нужны?
2. Публикация: создавать ли git-репозиторий на GitHub (имя, remote, публичность)?
3. Нужна ли синхронизация секций `AppConfig` в JSON-файлы LittleFS (сейчас только NVS)?
4. Какие типы объектов добавлять первыми (NTC, датчик давления, Modbus)?
5. Требования к энергопотреблению и DeepSleep — нужны ли для этого проекта?

## 3. Следующие шаги

1. [x] Развернуть каркас из шаблона и отделить идентичность проекта.
2. [x] Инициализировать Memory Bank и `CHANGELOG.md`.
3. [x] Выполнить `git init` и первый коммит.
4. [x] Проверить сборку прошивки `pio run` — `SUCCESS`.
5. [x] Завершить `npm ci`, выполнить `npm run build`, проверить ассеты в `data/`
   и `pio run -t buildfs` — выполнено 2026-11-10 (версия `10.11.2026.12.02`).
6. [ ] Определить доменную логику: объекты, вкладки frontend, API-модули.
7. [ ] Обновить `data/config/objects.json` под объекты проекта.
8. [ ] Проверить пины в `lib/BoardPins/include/BoardPins.hpp`.
9. [ ] После отдельного подтверждения — прошить плату (COM5) и проверить
   AP `DP_Project-AP`, веб-интерфейс и smoke-тест API.

Детали и статус проверок — `progress.md`; задачи — `plan.md`.
