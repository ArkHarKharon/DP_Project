#!/usr/bin/env python3
"""
Патч для ESPAsyncWebServer: предохранитель разбора тела как формы.

Проблема: если POST пришёл с Content-Type application/x-www-form-urlencoded
(или text/plain, похожим на форму), сервер разбирает тело посимвольно в
`_params` (`_parsePlainPostChar`) и не отдаёт его в onBody. Большое бинарное
тело (образ OTA 1–3.5 МБ) превращается в тысячи параметров → куча кончается →
std::terminate → abort() и перезагрузка устройства.

Патч ограничивает список параметров 64 записями: при превышении соединение
обрывается (запрос не доходит до обработчика). Для JSON/октетных тел и
multipart путь не затрагивается.
"""
import os
import shutil
from pathlib import Path

MARKER = "[DP_Project patch] plain-post guard"
LIMIT = 64


def log(msg):
    print(f"[patch_asyncwebserver_plainpost] {msg}")


def find_file(project_dir):
    libdeps = Path(project_dir) / ".pio" / "libdeps"
    if not libdeps.exists():
        return None
    for root, _, files in os.walk(libdeps):
        if "WebRequest.cpp" in files and "ESPAsyncWebServer" in root:
            return os.path.join(root, "WebRequest.cpp")
    return None


def apply(env):
    project_dir = env.get("PROJECT_DIR", os.getcwd())
    path = find_file(project_dir)
    if path is None:
        log("WebRequest.cpp не найден – пропускаем.")
        return

    with open(path, "r", encoding="utf-8") as f:
        content = f.read()

    if MARKER in content:
        log("Патч уже применён.")
        return

    anchor = "void AsyncWebServerRequest::_parsePlainPostChar(uint8_t data) {\n"
    if anchor not in content:
        log("ОШИБКА: не найдена сигнатура _parsePlainPostChar.")
        return

    guard = (
        anchor
        + "  // " + MARKER + ": не даём бинарному телу исчерпать кучу.\n"
        + "  // Список параметров формы ограничен " + str(LIMIT) + " записями,\n"
        + "  // дальше соединение обрывается (запрос до обработчика не дойдёт).\n"
        + "  if (_params.size() >= " + str(LIMIT) + ") {\n"
        + "    if (_client)\n"
        + "      _client->abort();\n"
        + "    return;\n"
        + "  }\n"
    )

    backup = path + ".bak"
    shutil.copy2(path, backup)
    log(f"Резервная копия: {backup}")

    new_content = content.replace(anchor, guard, 1)
    with open(path, "w", encoding="utf-8") as f:
        f.write(new_content)
    log(f"Патч применён: {path}")
