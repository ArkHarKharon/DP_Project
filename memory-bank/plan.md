# Plan — DP Project

Актуальные задачи проекта. Что уже сделано и проверено — `progress.md`.

---

## 1. Ближайшие шаги

- **Текущий приоритет — привести проект в проверенное состояние после создания
  из шаблона** и определить доменную логику.
- Прошивка устройства — только после отдельного подтверждения.

1. [x] Развернуть каркас из шаблона `DP_Template` v1.1.0 (101 отслеживаемый файл,
   без `.git`, `.pio`, `bin`, `tmp`, `frontend/node_modules`).
2. [x] Отделить идентичность проекта от шаблона: `README.md`, `docs/README.md`,
   `docs/development.md`, `lib/AppConfig` (`DP_Project` / `DP_Project-AP`),
   `frontend/package.json`, `frontend/index.html`, `src/main.cpp`, `lib/HttpServer`.
3. [x] Инициализировать Memory Bank проекта: `index.md`, L0 (`activeContext.md`,
   `plan.md`), L1 (`systemPatterns.md`, `techContext.md`), L2 (`progress.md`,
   `projectbrief.md`, `productContext.md`); артефакты аудита шаблона не переносились.
4. [x] Обновить `CHANGELOG.md` под версию проекта `0.1.0`.
5. [x] Инициализировать репозиторий проекта (`git init`) и создать первый коммит.
6. [x] Контрольная сборка прошивки `pio run` — `SUCCESS` (68.70 с, 2026-11-10,
   лог `tmp/verify/build_20261110.log`; `littlefs.bin` не собирался — это ожидаемо
   для `pio run` без `buildfs`).
7. [ ] Собрать frontend: `npm ci` + `npm run build` → ассеты в `data/`,
   затем `pio run -t buildfs`.
8. [ ] Определить доменную логику проекта: перечень объектов, вкладок UI и API-модулей.
9. [ ] Обновить `data/config/objects.json` под объекты проекта.
10. [ ] Проверить пины в `lib/BoardPins/include/BoardPins.hpp` под распайку проекта.
11. [ ] Прошить плату (COM5) и проверить: AP `DP_Project-AP`, веб-интерфейс,
    `GET /api/system/status`, smoke-тест `scripts/api_smoke_test.ps1`.

## 2. Среднесрочные задачи

- Синхронизация секций `AppConfig` в JSON-файлы LittleFS (сейчас только NVS).
- Политика версионирования frontend и прошивки: правила описаны в `README.md`
  и `docs/development.md` §11 — закрепить и автоматизировать.
- Документирование энергопотребления и DeepSleep.
- Новые типы объектов под задачи проекта (NTC, датчик давления, Modbus).
- Доменные автотесты или расширение smoke-проверок API.

## 3. Долгосрочные задачи

- Автоматизация релизов проекта (`.github/workflows/release.yml`, теги `v*`).
- Расширение поддерживаемых плат.
- Дополнительные транспорты телеметрии.

## 4. Открытые вопросы

Актуальный список — единственный источник: `activeContext.md` §3 (дубликат здесь
не поддерживается).

## 5. Критерии готовности

Критерии — `projectbrief.md` §6; фактический статус — `progress.md` §3.
