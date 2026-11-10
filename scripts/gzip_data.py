# scripts/gzip_data.py
import gzip, shutil
from pathlib import Path
Import("env")

def gzip_data(source, target, env):
    data_dir = Path("data")
    for f in data_dir.rglob("*"):
        if f.suffix in {".html", ".css", ".js", ".json"}:
            gz = f.with_suffix(f.suffix + ".gz")
            if not gz.exists() or f.stat().st_mtime > gz.stat().st_mtime:
                with f.open("rb") as s, gzip.open(gz, "wb", compresslevel=9) as d:
                    shutil.copyfileobj(s, d)
                print(f"[gz] {f.name}: {f.stat().st_size//1024} kB -> {gz.stat().st_size//1024} kB")

env.AddPreAction("$BUILD_DIR/littlefs.bin", gzip_data)
env.AddPreAction("program", gzip_data)
env.AddPreAction("buildfs", gzip_data)
env.AddPreAction("uploadfs", gzip_data)
env.AddPreAction("buildprog", gzip_data)