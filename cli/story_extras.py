"""/story 的章節順序與點綴：吉祥物、跑馬燈、轉場、目錄。"""
from __future__ import annotations
import random

from .story_canvas import Canvas, width, wrap, fg, bg, CY, GR, YE, MG, WH, GY, DK
from . import story_learning as L
from . import story_features as F
from .story_scenes import CHAPTERS as BASE

_B = {c[0]: c for c in BASE}
# 學習的理由放前面，製作過程在中段，學習方法與誠實使用收尾
ORDER = [
    _B["開場"], F.FIRST, L.WHY, _B["起點"], L.STEPS, L.SKILL, L.LEVEL, L.DAYC,
    _B["一路走來"], _B["重寫"], _B["架構"], _B["檔案地圖"], _B["登入"], _B["加密"], L.PRIVACY,
    _B["指令"], _B["修飾符"], L.DICT, F.SETTINGS, F.FOCUS, F.PETFUN, F.SETUP, _B["桌面介面"], _B["色彩"], _B["內嵌終端機"],
    _B["時數報表"], L.GOAL, L.GROW, _B["連結類型"], L.CURVE, L.METHOD, L.CARD, L.HONEST,
    _B["除錯事件簿"], _B["數字"], L.FUTURE, _B["尾聲"],
]

TIPS = [
    "先開始 5 分鐘，通常就停不下來了。", "聽不懂沒關係，先抓關鍵字。", "唸出聲音，記得比較牢。",
    "一次只學 5 個字，但真的會用。", "睡前複習一次，隔天再看一眼。", "字幕先關掉試試看。",
    "寫錯就是在學。", "固定時間做，比靠意志力輕鬆。", "今天比昨天多懂一句就贏了。",
    "累了就休息，明天繼續。", "看完用一句英文說出大意。", "把手機放遠一點。",
]


def ticker(c: Canvas, y: int, t: float) -> None:
    """分隔線上的學習小語跑馬燈。"""
    text = "　✦　".join(TIPS) + "　✦　"
    offset = int(t * 6) % len(text)
    x = 0
    for i in range(c.w):
        c.put(i, y, "─", DK)
    for ch in (text + text)[offset:]:
        w = width(ch)
        if x + w > c.w:
            break
        c.put(x, y, ch, GY)
        x += w


def owl(c: Canvas, x: int, y: int, w: int, t: float, index: int) -> None:
    """吉祥物：貓頭鷹老師，會眨眼、揮翅膀，輪流說一句學習提示。"""
    blink = (t % 3.2) > 3.0
    eyes = "(-,-)" if blink else "(o,o)"
    wing = int(t * 2) % 2
    art = ["  ,___,", f"  {eyes}", " /)__)" if wing else " (__(\\", '  -"-"-']
    for i, ln in enumerate(art):
        c.put(x, y + 1 + i, ln, YE)
    tip = TIPS[(index + int(t / 6)) % len(TIPS)]
    lines = wrap(tip, max(8, w - 13))[:3]
    bw = w - 9
    c.box(x + 9, y, bw, len(lines) + 2, "貓頭鷹老師", MG)
    c.put(x + 8, y + 1, "<", MG)
    for i, ln in enumerate(lines):
        c.put(x + 11, y + 1 + i, ln, WH)


def dissolve(c: Canvas, t: float, top: int, bottom: int, seed: int, dur: float = 0.45) -> None:
    """換章轉場：新畫面從雜訊裡浮出來。"""
    if t >= dur:
        return
    rng = random.Random(seed)
    keep = t / dur
    for y in range(top, bottom):
        for x in range(c.w):
            if rng.random() > keep:
                ch = c.cells[y][x][0]
                if ch and width(ch) == 1:
                    c.cells[y][x] = (rng.choice("  ·░▒"), fg(60, 90 + 100 * keep, 140))
                elif ch:
                    c.put(x, y, "  ", "")


def menu(c: Canvas, chapters, cursor: int) -> None:
    """目錄：方向鍵移動，Enter 跳過去。"""
    n = len(chapters)
    colw = 22
    cols = max(1, min(4, (c.w - 4) // colw))
    rows = (n + cols - 1) // cols
    vis = max(3, min(rows, c.h - 8))
    w = cols * colw + 4
    x, y = (c.w - w) // 2, max(2, (c.h - vis - 4) // 2)
    c.box(x, y, w, vis + 4, "目錄", CY)
    first = max(0, min(cursor % rows - vis // 2, rows - vis))
    for i, ch in enumerate(chapters):
        col, row = i // rows, i % rows
        if first <= row < first + vis:
            label = f"{i + 1:>2}. {ch[0]}"
            c.put(x + 2 + col * colw, y + 1 + row - first, label, bg(60, 110, 130) + WH if i == cursor else "")
    c.put(x + 2, y + vis + 2, "↑↓←→ 選擇 · Enter 前往 · M 關閉", GY)
