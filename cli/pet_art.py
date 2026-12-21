"""小寵物的點陣圖產生器：用幾何形狀「程序式」畫出來，所以同一隻寵物可以畫成任何解析度（10×8 到 28×24 像素），
邊緣有深色描邊、身體有受光／背光的色階，看起來清楚不糊。

每個字元代表一個像素（Canvas.pixels 一個字元＝上下兩個像素）：
  . 透明　O 描邊　B 主色　S 主色暗面　H 主色亮面　D 深色（耳朵／斑紋／腳）　W 淺色（肚子／口鼻）
  P 粉（鼻／耳內／腮紅）　K 眼睛深色　E 眼白　R 嘴／舌頭　Y 黃橘（嘴喙／腳蹼）　T 尾巴
"""
from __future__ import annotations
import math

SIZES = {"small": (10, 8), "medium": (14, 12), "large": (20, 16), "huge": (28, 24)}      # 像素寬×高；列數 = 高 ÷ 2
COMMON = {"K": (40, 30, 52), "E": (255, 255, 255), "R": (226, 84, 100), "P": (255, 140, 165), "Y": (255, 180, 60)}

TINTS = {   # 換毛色：只改主色系（B 主色、S 暗面、H 亮面、T 尾巴）
    "orange": {"B": (255, 165, 72), "S": (214, 118, 44), "H": (255, 196, 120), "T": (236, 138, 56)},
    "black": {"B": (76, 76, 96), "S": (44, 44, 62), "H": (120, 120, 148), "T": (58, 58, 76)},
    "gray": {"B": (152, 160, 172), "S": (112, 120, 136), "H": (200, 206, 216), "T": (124, 132, 146)},
    "white": {"B": (247, 243, 237), "S": (208, 200, 192), "H": (255, 255, 255), "T": (226, 219, 211)},
    "blue": {"B": (112, 162, 242), "S": (72, 112, 204), "H": (164, 200, 255), "T": (86, 132, 222)},
    "pink": {"B": (255, 150, 190), "S": (222, 104, 152), "H": (255, 196, 222), "T": (238, 128, 170)},
    "green": {"B": (120, 210, 130), "S": (76, 160, 90), "H": (180, 240, 186), "T": (96, 186, 108)},
}
TINT_LABELS = (("auto", "原本的毛色"), ("orange", "橘"), ("black", "黑"), ("gray", "灰"), ("white", "白"),
               ("blue", "藍"), ("pink", "粉"), ("green", "綠"))


class Grid:
    def __init__(self, w: int, h: int) -> None:
        self.w, self.h = w, h
        self.g = [["."] * w for _ in range(h)]

    def px(self, x: float, y: float, ch: str) -> None:
        x, y = int(round(x)), int(round(y))
        if 0 <= x < self.w and 0 <= y < self.h:
            self.g[y][x] = ch

    def get(self, x: int, y: int) -> str:
        return self.g[y][x] if 0 <= x < self.w and 0 <= y < self.h else "."

    def ell(self, cx: float, cy: float, rx: float, ry: float, ch: str) -> None:
        rx, ry = max(rx, 0.5), max(ry, 0.5)
        for y in range(self.h):
            for x in range(self.w):
                if ((x + 0.5 - cx) / rx) ** 2 + ((y + 0.5 - cy) / ry) ** 2 <= 1.0:
                    self.g[y][x] = ch

    def tri(self, a, b, c, ch: str) -> None:
        def side(p, q, r):
            return (p[0] - r[0]) * (q[1] - r[1]) - (q[0] - r[0]) * (p[1] - r[1])
        for y in range(self.h):
            for x in range(self.w):
                p = (x + 0.5, y + 0.5)
                d1, d2, d3 = side(p, a, b), side(p, b, c), side(p, c, a)
                if not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0)):
                    self.g[y][x] = ch

    def rect(self, x: float, y: float, w: int, h: int, ch: str) -> None:
        for j in range(h):
            for i in range(w):
                self.px(x + i, y + j, ch)

    def line(self, x0: float, y0: float, x1: float, y1: float, ch: str, thick: int = 1) -> None:
        n = int(max(abs(x1 - x0), abs(y1 - y0))) * 2 + 1
        for k in range(n + 1):
            t = k / n
            self.rect(round(x0 + (x1 - x0) * t - (thick - 1) / 2), round(y0 + (y1 - y0) * t - (thick - 1) / 2), thick, thick, ch)

    def finish(self) -> list[str]:
        """色階（下緣暗、左上亮）＋ 外圍描邊。"""
        g = self.g
        shaded = [row[:] for row in g]
        for y in range(self.h):
            for x in range(self.w):
                if g[y][x] == "B":
                    if self.get(x, y + 1) in (".", "O"):
                        shaded[y][x] = "S"
                    elif self.get(x - 1, y) == "." and self.get(x, y - 1) == "." or (self.get(x, y - 1) == "." and self.get(x - 1, y - 1) == "." and self.w >= 14):
                        shaded[y][x] = "H"
        for y in range(self.h):
            for x in range(self.w):
                if shaded[y][x] == "." and any(g[yy][xx] != "." for xx, yy in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1))
                                              if 0 <= xx < self.w and 0 <= yy < self.h):
                    shaded[y][x] = "O"
        return ["".join(r) for r in shaded]


class Pose:
    """動作參數：身體上下 bob、面向 dx、眼睛／嘴巴樣式、腳的姿勢、尾巴格。"""
    def __init__(self, state: str, face: str, direction: int, t: float, w: int) -> None:
        step = int(t * 6) % 2
        self.dx = 0 if w < 12 else (1 if direction > 0 else -1)
        self.legs = {"walk": "walk", "goto": "walk", "sit": "sit", "sleep": "sit", "air": "air", "grab": "air"}.get(state, "stand")
        self.step = step
        self.bob = 1 if (state in ("walk", "goto") and step) or (state == "happy" and int(t * 5) % 2) else 0
        self.sunk = 1 if state in ("sleep", "sit") else 0
        eyes = {"c": "open", "l": "open", "r": "open", "blink": "blink", "happy": "happy", "grab": "grab", "dizzy": "dizzy",
                "sleep": "blink", "sad": "sad"}.get(face, "open")
        if state == "sleep":
            eyes = "blink"
        elif state == "happy" and face in ("c", "l", "r"):
            eyes = "happy"
        elif state == "sad":
            eyes = "sad"
        self.eyes = eyes
        self.mouth = {"happy": "open", "grab": "open", "dizzy": "frown", "sad": "frown", "munch": "chew"}.get(state, "smile" if eyes == "happy" else "none")
        if state == "munch":
            self.mouth = "open" if int(t * 8) % 2 else "closed"
        self.tail = int(t * (6 if state == "happy" else 2.5)) % 3 if state != "sleep" else 1
        self.cheek = state == "happy"


def _eyes(g: Grid, p: Pose, cxl: float, cxr: float, cy: float, fg: str = "K", small: bool = False) -> None:
    w, h = g.w, g.h
    ew, eh = max(1, round(w * 0.10)), max(1, round(h * 0.15))
    if small:
        ew, eh = 1, max(1, eh - 1)
    for cx in (cxl, cxr):
        x, y = round(cx - ew / 2 + p.dx * 0.5), round(cy - eh / 2)
        if p.eyes == "open":
            g.rect(x, y, ew, eh, fg)
            if ew >= 2 and eh >= 2:
                g.px(x, y, "E")
        elif p.eyes == "blink":
            g.rect(x - (1 if ew > 1 else 0), y + eh - 1, ew + (1 if ew > 1 else 0), 1, fg)
        elif p.eyes == "happy":
            for i in range(ew + 1):
                g.px(x + i - (0 if ew > 1 else 0), y + (1 if i in (0, ew) else 0), fg)
        elif p.eyes == "sad":
            g.rect(x, y, ew, eh, fg)
            g.px(x + (ew - 1 if cx > w / 2 else 0), y + eh, "E")
        elif p.eyes == "dizzy":
            for i in range(ew + 1):
                for j in range(eh + 1):
                    if i * eh // max(ew, 1) == j or (ew - i) * eh // max(ew, 1) == j:
                        g.px(x + i, y + j, fg)
        elif p.eyes == "grab":
            g.rect(x - 1 if w >= 12 else x, y - (1 if h >= 12 else 0), ew + (2 if w >= 12 else 1), eh + (1 if h >= 12 else 0), "E")
            g.rect(x, y, ew, eh, "K")


def _mouth(g: Grid, p: Pose, cx: float, cy: float) -> None:
    cx = cx + p.dx * 0.5
    if p.mouth in ("smile",):
        g.px(cx - 1, cy, "K"); g.px(cx, cy + 1, "K"); g.px(cx + 1, cy, "K")
    elif p.mouth == "open":
        g.rect(round(cx - 1), round(cy), 2, 2 if g.h >= 12 else 1, "R")
    elif p.mouth == "frown":
        g.px(cx - 1, cy + 1, "K"); g.px(cx, cy, "K"); g.px(cx + 1, cy + 1, "K")
    elif p.mouth == "closed":
        g.px(cx, cy, "K")


def _feet(g: Grid, p: Pose, color: str, xs=(0.34, 0.66), ry: float = 0.06) -> None:
    w, h = g.w, g.h
    for k, fx in enumerate(xs):
        y = h * (1 - ry * 1.6)
        x = w * fx
        if p.legs == "walk":
            lift = 1 if (k + p.step) % 2 else 0
            y -= lift
        elif p.legs == "air":
            x += (-1 if k == 0 else 1) * max(1, w // 14)
            y -= 1
        elif p.legs == "sit":
            x += (1 if k == 0 else -1) * max(0, w // 14)
        g.ell(x, y, w * 0.10, h * ry, color)


def _body(g: Grid, p: Pose, cy: float, rx: float, ry: float, color: str = "B", belly: str | None = "W") -> None:
    w, h = g.w, g.h
    oy = -p.bob + p.sunk
    g.ell(w * 0.5, h * cy + oy, w * rx, h * ry, color)
    if belly:
        g.ell(w * 0.5, h * (cy + 0.03) + oy, w * rx * 0.5, h * ry * 0.62, belly)


def _tail(g: Grid, p: Pose, direction: int, color: str, base=(0.80, 0.82), tip=(0.97, 0.62), thick: float = 0.085) -> None:
    w, h = g.w, g.h
    sgn = -1 if direction > 0 else 1                         # 看右邊時尾巴在左邊
    bx, by = (0.5 + sgn * (base[0] - 0.5)) * w, base[1] * h + p.sunk
    tx, ty = (0.5 + sgn * (tip[0] - 0.5)) * w, (tip[1] + (p.tail - 1) * 0.07) * h + p.sunk
    g.line(bx, by, tx, ty, color, max(1, round(w * thick)))


# ───────────────────────────── 八種動物 ─────────────────────────────
def draw_cat(g: Grid, p: Pose, d: int) -> None:
    w, h = g.w, g.h
    oy = -p.bob + p.sunk
    _tail(g, p, d, "T")
    _body(g, p, 0.80, 0.27, 0.19)
    for s in (-1, 1):
        ex = 0.5 + s * 0.38
        g.tri((w * (0.5 + s * 0.40), h * 0.36 + oy), (w * (0.5 + s * 0.35), h * 0.03 + oy), (w * (0.5 + s * 0.08), h * 0.16 + oy), "B")
        if w >= 12:
            g.tri((w * (0.5 + s * 0.34), h * 0.30 + oy), (w * (0.5 + s * 0.32), h * 0.10 + oy), (w * (0.5 + s * 0.16), h * 0.19 + oy), "P")
    g.ell(w * 0.5, h * 0.42 + oy, w * 0.40, h * 0.33, "B")
    if w >= 12:
        for dx in (-1, 0, 1):
            g.rect(w * 0.5 + dx * max(1, w * 0.09), h * 0.10 + oy, 1, 2 if h >= 12 else 1, "D")
    _eyes(g, p, w * 0.31, w * 0.69, h * 0.45 + oy)
    g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.55 + oy), 2 if w >= 12 else 1, 1, "P")
    _mouth(g, p, w * 0.5, h * 0.60 + oy)
    if p.cheek and w >= 12:
        g.px(w * 0.18, h * 0.58 + oy, "P"); g.px(w * 0.82 - 1, h * 0.58 + oy, "P")
    _feet(g, p, "D")


def draw_dog(g: Grid, p: Pose, d: int) -> None:
    w, h = g.w, g.h
    oy = -p.bob + p.sunk
    _tail(g, p, d, "T", base=(0.80, 0.80), tip=(0.94, 0.60))
    _body(g, p, 0.80, 0.27, 0.19)
    for s in (-1, 1):
        g.ell(w * (0.5 + s * 0.40), h * 0.40 + oy + (1 if p.eyes == "sad" else 0), w * 0.10, h * 0.20, "D")
    g.ell(w * 0.5, h * 0.42 + oy, w * 0.37, h * 0.32, "B")
    g.ell(w * 0.5, h * 0.58 + oy, w * 0.20, h * 0.15, "W")
    g.ell(w * 0.31, h * 0.38 + oy, w * 0.10, h * 0.13, "D")                         # 一邊眼圈的斑點
    _eyes(g, p, w * 0.31, w * 0.69, h * 0.40 + oy)
    g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.50 + oy), 2 if w >= 12 else 1, 1, "K")
    _mouth(g, p, w * 0.5, h * 0.60 + oy)
    if p.mouth == "open":
        g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.66 + oy), 2, 1, "R")
    _feet(g, p, "D")


def draw_rabbit(g: Grid, p: Pose, d: int) -> None:
    w, h = g.w, g.h
    oy = -p.bob + p.sunk
    g.ell(w * (0.84 if d < 0 else 0.16), h * 0.86 + p.sunk, w * 0.09, w * 0.09 * 0.9, "W")        # 圓尾巴
    _body(g, p, 0.85, 0.25, 0.14)
    lean = 1 if p.eyes == "sad" else 0
    for s in (-1, 1):
        g.ell(w * (0.5 + s * 0.17) + s * lean, h * 0.17 + oy + lean, w * 0.09, h * 0.19, "B")
        if w >= 12:
            g.ell(w * (0.5 + s * 0.17) + s * lean, h * 0.18 + oy + lean, w * 0.04, h * 0.14, "P")
    g.ell(w * 0.5, h * 0.55 + oy, w * 0.36, h * 0.27, "B")
    _eyes(g, p, w * 0.32, w * 0.68, h * 0.55 + oy)
    g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.63 + oy), 2 if w >= 12 else 1, 1, "P")
    _mouth(g, p, w * 0.5, h * 0.68 + oy)
    if p.mouth in ("open", "smile") and w >= 12:
        g.px(w * 0.5 - 1 + p.dx * 0.5, h * 0.74 + oy, "E")
    if p.cheek and w >= 12:
        g.px(w * 0.20, h * 0.66 + oy, "P"); g.px(w * 0.80 - 1, h * 0.66 + oy, "P")
    _feet(g, p, "D", ry=0.05)


def draw_fox(g: Grid, p: Pose, d: int) -> None:
    w, h = g.w, g.h
    oy = -p.bob + p.sunk
    sgn = -1 if d > 0 else 1
    tx = w * (0.5 + sgn * 0.36)
    g.ell(tx, h * 0.72 + p.sunk, w * 0.14, h * 0.20, "T")
    g.ell(tx + sgn * w * 0.02, h * (0.58 + (p.tail - 1) * 0.03) + p.sunk, w * 0.08, h * 0.09, "W")
    _body(g, p, 0.80, 0.26, 0.19)
    for s in (-1, 1):
        a, b, c = (w * (0.5 + s * 0.40), h * 0.36 + oy), (w * (0.5 + s * 0.36), h * 0.02 + oy), (w * (0.5 + s * 0.08), h * 0.16 + oy)
        g.tri(a, b, c, "B")
        g.tri((w * (0.5 + s * 0.37), h * 0.14 + oy), (w * (0.5 + s * 0.36), h * 0.02 + oy), (w * (0.5 + s * 0.27), h * 0.09 + oy), "D")
    g.ell(w * 0.5, h * 0.42 + oy, w * 0.40, h * 0.32, "B")
    for s in (-1, 1):
        g.ell(w * (0.5 + s * 0.24), h * 0.60 + oy, w * 0.16, h * 0.12, "W")
    g.ell(w * 0.5, h * 0.64 + oy, w * 0.14, h * 0.09, "W")
    _eyes(g, p, w * 0.31, w * 0.69, h * 0.44 + oy)
    g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.56 + oy), 2 if w >= 12 else 1, 1, "K")
    _mouth(g, p, w * 0.5, h * 0.64 + oy)
    _feet(g, p, "D")


def draw_panda(g: Grid, p: Pose, d: int) -> None:
    w, h = g.w, g.h
    oy = -p.bob + p.sunk
    for s in (-1, 1):                                          # 黑手臂
        g.ell(w * (0.5 + s * 0.30), h * 0.80 + oy, w * 0.09, h * 0.13, "D")
    _body(g, p, 0.80, 0.27, 0.19, color="W", belly=None)
    for s in (-1, 1):
        g.ell(w * (0.5 + s * 0.31), h * 0.15 + oy, w * 0.12, h * 0.11, "D")
    g.ell(w * 0.5, h * 0.42 + oy, w * 0.40, h * 0.33, "W")
    for s in (-1, 1):
        g.ell(w * (0.5 + s * 0.19) + s * p.dx * 0.3, h * 0.45 + oy, w * 0.13, h * 0.16, "D")
    _eyes(g, p, w * 0.31, w * 0.69, h * 0.45 + oy, fg="E", small=True)
    g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.57 + oy), 2 if w >= 12 else 1, 1, "K")
    _mouth(g, p, w * 0.5, h * 0.63 + oy)
    _feet(g, p, "D")


def draw_penguin(g: Grid, p: Pose, d: int) -> None:
    w, h = g.w, g.h
    oy = -p.bob + p.sunk
    for s in (-1, 1):                                          # 鰭
        g.ell(w * (0.5 + s * 0.40), h * 0.60 + oy + (1 if p.legs == "air" else 0), w * 0.07, h * 0.18, "D")
    g.ell(w * 0.5, h * 0.50 + oy, w * 0.38, h * 0.46, "B")
    g.ell(w * 0.5, h * 0.64 + oy, w * 0.25, h * 0.29, "W")
    g.ell(w * 0.5, h * 0.40 + oy, w * 0.27, h * 0.15, "W")
    _eyes(g, p, w * 0.36, w * 0.64, h * 0.38 + oy)
    g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.48 + oy), 2 if w >= 12 else 1, 1, "Y")
    if p.mouth == "open":
        g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.52 + oy), 2, 1, "R")
    elif w >= 14:
        g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.52 + oy), 2, 1, "Y")
    _feet(g, p, "Y", xs=(0.36, 0.64))


def draw_chick(g: Grid, p: Pose, d: int) -> None:
    w, h = g.w, g.h
    oy = -p.bob + p.sunk
    g.ell(w * 0.5, h * 0.56 + oy, w * 0.41, h * 0.42, "B")
    for s in (-1, 1):
        g.ell(w * (0.5 + s * 0.38), h * 0.64 + oy + (-1 if p.legs == "air" else 0), w * 0.08, h * 0.14, "S")
    for k in (-1, 0, 1):
        g.px(w * 0.5 + k * max(1, w * 0.07), h * 0.12 + oy - (1 if k == 0 else 0) + 1, "Y")
    _eyes(g, p, w * 0.32, w * 0.68, h * 0.44 + oy)
    g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.54 + oy), 2 if w >= 12 else 1, 1, "Y")
    if p.mouth == "open":
        g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.58 + oy), 2, 1, "R")
    elif w >= 12:
        g.rect(round(w * 0.5 - 1 + p.dx * 0.5), round(h * 0.58 + oy), 2, 1, "Y")
    if w >= 12:
        g.px(w * 0.18, h * 0.56 + oy, "P"); g.px(w * 0.82 - 1, h * 0.56 + oy, "P")
    _feet(g, p, "Y", xs=(0.38, 0.62), ry=0.05)


def draw_slime(g: Grid, p: Pose, d: int) -> None:
    w, h = g.w, g.h
    squash = 0.06 if p.bob else (-0.04 if p.legs == "air" else 0)
    sink = p.sunk
    g.ell(w * 0.5, h * 0.72 + sink, w * (0.44 + squash), h * (0.26 - squash * 0.8), "B")
    g.ell(w * 0.5, h * 0.60 + sink, w * (0.34 + squash * 0.5), h * (0.30 - squash), "B")
    g.tri((w * 0.5 - 1.5, h * 0.18 + sink), (w * 0.5 + 1.5, h * 0.18 + sink), (w * 0.5, h * 0.06 + sink), "B") if w >= 14 else None
    if w >= 12:
        g.ell(w * 0.30, h * 0.48 + sink, w * 0.07, h * 0.07, "H")
    _eyes(g, p, w * 0.33, w * 0.67, h * 0.62 + sink)
    _mouth(g, p, w * 0.5, h * 0.74 + sink)


SPECIES = {
    "cat": ("貓", "cat", draw_cat, True, ["Bit", "Mochi", "Tama", "Miso", "Kiki", "小橘", "咪咪", "阿喵"]),
    "dog": ("狗", "dog", draw_dog, True, ["Pochi", "Coco", "旺財", "Taro", "Buddy", "小黃", "球球", "阿柴"]),
    "rabbit": ("兔", "rabbit", draw_rabbit, True, ["Momo", "Usagi", "糖糖", "Snow", "Pyon", "小白", "年糕", "跳跳"]),
    "fox": ("狐狸", "fox", draw_fox, True, ["Ember", "Kitsune", "阿狐", "Rusty", "Fuji", "小紅", "狐狸先生", "Sunny"]),
    "panda": ("熊貓", "panda", draw_panda, False, ["Bamboo", "圓圓", "糰子", "Panpan", "Oreo", "黑白", "滾滾", "Mei"]),
    "penguin": ("企鵝", "penguin", draw_penguin, False, ["Pingu", "Waddle", "企企", "Noot", "Frost", "搖搖", "南極", "Tux"]),
    "chick": ("小雞", "chick", draw_chick, True, ["Piyo", "小黃", "Cheep", "咕咕", "Nugget", "毛毛", "啾啾", "Sunny"]),
    "slime": ("史萊姆", "slime", draw_slime, True, ["Jelly", "Blob", "布丁", "Gumi", "Goo", "果凍", "噗噗", "Pudding"]),
}
BASE_COLORS = {
    "cat": {"B": (255, 165, 72), "S": (214, 118, 44), "H": (255, 196, 120), "D": (190, 96, 36), "W": (255, 240, 222), "T": (236, 138, 56), "O": (96, 52, 36)},
    "dog": {"B": (214, 166, 110), "S": (168, 120, 72), "H": (236, 200, 150), "D": (122, 80, 48), "W": (250, 236, 214), "T": (190, 140, 90), "O": (70, 44, 30)},
    "rabbit": {"B": (244, 240, 248), "S": (206, 198, 222), "H": (255, 255, 255), "D": (176, 168, 196), "W": (255, 255, 255), "T": (255, 255, 255), "O": (88, 76, 108)},
    "fox": {"B": (244, 128, 52), "S": (204, 92, 32), "H": (255, 170, 100), "D": (60, 40, 44), "W": (255, 246, 236), "T": (236, 112, 40), "O": (92, 46, 28)},
    "panda": {"B": (250, 250, 250), "S": (214, 214, 222), "H": (255, 255, 255), "D": (44, 44, 56), "W": (250, 250, 250), "T": (44, 44, 56), "O": (24, 24, 36)},
    "penguin": {"B": (66, 92, 150), "S": (44, 64, 112), "H": (98, 128, 190), "D": (40, 56, 100), "W": (250, 250, 255), "T": (44, 64, 112), "O": (16, 24, 52)},
    "chick": {"B": (255, 224, 80), "S": (232, 184, 40), "H": (255, 240, 150), "D": (222, 168, 30), "W": (255, 248, 210), "T": (232, 184, 40), "O": (120, 80, 20), "Y": (255, 150, 40)},
    "slime": {"B": (98, 214, 140), "S": (56, 160, 100), "H": (190, 255, 214), "D": (40, 120, 80), "W": (200, 250, 220), "T": (56, 160, 100), "O": (24, 80, 56)},
}
SPECIES_ORDER = list(SPECIES)
ALIASES = {**{v[0]: k for k, v in SPECIES.items()}, "貓咪": "cat", "狗狗": "dog", "兔子": "rabbit", "企鵝": "penguin", "雞": "chick", "史萊姆": "slime", "熊": "panda"}


def resolve(name: str) -> str | None:
    """「貓」「cat」「Cat」→ cat；認不得回傳 None。"""
    n = name.strip()
    if n.lower() in SPECIES:
        return n.lower()
    return ALIASES.get(n)


def default_name(species: str) -> str:
    return SPECIES.get(species, SPECIES["cat"])[4][0]


def palette(species: str = "cat", color: str = "auto") -> dict[str, tuple[int, int, int]]:
    species = species if species in SPECIES else "cat"
    pal = {**COMMON, **BASE_COLORS[species]}
    if color != "auto" and SPECIES[species][3] and color in TINTS:
        pal.update(TINTS[color])
    return pal


def render(species: str = "cat", state: str = "idle", face: str = "c", direction: int = 1, t: float = 0.0,
           size: str | tuple[int, int] = "medium") -> list[str]:
    """回傳 h 列、每列 w 個字元的像素圖（見檔頭的字母表）。"""
    w, h = SIZES.get(size, SIZES["medium"]) if isinstance(size, str) else size
    species = species if species in SPECIES else "cat"
    g = Grid(w, h)
    SPECIES[species][2](g, Pose(state, face, direction, t, w), direction)
    return g.finish()


def rows_for(size: str) -> int:
    return SIZES.get(size, SIZES["medium"])[1] // 2


__all__ = ["SIZES", "SPECIES", "SPECIES_ORDER", "TINT_LABELS", "render", "palette", "resolve", "default_name", "rows_for"]
