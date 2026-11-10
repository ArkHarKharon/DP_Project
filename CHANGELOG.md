# Changelog

Формат — [Keep a Changelog](https://keepachangelog.com/ru/1.1.0/).
Проект создан из шаблона `DP_Template` **v1.1.0** (2026-10-28); история шаблона
ведётся в его собственном репозитории и здесь не дублируется.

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
