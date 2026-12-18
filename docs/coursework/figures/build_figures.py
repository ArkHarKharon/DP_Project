"""Построение рисунков курсовой: раскладка в мм, кегли в пт, полотно 165 мм.

Почему так, а не Mermaid: у Mermaid полотно масштабируется под окно рендера,
поэтому кегль на печати зависит от сложности схемы (у старых рисунков он падал
до 4 пт). Здесь SVG верстается в миллиметрах полосы набора, поэтому кегль,
заданный в скрипте, равен кеглю на печати.

    python docs/coursework/figures/build_figures.py          # все рисунки
    python docs/coursework/figures/build_figures.py 5.1 5.2  # выборочно

Из одного источника получаются два файла: `.svg` (верстается в мм, правится
вручную) и `.png` в подкаталоге `png/` (растр ×3 для вставки в .docx). В конце печатается таблица:
кегль на печати, габариты в мм, проверка вписывания в полосу 165 × 190 мм.
"""

from __future__ import annotations

import argparse
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageFont

HERE = Path(__file__).resolve().parent
PNG_DIR = HERE / "png"  # растры для .docx; исходники (.svg) лежат рядом
PAGE_MM = 165.0
PX_PER_MM = 96.0 / 25.4  # 1 мм = 96/25.4 CSS px (единица viewBox = 1 px)
PX_PER_PT = 96.0 / 72.0  # 1 пт = 96/72 CSS px
FONT_FAMILY = "Arial"
FONT_DIR = Path(os.environ.get("WINDIR", r"C:\Windows")) / "Fonts"
FONT_FILES = {False: "arial.ttf", True: "arialbd.ttf"}

CHROME_CANDIDATES = (
    r"C:\Program Files\Google\Chrome\Application\chrome.exe",
    r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
    r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
    r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
)

_fonts: dict[bool, ImageFont.FreeTypeFont] = {}


def _pil_font(bold: bool) -> ImageFont.FreeTypeFont:
    """Шрифт для измерения текста (кегль 200 px — точности хватает с запасом)."""
    if bold not in _fonts:
        _fonts[bold] = ImageFont.truetype(str(FONT_DIR / FONT_FILES[bold]), 200)
    return _fonts[bold]


def text_width(text: str, pt: float, bold: bool = False) -> float:
    """Ширина строки в мм при кегле `pt`."""
    px = _pil_font(bold).getlength(text) * (pt * PX_PER_PT / 200.0)
    return px / PX_PER_MM


def wrap(text: str, max_mm: float, pt: float, bold: bool = False) -> list[str]:
    """Перенос по словам под заданную ширину (для блоков с автоподбором)."""
    words = text.split()
    lines: list[str] = []
    current = ""
    for word in words:
        probe = f"{current} {word}".strip()
        if current and text_width(probe, pt, bold) > max_mm:
            lines.append(current)
            current = word
        else:
            current = probe
    if current:
        lines.append(current)
    return lines


def fmt(value: float) -> str:
    """Число для SVG: единицы viewBox, 2 знака — этого достаточно для 0.01 px."""
    return f"{value:.2f}"


class Canvas:
    """Полотно в мм: методы принимают миллиметры, кегли — пункты."""

    def __init__(self, width_mm: float = PAGE_MM) -> None:
        self.width = width_mm
        self.height = 0.0
        self.items: list[str] = []

    # --- служебное ---------------------------------------------------------
    def _emit(self, markup: str) -> None:
        self.items.append(markup)

    def _u(self, mm: float) -> str:
        return fmt(mm * PX_PER_MM)

    def _fs(self, pt: float) -> str:
        return fmt(pt * PX_PER_PT)

    def bottom(self, y_mm: float) -> None:
        """Учесть нижнюю границу содержимого."""
        self.height = max(self.height, y_mm)

    def save(self, path: Path) -> Path:
        """Записать SVG; высота = содержимое + поле 1 мм."""
        height = math.ceil((self.height + 1.0) * 2) / 2
        body = "\n  ".join(self.items)
        svg = (
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.width}mm" '
            f'height="{height}mm" viewBox="0 0 {self._u(self.width)} {self._u(height)}">\n'
            f'  <rect x="0" y="0" width="{self._u(self.width)}" height="{self._u(height)}" fill="#ffffff"/>\n'
            f"  {body}\n"
            "</svg>\n"
        )
        path.write_text(svg, encoding="utf-8")
        return path

    # --- примитивы ---------------------------------------------------------
    def text(self, x: float, y: float, s: str, size: float = 10, bold: bool = False,
             anchor: str = "middle", italic: bool = False, halo: bool = False,
             rotate: float | None = None) -> None:
        """Строка текста; (x, y) — центр строки по вертикали."""
        style = f'font-family="{FONT_FAMILY}" font-size="{self._fs(size)}"'
        if bold:
            style += ' font-weight="bold"'
        if italic:
            style += ' font-style="italic"'
        if halo:
            style += ' stroke="#ffffff" stroke-width="2.6" paint-order="stroke"'
        if rotate is not None:
            style += f' transform="rotate({fmt(rotate)} {self._u(x)} {self._u(y)})"'
        self._emit(
            f'<text x="{self._u(x)}" y="{self._u(y)}" text-anchor="{anchor}" '
            f'dominant-baseline="middle" fill="#000000" {style}>{s}</text>'
        )

    def _lines(self, text: str, max_mm: float, size: float, bold: bool) -> list[str]:
        out: list[str] = []
        for raw in str(text).split("\n"):
            if raw.strip():
                out.extend(wrap(raw, max_mm, size, bold))
            else:
                out.append("")
        return out

    def text_block(self, x: float, y: float, w: float, h: float, text: str,
                   size: float = 10, bold: bool = False, align: str = "middle",
                   pad: float = 1.6, first_bold: bool = False) -> None:
        """Текст внутри прямоугольника (x, y, w, h), центрирован по вертикали."""
        lines = self._lines(text, w - 2 * pad, size, bold)
        if not lines:
            return
        lh = 1.22 * size * PX_PER_PT / PX_PER_MM
        cy = y + (h - lh * len(lines)) / 2 + lh / 2
        for i, line in enumerate(lines):
            if align == "start":
                tx, anchor = x + pad, "start"
            elif align == "end":
                tx, anchor = x + w - pad, "end"
            else:
                tx, anchor = x + w / 2, "middle"
            self.text(tx, cy, line, size=size, bold=bold or (first_bold and i == 0),
                      anchor=anchor)
            cy += lh

    def rect(self, x: float, y: float, w: float, h: float, text: str = "",
             size: float = 10, bold: bool = False, dashed: bool = False,
             align: str = "middle", pad: float = 1.6, lw_mm: float = 0.4,
             fill: str = "#ffffff", first_bold: bool = False) -> None:
        dash = ' stroke-dasharray="2.4 1.4"' if dashed else ""
        self._emit(
            f'<rect x="{self._u(x)}" y="{self._u(y)}" width="{self._u(w)}" '
            f'height="{self._u(h)}" fill="{fill}" stroke="#000000" '
            f'stroke-width="{fmt(lw_mm * PX_PER_MM)}"{dash}/>'
        )
        self.text_block(x, y, w, h, text, size=size, bold=bold, align=align,
                        pad=pad, first_bold=first_bold)
        self.bottom(y + h)

    def ellipse(self, cx: float, cy: float, rx: float, ry: float, text: str = "",
                size: float = 10, dashed: bool = False, lw_mm: float = 0.4,
                pad: float = 2.0) -> None:
        dash = ' stroke-dasharray="2.4 1.4"' if dashed else ""
        self._emit(
            f'<ellipse cx="{self._u(cx)}" cy="{self._u(cy)}" rx="{self._u(rx)}" '
            f'ry="{self._u(ry)}" fill="#ffffff" stroke="#000000" '
            f'stroke-width="{fmt(lw_mm * PX_PER_MM)}"{dash}/>'
        )
        if text:
            self.text_block(cx - rx, cy - ry, 2 * rx, 2 * ry, text, size=size, pad=pad)
        self.bottom(cy + ry)

    # --- линии -------------------------------------------------------------
    def _head(self, kind: str, x: float, y: float, angle: float) -> None:
        """Наконечник в точке (x, y); `angle` — направление линии, градусы."""
        if kind == "arrow":
            pts, fill = [(0, 0), (-2.6, 1.15), (-2.6, -1.15)], "#000000"
        elif kind == "triangle":
            pts, fill = [(0, 0), (-3.4, 1.5), (-3.4, -1.5)], "#ffffff"
        elif kind == "diamond":
            pts, fill = [(0, 0), (-2.0, 1.25), (-4.0, 0), (-2.0, -1.25)], "#000000"
        else:
            return
        path = " ".join(f"{self._u(x + dx)},{self._u(y + dy)}" for dx, dy in pts)
        self._emit(
            f'<polygon points="{path}" fill="{fill}" stroke="#000000" '
            f'stroke-width="{fmt(0.3 * PX_PER_MM)}" '
            f'transform="rotate({fmt(angle)} {self._u(x)} {self._u(y)})"/>'
        )

    def line(self, pts: list[tuple[float, float]], dashed: bool = False,
             head: str | None = None, tail: str | None = None, label: str = "",
             lsize: float = 8.5, label_at: int | None = None,
             ldx: float = 0.0, ldy: float = -1.3, lw_mm: float = 0.3) -> None:
        """Ломаная (точки в мм); наконечники: 'arrow', 'triangle', 'diamond'."""
        coords = " ".join(f"{self._u(px)},{self._u(py)}" for px, py in pts)
        dash = ' stroke-dasharray="2.4 1.4"' if dashed else ""
        self._emit(
            f'<polyline points="{coords}" fill="none" stroke="#000000" '
            f'stroke-width="{fmt(lw_mm * PX_PER_MM)}"{dash}/>'
        )
        if head:
            (x1, y1), (x2, y2) = pts[-2], pts[-1]
            self._head(head, x2, y2, math.degrees(math.atan2(y2 - y1, x2 - x1)))
        if tail:
            (x1, y1), (x2, y2) = pts[1], pts[0]
            self._head(tail, x2, y2, math.degrees(math.atan2(y2 - y1, x2 - x1)))
        if label:
            if label_at is not None:
                mx, my = pts[label_at]
            else:
                best, mx, my = -1.0, pts[0][0], pts[0][1]
                for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
                    seg = math.hypot(x2 - x1, y2 - y1)
                    if seg > best:
                        best, mx, my = seg, (x1 + x2) / 2, (y1 + y2) / 2
            self.text(mx + ldx, my + ldy, label, size=lsize, halo=True)
        self.bottom(max(py for _, py in pts))

    def frame(self, x: float, y: float, w: float, h: float, title: str = "",
              size: float = 10) -> None:
        """Граница системы (UML boundary) с подписью поверх верхней линии."""
        self._emit(
            f'<rect x="{self._u(x)}" y="{self._u(y)}" width="{self._u(w)}" '
            f'height="{self._u(h)}" fill="none" stroke="#000000" '
            f'stroke-width="{fmt(0.4 * PX_PER_MM)}"/>'
        )
        if title:
            tw = text_width(title, size, True) + 4.0
            th = 1.7 * size * PX_PER_PT / PX_PER_MM
            self._emit(
                f'<rect x="{self._u(x + w / 2 - tw / 2)}" y="{self._u(y - th / 2)}" '
                f'width="{self._u(tw)}" height="{self._u(th)}" fill="#ffffff"/>'
            )
            self.text(x + w / 2, y, title, size=size, bold=True)
        self.bottom(y + h)

    def actor(self, cx: float, cy: float, text: str, size: float = 10,
              w: float = 30.0) -> None:
        """Актор UML: фигурка, подпись под ней; (cx, cy) — центр головы."""
        self._emit(
            f'<circle cx="{self._u(cx)}" cy="{self._u(cy)}" r="{self._u(1.5)}" '
            f'fill="#ffffff" stroke="#000000" stroke-width="{fmt(0.35 * PX_PER_MM)}"/>'
        )
        self.line([(cx, cy + 1.5), (cx, cy + 8.0)], lw_mm=0.35)
        self.line([(cx - 3.2, cy + 3.6), (cx + 3.2, cy + 3.6)], lw_mm=0.35)
        self.line([(cx, cy + 8.0), (cx - 3.0, cy + 13.0)], lw_mm=0.35)
        self.line([(cx, cy + 8.0), (cx + 3.0, cy + 13.0)], lw_mm=0.35)
        ly = cy + 16.0
        for line in self._lines(text, w, size, False):
            self.text(cx, ly, line, size=size)
            ly += 1.22 * size * PX_PER_PT / PX_PER_MM
        self.bottom(ly)

    def classbox(self, x: float, y: float, w: float, name: str,
                 stereotype: str = "", attrs: str = "", ops: str = "",
                 size: float = 9.5, name_size: float = 10.0,
                 italic_name: bool = False, dashed: bool = False) -> float:
        """Класс UML: секции имени, атрибутов и операций; возвращает высоту."""
        name_lines = self._lines(name, w - 3.0, name_size, True)
        st_lines = self._lines(stereotype, w - 3.0, size - 1.0, False) if stereotype else []
        attr_lines = self._lines(attrs, w - 3.0, size, False) if attrs else []
        op_lines = self._lines(ops, w - 3.0, size, False) if ops else []
        lh = 1.24 * size * PX_PER_PT / PX_PER_MM
        lh_n = 1.24 * name_size * PX_PER_PT / PX_PER_MM
        h_name = lh_n * len(name_lines) + lh * len(st_lines) + 2.8
        h_attr = lh * len(attr_lines) + 2.6 if attr_lines else 0.0
        h_ops = lh * len(op_lines) + 2.6 if op_lines else 0.0
        height = h_name + h_attr + h_ops
        dash = ' stroke-dasharray="2.4 1.4"' if dashed else ""
        self._emit(
            f'<rect x="{self._u(x)}" y="{self._u(y)}" width="{self._u(w)}" '
            f'height="{self._u(height)}" fill="#ffffff" stroke="#000000" '
            f'stroke-width="{fmt(0.4 * PX_PER_MM)}"{dash}/>'
        )
        cy = y + 1.4
        for line in st_lines:
            self.text(x + w / 2, cy + lh / 2, line, size=size - 1.0)
            cy += lh
        for line in name_lines:
            self.text(x + w / 2, cy + lh_n / 2, line, size=name_size, bold=True,
                      italic=italic_name)
            cy += lh_n
        cy = y + h_name
        if h_attr:
            self._emit(
                f'<line x1="{self._u(x)}" y1="{self._u(cy)}" x2="{self._u(x + w)}" '
                f'y2="{self._u(cy)}" stroke="#000000" '
                f'stroke-width="{fmt(0.4 * PX_PER_MM)}"/>'
            )
            ty = cy + 1.3
            for line in attr_lines:
                self.text(x + 1.5, ty + lh / 2, line, size=size, anchor="start")
                ty += lh
            cy += h_attr
        if h_ops:
            self._emit(
                f'<line x1="{self._u(x)}" y1="{self._u(cy)}" x2="{self._u(x + w)}" '
                f'y2="{self._u(cy)}" stroke="#000000" '
                f'stroke-width="{fmt(0.4 * PX_PER_MM)}"/>'
            )
            ty = cy + 1.3
            for line in op_lines:
                self.text(x + 1.5, ty + lh / 2, line, size=size, anchor="start")
                ty += lh
        self.bottom(y + height)
        return height


# ======================================================================
# Рисунок 5.1 — Структурная схема устройства (ГОСТ-подобная)
# ======================================================================
def fig_51() -> Canvas:
    c = Canvas()
    # контроллер
    c.rect(52, 24, 60, 32, "A1\nКонтроллер ESP32-S3\nWi-Fi · 16 МБ flash",
           size=10, first_bold=True)
    # питание
    c.rect(2, 4, 40, 13, "USB\nпитание и прошивка", size=9.5)
    c.rect(2, 22, 40, 18, "A6\nУзел заряда\nи стабилизации\n+3,3 В", size=9.5,
           first_bold=True)
    c.rect(2, 45, 40, 12, "GB1\nАккумулятор 1S Li-ion", size=9.5, first_bold=True)
    c.rect(2, 62, 40, 18, "A6.1\nДелитель напряжения\nADC — GPIO1\nключ — GPIO37",
           size=9, first_bold=True)
    # шина датчиков
    c.rect(122, 8, 41, 12, "A2\nSCD40 · 0x62", size=9.5, first_bold=True)
    c.rect(122, 24, 41, 12, "A3\nSHT40 · 0x44", size=9.5, first_bold=True)
    c.rect(122, 40, 41, 12, "A4\nBH1750 · 0x23", size=9.5, first_bold=True)
    c.rect(122, 66, 41, 12, "A5\nOLED SSD1306 · 0x3C", size=9.5, first_bold=True)
    # сопряжение с техникой
    c.rect(52, 66, 34, 12, "A7\nИК-передатчик\nGPIO", size=9.5, first_bold=True)
    c.rect(52, 84, 34, 12, "HA1\nШлюз умного дома", size=9.5, first_bold=True,
           dashed=True)
    c.rect(52, 102, 34, 16, "EA1 кондиционер\nEA2 обогреватель", size=9,
           dashed=True)
    # линии питания (слева)
    c.line([(22, 17), (22, 22)])
    c.line([(22, 40), (22, 45)])
    c.line([(22, 57), (22, 62)])
    c.line([(42, 30), (52, 30)])
    c.line([(42, 67), (46, 67), (46, 44), (52, 44)])
    # шина I²C-1: ствол в коридоре, отводы к датчикам
    c.line([(112, 50), (117, 50), (117, 14), (122, 14)], lw_mm=0.6)
    c.line([(117, 30), (122, 30)])
    c.line([(117, 46), (122, 46)])
    c.text(115.0, 38, "I²C-1", size=8, rotate=-90)
    # шина I²C-0 и дисплей
    c.line([(108, 56), (108, 72), (122, 72)])
    c.text(106.0, 64, "I²C-0", size=8, rotate=-90)
    # контур управления
    c.line([(69, 56), (69, 66)])
    c.line([(96, 56), (96, 90), (86, 90)])
    c.line([(69, 96), (69, 102)])
    return c


# ======================================================================
# Рисунок 5.2 — Функциональная схема программного обеспечения
# ======================================================================
def fig_52() -> Canvas:
    c = Canvas()
    lvl = [
        ("1. Драйверы\nSCD40 · SHT40 · BH1750\nSSD1306 · АЦП аккумулятора · ИК-передатчик", ""),
        ("2. Объектная модель\nObjectRegistry · ObjectManager\n(кэш, мьютекс) · AppConfig / NVSStorage", "значения"),
        ("3. Логика управления\nControlManager → ClimateController:\nуставка · гистерезис · мин. интервал · проверка valid", "команда"),
        ("4. Публикация\nDevicePayload → HttpTransport (телеметрия)\nHttpCommandTransport (команды)", "телеметрия"),
        ("5. Потребители\nHttpServer + API · OledManager · WiFiManager", ""),
    ]
    y = 6.0
    for text, _ in lvl:
        c.rect(4, y, 114, 16, text, size=9.5, first_bold=True)
        y += 22.0
    # связи между уровнями
    for i, (_, label) in enumerate(lvl):
        top = 6.0 + i * 22.0
        if i < len(lvl) - 1:
            c.line([(61, top + 16), (61, top + 22)], head="arrow")
            if label:
                c.text(66, top + 19, label, size=8.5, anchor="start", halo=True)
    # планировщик задач и синхронизация
    c.rect(126, 40, 37, 36,
           "Планировщик задач\nobjectReadTask\noledTask\nhttpTelemetryTask\n"
           "controlTask\nмьютекс кэша\nсемафоры опроса", size=9, first_bold=True)
    c.line([(118, 58), (126, 58)], dashed=True, head="arrow")
    return c


# ======================================================================
# Рисунок 3.1 — Диаграмма вариантов использования (UML)
# ======================================================================
def fig_31() -> Canvas:
    """Вариант A: две колонки, акторы по сторонам, короткие связи «include»."""
    c = Canvas()
    left = [
        "Просмотр показаний\nна дисплее",
        "Просмотр состояния\nв веб-интерфейсе",
        "Настройка уставок\nи правил",
        "Ручное управление\nтехникой",
        "Выдача команды\nисполнительному устройству",
        "Автоматическое\nподдержание уставки",
    ]
    right = [
        "Получение показаний\nпо HTTP API",
        "Передача телеметрии\nна внешний сервер",
        "Настройка подключения\nк сети",
        "Изменение состава каналов\nи периода опроса",
        "Проверка достоверности\nданных канала",
        "Обновление\nвстроенного ПО",
    ]
    rows = [24.0, 45.5, 67.0, 88.5, 110.0, 131.5]
    c.frame(28, 4, 110, 142)
    c.text(30, 11, "Система мониторинга и управления микроклиматом", size=9,
           bold=True, anchor="start")
    for y, text in zip(rows, left):
        c.ellipse(56, y, 25, 8, text, size=9)
    for y, text in zip(rows, right):
        c.ellipse(112, y, 25, 8, text, size=9)
    # акторы: слева — те, кто действует, справа — потребители данных и сервис
    c.actor(13, 52, "Оператор\nпомещения", size=9, w=25)
    c.actor(13, 106, "Климатическая\nтехника / шлюз", size=8.5, w=25)
    c.actor(152, 31, "Пользователь\nприложения", size=9, w=25)
    c.actor(152, 85, "Сервисный\nинженер", size=9, w=25)
    for i in (0, 1, 2, 3):
        c.line([(17, 56), (31, rows[i])], lw_mm=0.25)
    c.line([(17, 110), (31, rows[4])], lw_mm=0.25)
    for i in (0, 1):
        c.line([(147, 35), (137, rows[i])], lw_mm=0.25)
    for i in (2, 3, 5):
        c.line([(147, 89), (137, rows[i])], lw_mm=0.25)
    # «include»: ручное и автоматическое → выдача команды → проверка
    c.line([(56, 96.5), (56, 102)], dashed=True, head="arrow")
    c.line([(56, 123.5), (56, 118)], dashed=True, head="arrow")
    c.line([(81, 110), (87, 110)], dashed=True, head="arrow")
    c.text(58, 99.2, "«include»", size=8, anchor="start")
    c.text(58, 120.8, "«include»", size=8, anchor="start")
    c.text(84, 105, "«include»", size=8)
    return c


# ======================================================================
# Рисунок 3.1 (вариант C) — 10 прецедентов: «дисплей + веб» и
# «сеть + состав каналов» объединены, кегль 10 пт
# ======================================================================
def fig_31c() -> Canvas:
    c = Canvas()
    left = [
        "Просмотр показаний\n(дисплей, веб-интерфейс)",
        "Настройка уставок\nи правил",
        "Ручное управление\nтехникой",
        "Выдача команды\nисполнительному устройству",
        "Автоматическое\nподдержание уставки",
    ]
    right = [
        "Получение показаний\nпо HTTP API",
        "Передача телеметрии\nна внешний сервер",
        "Настройка сети\nи состава каналов",
        "Проверка достоверности\nданных канала",
        "Обновление\nвстроенного ПО",
    ]
    rows = [24.0, 48.0, 72.0, 96.0, 120.0]
    c.frame(28, 4, 110, 132)
    c.text(30, 11, "Система мониторинга и управления микроклиматом", size=9.5,
           bold=True, anchor="start")
    for y, text in zip(rows, left):
        c.ellipse(56, y, 25, 9.5, text, size=10)
    for y, text in zip(rows, right):
        c.ellipse(112, y, 25, 9.5, text, size=10)
    c.actor(13, 44, "Оператор\nпомещения", size=10, w=25)
    c.actor(13, 92, "Климатическая\nтехника / шлюз", size=9, w=25)
    c.actor(152, 32, "Пользователь\nприложения", size=10, w=25)
    c.actor(152, 80, "Сервисный\nинженер", size=10, w=25)
    for i in (0, 1, 2):
        c.line([(17, 48), (31, rows[i])], lw_mm=0.25)
    c.line([(17, 96), (31, rows[3])], lw_mm=0.25)
    for i in (0, 1):
        c.line([(147, 36), (137, rows[i])], lw_mm=0.25)
    for i in (2, 4):
        c.line([(147, 84), (137, rows[i])], lw_mm=0.25)
    c.line([(56, 81.5), (56, 86.5)], dashed=True, head="arrow")
    c.line([(56, 110.5), (56, 105.5)], dashed=True, head="arrow")
    c.line([(81, 96), (87, 96)], dashed=True, head="arrow")
    c.text(58, 84.2, "«include»", size=8, anchor="start")
    c.text(58, 108.2, "«include»", size=8, anchor="start")
    c.text(84, 90, "«include»", size=8)
    return c


# ======================================================================
# Рисунок 4.1 — Иерархия объектов (базовый класс и наследники)
# ======================================================================
def fig_41() -> Canvas:
    c = Canvas()
    base_h = c.classbox(
        2, 30, 68, "AbstractDeviceObject", "«abstract»",
        attrs="- id · name · variable\n- typeName · unit · enabled",
        ops="+ begin() · read() · readValues()\n+ writeFloat() · writeBool()\n"
            "+ writable() · setEnabled()\n+ getUnit() · toJSON()",
        size=9, name_size=10, italic_name=True,
    )
    children = [
        ("Bh1750Object", "датчик освещённости · 0x23"),
        ("Scd40Object", "датчик CO₂ · 0x62"),
        ("Sht40Object", "датчик T/RH · 0x44"),
        ("RelayObject", "исполнитель · вывод GPIO"),
        ("SmartActuatorObject", "исполнитель · сущность шлюза"),
        ("IrBlasterObject", "исполнитель · ИК-коды"),
        ("VarFloatObject", "уставка · границы значения"),
        ("VarBoolObject", "уставка · режим вкл/выкл"),
    ]
    tops = [2 + 12 * i for i in range(len(children))]
    for top, (name, role) in zip(tops, children):
        c.rect(82, top, 81, 11, f"{name}\n{role}", size=9, first_bold=True)
    mid = tops[0] + 5.5
    last = tops[-1] + 5.5
    c.line([(76, mid), (76, last)])
    for top in tops:
        c.line([(76, top + 5.5), (82, top + 5.5)])
    c.line([(76, 30 + base_h / 2), (70, 30 + base_h / 2)], head="triangle")
    return c


# ======================================================================
# Рисунок 4.2 — Инфраструктура объектной модели и контур управления
# ======================================================================
def fig_42() -> Canvas:
    c = Canvas()
    c.classbox(2, 6, 50, "ObjectRegistry", ops="+ registerType(type, factory)\n"
                                                 "+ create(type, config)", size=9)
    c.classbox(56, 6, 58, "ObjectManager",
               attrs="- objects · values\n- validFlags · mutex",
               ops="+ loadFromSpec() · readAll()\n+ setValue() · toPayload()", size=9)
    c.classbox(120, 6, 43, "DevicePayload",
               attrs="- floatValues · boolValues\n- valid · controlState",
               ops="+ toJSON()", size=9)
    c.classbox(2, 56, 50, "ControlManager", attrs="- controllers",
               ops="+ loadRules() · tick()", size=9)
    c.classbox(56, 46, 56, "ClimateController",
               attrs="- setpoint · mode\n- hysteresis · minSwitchInterval",
               ops="+ evaluate() · command()", size=9)
    c.classbox(120, 44, 43, "AbstractDeviceObject", "«см. рисунок 4.1»",
               size=8.5, name_size=8.5, italic_name=True)
    # связи
    c.line([(114, 30), (116, 30), (116, 50), (120, 50)], tail="diamond")
    c.line([(56, 22), (52, 22)], dashed=True, head="arrow")
    c.line([(114, 20), (120, 20)], head="arrow")
    c.line([(112, 46), (112, 38), (86, 38)], head="arrow")
    c.text(90, 41, "setValue()", size=8, anchor="start", halo=True)
    c.line([(52, 62), (56, 62)], tail="diamond")
    c.line([(112, 52), (120, 52)], dashed=True, head="arrow")
    return c


# ======================================================================
# Растр и сборка
# ======================================================================
def find_browser() -> Path:
    for candidate in CHROME_CANDIDATES:
        if Path(candidate).is_file():
            return Path(candidate)
    raise SystemExit("Не найден Chrome/Edge для растра.")


def svg_size_mm(svg: Path) -> tuple[float, float]:
    head = svg.read_text(encoding="utf-8").split("<rect", 1)[0]
    w = float(head.split('width="', 1)[1].split("mm", 1)[0])
    h = float(head.split('height="', 1)[1].split("mm", 1)[0])
    return w, h


def render_png(svg: Path, png: Path, scale: int = 3) -> tuple[int, int]:
    """Растр SVG через Chrome: полотно 1:1 в px, затем масштаб целым числом."""
    body = svg.read_text(encoding="utf-8").split("?>", 1)[-1].strip()
    w_mm, h_mm = svg_size_mm(svg)
    w, h = round(w_mm * PX_PER_MM), round(h_mm * PX_PER_MM)
    page = Path(tempfile.mkdtemp(prefix="fig-")) / "page.html"
    page.write_text(
        '<!doctype html><html><head><meta charset="utf-8"><style>'
        f"html,body{{margin:0;padding:0}}svg{{display:block;width:{w}px;height:{h}px}}"
        f"</style></head><body>{body}</body></html>",
        encoding="utf-8",
    )
    subprocess.run(
        [str(find_browser()), "--headless=new", "--disable-gpu", "--hide-scrollbars",
         f"--force-device-scale-factor={scale}", f"--window-size={w},{h}",
         f"--screenshot={png}", page.as_uri()],
        capture_output=True, timeout=180,
    )
    if not png.is_file():
        raise SystemExit(f"Chrome не создал {png.name}")
    with Image.open(png) as im:
        return im.size


FIGURES = {
    "3.1": fig_31,
    "3.1c": fig_31c,
    "4.1": fig_41,
    "4.2": fig_42,
    "5.1": fig_51,
    "5.2": fig_52,
}

# Имя файла (без расширения) и диапазон кеглей — для отчёта в конце сборки.
SLUG = {"3.1": "usecases", "3.1c": "usecases-compact", "4.1": "classes-core",
        "4.2": "classes-infra", "5.1": "device-structure", "5.2": "sw-functional"}
MIN_PT = {"3.1": 8.0, "3.1c": 8.0, "4.1": 9.0, "4.2": 8.0, "5.1": 8.0, "5.2": 8.5}
MAX_PT = {"3.1": 9.0, "3.1c": 10.0, "4.1": 10.0, "4.2": 9.0, "5.1": 10.0, "5.2": 9.5}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Собрать рисунки курсовой")
    parser.add_argument("names", nargs="*", help="например: 5.1 5.2 (по умолчанию все)")
    parser.add_argument("--no-png", action="store_true", help="только SVG")
    parser.add_argument("--scale", type=int, default=3, help="масштаб растра (3 = ~288 dpi)")
    args = parser.parse_args(argv)

    names = args.names or list(FIGURES)
    unknown = [n for n in names if n not in FIGURES]
    if unknown:
        print(f"Нет таких рисунков: {', '.join(unknown)}; есть: {', '.join(FIGURES)}")
        return 2

    PNG_DIR.mkdir(exist_ok=True)

    print(f"{'рис.':<5}{'SVG, мм':<14}{'PNG, px':<16}{'на печати, мм':<14}кегль, пт")
    for name in names:
        canvas = FIGURES[name]()
        svg = canvas.save(HERE / f"{name}-{SLUG[name]}.svg")
        w_mm, h_mm = svg_size_mm(svg)
        if args.no_png:
            print(f"{name:<5}{f'{w_mm:.0f} × {h_mm:.1f}':<14}")
            continue
        png = PNG_DIR / f"{name}-{SLUG[name]}.png"
        px = render_png(svg, png, scale=args.scale)
        print(f"{name:<5}{f'{w_mm:.0f} × {h_mm:.1f}':<14}{f'{px[0]} × {px[1]}':<16}"
              f"{f'{w_mm:.0f} × {h_mm:.1f}':<14}{MIN_PT[name]:.1f}–{MAX_PT[name]:.1f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
