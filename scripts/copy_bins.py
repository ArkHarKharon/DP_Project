import shutil
import os
from datetime import datetime
import json
Import("env")

def get_version(project_dir):
    """Читает версию из data/config/version.json"""
    version_path = os.path.join(project_dir, "data", "config", "version.json")
    try:
        with open(version_path, 'r') as vf:
            data = json.load(vf)
            return data.get("version")
    except Exception as e:
        print(f"[copy_bins] ERROR reading version.json: {e}")
        return None

def clear_directory(dir_path):
    """Удаляет всё содержимое каталога, но не сам каталог"""
    if os.path.exists(dir_path):
        for item in os.listdir(dir_path):
            item_path = os.path.join(dir_path, item)
            if os.path.isfile(item_path) or os.path.islink(item_path):
                os.unlink(item_path)
            elif os.path.isdir(item_path):
                shutil.rmtree(item_path)
        print(f"[copy_bins] Cleared contents of {dir_path}")

def copy_bins(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    project_dir = env.subst("$PROJECT_DIR")
    
    now = datetime.now()
    month_folder = now.strftime("%m-%Y")           # текущий месяц
    day_folder   = now.strftime("%d-%m-%Y")        # сегодняшний день
    
    bin_dir = os.path.join(project_dir, "bin", month_folder, day_folder)
    os.makedirs(bin_dir, exist_ok=True)
    
    # Очищаем папку перед копированием
    clear_directory(bin_dir)
    
    files = ["bootloader.bin", "firmware.bin", "littlefs.bin", "partitions.bin"]
    
    for f in files:
        src = os.path.join(build_dir, f)
        dst = os.path.join(bin_dir, f)
        if os.path.exists(src):
            shutil.copy2(src, dst)
            print(f"[copy_bins] Copied: {f} -> bin/{month_folder}/{day_folder}/")
        else:
            print(f"[copy_bins] WARNING: {f} not found, skipping")
    
    # Получаем версию
    version = get_version(project_dir)
    if not version:
        print("[copy_bins] No version found, skipping rename")
        return
    
    # ---- Переименовываем firmware.bin (с перезаписью) ----
    fw_src = os.path.join(bin_dir, "firmware.bin")
    if os.path.exists(fw_src):
        new_fw = f"Device_FW_{version}.bin"
        new_path = os.path.join(bin_dir, new_fw)
        os.replace(fw_src, new_path)
        print(f"[copy_bins] Renamed firmware.bin -> {new_fw}")
    else:
        print("[copy_bins] firmware.bin not found in bin dir, skipping rename")
    
    # ---- Переименовываем littlefs.bin (с перезаписью) ----
    lfs_src = os.path.join(bin_dir, "littlefs.bin")
    if os.path.exists(lfs_src):
        new_lfs = f"Device_FS_{version}.bin"
        new_path = os.path.join(bin_dir, new_lfs)
        os.replace(lfs_src, new_path)
        print(f"[copy_bins] Renamed littlefs.bin -> {new_lfs}")
    else:
        print("[copy_bins] littlefs.bin not found in bin dir, skipping rename")

# Добавляем пост-действия
env.AddPostAction("$BUILD_DIR/firmware.bin", copy_bins)
env.AddPostAction("$BUILD_DIR/littlefs.bin", copy_bins)
env.AddPostAction("buildprog", copy_bins)
env.AddPostAction("upload", copy_bins)
env.AddPostAction("program", copy_bins)
env.AddPostAction("buildfs", copy_bins)
env.AddPostAction("uploadfs", copy_bins)