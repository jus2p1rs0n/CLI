"""/story 用的字元畫布：依終端機大小畫圖，支援中文寬字元、點陣（盲文）與半格像素圖。"""
from __future__ import annotations
import unicodedata

from . import lightmode

R = "\033[0m"


def fg(r: int, g: int, b: int) -> str:
    return f"\033[38;2;{int(r)};{int(g)};{int(b)}m"


def bg(r: int, g: int, b: int) -> str:
    return f"\033[48;2;{int(r)};{int(g)};{int(b)}m"


CY, GR, YE = fg(90, 215, 235), fg(120, 220, 130), fg(250, 205, 90)
RD, MG, BL = fg(255, 100, 100), fg(200, 140, 255), fg(110, 160, 255)
WH, GY, DK = fg(240, 245, 250), fg(135, 145, 160), fg(80, 90, 105)


def ch_width(c: str) -> int:
    return 2 if unicodedata.east_asian_width(c) in "WF" else 1


def width(s: str) -> int:
    return sum(ch_width(c) for c in s)


def wrap(text: str, w: int) -> list[str]:
    """依顯示寬度換行；英文單字盡量不切斷，中文可以任意斷。"""
    out, line, used = [], "", 0
    token = ""
    tokens: list[str] = []
    for c in text:
        if ch_width(c) == 2 or c == " ":
            if token:
                tokens.append(token)
                token = ""
            tokens.append(c)
        else:
            token += c
    if token:
        tokens.append(token)
    for tk in tokens:
        tw = width(tk)
        if used + tw > w and line:
            if tk in "，。、；：！？）」』" and used + tw <= w + 2:    # 標點不放行首
                line, used = line + tk, used + tw
                continue
            out.append(line.rstrip())
            line, used = "", 0
            if tk == " ":
                continue
        while tw > w:                       # 超長網址之類硬切
            out.append(tk[:w])
            tk = tk[w:]
            tw = width(tk)
        line, used = line + tk, used + tw
    if line:
        out.append(line.rstrip())
    return out


class Canvas:
    def __init__(self, w: int, h: int) -> None:
        self.w, self.h = w, h
        self.cells = [[(" ", "")] * w for _ in range(h)]

    def put(self, x: int, y: int, text: str, style: str = "", ink: bool = True) -> None:
        if not 0 <= y < self.h:
            return
        if ink and style and lightmode.light():
            style = lightmode.ink_style(style)
        row = self.cells[y]
        for c in text:
            cw = ch_width(c)
            if x >= 0 and x + cw <= self.w:
                # 蓋到寬字元的另一半時，把剩下那半清成空白，避免整列錯位
                if row[x][0] == "" and x > 0:
                    row[x - 1] = (" ", "")
                if x + cw < self.w and row[x + cw][0] == "":
                    row[x + cw] = (" ", "")
                row[x] = (c, style)
                if cw == 2:
                    row[x + 1] = ("", style)
            x += cw

    def center(self, y: int, text: str, style: str = "") -> None:
        self.put((self.w - width(text)) // 2, y, text, style)

    def box(self, x: int, y: int, w: int, h: int, title: str = "", style: str = CY, fill: bool = True) -> None:
        if w < 4 or h < 2:
            return
        self.put(x, y, "┌" + "─" * (w - 2) + "┐", style)
        for j in range(1, h - 1):
            self.put(x, y + j, "│", style)
            if fill:
                self.put(x + 1, y + j, " " * (w - 2))
            self.put(x + w - 1, y + j, "│", style)
        self.put(x, y + h - 1, "└" + "─" * (w - 2) + "┘", style)
        if title:
            t = f" {title} "
            while width(t) > w - 4 and len(t) > 2:
                t = t[:-2] + " "
            self.put(x + 2, y, t, style)

    def pixels(self, x: int, y: int, art: list[str], palette: dict[str, tuple[int, int, int]], scale: int = 1) -> None:
        """點陣圖：每個字元代表上下兩個像素（用半格方塊 ▀）。art 的 '.' 是透明。"""
        if scale > 1:
            art = ["".join(c * scale for c in row) for row in art for _ in range(scale)]
        for j in range(0, len(art), 2):
            top = art[j]
            bot = art[j + 1] if j + 1 < len(art) else "." * len(top)
            for i, (a, b) in enumerate(zip(top, bot)):
                pa, pb = palette.get(a), palette.get(b)
                if pa and pb:
                    self.put(x + i, y + j // 2, "▀", fg(*pa) + bg(*pb))
                elif pa:
                    self.put(x + i, y + j // 2, "▀", fg(*pa), ink=False)
                elif pb:
                    self.put(x + i, y + j // 2, "▄", fg(*pb), ink=False)

    def braille(self, x: int, y: int, cols: int, rows: int, points, style: str = "") -> None:
        """points：點座標 (px, py)，畫布解析度是 cols*2 × rows*4。"""
        bits = ((0x01, 0x08), (0x02, 0x10), (0x04, 0x20), (0x40, 0x80))
        cells = [[0] * cols for _ in range(rows)]
        for px, py in points:
            px, py = int(px), int(py)
            if 0 <= px < cols * 2 and 0 <= py < rows * 4:
                cells[py // 4][px // 2] |= bits[py % 4][px % 2]
        for j in range(rows):
            for i in range(cols):
                if cells[j][i]:
                    self.put(x + i, y + j, chr(0x2800 + cells[j][i]), style)

    def blit(self, other: "Canvas", x: int, y: int) -> None:
        for j in range(other.h):
            if 0 <= y + j < self.h:
                for i in range(other.w):
                    if 0 <= x + i < self.w:
                        self.cells[y + j][x + i] = other.cells[j][i]

    def lines(self, color: bool = True) -> list[str]:
        out = []
        for row in self.cells:
            buf, last = [], ""
            for c, st in row:
                if color and c and st != last:
                    buf.append(R + st)
                    last = st
                buf.append(c)
            out.append("".join(buf) + (R if color and last else ""))
        return out
