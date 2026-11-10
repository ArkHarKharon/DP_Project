#!/usr/bin/env python3
"""
Патч для Heltec ESP32 Dev-Boards: RegionEU868.c и RegionEU868.h.
"""
import os
import re
import shutil
from pathlib import Path

def log(msg):
    print(f"[patch_region_eu868] {msg}")

def find_file(project_dir, rel_path):
    project_dir = Path(project_dir)
    lib_folder = "Heltec ESP32 Dev-Boards"
    for variant in [lib_folder, "Heltec_ESP32_Dev-Boards", "Heltec ESP32 Dev-Boards-master"]:
        candidate = project_dir / ".pio" / "libdeps" / "heltec_wifi_lora_32_V4" / variant / rel_path
        if candidate.is_file():
            return str(candidate)

    libdeps = project_dir / ".pio" / "libdeps"
    if libdeps.exists():
        for root, _, files in os.walk(libdeps):
            full = os.path.join(root, rel_path)
            if os.path.isfile(full):
                return full
    return None

def apply_c(project_dir):
    rel_path = "src/loramac/region/RegionEU868.c"
    c_file = find_file(project_dir, rel_path)
    if c_file is None:
        log(f"Файл {rel_path} не найден – пропускаем.")
        return

    log(f"Обработка {c_file}")
    backup = c_file + ".bak"
    shutil.copy2(c_file, backup)
    log(f"Резервная копия: {backup}")

    with open(c_file, "r", encoding="utf-8") as f:
        content = f.read()

    if "getEirpForLoRaWAN" in content:
        log("Патч для .c уже применён.")
        return

    pattern = r'(case\s+PHY_DEF_MAX_EIRP\s*:\s*\{)(.*?)(\s*break;\s*)(\})'
    replacement = r'''\1
        extern float getEirpForLoRaWAN();
        float EU868_MAX_EIRP_SI_CUSTOM = getEirpForLoRaWAN();
        phyParam.fValue = EU868_MAX_EIRP_SI_CUSTOM;
        break;
    }'''
    new_content, count = re.subn(pattern, replacement, content, flags=re.DOTALL)

    if count == 0:
        log("ОШИБКА: не найден case PHY_DEF_MAX_EIRP.")
        return

    with open(c_file, "w", encoding="utf-8") as f:
        f.write(new_content)
    log("Патч для .c применён.")

def apply_h(project_dir):
    rel_path = "src/loramac/region/RegionEU868.h"
    h_file = find_file(project_dir, rel_path)
    if h_file is None:
        log(f"Файл {rel_path} не найден – пропускаем.")
        return

    log(f"Обработка {h_file}")
    backup = h_file + ".bak"
    shutil.copy2(h_file, backup)
    log(f"Резервная копия: {backup}")

    with open(h_file, "r", encoding="utf-8") as f:
        content = f.read()

    if re.search(r'EU868_DEFAULT_ANTENNA_GAIN\s+0\.0f', content):
        log("Патч для .h уже применён (значение 0.0f).")
        return

    pattern = r'(#define\s+EU868_DEFAULT_ANTENNA_GAIN\s+)[^\n]+'
    replacement = r'\g<1>0.0f'
    new_content, count = re.subn(pattern, replacement, content)

    if count == 0:
        log("ОШИБКА: не найдено определение EU868_DEFAULT_ANTENNA_GAIN.")
        return

    with open(h_file, "w", encoding="utf-8") as f:
        f.write(new_content)
    log("Патч для .h применён (значение изменено на 0.0f).")

def apply(env):
    project_dir = env.get("PROJECT_DIR", os.getcwd())
    apply_c(project_dir)
    apply_h(project_dir)