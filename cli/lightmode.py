"""淺色（米白）背景的文字配色：背景一亮，原本給深色底用的淺色字要換成深色。

兩種顏色分開處理：16 色由終端機色盤決定，用 OSC 4 改色盤；24 位元色由 ink() 在畫出前調整。
"""
from __future__ import annotations
import re
import time

# 淺色背景用的 16 色（0–15）
PALETTE = ("#2f2a22", "#b3261e", "#2e6b30", "#8a5a00", "#2456a6", "#8e3a8e", "#00697a", "#4a443a",
           "#7a7266", "#c4362c", "#367a38", "#95640a", "#2f66bd", "#a044a0", "#007a8c", "#2f2a22")
_FG = re.compile(r"\033\[38;2;(\d+);(\d+);(\d+)m")
_cache = (0.0, False)


def is_light_hex(value: str) -> bool:
    if not re.fullmatch(r"#[0-9a-fA-F]{6}", value or ""):
        return False
    r, g, b = (int(value[i:i + 2], 16) for i in (1, 3, 5))
    return 0.2126 * r + 0.7152 * g + 0.0722 * b > 150


def light() -> bool:
    """目前套用到終端機的背景是不是淺色（沒開「套用終端機配色」就一律當深色）。一秒內重複詢問用快取。"""
    global _cache
    now = time.monotonic()
    if now - _cache[0] > 1:
        from . import settings
        from .colors import load_colors
        _cache = (now, bool(settings.get("ui.apply_colors"))
                  and is_light_hex(load_colors().get("terminal_background_color", "")))
    return _cache[1]


def reset() -> None:
    global _cache
    _cache = (0.0, False)


def ink(r: int, g: int, b: int) -> tuple[int, int, int]:
    """把給深色底設計的顏色換成米白底看得清楚的顏色：越亮的變越深，很暗的（分隔線）變淡。"""
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    target = min(190.0, max(40.0, 230 - 0.78 * lum))
    if target <= lum:
        k = target / lum
        return int(r * k), int(g * k), int(b * k)
    k = (target - lum) / (255 - lum)
    return tuple(int(v + (255 - v) * k) for v in (r, g, b))  # type: ignore[return-value]


def ink_style(style: str) -> str:
    """樣式自己有鋪底色（或反白）時保持原樣，否則把 24 位元前景色換深。"""
    if not style or "[48;" in style or "\033[7m" in style:
        return style
    return _FG.sub(lambda m: "\033[38;2;%d;%d;%dm" % ink(*map(int, m.groups())), style)
