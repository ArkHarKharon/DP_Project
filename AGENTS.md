# AGENTS.md — DP Project

Проектные правила агента поверх глобальных (`~/.agents/AGENTS.md`).

## Git и публикация

- Репозиторий: <https://github.com/ArkHarKharon/DP_Project> (public, ветка `main`).
- `remote origin` = `git@github.com:ArkHarKharon/DP_Project.git` (SSH), `main`
  отслеживает `origin/main`.
- Завершённая и проверенная работа → коммит → `git push`; рабочее дерево оставляем
  чистым. Порядок и детали — `docs/development.md` §5 «Удалённый репозиторий (GitHub)».
- Сообщения коммитов — ASCII, стиль как в истории: `feat(scope): …`,
  `docs(scope): …`, `fix(scope): …`; в теле — что и зачем, без «воды».
- Секреты (токены, пароли Wi-Fi, `.env`) не коммитим; генераты (`bin/`, `tmp/`,
  `data/*` кроме `data/config/*.json`) уже в `.gitignore`.
