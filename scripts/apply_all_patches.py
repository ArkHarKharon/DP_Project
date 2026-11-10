#!/usr/bin/env python3
"""
Оркестратор патчей: последовательно применяет все патчи из папки patches/.
Выполняется немедленно при загрузке, а также как PreAction.
"""
import os
import importlib.util
from pathlib import Path

Import("env")

def log(msg):
    print(f"[patches] {msg}")

def apply_all_patches(target, source, env):
    log("Начинаем применение патчей...")
    project_dir = Path(env.get("PROJECT_DIR", os.getcwd()))
    patches_dir = project_dir / "scripts" / "patches"

    if not patches_dir.exists():
        log(f"Папка {patches_dir} не найдена. Пропускаем.")
        return

    patch_files = [f for f in patches_dir.glob("*.py") if f.name != "__init__.py"]
    if not patch_files:
        log("Нет файлов патчей.")
        return

    for patch_file in sorted(patch_files):
        module_name = patch_file.stem
        try:
            spec = importlib.util.spec_from_file_location(module_name, patch_file)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            if hasattr(module, "apply"):
                log(f"Применяем патч из {module_name}.py")
                module.apply(env)
            else:
                log(f"В {module_name}.py нет функции apply(env) – пропускаем.")
        except Exception as e:
            log(f"Ошибка при применении патча {module_name}.py: {e}")

    log("Все патчи обработаны.")

# Регистрация PreAction (на случай, если потребуется переприменение)
env.AddPreAction("program", apply_all_patches)
env.AddPreAction("buildprog", apply_all_patches)
log("Оркестратор зарегистрирован как PreAction для program и buildprog")

# НЕМЕДЛЕННОЕ ПРИМЕНЕНИЕ (гарантирует выполнение до компиляции)
apply_all_patches(None, None, env)