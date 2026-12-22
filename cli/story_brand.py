"""/story 的品牌顯示：頂端大字 COOL，以及畫面中每個 cool 字樣的醒目標示。"""
from __future__ import annotations
import re

from . import lightmode
from .story_canvas import Canvas, fg, bg
from .story_scenes import grad
from .logo import ART, _color

BIG_MIN_H, BIG_MIN_W = 26, 80      # 夠高夠寬才放真正的 logo，否則改用色塊標籤
BIG_WIDTH = max(len(a) for a in ART)
_WORD = re.compile(r"(?<![A-Za-z])(cool(?:\.py)?|Cool|COOL)(?![A-Za-z])")
GOLD = "\033[1m" + fg(255, 205, 40)


def header_rows(w: int, h: int) -> int:
    return len(ART) + 1 if h >= BIG_MIN_H and w >= BIG_MIN_W else 2


def big_word(c: Canvas, x: int, y: int, t: float) -> None:
    """畫 /logo 同一個標誌（同樣的字形與流動漸層）。"""
    for row, line in enumerate(ART):
        for col, ch in enumerate(line):
            if ch != " ":
                c.put(x + col, y + row, ch, grad(col / 45 + row * 0.03 - t * 0.22))


def badge(c: Canvas, x: int, y: int, t: float) -> int:
    """矮畫面用的標籤，回傳寬度。"""
    r, g, b = _color(t * 0.2)
    c.put(x, y, " C O O L ", "\033[1m" + bg(r, g, b) + fg(10, 15, 25))
    return 9


def highlight(c: Canvas, top: int, bottom: int) -> None:
    """把 top～bottom 列裡的 cool / cool.py / Cool / COOL 改成金色粗體（coolenglish 之類的不算）。"""
    gold = lightmode.ink_style(GOLD) if lightmode.light() else GOLD
    for y in range(max(0, top), min(c.h, bottom)):
        row = c.cells[y]
        cols = [i for i, (ch, _) in enumerate(row) if ch]           # 寬字元的後半格是空字串
        text = "".join(row[i][0] for i in cols)
        for m in _WORD.finditer(text):
            for k in range(m.start(), m.end()):
                ch, style = row[cols[k]]
                if "[48;" not in style:                              # 反白選取中的保持原樣
                    row[cols[k]] = (ch, gold)
