#!/usr/bin/env python3
"""Сбор датапоинтов питания устройства в CSV и XLSX.

Опрашивает GET /api/system/status (и /api/nocode/variables) с заданным
интервалом и складывает точки в CSV (строка на опрос, дописывается сразу) и
XLSX (перезаписывается каждые N точек и при выходе).

Зачем отдельный скрипт: телеметрия устройства (POST на integrations.servers)
несёт только значения объектов, а батарея, uptime, RSSI, режим Wi-Fi/экрана
есть только в /api/system/status.

Примеры:
    python scripts/power_log.py                     # 60 с, 192.168.1.139
    python scripts/power_log.py --interval 30 --out tmp/power_log
    python scripts/power_log.py --once              # одна точка и выход
    python scripts/power_log.py --capacity 3.0      # ёмкость банки для оценки тока

Зависимости: Python 3.8+ (xlsxwriter — только для XLSX; CSV пишется и без него).
Остановка — Ctrl+C, при этом XLSX сохраняется.
"""
import argparse
import csv
import json
import os
import time
import urllib.error
import urllib.request
from datetime import datetime

try:
    import xlsxwriter
except ImportError:                      # без xlsxwriter останется только CSV
    xlsxwriter = None

# OCV-кривая Li-ion/LiPo 1S — копия voltageToPercent() из BatteryMonitor.cpp.
OCV_CURVE = [
    (4.20, 100), (4.15, 95), (4.10, 89), (4.05, 84), (4.00, 78),
    (3.95, 71), (3.90, 64), (3.85, 57), (3.80, 50), (3.75, 42),
    (3.70, 33), (3.65, 24), (3.60, 15), (3.55, 9), (3.50, 6),
    (3.45, 3), (3.40, 2), (3.35, 1), (3.30, 0),
]


def voltage_to_percent(v):
    """Напряжение (В) → заряд (%), как в прошивке (линейная интерполяция)."""
    if v is None:
        return None
    if v >= OCV_CURVE[0][0]:
        return 100
    if v <= OCV_CURVE[-1][0]:
        return 0
    for i in range(1, len(OCV_CURVE)):
        hi_v, hi_p = OCV_CURVE[i - 1]
        lo_v, lo_p = OCV_CURVE[i]
        if v >= lo_v:
            k = (v - lo_v) / (hi_v - lo_v)
            return int(lo_p + k * (hi_p - lo_p) + 0.5)
    return 0


# Колонки: ключ строки → заголовок в CSV/XLSX.
COLUMNS = [
    ("timestamp", "Время"),
    ("uptime_s", "Uptime, с"),
    ("voltage_v", "V батареи, В"),
    ("percent", "Заряд, %"),
    ("battery_valid", "Замер достоверен"),
    ("median_mv", "Медиана АЦП, мВ"),
    ("raw_mv", "Сырой АЦП, мВ"),
    ("min_mv", "Окно min, мВ"),
    ("max_mv", "Окно max, мВ"),
    ("samples", "Отсчётов в окне"),
    ("multiplier", "Множитель делителя"),
    ("divider_on", "Ключ делителя"),
    ("rssi_dbm", "RSSI, дБм"),
    ("channel", "Канал Wi-Fi"),
    ("ps_mode", "Wi-Fi power save"),
    ("tx_power_dbm", "TX, дБм"),
    ("oled_asleep", "Экран погашен"),
    ("cpu_mhz", "CPU, МГц"),
    ("free_heap", "Свободная куча, Б"),
    ("illuminance_lx", "Освещённость, лк"),
]


def _num(value, cast=float):
    """Значение из JSON → float/int; пустое или нечисловое → None."""
    try:
        if value is None or value == "":
            return None
        return cast(value)
    except (TypeError, ValueError):
        return None


def http_get_json(url, timeout=8.0):
    req = urllib.request.Request(url, headers={"Accept": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8"))


def fetch_status(host, timeout=8.0):
    return http_get_json(f"http://{host}/api/system/status", timeout)


def fetch_variables(host, timeout=8.0):
    """Значения объектов (illuminance и др.) → {переменная: число}."""
    try:
        items = http_get_json(f"http://{host}/api/nocode/variables", timeout)
    except (urllib.error.URLError, OSError, ValueError):
        return {}
    out = {}
    if isinstance(items, list):
        for it in items:
            name = it.get("variable")
            val = _num(it.get("value"))
            if name and val is not None:
                out[name] = val
    return out


def make_row(status, variables):
    """Строка таблицы из ответа /api/system/status (+ значения переменных)."""
    wifi = status.get("wifi") or {}
    bat = status.get("battery") or {}
    oled = status.get("oled") or {}
    percent = bat.get("percent")
    return {
        "timestamp": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
        "uptime_s": _num(status.get("uptime"), int),
        "voltage_v": _num(bat.get("voltage")),
        "percent": percent if isinstance(percent, int) and percent >= 0 else None,
        "battery_valid": bool(bat.get("valid")) if "valid" in bat else None,
        "median_mv": _num(bat.get("medianMv"), int),
        "raw_mv": _num(bat.get("rawMv"), int),
        "min_mv": _num(bat.get("minMv"), int),
        "max_mv": _num(bat.get("maxMv"), int),
        "samples": _num(bat.get("samples"), int),
        "multiplier": _num(bat.get("multiplier")),
        "divider_on": bool(bat.get("dividerOn")) if "dividerOn" in bat else None,
        "rssi_dbm": _num(wifi.get("rssi"), int),
        "channel": _num(wifi.get("channel"), int),
        "ps_mode": wifi.get("psModeName"),
        "tx_power_dbm": _num(wifi.get("txPowerDbm")),
        "oled_asleep": bool(oled.get("asleep")) if "asleep" in oled else None,
        "cpu_mhz": _num(status.get("cpuFreqMHz"), int),
        "free_heap": _num(status.get("freeHeap"), int),
        "illuminance_lx": variables.get("illuminance"),
    }


def _cell(value, decimal=","):
    """Значение для CSV: bool → «да/нет», None → пусто, float → с разделителем.

    Дробные по умолчанию пишутся с десятичной запятой: русский Excel иначе
    принимает «4.1», «4.10», «3.6» за даты (дд.мм) и портит колонку напряжения.
    """
    if value is None:
        return ""
    if isinstance(value, bool):
        return "да" if value else "нет"
    if isinstance(value, float):
        text = f"{value:g}"
        return text.replace(".", decimal) if decimal != "." else text
    return value


def append_csv(path, row, new_file, decimal=","):
    """Дописать строку в CSV (utf-8-sig, «;» — Excel видит кириллицу).

    decimal=',' — для Excel (русская локаль), decimal='.' — для машинного разбора.
    """
    with open(path, "a", newline="", encoding="utf-8-sig") as f:
        writer = csv.writer(f, delimiter=";")
        if new_file:
            writer.writerow([title for _, title in COLUMNS])
        writer.writerow([_cell(row.get(key), decimal) for key, _ in COLUMNS])


def safe_write_xlsx(path, rows, capacity_ah):
    """write_xlsx, но занятый файл (открыт в Excel) не роняет сбор."""
    try:
        return write_xlsx(path, rows, capacity_ah)
    except PermissionError:
        print(f"  XLSX занят (открыт в Excel?) — пропускаю перезапись: {path}")
        return False


def summarize(rows, capacity_ah):
    """Сводка: диапазон напряжений, длительность, наклон и оценка тока."""
    timed = [(r["timestamp"], r["voltage_v"]) for r in rows if r.get("voltage_v") is not None]
    out = [("Точек всего", len(rows)), ("Точек с напряжением", len(timed))]
    if not timed:
        return out
    t0 = datetime.strptime(timed[0][0], "%Y-%m-%d %H:%M:%S")
    t1 = datetime.strptime(timed[-1][0], "%Y-%m-%d %H:%M:%S")
    hours = (t1 - t0).total_seconds() / 3600.0
    volts = [v for _, v in timed]
    out += [
        ("Начало", timed[0][0]),
        ("Конец", timed[-1][0]),
        ("Длительность, ч", round(hours, 3)),
        ("V первое, В", round(timed[0][1], 3)),
        ("V последнее, В", round(timed[-1][1], 3)),
        ("V мин / макс, В", f"{min(volts):.3f} / {max(volts):.3f}"),
        ("ΔV, В", round(timed[-1][1] - timed[0][1], 3)),
    ]
    if hours > 0:
        out.append(("Наклон, В/ч", round((timed[-1][1] - timed[0][1]) / hours, 4)))
        p0 = voltage_to_percent(timed[0][1])
        p1 = voltage_to_percent(timed[-1][1])
        out.append(("Заряд по OCV: начало / конец, %", f"{p0} / {p1}"))
        out.append(("Δ заряда, %", p1 - p0))
        if p1 < p0 and capacity_ah > 0:
            dq = (p0 - p1) / 100.0 * capacity_ah            # А·ч
            out.append((f"Оценка тока (ёмкость {capacity_ah:g} Ач), мА",
                        round(dq / hours * 1000.0, 1)))
    out.append(("", ""))
    out.append(("Примечание", "заряд — по OCV-кривой напряжения под нагрузкой; "
                              "ток — оценка по этой кривой и принятой ёмкости"))
    return out


def write_xlsx(path, rows, capacity_ah):
    """Перезаписать XLSX: лист «Данные» + лист «Сводка». False — нет xlsxwriter."""
    if xlsxwriter is None:
        return False
    wb = xlsxwriter.Workbook(path)
    ws = wb.add_worksheet("Данные")
    bold = wb.add_format({"bold": True})
    fmt2 = wb.add_format({"num_format": "0.00"})
    fmt3 = wb.add_format({"num_format": "0.000"})
    for c, (_, title) in enumerate(COLUMNS):
        ws.write(0, c, title, bold)
        ws.set_column(c, c, max(11, min(24, len(title) + 4)))
    ws.freeze_panes(1, 0)
    for r, row in enumerate(rows, start=1):
        for c, (key, _) in enumerate(COLUMNS):
            val = row.get(key)
            if val is None:
                ws.write_blank(r, c, None)
            elif isinstance(val, bool):
                ws.write_string(r, c, "да" if val else "нет")
            elif isinstance(val, (int, float)):
                fmt = fmt3 if key == "voltage_v" else (
                    fmt2 if key in ("multiplier", "tx_power_dbm", "illuminance_lx") else None)
                ws.write_number(r, c, val, fmt)
            else:
                ws.write_string(r, c, str(val))
    ws2 = wb.add_worksheet("Сводка")
    ws2.set_column(0, 0, 42)
    ws2.set_column(1, 1, 26)
    for r, (label, value) in enumerate(summarize(rows, capacity_ah)):
        ws2.write(r, 0, label)
        if isinstance(value, (int, float)) and not isinstance(value, bool):
            ws2.write_number(r, 1, value)
        else:
            ws2.write(r, 1, str(value))
    wb.close()
    return True


def main():
    ap = argparse.ArgumentParser(description="Сбор датапоинтов питания устройства в CSV/XLSX")
    ap.add_argument("--host", default="192.168.1.139", help="IP устройства (по умолчанию 192.168.1.139)")
    ap.add_argument("--interval", type=float, default=60.0, help="период опроса, с (по умолчанию 60)")
    ap.add_argument("--out", default=os.path.join("tmp", "power_log"), help="каталог для файлов")
    ap.add_argument("--capacity", type=float, default=3.0, help="ёмкость банки, А·ч (оценка тока)")
    ap.add_argument("--xlsx-every", type=int, default=1,
                    help="перезаписывать XLSX каждые N точек (по умолчанию 1 — после каждой)")
    ap.add_argument("--csv-decimal", choices=["comma", "dot"], default="comma",
                    help="разделитель дробной части в CSV: comma (Excel, по умолчанию) или dot")
    ap.add_argument("--once", action="store_true", help="один опрос и выход")
    args = ap.parse_args()
    decimal = "," if args.csv_decimal == "comma" else "."

    os.makedirs(args.out, exist_ok=True)
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    csv_path = os.path.join(args.out, f"power_log_{stamp}.csv")
    xlsx_path = os.path.join(args.out, f"power_log_{stamp}.xlsx")

    print(f"Опрос http://{args.host}/api/system/status каждые {args.interval:g} с (Ctrl+C — стоп)")
    print(f"CSV : {csv_path}")
    print(f"XLSX: {xlsx_path}" + ("" if xlsxwriter else "  (xlsxwriter не найден — только CSV)"))

    rows = []
    try:
        while True:
            try:
                status = fetch_status(args.host)
                row = make_row(status, fetch_variables(args.host))
                rows.append(row)
                try:
                    append_csv(csv_path, row, new_file=(len(rows) == 1), decimal=decimal)
                except PermissionError:
                    print("  CSV занят (открыт в Excel?) — точка не записана в CSV")
                v, p = row["voltage_v"], row["percent"]
                print(f"[{row['timestamp']}] "
                      f"{'—' if v is None else f'{v:.2f} В'} / {'—' if p is None else f'{p} %'}"
                      f" (медиана {row['median_mv']} мВ, экран "
                      f"{'спит' if row['oled_asleep'] else 'горит'})")
                if len(rows) % max(1, args.xlsx_every) == 0 or args.once:
                    safe_write_xlsx(xlsx_path, rows, args.capacity)
            except Exception as exc:             # noqa: BLE001 — лог и продолжаем
                print(f"ошибка опроса: {exc}")
            if args.once:
                break
            time.sleep(args.interval)
    except KeyboardInterrupt:
        print("\nостановлено пользователем")
    finally:
        if rows and safe_write_xlsx(xlsx_path, rows, args.capacity):
            print(f"точек: {len(rows)}; XLSX обновлён: {xlsx_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())


