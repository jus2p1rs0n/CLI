"""/story 的「學習」章節：這個工具想幫忙的事——把雜事變少、把時間留給真的學習。

圖表標「示意」的都不是量測數據；網站分類與課程數量來自公開課程目錄。
"""
from __future__ import annotations
import math
import random

from .story_canvas import Canvas, fg, bg, width, CY, GR, YE, RD, MG, BL, WH, GY, DK
from .story_scenes import ease, grad, typing, stars, SPIN, _bignum, AUTHOR, REPO


def _mid(c: Canvas, need: int) -> int:
    return max(0, (c.h - need) // 2)


# ─────────────── 為什麼做這個 ───────────────
def st_why(c: Canvas, t: float) -> None:
    c.center(0, "為什麼要做？因為時間應該花在英文上", WH)
    w = min(c.w - 4, 90)
    x = (c.w - w) // 2
    rows = [("找連結、切帳號、開分頁", 0.72, RD, "以前：雜事佔掉大半"),
            ("真的在聽、讀、說、寫", 0.28, GR, "")]
    after = [("找連結、切帳號、開分頁", 0.12, RD, "想要的樣子：一行指令帶過"),
             ("真的在聽、讀、說、寫", 0.88, GR, "")]
    p = ease((t - 3.5) / 1.6)
    gap = 3 if c.h >= 12 else 2
    y = _mid(c, 12) + 2 if c.h >= 12 else 1
    for i, ((name, a, col, note_a), (_, b, _, note_b)) in enumerate(zip(rows, after)):
        v = a + (b - a) * p
        c.put(x, y + i * gap, name, WH)
        units = int((w - 2) * v * ease(t / 1.2))
        c.put(x, y + i * gap + 1, "█" * units, col)
        c.put(x + units, y + i * gap + 1, "░" * (w - 2 - units), DK)
    end = y + gap * 2 + (1 if gap == 3 else 0)
    c.center(end, "以前：雜事佔掉大半" if p < 0.5 else "目標：時間還給學習", YE if p < 0.5 else GR)
    c.center(end + 1, "（比例是示意，不是量測值）", GY)
    if t > 6.0 and y + 10 < c.h:
        c.center(y + 10, typing("工具不會替你學，它只負責把路上的石頭搬開。", t, 6.0, 20), CY)


# ─────────────── 省掉的步驟 ───────────────
def st_steps(c: Canvas, t: float) -> None:
    c.center(0, "打開今天的 4 個課程，要做幾件事？", WH)
    manual = ["開瀏覽器", "打網址", "按 Google 登入", "選帳號", "金鑰驗證", "找課程 1", "點進活動", "找課程 2",
              "點進活動", "找課程 3", "點進活動", "找課程 4", "點進活動", "記得等一下要關"]
    half = c.w // 2
    c.put(2, 2, "手動", RD)
    c.put(half + 2, 2, "cool", GR)
    for j in range(3, c.h - 2):
        c.put(half - 1, j, "│", DK)
    n = min(len(manual), int(t / 0.4))
    room = c.h - 6
    first = max(0, n - room)
    for row, i in enumerate(range(first, n)):
        c.put(2, 3 + row, f"{i + 1:>2}. {manual[i]}", WH if i == n - 1 else GY)
    cmd = "cool -g a|b > /timer 25:00"
    c.put(half + 2, 3, typing(cmd, t, 0.5, 16), GR)
    if t > 2.6:
        for i, ln in enumerate(["✓ 開啟連結組 a、b", "✓ 25 分鐘後自動收工"]):
            c.put(half + 2, 5 + i, ln, WH)
    if t > 3.6 and c.h >= 12:
        for i, ln in enumerate([r"  \o/  ", "   |   ", "  / \\  "]):
            c.put(half + 6, 8 + i, ln, YE)
        c.put(half + 14, 9, "剩下的精神拿去學", CY)
    c.put(2, c.h - 1, f"{n} 步", RD)
    c.put(half + 2, c.h - 1, "1 行" if t > 2.0 else "…", GR)


# ─────────────── 可以學什麼 ───────────────
SKILLS = [("聽力", "♪", CY, "聽對話、短講，抓大意和細節"), ("口說", "◎", MG, "開口跟著說，不怕錯"),
          ("發音評測", "◉", RD, "系統幫忙聽你唸得清不清楚"), ("閱讀", "▤", GR, "從短文讀到長文"),
          ("寫作", "✎", YE, "把想法寫成句子"), ("字彙", "Ａ", BL, "單字是地基"),
          ("文法", "§", CY, "國中以上的分類裡有"), ("遊戲", "★", MG, "邊玩邊記")]


def st_skills(c: Canvas, t: float) -> None:
    c.center(0, "coolenglish 上可以練什麼", WH)
    cols = 4 if c.w >= 92 else 2
    bw = min(30, (c.w - 2) // cols)
    rows = math.ceil(len(SKILLS) / cols)
    if 2 + rows * 3 > c.h:                      # 太矮放不下方框：改成清單，8 項一個不少
        half = c.w // 2
        for i, (name, icon, col, _) in enumerate(SKILLS):
            if t >= 0.3 + i * 0.3 and 2 + i // 2 < c.h:
                on = i == int(t * 1.3) % len(SKILLS)
                c.put(half - 16 + (i % 2) * 18, 2 + i // 2, f"{icon} {name}", bg(60, 110, 130) + WH if on else col)
        return
    bh = max(3, min(7, (c.h - 3) // rows))
    x0 = (c.w - bw * cols) // 2
    lit = int(t * 1.3) % len(SKILLS)
    for i, (name, icon, col, note) in enumerate(SKILLS):
        if t < 0.3 + i * 0.3:
            continue
        x, y = x0 + (i % cols) * bw, 2 + (i // cols) * bh
        if y + bh > c.h:
            continue
        on = i == lit
        c.box(x, y, bw - 1, bh, "", YE if on else col)
        c.put(x + 2, y + 1, f"{icon} {name}", WH if on else col)
        if bh >= 4:
            c.put(x + 2, y + 2, note[: (bw - 5) // 2 + 2], WH if on else GY)
        if bh >= 5:
            wave = "".join("▁▂▃▄▅▆▇█"[int((math.sin(t * 5 + k * 0.7 + i) + 1) * 3.5)] for k in range(bw - 6))
            c.put(x + 2, y + 3, wave if on else "▁" * (bw - 6), col if on else DK)


# ─────────────── 年級與課程數量 ───────────────
def st_levels(c: Canvas, t: float) -> None:
    data = [("國小", 102, CY), ("國中", 121, GR), ("普高", 108, YE), ("技高", 107, MG)]
    c.center(0, "每個年級都有自己的一區", WH)
    bw = max(7, min(16, (c.w - 8) // 4))
    base = c.h - 3
    top = max(3, base - 2)
    x0 = (c.w - bw * 4) // 2
    for i, (name, n, col) in enumerate(data):
        h = max(1, int((top - 1) * n / 130 * ease((t - 0.4 - i * 0.35) / 1.4)))
        for j in range(h):
            c.put(x0 + i * bw + 1, base - j, "█" * (bw - 3), col)
        c.put(x0 + i * bw + 1, base - h, f"{int(n * ease((t - 0.4 - i * 0.35) / 1.4))} 門", WH)
        c.put(x0 + i * bw + 2, base + 1, name, col)
    c.center(c.h - 1, "有些課程只開放給特定年級，找不到時先確認年級", GY)


# ─────────────── 學習的一天 ───────────────
DAY = [("07:30", "cool -t", "先看這個月到哪了", "☀"), ("07:40", "單字 10 分鐘", "通勤時背一小組", "☕"),
       ("12:30", "cool -g a > /timer 15:00", "午休聽一段", "♪"), ("17:00", "跟讀一段影片", "開口唸出來", "◎"),
       ("20:00", "cool -g b > /timer 25:00", "一個番茄鐘閱讀", "▤"), ("21:30", "複習今天的生字", "寫下 3 個句子", "✎"),
       ("22:00", "cool -t", "看看累積，睡覺", "☾")]


def st_day(c: Canvas, t: float) -> None:
    now = min(len(DAY) - 1, int(t / 1.5))
    night = ease((now - 3) / 3)
    c.center(0, "學習的一天（一個可以參考的排法）", WH)
    w = c.w - 4
    sun_x = 2 + int(w * min(1.0, t / (len(DAY) * 1.5)))
    c.put(sun_x, 1, "☀" if now < 4 else "☾", YE if now < 4 else BL)
    for i in range(w):
        c.put(2 + i, 2, "─", fg(250 - 180 * i / w, 200 - 100 * i / w, 90 + 150 * i / w))
    if night > 0.3:
        rng = random.Random(4)
        for _ in range(12):
            c.put(rng.randrange(c.w), rng.randrange(1, 2), "·", WH)
    step = 2 if c.h >= len(DAY) * 2 + 3 else 1
    room = (c.h - 4) // step
    first = max(0, now + 1 - room)
    for row, i in enumerate(range(first, now + 1)):
        clock, act, note, icon = DAY[i]
        y = 4 + row * step
        cur = i == now
        c.put(1, y, clock, YE if cur else GY)
        c.put(8, y, icon, WH if cur else DK)
        c.put(11, y, typing(act, t, i * 1.5, 34), GR if act.startswith("cool") else WH)
        if c.w >= 62:
            c.put(max(40, c.w // 2), y, note, CY if cur else GY)


# ─────────────── 遺忘曲線 ───────────────
def st_curve(c: Canvas, t: float) -> None:
    c.center(0, "為什麼要複習：記憶會掉，複習把它拉回來（示意圖）", WH)
    cols, rows = max(20, c.w - 10), max(4, c.h - 5)
    pw, ph = cols * 2, rows * 4
    reviews = [0.0, 0.14, 0.32, 0.58]
    decay = [3.4, 2.0, 1.2, 0.7]
    reveal = ease(t / 7.0)
    with_r, without = [], []
    for px in range(int(pw * reveal)):
        u = px / pw
        without.append((px, (ph - 1) * (1 - math.exp(-3.4 * u))))
        k = max(i for i, r in enumerate(reviews) if r <= u)
        with_r.append((px, (ph - 1) * (1 - math.exp(-decay[k] * (u - reviews[k])))))
    x = 7
    for j in range(rows):
        c.put(x - 1, 2 + j, "│", DK)
    c.put(0, 2, "記得", GY)
    c.put(0, 1 + rows, "忘了", GY)
    c.braille(x, 2, cols, rows, without, RD)
    c.braille(x, 2, cols, rows, with_r, GR)
    c.put(x - 1, 2 + rows, "└" + "─" * cols, DK)
    for i, r in enumerate(reviews[1:], 1):
        if reveal > r:
            c.put(x + int(cols * r), 3 + rows, f"▲複習{i}", YE)
    c.put(x, c.h - 1, "── 有複習", GR)
    c.put(x + 14, c.h - 1, "── 學一次就放著", RD)


# ─────────────── 學習方法 ───────────────
METHODS = [
    ("聽力三遍法", ["第 1 遍：不看字幕，抓大意", "第 2 遍：看英文字幕，找漏掉的字", "第 3 遍：關字幕，再聽一次"], "♪"),
    ("跟讀 Shadowing", ["放一句，暫停", "模仿語調和連音唸一次", "再放原音比對"], "◎"),
    ("番茄鐘", ["專心 25 分鐘", "休息 5 分鐘", "cool -g a > /timer 25:00"], "◷"),
    ("間隔複習", ["今天學的，明天看一次", "第 3 天、第 7 天再看", "記住了就拉長間隔"], "↻"),
    ("用自己的話", ["學完寫 3 個句子", "句子裡放今天的生字", "唸出來給自己聽"], "✎"),
]


def st_methods(c: Canvas, t: float) -> None:
    per = 3.2
    i = int(t / per) % len(METHODS)
    local = t % per
    name, steps, icon = METHODS[i]
    c.center(0, f"讓練習有效的方法  {i + 1}/{len(METHODS)}", WH)
    w = min(c.w - 4, 70)
    x = (c.w - w) // 2
    slide = int((1 - ease(local / 0.4)) * 20)
    y = max(2, _mid(c, 9))
    c.box(x + slide, y, w, 7, f"{icon} {name}", [CY, MG, RD, GR, YE][i])
    for j, ln in enumerate(steps):
        c.put(x + slide + 3, y + 2 + j, typing(f"{j + 1}. {ln}", local, 0.4 + j * 0.6, 44), WH)
    if y + 10 < c.h:
        frac = local / per
        r = min(5, (c.h - y - 9) // 2)
        cx, cy = c.w // 2, y + 8 + r
        for a in range(0, 360, 10):
            ang = math.radians(a - 90)
            c.put(int(cx + math.cos(ang) * r * 2), int(cy + math.sin(ang) * r), "●" if a / 360 < frac else "·",
                  GR if a / 360 < frac else DK)
        c.put(cx - 2, cy, f"{int(25 * (1 - frac)):>2}分", WH) if i == 2 else c.put(cx - 1, cy, icon, YE)


# ─────────────── 單字卡 ───────────────
CARDS = [("organize", "整理；安排", "I organize my course links by skill."),
         ("review", "複習", "A short review helps you remember."),
         ("fluent", "流利的", "Practice makes you more fluent."),
         ("record", "記錄", "The site records your study time."),
         ("improve", "進步；改善", "Small steps improve your English."),
         ("habit", "習慣", "Make listening a daily habit."),
         ("goal", "目標", "Set a goal you can reach."),
         ("patient", "有耐心的", "Be patient with yourself.")]


def st_cards(c: Canvas, t: float) -> None:
    per = 2.6
    i = int(t / per) % len(CARDS)
    local = t % per
    word, zh, sent = CARDS[i]
    c.center(0, "順便背幾個單字（翻卡）", WH)
    w = min(c.w - 6, 60)
    squeeze = abs(math.cos(min(1.0, max(0.0, (local - 1.0) / 0.4)) * math.pi))
    cw = max(4, int(w * squeeze))
    x = (c.w - cw) // 2
    bh = max(5, min(8, c.h - 1))
    y = max(1, _mid(c, 11))
    back = local >= 1.2
    c.box(x, y, cw, bh, "", GR if back else CY)
    mid, low = (y + 3, y + 5) if bh >= 7 else (y + 2, y + bh - 2)
    if squeeze > 0.9:
        if not back:
            c.center(mid, " ".join(word.upper()), WH)
            c.center(low, "想一下意思…", GY)
        else:
            c.center(mid - 1, word, CY)
            c.center(mid, zh, YE)
            c.center(low, sent[: w - 4], WH)
    if y + 9 < c.h:
        c.center(y + 9, "".join("●" if k <= i else "○" for k in range(len(CARDS))), GR)


# ─────────────── 目標與進度 ───────────────
def st_goal(c: Canvas, t: float) -> None:
    c.center(0, "看得到進度，比較走得下去（示意）", WH)
    p = ease((t - 0.3) / 3.5) * 0.82
    r = max(3, min(c.h // 2 - 3 if c.h >= 14 else (c.h - 3) // 2, c.w // 4 - 2))
    cx, cy = c.w // 2, 2 + r
    for a in range(0, 360, 4):
        ang = math.radians(a - 90)
        on = a / 360 < p
        for d in (0, 1):
            c.put(int(cx + math.cos(ang) * (r - d * 0.6) * 2.1), int(cy + math.sin(ang) * (r - d * 0.6)),
                  "█" if on else "·", grad(a / 500) if on else DK)
    c.put(cx - 2, cy, f"{int(p * 100):>3}%", WH)
    y = 2 + r * 2 + 2
    marks = [(0.25, "起步"), (0.5, "過半"), (0.8, "快到了"), (1.0, "達標")]
    w = min(c.w - 4, 70)
    x = (c.w - w) // 2
    if y + 1 < c.h:
        c.put(x, y, "█" * int(w * p) + "░" * (w - int(w * p)), GR)
        for m, name in marks:
            c.put(x + int((w - 6) * m), y + 1, name, YE if p >= m * 0.8 else DK)
    if y + 3 < c.h and t > 4:
        c.center(y + 3, "cool -t 看這個月的時數，和自己比就好", CY)


# ─────────────── 誠實使用 ───────────────
def st_honest(c: Canvas, t: float) -> None:
    c.center(0, "時數要代表真的學過", WH)
    w = min(c.w - 4, 80)
    x = (c.w - w) // 2
    does = ["整理帳號與連結", "一次開好要上的課", "時間到自動收工", "把時數報表看清楚", "指出不記錄的頁面"]
    nots = ["不偽造學習事件", "不代替你做測驗", "不代做身分驗證", "不假裝播放影片", "不把密碼給第三方"]
    hw = w // 2 - 1
    bh = min(max(7, c.h - 6), 9, c.h - 2)
    c.box(x, 2, hw, bh, "它幫你做", GR)
    c.box(x + hw + 2, 2, hw, bh, "它不做", RD)
    for i, (a, b) in enumerate(zip(does, nots)):
        if i + 2 < bh and t > 0.5 + i * 0.6:
            c.put(x + 2, 3 + i, "✓ " + a, WH)
            c.put(x + hw + 4, 3 + i, "✗ " + b, WH)
    if t > 4.2:
        if 2 + bh < c.h:
            c.center(min(c.h - 1, 2 + bh + 1), typing("開著網頁不看，時數會動，英文不會。", t, 4.2, 18), YE)
        if 2 + bh + 3 < c.h:
            c.center(2 + bh + 3, typing("認真看完一支短片，比掛一小時有用。", t, 6.2, 18), CY)


# ─────────────── 本機與隱私 ───────────────
def st_privacy(c: Canvas, t: float) -> None:
    c.center(0, "你的資料留在哪裡", WH)
    w = min(c.w - 2, 84)
    x = (c.w - w) // 2
    items = ["帳號清單 accounts.json", "Cookie（CLI 版是明文）", "課程連結 urls.txt", "時數報表 reports.json", "頭像與設定"]
    bh = min(c.h - 4, 10)
    lw = max(20, w * 3 // 5)
    c.box(x, 2, lw, bh, "這台電腦", GR)
    for i, it in enumerate(items):
        if i < bh - 2 and t > 0.4 + i * 0.4:
            c.put(x + 2, 3 + i, "▣ " + it, WH)
    cloud = [r"   .--.    ", r" .(    ).  ", r"(___.__)__)", r" GitHub    "]
    cx = x + lw + max(3, (w - lw - 11) // 2)
    for i, ln in enumerate(cloud):
        c.put(cx, 3 + i, ln, BL)
    if t > 2.8:
        c.put(cx, 8, "只有原始碼", CY)
        c.put(x + lw + 1, 5, "✗", RD)
    if t > 3.6:
        c.center(min(c.h - 1, 2 + bh + 1), "上傳與打包前，上面這些個人資料全部排除", YE)


# ─────────────── 指令字典 ───────────────
COMMANDS = [("cool -l", "登入帳號"), ("cool -a", "帳號狀態與選擇"), ("cool -A", "完整帳號清單"), ("cool -g", "開啟連結組"),
            ("cool -g a|b", "一次開多組"), ("cool -u", "新增／刪除連結"), ("cool -u -w", "批量貼上"), ("cool -t", "學習時數"),
            ("cool -n", "重新命名"), ("cool -c", "自訂顏色"), ("cool -k", "連結類型"), ("cool -v", "版本"), ("cool -h", "說明"),
            ("/logo", "動態標誌"), ("/story", "製作故事"), ("/clear", "清畫面"), ("/passwd", "設定密碼"), ("/exit", "離開"),
            ("> /delay T", "過多久才開始"), ("> /at 時:分", "指定時刻開始"), ("> /timer T", "最多開多久"),
            ("> /repeat N", "重複幾次"), ("> /show", "顯示瀏覽器"), ("a && b", "成功才做下一個"), ("a | b", "依序執行")]


def st_commands(c: Canvas, t: float) -> None:
    c.center(0, "指令字典（任何指令後加 -h 看詳細）", WH)
    colw = 34
    cols = max(1, min(4, c.w // colw))
    room = c.h - 2
    per_page = room * cols
    pages = max(1, math.ceil(len(COMMANDS) / per_page))
    page = int(t / 3.5) % pages
    x0 = (c.w - cols * colw) // 2 + 1
    lit = int(t * 4) % len(COMMANDS)
    for k, (cmd, what) in enumerate(COMMANDS[page * per_page: (page + 1) * per_page]):
        col, row = k // room, k % room
        i = page * per_page + k
        if t % 3.5 < k * 0.05:
            continue
        x = x0 + col * colw
        c.put(x, 2 + row, cmd, bg(60, 110, 130) + WH if i == lit else GR)
        c.put(x + 16, 2 + row, what, WH if i == lit else GY)
    if pages > 1:
        c.put(c.w - 8, 1, f"{page + 1}/{pages}", GY)


# ─────────────── 未來構想 ───────────────
IDEAS = [("複習提醒", "幾天前看過的內容，該回頭看了"), ("每週目標", "自己訂，達成時給一點掌聲"), ("生字本", "看影片時順手記下的字"),
         ("技能雷達", "聽說讀寫哪一項練得少"), ("學習筆記", "每個連結旁寫一句心得"), ("朋友共讀", "分享連結清單，不分享帳號")]


def st_future(c: Canvas, t: float) -> None:
    c.center(0, "之後想試試看的（只是構想，還沒做）", WH)
    stars(c, t, max(12, c.w * c.h // 80), 9)
    lift = ease(t / 6.0)
    ry = int((c.h - 6) * (1 - lift)) + 1
    rocket = ["  /\\  ", " |==| ", " |  | ", "/_||_\\", "  **  " if int(t * 8) % 2 else "  ''  "]
    for i, ln in enumerate(rocket):
        c.put(c.w - 10, ry + i, ln, YE if i == 4 else WH)
    w = min(c.w - 14, 66)
    for i, (name, note) in enumerate(IDEAS):
        y = 2 + i * (2 if c.h >= 15 else 1)
        if y < c.h and t > 0.5 + i * 0.6:
            c.put(2, y, f"◇ {name}", CY)
            if w > 40:
                c.put(16, y, note, WH)


# ─────────────── 學習成果的累積 ───────────────
def st_growth(c: Canvas, t: float) -> None:
    c.center(0, "一天一點點，疊起來很可觀（示意）", WH)
    base = c.h - 3
    n = min(30, (c.w - 6) // 3)
    x0 = (c.w - n * 3) // 2
    shown = min(n, int(t * 6))
    for i in range(shown):
        h = max(1, int((i + 1) / n * (c.h - 7)))
        for j in range(h):
            c.put(x0 + i * 3, base - j, "▇▇", grad(i / n * 0.7))
    if shown:
        px = x0 + (shown - 1) * 3
        py = base - max(1, int(shown / n * (c.h - 7)))
        for k, ln in enumerate([" o ", "/|\\", "/ \\"]):
            c.put(px - 1, py - 3 + k, ln, YE)
        c.put(x0, 2, f"第 {shown} 天 · 累積 {shown * 20} 分鐘（每天 20 分鐘）", CY)
    c.put(x0, base + 1, "─" * (n * 3), DK)
    if shown >= n:
        c.center(c.h - 1, f"{n} 天 × 20 分鐘 = {n * 20 // 60} 小時 {n * 20 % 60} 分", GR)


# （標題, 舞台, 動畫秒數, 說明段落）
WHY = ("為了學習", st_why, 9.0, [
    "做這個工具的出發點：想花時間在英文上，不是花在找連結上。",
    "把登入、切帳號、開課程、查時數這些固定動作交給程式。",
    "省下來的注意力，留給聽、說、讀、寫。",
    "工具幫不了你理解內容，那一步永遠是自己的。"])
STEPS = ("省掉的步驟", st_steps, 8.0, [
    "手動開課程，每一步都很小，加起來很煩。",
    "煩的事會讓人拖延，拖延就沒開始學。",
    "一行指令把「開始」的門檻降到最低。",
    "加上 /timer，時間到自動收工，不用一直分心看時鐘。"])
SKILL = ("可以學什麼", st_skills, 9.0, [
    "網站的自學分類：聽力、口說、發音評測、閱讀、寫作、字彙、文法、遊戲。",
    "另外還有課本戰力提升包、歷屆學力檢測等專區。",
    "建議不要只挑一種：聽和讀是輸入，說和寫是輸出，兩邊都要。",
    "把連結依技能分組（cool -u），就知道哪一項最近沒碰。"])
LEVEL = ("各年級課程", st_levels, 6.0, [
    "公開課程目錄整理出：國小 102、國中 121、普高 108、技高 107 門。",
    "不同年級看得到的內容不一樣，所以 cool -k 一開始先問年級。",
    "選適合自己程度的內容，比硬撐很難的內容更容易持續。"])
DAYC = ("學習的一天", st_day, 11.0, [
    "短而固定，比偶爾一次很久更有效。",
    "早上看進度、中午聽一段、晚上一個番茄鐘。",
    "指令可以排程：cool -g > /at 20:00，時間到才開。",
    "這只是一種排法，照自己的作息調整。"])
CURVE = ("複習曲線", st_curve, 8.0, [
    "剛學完記得很清楚，不複習很快就模糊。",
    "在快忘記時回頭看，下一次忘得比較慢。",
    "把要複習的連結另外分一組，定期用 cool -g 打開。",
    "圖是概念示意，每個人忘記的速度不同。"])
METHOD = ("學習方法", st_methods, 16.0, [
    "聽力三遍法：大意、細節、再驗收。",
    "跟讀能同時練耳朵和嘴巴。",
    "番茄鐘用 /timer 25:00 就能做到。",
    "間隔複習和用自己的話造句，幫助記得久。",
    "一次挑一種方法練熟，不必全部都做。"])
CARD = ("翻單字卡", st_cards, 21.0, [
    "看到單字先自己想意思，再翻面對答案。",
    "主動回想比重看一次更能記住。",
    "例句比單獨背字義有用。",
    "想一直翻：按空白暫停，看清楚再繼續。"])
GOAL = ("目標與進度", st_goal, 7.0, [
    "目標要小到做得到，例如每天 20 分鐘。",
    "時數報表顯示到秒，可以和上個月的自己比。",
    "連續幾天沒達成也沒關係，從今天再開始。"])
GROW = ("慢慢累積", st_growth, 7.0, [
    "每天 20 分鐘，一個月就是 10 小時。",
    "重點是每天都有開始，不是某一天衝很多。",
    "圖上的數字是單純的乘法，不是任何人的紀錄。"])
HONEST = ("誠實使用", st_honest, 9.0, [
    "程式替你處理雜事，不替你學習。",
    "時數是給自己和老師看的紀錄，要對得起內容。",
    "cool -k 只讀頁面，不會產生任何學習紀錄。",
    "需要本人驗證的步驟，一定由本人做。"])
PRIVACY = ("資料與隱私", st_privacy, 7.0, [
    "帳號、Cookie、連結、報表都存在自己的電腦。",
    "桌面程式那份用 Windows DPAPI 加密；CLI 用的 Cookie 副本是明文。",
    "原始碼公開在 GitHub，任何人都能檢查它做了什麼。",
    "分享連結清單可以，不要分享帳號和 Cookie。"])
DICT = ("指令字典", st_commands, 12.0, [
    "不用背，忘了就打 cool -h 或在指令後加 -h。",
    "打錯字時會建議最接近的指令。",
    "用 & 、&&、| 可以把多個指令串在一起。"])
FUTURE = ("未來構想", st_future, 8.0, [
    "這些還沒有做，是想過、覺得對學習有幫助的方向。",
    "有想法可以到 GitHub 開 issue，或在 IG 說一聲。",
    f"原始碼：{REPO}"])
