#!/usr/bin/env python3
"""
Патч для Adafruit ADS1X15: добавляет виртуальный деструктор.
"""
import os
import shutil
from pathlib import Path

def log(msg):
    print(f"[patch_ads1x15] {msg}")

def find_header_file(project_dir):
    project_dir = Path(project_dir)
    for lib_folder in ["Adafruit ADS1X15", "Adafruit_ADS1X15", "Adafruit ADS1X15-master"]:
        candidate = project_dir / ".pio" / "libdeps" / "heltec_wifi_lora_32_V4" / lib_folder / "Adafruit_ADS1X15.h"
        if candidate.is_file():
            return str(candidate)

    libdeps = project_dir / ".pio" / "libdeps"
    if libdeps.exists():
        for root, _, files in os.walk(libdeps):
            if "Adafruit_ADS1X15.h" in files:
                return os.path.join(root, "Adafruit_ADS1X15.h")

    home = Path.home()
    global_lib = home / ".platformio" / "lib"
    if global_lib.exists():
        for root, _, files in os.walk(global_lib):
            if "Adafruit_ADS1X15.h" in files:
                return os.path.join(root, "Adafruit_ADS1X15.h")
    return None

def apply(env):
    project_dir = env.get("PROJECT_DIR", os.getcwd())
    header_path = find_header_file(project_dir)
    if header_path is None:
        log("Файл не найден – пропускаем.")
        return

    backup = header_path + ".bak"
    shutil.copy2(header_path, backup)
    log(f"Резервная копия: {backup}")

    with open(header_path, "r", encoding="utf-8") as f:
        lines = f.readlines()

    for line in lines:
        if "virtual ~Adafruit_ADS1X15()" in line:
            log("Патч уже применён.")
            return

    new_lines = []
    in_class = False
    inserted = False
    indent = "    "
    for line in lines:
        new_lines.append(line)
        if not inserted:
            if "class Adafruit_ADS1X15" in line:
                in_class = True
            if in_class and "public:" in line:
                indent = line[:len(line) - len(line.lstrip())]
                new_lines.append(indent + "virtual ~Adafruit_ADS1X15() {\n")
                new_lines.append(indent + "    delete m_i2c_dev;\n")
                new_lines.append(indent + "}\n")
                inserted = True
                log("Вставлен виртуальный деструктор.")

    if not inserted:
        log("ОШИБКА: секция public: не найдена.")
        return

    with open(header_path, "w", encoding="utf-8") as f:
        f.writelines(new_lines)
    log("Патч применён.")