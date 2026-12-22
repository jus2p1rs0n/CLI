"""/logo：CLI 版的動態標誌。

動畫分三段：字母由左到右刷出 → 漸層光帶掃過 → 副標逐字打出，最後停在靜止畫面。
輸出不是終端機（導向檔案／管線）時只印靜態版本，不送任何游標控制碼；Ctrl+C 可隨時跳過動畫。
"""
from __future__ import annotations
import shutil
import sys
import time

from . import lightmode
from .version import VERSION
from .fullscreen import fullscreen

_LETTERS = {
    "C": (" ██████╗", "██╔════╝", "██║     ", "██║     ", "╚██████╗", " ╚═════╝"),
    "O": (" ██████╗ ", "██╔═══██╗", "██║   ██║", "██║   ██║", "╚██████╔╝", " ╚═════╝ "),
    "L": ("██╗     ", "██║     ", "██║     ", "██║     ", "███████╗", "╚══════╝"),
}
ART = ["".join(_LETTERS[c][row] for c in "COOL") for row in range(6)]
WIDTH = max(len(line) for line in ART)
TAGLINE = f"coolenglish · 終端機工具 v{VERSION}"

# 冰藍 → 青 → 紫，首尾相接才能循環流動
_STOPS = ((120, 220, 255), (60, 200, 210), (90, 140, 255), (190, 120, 255), (120, 220, 255))
_RESET = "\033[0m"


def _color(t: float) -> tuple[int, int, int]:
    t = (t % 1.0) * (len(_STOPS) - 1)
    i = min(int(t), len(_STOPS) - 2)                  # t % 1.0 在極小負數時會剛好等於 1.0
    a, b, f = _STOPS[i], _STOPS[i + 1], t - i
    return tuple(int(a[k] + (b[k] - a[k]) * f) for k in range(3))  # type: ignore[return-value]


def _paint(line: str, row: int, phase: float, reveal: int, shine: float) -> str:
    """reveal＝目前刷出到第幾欄；shine＝高光中心欄位（超出範圍就沒有高光）。"""
    out, last = [], None
    for col, ch in enumerate(line):
        if col >= reveal or ch == " ":
            out.append(" ")
            continue
        r, g, b = _color(col / (WIDTH * 1.4) + row * 0.03 - phase)
        glow = max(0.0, 1.0 - abs(col - shine + row * 0.8) / 4.0)
        if col >= reveal - 2 and reveal < WIDTH:
            glow = 1.0                                  # 刷出時的前緣亮邊
        if ch != "█":                                   # 框線字元稍微壓暗，做出立體感
            r, g, b = int(r * 0.6), int(g * 0.6), int(b * 0.6)
        r, g, b = (int(v + (255 - v) * glow) for v in (r, g, b))
        if lightmode.light():
            r, g, b = lightmode.ink(r, g, b)
        code = f"\033[38;2;{r};{g};{b}m"
        if code != last:
            out.append(code)
            last = code
        out.append(ch)
    return "".join(out) + _RESET


def _frame(phase: float, reveal: int, shine: float, typed: int) -> list[str]:
    lines = [_paint(line, row, phase, reveal, shine) for row, line in enumerate(ART)]
    lines.append(f"\033[2m{TAGLINE[:typed]}{_RESET}")
    return ["  " + line for line in lines]


@fullscreen
def show_logo() -> bool:
    out = sys.stdout
    if not out.isatty():
        print("\n".join(ART + [TAGLINE]))
        return True
    if shutil.get_terminal_size((80, 24)).columns < WIDTH + 3:
        print(f"\033[1;36mCOOL{_RESET}  {TAGLINE}")     # 視窗太窄放不下大字
        return True

    def draw(lines: list[str], first: bool = False) -> None:
        if not first:
            out.write(f"\033[{len(lines)}A")
        out.write("".join(f"\r\033[2K{line}\n" for line in lines))
        out.flush()

    phase = 0.0
    out.write("\033[?25l\n")                            # 藏游標
    try:
        draw(_frame(0.0, 0, -99, 0), first=True)
        try:
            for reveal in range(1, WIDTH + 1, 2):       # 1. 刷出
                draw(_frame(phase, reveal, -99, 0))
                phase += 0.012
                time.sleep(0.022)
            for step in range(46):                      # 2. 光帶掃過＋漸層流動
                draw(_frame(phase, WIDTH, step * (WIDTH + 14) / 34 - 6, 0))
                phase += 0.022
                time.sleep(0.032)
            for typed in range(1, len(TAGLINE) + 1):    # 3. 副標
                draw(_frame(phase, WIDTH, -99, typed))
                phase += 0.012
                time.sleep(0.028)
        except KeyboardInterrupt:
            pass
        draw(_frame(phase, WIDTH, -99, len(TAGLINE)))   # 停在完整畫面
    finally:
        out.write("\033[?25h\n")
        out.flush()
    return True


__all__ = ["show_logo"]
