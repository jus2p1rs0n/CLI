"""/story 的章節內容。

每章有：標題、舞台動畫 stage(畫布, 時間)、以及右側／下方的說明段落。
舞台要依畫布大小調整版面；說明放不下時播放器會自動分頁，不會被切掉。
內容依 git 歷史與開發時實際遇到的問題寫成；報表、連結、指令輸出都是示意資料。
"""
from __future__ import annotations
import math
import random
from pathlib import Path

from .logo import ART, _color
from .story_canvas import Canvas, fg, bg, width, ch_width, wrap, CY, GR, YE, RD, MG, BL, WH, GY, DK
from .version import VERSION

REPO = "github.com/jus2p1rs0n/CLI"
AUTHOR = "jus2p1rs0n"


def ease(x: float) -> float:
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def grad(t: float) -> str:
    return fg(*_color(t))


def typing(text: str, t: float, start: float, cps: float = 26.0) -> str:
    return text[: max(0, int((t - start) * cps))]


SPIN = "|/-\\"


def stars(c: Canvas, t: float, n: int, seed: int = 1, chars: str = "·+*.") -> None:
    rng = random.Random(seed)
    for _ in range(n):
        x, y, v = rng.randrange(c.w), rng.uniform(0, c.h), rng.uniform(0.6, 2.4)
        tw = (math.sin(t * v * 2 + x) + 1) / 2
        c.put(int(x + math.sin(t * 0.6 + y) * 2) % c.w, int(y + t * v) % c.h, rng.choice(chars),
              fg(70 + 120 * tw, 110 + 120 * tw, 160 + 90 * tw))


def logo_scale(c: Canvas) -> int:
    base = max(len(a) for a in ART)
    if c.w >= base * 3 + 8 and c.h >= 32:
        return 3
    return 2 if c.w >= base * 2 + 4 and c.h >= 18 else 1


def big_logo(c: Canvas, y: int, t: float, show: float = 1.0) -> int:
    """畫 COOL 標誌，空間夠就放大兩倍。回傳佔用列數。"""
    base = max(len(a) for a in ART)
    scale = logo_scale(c)
    rng = random.Random(5)
    x0 = (c.w - base * scale) // 2
    for row, line in enumerate(ART):
        for col, ch in enumerate(line):
            if ch == " " or rng.random() > show:
                continue
            style = grad(col / 45 + row * 0.03 - t * 0.22)
            for dy in range(scale):
                glyph = ch if scale == 1 else ("█" if ch == "█" else "▓" if ch in "╔╗╚╝" else "▒") * scale
                c.put(x0 + col * scale, y + row * scale + dy, glyph, style)
    return len(ART) * scale


# ═══════════════════════════ 1 開場 ═══════════════════════════
def st_open(c: Canvas, t: float) -> None:
    rng = random.Random(7)
    for x in range(0, c.w, 2):
        speed, off = rng.uniform(7, 22), rng.uniform(0, c.h * 1.5)
        head = int(t * speed - off) % (c.h + 14)
        for k in range(6):
            fade = max(0.0, 1 - ease((t - 3.0) / 1.6))
            y = head - k
            if fade > rng.random():
                c.put(x, y, rng.choice("01<>/{};=+*#"), fg(30, (255 - k * 38), 130))
    if t > 1.4:
        h = len(ART) * logo_scale(c)
        y = max(0, (c.h - h - 4) // 2)
        clear = min(c.w, max(len(a) for a in ART) * logo_scale(c) + 8)
        for j in range(y - 1, y + h + 4):               # 標誌周圍清出空間
            c.put((c.w - clear) // 2, j, " " * clear)
        big_logo(c, y, t, ease((t - 1.4) / 1.8))
        c.center(y + h + 1, typing("這個專案是怎麼做出來的", t, 3.0, 12), WH)
        c.center(y + h + 2, typing(f"by {AUTHOR} · v{VERSION}", t, 4.2, 20), GY)


# ═══════════════════════════ 2 起點 ═══════════════════════════
def st_problem(c: Canvas, t: float) -> None:
    c.center(0, "一開始：每天重複同樣的事", RD)
    chores = [("登入", "帳號 A 又被登出了"), ("分頁", "課程 1、2、3、4…"), ("聊天紀錄", "那個連結在哪？"),
              ("時數", "這個月到幾小時了？"), ("切換", "換另一個帳號"), ("分頁", "到底哪個是影片？"),
              ("Cookie", "又過期了"), ("登入", "再一次…")]
    rng = random.Random(11)
    ww = max(18, min(34, c.w // 4))
    extra = min(10, max(0, (c.w * c.h - 2400) // 700))      # 視窗越大，堆的雜事越多
    more = [("截圖", "上次的時數是多少？"), ("便條紙", "密碼寫在哪？"), ("分頁", "又開錯課程"), ("記事本", "網址清單 v3 最終版"),
            ("行事曆", "月底前要補完"), ("瀏覽器", "登到別人的帳號"), ("分頁", "30 個分頁…"), ("聊天紀錄", "往上滑 500 則"),
            ("滑鼠", "點、點、點"), ("時鐘", "又過半小時")]
    chores = chores + more[:extra]
    for i, (title, body) in enumerate(chores):
        born = 0.4 + i * (4.8 / len(chores))
        if t < born:
            continue
        p = ease((t - born) / 0.35)
        x = rng.randrange(0, max(1, c.w - ww))
        y = rng.randrange(1, max(2, c.h - 9))
        yy = int(-3 + (y + 3) * p)
        col = [YE, CY, MG, GR][i % 4]
        c.box(x, yy, ww, 3, title, col)
        c.put(x + 2, yy + 1, body[: ww // 2], WH)
    face = [r"  \(°o°)/  ", r"    | |    ", r"   _/ \_   "] if t > 4 else [r"   (-_-)   ", r"   /| |\   ", r"   _/ \_   "]
    base = c.h - 4
    for i, ln in enumerate(face):
        c.put(c.w // 2 - 5, base + i, ln, WH)
    c.put(c.w // 2 - 14, c.h - 1, "▔" * 28, GY)
    if t > 5.5:
        msg = " 能不能打一行指令就搞定？ "
        c.box((c.w - width(msg) - 2) // 2, c.h - 8, width(msg) + 2, 3, "", GR)
        c.center(c.h - 7, typing(msg, t, 5.6, 16), WH)


# ═══════════════════════════ 3 時間軸 ═══════════════════════════
COMMITS = [
    ("10/25", "0af58b3", "Initial commit"), ("10/25", "3183361", "Add UI spec"),
    ("10/25", "5590803", "Normalize line endings"), ("10/25", "803c881", "Add UI capture tool"),
    ("11/24", "ec7d8b5", "整個換成 Cool Desktop (Qt/QML) + cool.py"), ("11/24", "36e26ca", "重寫 README，清掉實驗檔"),
    ("11/24", "26597bf", "標記第三方檔案"), ("11/24", "7da6aab", "還原工作資料夾（不含個資與建置物）"),
    ("11/24", "554f041", "發佈檔改放 Release"), ("11/24", "55b18d7", "第三方授權、requirements、下載說明"),
    ("11/24", "460e51f", "語言統計修正"), ("11/24", "1c4035e", "加上 MIT 授權"),
    ("12/13", "dda0ef4", "連結類型、時數到秒、登入與啟動修正"), ("12/15", "4093bb4", "貼多個網址分開儲存"),
]


def st_history(c: Canvas, t: float) -> None:
    c.center(0, "git log：真的走過的路", WH)
    step = 2 if c.h >= len(COMMITS) * 2 + 5 else 1
    room = (c.h - 5) // step
    shown = min(len(COMMITS), int(t / 0.45) + 1)
    first = max(0, shown - room)
    for row, i in enumerate(range(first, shown)):
        date, sha, msg = COMMITS[i]
        y = 2 + row * step
        new = i == shown - 1 and shown < len(COMMITS)
        c.put(1, y, date, YE)
        c.put(8, y, "●" if not new else "◉", GR if i < 4 else CY if i < 12 else MG)
        if i + 1 < shown:
            for k in range(1, step + 1):
                c.put(8, y + k, "│", DK)
        c.put(11, y, sha, GY)
        c.put(20, y, typing(msg, t, i * 0.45, 60), WH if new else "")
    grow = ease(t / 7.0)
    n = max(10, c.w - 4)
    for i in range(int(n * grow)):
        c.put(2 + i, c.h - 2, "━", grad(i / n * 0.8 - t * 0.1))
    c.put(2, c.h - 1, "Python + Electron", GR)
    if c.w >= 62:
        c.center(c.h - 1, "Qt / C++ 重寫", CY)
    c.put(c.w - 9, c.h - 1, "持續長大", MG)


# ═══════════════════════════ 4 重寫 ═══════════════════════════
def st_rewrite(c: Canvas, t: float) -> None:
    c.center(0, "11 月：舊的整個拆掉", YE)
    if c.h < 12:
        w = min(44, c.w - 4)
        x = (c.w - w) // 2
        if t < 3.5:
            c.box(x, 2 + int(5 * ease((t - 2.0) / 1.5) ** 2), w, 3, "舊", GY)
            c.put(x + 2, 3 + int(5 * ease((t - 2.0) / 1.5) ** 2), "Electron 桌面版", WH)
        else:
            c.box(x, 2, w, 3, "新", CY)
            c.put(x + 2, 3, "Qt / QML 桌面版（只當外殼）", WH)
            c.box(x, 5, w, 3, "保留", GR)
            c.put(x + 2, 6, "cool.py：邏輯只寫一次", WH)
        return
    half = c.w // 2
    bw = min(half - 3, 44)
    lx, rx = (half - bw) // 2, half + (half - bw) // 2
    top = max(2, (c.h - 12) // 2)
    old = Canvas(bw, 10)
    old.box(0, 0, bw, 5, "Electron 桌面版", GY)
    old.put(2, 1, "HTML / CSS / JS", WH)
    old.put(2, 2, "內建一整個 Chromium", GY)
    old.put(2, 3, "介面與邏輯綁在一起", GY)
    old.box(0, 5, bw, 4, "Python CLI", GR)
    old.put(2, 6, "cool.py", WH)
    old.put(2, 7, "指令列工具", GY)
    fall = max(0.0, t - 2.0)
    rng = random.Random(13)
    for j in range(old.h):
        for i in range(old.w):
            ch, st = old.cells[j][i]
            if ch in ("", " "):
                continue
            keep = j >= 5                                   # CLI 留下來
            delay = rng.uniform(0, 1.4)
            d = 0 if keep else max(0.0, fall - delay)
            c.put(lx + i + int(rng.uniform(-2, 2) * d), top + j + int(9 * d * d), ch, st)
    if t > 4.0:
        p = ease((t - 4.0) / 0.8)
        y = int(-8 + (top + 8) * p)
        c.box(rx, y, bw, 5, "Qt / QML 桌面版", CY)
        c.put(rx + 2, y + 1, "C++17 · Qt 6.9", WH)
        c.put(rx + 2, y + 2, "QML 畫介面", GY)
        c.put(rx + 2, y + 3, "只當 CLI 的外殼", GY)
    if t > 5.2:
        c.box(rx, top + 5, bw, 4, "cool.py（保留並擴充）", GR)
        c.put(rx + 2, top + 6, "邏輯只寫一次", WH)
        c.put(rx + 2, top + 7, "兩邊共用同一份資料", GY)
        n = rx - (lx + bw) - 1
        if n > 2:
            k = int(n * ease((t - 5.2) / 1.0))
            c.put(lx + bw, top + 6, "═" * max(0, k - 1) + ">", GR)
    if t > 6.5:
        c.center(c.h - 1, "規矩：桌面程式做得到的事，都是呼叫 cool.py 做到的", WH)


# ═══════════════════════════ 5 架構 ═══════════════════════════
def _pipe(c: Canvas, x: int, y: int, h: int, t: float, up: bool = False) -> None:
    for j in range(h):
        hit = (int(t * 7) + (j if up else -j)) % 4 == 0
        c.put(x, y + j, "●" if hit else "│", YE if hit else DK)


def st_arch(c: Canvas, t: float) -> None:
    w = min(c.w - 2, 130)
    x = (c.w - w) // 2
    gap = 2 if c.h >= 20 else 1
    bh = max(3, min(10, (c.h - 1 - 2 * gap) // 3))
    gap = max(gap, min(5, (c.h - 3 * bh) // 2)) if c.h >= 11 else 0
    layers = [
        ("桌面程式 · C++17 / Qt 6.9 / QML", CY, ["工作台 帳號 課程 報表 網路 瀏覽器 設定", "xterm.js 終端機 · Windows ConPTY",
                                            "Backend 把資料與動作交給介面", "檔案監看：CLI 改了，畫面跟著變",
                                            "color_engine.cpp：OKLCH 主題", "window_host.cpp：嵌入瀏覽器視窗",
                                            "native.cpp：DPAPI、報表解析", "QML 從磁碟載入，改完重開即可"],
         "啟動子程序 · 讀輸出 · 自動回答提示"),
        ("cool.py · Python 3", GR, ["-l -a -g -u -t -n -c -k /logo /story", "accounts.json · cookies/ · urls.txt",
                                    "修飾符：/delay /at /timer /repeat", "cli/cookies 是明文，勿分享",
                                    "account.py 登入 · urls.py 連結", "time_report.py 時數 · linkkind.py 分類",
                                    "modifiers.py · runner.py 排程", "help.py：每個指令的詳細說明"],
         "Playwright 開瀏覽器 · 或直接送 GET"),
        ("外面的世界", MG, ["Microsoft Edge / Chrome", "coolenglish.edu.tw（Moodle）", "Google 帳號登入", "時數報表頁",
                        "公開的課程目錄", "活動頁（需要登入）", "記錄學習行為的腳本", "工作階段 40 分鐘"], ""),
    ]
    y = 0
    for i, (title, col, rows, link) in enumerate(layers):
        if t < 0.3 + i * 1.3:
            break
        c.box(x, y, w, bh, title, col)
        for j, text in enumerate(rows[: bh - 2]):
            c.put(x + 3, y + 1 + j, typing(text, t, 0.6 + i * 1.3 + j * 0.3, 40), WH if j == 0 else GY)
        y += bh
        if link and gap and t > 1.0 + i * 1.3:
            _pipe(c, x + 6, y, gap, t)
            _pipe(c, x + w - 8, y, gap, t, up=True)
            c.put(x + 9, y, link[: (w - 18)], GY)
            y += gap


# ═══════════════════════════ 6 檔案地圖 ═══════════════════════════
def _root() -> Path:
    return Path(__file__).resolve().parent.parent


def _lines(paths) -> int:
    n = 0
    for p in paths:
        try:
            n += p.read_bytes().count(b"\n")
        except OSError:
            pass
    return n


FILES = [
    ("main.cpp", "進入點、測試開關"), ("backend.cpp", "設定、主題、終端機分頁"), ("backend_native.inc", "帳號、工作階段、檔案同步"),
    ("backend_cli.inc", "啟動 cool.py、解析輸出"), ("native.cpp", "DPAPI 加解密、報表解析"), ("color_engine.cpp", "OKLCH 色彩引擎"),
    ("conpty.cpp", "Windows 虛擬終端機"), ("window_host.cpp", "把瀏覽器視窗嵌進來"), ("qml/Main.qml", "主視窗與導覽列"),
    ("qml/pages/Courses.qml", "課程與連結類型"), ("qml/pages/Reports.qml", "時數圖表"), ("cli/dispatch.py", "指令分派"),
    ("cli/commands/account.py", "登入與帳號"), ("cli/commands/urls.py", "課程連結"), ("cli/commands/time_report.py", "時數報表"),
    ("cli/commands/linkkind.py", "連結類型判斷"), ("cli/modifiers.py", "/timer /delay 等修飾符"), ("cli/repl.py", "互動模式 cool>"),
    ("cli/story_scenes.py", "你現在看的動畫"),
]
_COUNTS: dict[str, int] = {}


def _count(rel: str) -> int:
    if rel not in _COUNTS:
        _COUNTS[rel] = _lines([_root() / rel])
    return _COUNTS[rel]


def st_files(c: Canvas, t: float) -> None:
    c.center(0, "檔案地圖（行數是現在從硬碟數的）", WH)
    step = 2 if c.h >= len(FILES) * 2 + 3 else 1
    room = (c.h - 2) // step
    top_n = max((_count(f) for f, _ in FILES), default=1) or 1
    shown = int(t / 0.3) + 1
    first = max(0, min(shown, len(FILES)) - room)
    namew = min(30, c.w // 2 - 2)
    barw = max(6, min(60, c.w - namew - 40))
    for row, i in enumerate(range(first, min(shown, len(FILES)))):
        name, what = FILES[i]
        y = 2 + row * step
        n = _count(name)
        c.put(1, y, "└─" if i == len(FILES) - 1 else "├─", DK)
        c.put(4, y, name if len(name) <= namew else name.rsplit("/", 1)[-1], CY if name.endswith((".cpp", ".inc")) else MG if name.endswith(".qml") else GR)
        units = int(barw * 8 * n / top_n * ease((t - i * 0.3) / 0.8))
        bar = "█" * (units // 8) + (" ▏▎▍▌▋▊▉"[units % 8] if units % 8 else "")
        c.put(namew + 6, y, bar, grad(i / 19))
        c.put(namew + 7 + barw, y, f"{n:>5}", GY)
        c.put(namew + 14 + barw, y, what, "")


# ═══════════════════════════ 7 登入 ═══════════════════════════
def st_login(c: Canvas, t: float) -> None:
    steps = [("開啟登入頁", "coolenglish.edu.tw/login"), ("選 Google 帳號", "accounts.google.com"),
             ("金鑰驗證", "只有本人能按"), ("按下「繼續」", "程式代按確認鈕"), ("回到網站", "看到「登出」才算"),
             ("儲存 Cookie", "寫進本機檔案")]
    cur = int(t / 1.2)
    w = min(c.w - 2, 110)
    x = (c.w - w) // 2
    bh = min(18, max(7, c.h - len(steps) - 3))
    if c.h < 14:                                        # 矮畫面：只放步驟清單
        for i, (name, note) in enumerate(steps):
            mark, st = ("[✓]", GR) if i < cur else (f"[{SPIN[int(t * 10) % 4]}]", YE) if i == cur else ("[ ]", DK)
            c.put(x + 2, 1 + i, mark, st)
            c.put(x + 6, 1 + i, name, WH if i == cur else "" if i < cur else DK)
            if i <= cur and w >= 46:
                c.put(x + 24, 1 + i, note[: w - 25], GY)
        return
    c.box(x, 0, w, bh, "Microsoft Edge", GY)
    urls = ["https://www.coolenglish.edu.tw/login/index.php", "https://accounts.google.com/signin",
            "https://accounts.google.com/…/challenge/sk", "https://accounts.google.com/…/consent",
            "https://www.coolenglish.edu.tw/my/", "（完成）"]
    c.put(x + 2, 1, typing(urls[min(cur, 5)], t % 1.2 if cur < 6 else 9, 0, 70)[: w - 4], BL)
    c.put(x + 1, 2, "─" * (w - 2), DK)
    mid = 3 + (bh - 4) // 2
    screens = [["帳號 [______________]", "[ 使用 Google 登入 ]"], ["○ 選擇帳戶", "[ 下一步 ]"],
               ["請觸碰你的安全金鑰", "(•) 等待中" + "." * (int(t * 3) % 4)], ["要繼續嗎？", "[ 繼續 ] ◀ 自動按下"],
               ["歡迎回來", "[ 登出 ] ✓ 確認成功"], ["✓ 已儲存帳號", "cookies/…txt"]]
    for j, ln in enumerate(screens[min(cur, 5)]):
        c.center(mid + j - 1, ln, WH if j == 0 else YE)
    for i, (name, note) in enumerate(steps):
        y = bh + 1 + i
        if i < cur:
            c.put(x + 2, y, "[✓]", GR)
            c.put(x + 6, y, name, "")
        elif i == cur:
            c.put(x + 2, y, f"[{SPIN[int(t * 10) % 4]}]", YE)
            c.put(x + 6, y, name, WH)
        else:
            c.put(x + 2, y, "[ ]", DK)
            c.put(x + 6, y, name, DK)
        if i <= cur:
            c.put(x + 24, y, note, GY)
    y = bh + len(steps) + 2
    if t > 7.0 and c.h - y >= 5:
        c.box(x, y, w, 5, "踩過的坑", YE)
        c.put(x + 3, y + 1, typing("明明卡在金鑰頁，卻顯示「已儲存帳號」", t, 7.2, 30), RD)
        c.put(x + 3, y + 2, typing("因為 Google 的網址參數裡也有 coolenglish.edu.tw", t, 8.0, 30), WH)
        c.put(x + 3, y + 3, typing("現在：比對主機名稱，而且要看到「登出」連結", t, 9.0, 30), GR)


# ═══════════════════════════ 8 加密 ═══════════════════════════
_LOCK = [
    "....######....", "...##....##...", "..##......##..", "..##......##..", "..##......##..",
    ".############.", ".############.", ".#####oo#####.", ".#####oo#####.", ".######o#####.",
    ".######o#####.", ".############.", ".############.", "..............",
]


def st_lock(c: Canvas, t: float) -> None:
    c.center(0, "桌面程式的保險箱：鎖在這台電腦、這個使用者", WH)
    scale = 3 if c.h >= 32 and c.w >= 90 else 2 if c.h >= 20 and c.w >= 60 else 1
    lw, lh = 14 * scale, 7 * scale
    closed = ease((t - 3.0) / 0.8)
    art = list(_LOCK)
    if closed < 1:                                     # 鎖扣打開：右側鎖桿抬起
        art = [r[:8] + ("......" if 3 <= i <= 4 else r[8:]) for i, r in enumerate(art)]
    shine = int(150 + 100 * closed)
    pal = {"#": (shine, int(shine * 0.78), 60), "o": (40, 40, 55)}
    x, y = (c.w - lw) // 2, 2
    if c.h >= 13:
        c.pixels(x, y, art, pal, scale)
    else:
        lh = 4
        for j, ln in enumerate([" .--." if closed >= 1 else " .--.  ", " |  |" if closed >= 1 else " |", "[####]", "[####]"]):
            c.put(c.w // 2 - 3, 2 + j, ln, YE)
    plain = "MoodleSession = hello-this-is-secret"
    junk = "A9f#Qz!7pL@x2%Kd8&mR4^sT0*bN6+vC1=hJ3?"
    p = ease((t - 1.0) / 2.0)
    n = int(len(plain) * p)
    rng = random.Random(int(t * 14) if p < 1 else 1)
    mixed = "".join(rng.choice(junk) if i < n else ch for i, ch in enumerate(plain))
    y2 = min(c.h - 3, y + lh + 1)
    c.center(y2, mixed, RD if p < 0.05 else YE if p < 1 else GR)
    c.center(y2 + 1, "明文（示意）" if p < 0.05 else "加密中…" if p < 1 else "DPAPI 密文：換一台電腦就解不開", GY)
    if t > 4.5:
        stars(c, t, 14, 3, "·*")


# ═══════════════════════════ 9 指令 ═══════════════════════════
DEMO = [
    ("cool -a", ["帳號狀態", "  1. work     Cookie 有效", "  2. test     需要重新登入"]),
    ("cool -u -w", ["直接貼上文字，自動抓出網址…", "  找到 3 個網址，已分組儲存"]),
    ("cool -g a|b > /timer 1:00:00", ["開啟 2 個連結組", "  1 小時後自動關閉"]),
    ("cool -t", ["學習時數", "  本月  13小時 34分 07秒"]),
    ("cool -k", ["你是哪個年級？ 技高", "  影片 9 · 學習 5 · 不記錄 1"]),
    ("cool -tiem", ["[WARN] 未知指令，你是不是要 -t？"]),
    ("cool -g -h", ["用法 / 說明 / 運作方式 / 選項 / 範例"]),
]


def st_terminal(c: Canvas, t: float) -> None:
    w = min(c.w - 2, 140)
    x = (c.w - w) // 2
    c.box(x, 0, w, c.h, "cool> 互動模式（示意）", GR)
    if w >= 100:                                        # 寬畫面：右邊附指令速查
        ref = ["指令速查", "", "-l  登入帳號", "-a  帳號狀態", "-A  完整帳號清單", "-g  開啟連結組", "-u  新增／刪除連結",
               "-t  學習時數", "-n  重新命名", "-c  自訂顏色", "-k  連結類型", "-v  版本", "-h  說明",
               "", "/logo  動態標誌", "/story 製作故事", "/clear /passwd /exit"]
        for j, ln in enumerate(ref[: c.h - 3]):
            c.put(x + w - 26, 1 + j, ln, CY if j == 0 else GY)
    log: list[tuple[str, str]] = []
    clock = 0.3
    for cmd, out in DEMO:
        if t < clock:
            break
        typed = typing(cmd, t, clock, 18)
        log.append(("cmd", typed))
        clock += len(cmd) / 18 + 0.35
        if t >= clock:
            for i, ln in enumerate(out):
                if t > clock + i * 0.18:
                    log.append(("out", ln))
        clock += len(out) * 0.18 + 0.7
    rows = log[-(c.h - 3):]
    for j, (kind, text) in enumerate(rows):
        if kind == "cmd":
            c.put(x + 2, 1 + j, "cool> ", CY)
            c.put(x + 8, 1 + j, text, WH)
        else:
            c.put(x + 4, 1 + j, text, YE if "WARN" in text else GY)
    if int(t * 2) % 2:
        last = rows[-1] if rows else ("cmd", "")
        yy = 1 + max(0, len(rows) - 1)
        if last[0] == "cmd":
            c.put(x + 8 + width(last[1]), yy, "█", WH)


# ═══════════════════════════ 10 修飾符 ═══════════════════════════
def st_modifiers(c: Canvas, t: float) -> None:
    cmd = "cool -g a|b > /delay 10:00 /timer 1:00:00 /exit"
    c.center(0, "一行指令，分三個階段", WH)
    c.center(2, typing(cmd, t, 0.2, 24), GR)
    w = min(c.w - 6, 100)
    x = (c.w - w) // 2
    p = ease((t - 2.5) / 7.0)
    a, b = w // 5, w * 4 // 5
    y = max(4, c.h // 2 - 2) if c.h >= 12 else 3
    for i in range(w):
        col = BL if i < a else GR if i < b else MG
        on = i < int(w * p)
        for j in range(2):
            c.put(x + i, y + j, "█" if on else "░", col if on else DK)
    c.put(x, y + 3, "① 開始前", BL)
    c.put(x + a, y + 3, "② 執行中", GR)
    c.put(x + b, y + 3, "③ 結束後", MG)
    if c.h >= 12:
        c.put(x, y + 4, "/delay /at", GY)
        c.put(x + a, y + 4, "/timer /for /show /repeat", GY)
        c.put(x + b, y + 4, "/clear /exit", GY)
    mark = x + min(w - 1, int(w * p))
    if c.h >= 12:
        c.put(mark - 1, y - 2, "\\o/" if p >= 1 else (" o>" if int(t * 6) % 2 else " o "), YE)
        c.put(mark - 1, y - 1, " | " if p >= 1 else ("/ \\" if int(t * 6) % 2 else " | "), YE)
    left = max(0, int((1 - p) * 4200))
    state = "等時間到…" if p < 0.2 else "課程開著" if p < 0.8 else "收工" if p >= 1 else "快好了"
    c.center(min(c.h - 1, y + 6), f"剩 {left // 3600}:{left // 60 % 60:02d}:{left % 60:02d}   {state}", WH)
    examples = [("cool -g > /timer 1:30:00", "90 分鐘後自動關閉"), ("cool -g a > /at 07:05", "到 07:05 才開始"),
                ("cool -t > /timer 10 /clear", "看 10 秒後清畫面"), ("cool -l > /show", "登入時顯示瀏覽器"),
                ("cool -c > /timer 30", "調色最多 30 秒"), ("cool -t && cool -g a", "查完時數再開課程"),
                ("cool -t > /exit", "查完就離開"), ("cool -g -h", "看這個指令的說明")]
    for i, (ex, what) in enumerate(examples):
        yy = y + 8 + i
        if yy < c.h and t > 3.0 + i * 0.5:
            c.put(x, yy, "cool> ", CY)
            c.put(x + 6, yy, ex[5:] and ex, GR)
            c.put(x + min(34, w // 2), yy, what, GY)


# ═══════════════════════════ 11 介面 ═══════════════════════════
PAGES = [
    ("工作台", ["本月時數 ▓▓▓▓▓▓▓░░░", "帳號 3 · 連結 15", "最近的工作階段"]),
    ("帳號", ["◉ work   Cookie 有效", "○ test   需要重新登入", "[ 新增帳號 ]"]),
    ("課程", ["連結類型  年級：技高", "▸ 影片 12   ▸ 學習 3", "[ 檢查連結類型 ]"]),
    ("報表", ["13小時 34分 07秒", " ▂▄▆█▅▃▇▆  ← 左右滑動", "點月份 → 明細閃三下"]),
    ("網路", ["正在運行 1", "排版｜JSONL｜CLI 畫面", "[ 終止 ]"]),
    ("瀏覽器", ["┌────┬────┐", "│ A  │ B  │ 自動分割", "└────┴────┘"]),
    ("設定", ["24 組主題", "淺色 / 深色", "跳轉閃爍顏色 ■"]),
]


def st_app(c: Canvas, t: float) -> None:
    w = min(c.w - 2, 130)
    h = min(c.h, 34)
    x, y = (c.w - w) // 2, (c.h - h) // 2
    cur = int(t / 1.5) % len(PAGES)
    c.box(x, y, w, h, "cool · 學習工作台", CY)
    for i, (name, _) in enumerate(PAGES):
        yy = y + (2 if h >= 11 else 1) + i * max(1, (h - 3) // len(PAGES))
        if yy < y + h - 1:
            c.put(x + 2, yy, f" {name}" + " " * (8 - width(name)), bg(60, 110, 130) + WH if i == cur else GY)
    for j in range(1, h - 1):
        c.put(x + 12, y + j, "│", DK)
    name, rows = PAGES[cur]
    local = t % 1.5
    off = int((1 - ease(local / 0.35)) * 10)
    c.put(x + 15 + off, y + 2, name, grad(cur / 7))
    c.put(x + 15, y + 3, "─" * (w - 18), DK)
    for i, ln in enumerate(rows):
        if local > 0.15 + i * 0.15 and y + 5 + i * 2 < y + h - 1:
            c.put(x + 15 + off, y + 5 + i * 2, ln[: w - 17], WH)
    py = y + (2 if h >= 11 else 1) + cur * max(1, (h - 3) // len(PAGES))
    c.put(x + 11, py, "◄", YE)


# ═══════════════════════════ 12 色彩引擎 ═══════════════════════════
def _oklch(l: float, ch: float, h: float) -> tuple[int, int, int]:
    a, b = ch * math.cos(h), ch * math.sin(h)
    l_, m_, s_ = l + 0.3963377774 * a + 0.2158037573 * b, l - 0.1055613458 * a - 0.0638541728 * b, l - 0.0894841775 * a - 1.2914855480 * b
    l_, m_, s_ = l_ ** 3, m_ ** 3, s_ ** 3
    rgb = (4.0767416621 * l_ - 3.3077115913 * m_ + 0.2309699292 * s_,
           -1.2684380046 * l_ + 2.6097574011 * m_ - 0.3413193965 * s_,
           -0.0041960863 * l_ - 0.7034186147 * m_ + 1.7076147010 * s_)

    def gam(v: float) -> int:
        v = min(1.0, max(0.0, v))
        v = 12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055
        return int(v * 255)
    return gam(rgb[0]), gam(rgb[1]), gam(rgb[2])


def st_color(c: Canvas, t: float) -> None:
    c.center(0, "color_engine：用 OKLCH 算出整套配色", WH)
    r = max(5, min(c.h - 7, c.w // 2 - 4))             # 半徑（像素）
    size = r * 2
    art_h = (size + 1) // 2
    x0, y0 = (c.w - size) // 2, 2
    sweep = ease(t / 2.5) * math.tau
    for j in range(art_h):
        for i in range(size):
            cols = []
            for k in (0, 1):
                dx, dy = i - r + 0.5, j * 2 + k - r + 0.5
                d = math.hypot(dx, dy) / r
                ang = math.atan2(dy, dx) % math.tau
                cols.append(_oklch(0.95 - 0.35 * d, 0.15 * d, ang + t * 0.5) if 0.38 < d <= 1 and ang <= sweep else None)
            a, b = cols
            if a and b:
                c.put(x0 + i, y0 + j, "▀", fg(*a) + bg(*b))
            elif a:
                c.put(x0 + i, y0 + j, "▀", fg(*a))
            elif b:
                c.put(x0 + i, y0 + j, "▄", fg(*b))
    y = y0 + art_h + 1
    hue = t * 0.5
    tones = [0.25, 0.4, 0.55, 0.68, 0.78, 0.87, 0.94, 0.98]
    sw = max(3, min(7, (c.w - 4) // len(tones)))
    bx = (c.w - sw * len(tones)) // 2
    for i, l in enumerate(tones):
        col = _oklch(l, 0.09, hue)
        c.put(bx + i * sw, y, "█" * (sw - 1), fg(*col))
        c.put(bx + i * sw, y + 1, f"{int(l * 100)}", GY)
    c.center(min(c.h - 1, y + 2), "同一個色相、不同明度 → 文字對比可以先檢查好", GY)


# ═══════════════════════════ 13 終端機內嵌 ═══════════════════════════
def st_pty(c: Canvas, t: float) -> None:
    c.center(0, "視窗裡的終端機，是這樣接起來的", WH)
    nodes = [("鍵盤", WH), ("xterm.js（網頁）", MG), ("QWebChannel", BL), ("C++ 橋接", CY), ("Windows ConPTY", GR), ("cool.py", YE)]
    w = min(34, c.w - 4)
    avail = c.h - 2
    step = max(1, min(6, avail // len(nodes)))
    x = (c.w - w) // 2
    for i, (name, col) in enumerate(nodes):
        y = 2 + i * step
        if y >= c.h:
            break
        lit = int(t * 4) % (len(nodes) * 2)
        active = lit == i or lit == len(nodes) * 2 - 1 - i
        if step >= 3:
            c.box(x, y, w, 3 if step >= 3 else 1, "", YE if active else col)
            c.center(y + 1, name, WH if active else col)
            if step >= 4 and i < len(nodes) - 1:
                c.center(y + 3, "▼" if lit < len(nodes) else "▲", YE if active else DK)
        else:
            c.center(y, f"[ {name} ]", WH if active else col)
            if step == 2 and i < len(nodes) - 1:
                c.center(y + 1, "▼" if lit < len(nodes) else "▲", DK)
    if c.w >= 76:
        keys = "cool -t⏎"
        c.put(x - 14, 3, typing(keys, t % 5, 0, 5), GR)
        c.put(x + w + 3, 2 + 5 * step, typing("學習時數…", t % 5, 2.6, 12), YE)


# ═══════════════════════════ 14 報表 ═══════════════════════════
def st_report(c: Canvas, t: float) -> None:
    values = [14, 9, 22, 31, 12, 0, 27, 35, 18, 24, 29, 16]     # 示意資料
    c.center(0, "學習時數：網站顯示什麼，這裡就顯示什麼", WH)
    cols = min(c.w - 8, 180)
    rows = max(5, c.h - 7)
    x = (c.w - cols) // 2 + 2
    slot = cols * 2 // 12
    top = rows * 4
    pts, line = [], []
    for i, v in enumerate(values):
        h = int(v / 36 * (top - 2) * ease((t - 0.4 - i * 0.16) / 0.9))
        for dx in range(max(2, slot - 5)):
            for dy in range(h):
                pts.append((i * slot + 2 + dx, top - 1 - dy))
    for px in range(0, cols * 2, 4):
        if t > 3.0:
            line.append((px, top - 1 - int(20 / 36 * (top - 2))))
    for j in range(rows):
        c.put(x - 1, 2 + j, "┤" if j % 2 == 0 else "│", DK)
    c.put(x - 5, 2, "36時", GY)
    c.braille(x, 2, cols, rows, pts, CY)
    c.braille(x, 2, cols, rows, [p for p in line if p not in pts], RD)
    c.put(x - 1, 2 + rows, "└" + "─" * cols, DK)
    for i in range(12):
        c.put(x + i * slot // 2, 3 + rows, f"{i + 1}月", YE if int(t * 2) % 12 == i else GY)
    pick = int(t / 1.3) % 12
    if t > 4.0:
        v = values[pick]
        txt = f"{pick + 1:>2}月  {v:>2}小時 {v * 7 % 60:02d}分 {v * 13 % 60:02d}秒（示意）"
        flash = (t % 1.3) < 0.7 and int(t * 8) % 2 == 0
        c.center(5 + rows if 5 + rows < c.h else 1, txt, bg(255, 179, 0) + fg(20, 20, 20) if flash else WH)


# ═══════════════════════════ 15 連結類型 ═══════════════════════════
LINKS = [("電影頁 <video>", 0), ("閱讀練習", 1), ("口說評測", 1), ("動畫影片", 0), ("外掛式課程", 2),
         ("單字遊戲", 1), ("英語短片", 0), ("聽力測驗", 1), ("公告頁", 2)]


def st_kind(c: Canvas, t: float) -> None:
    c.center(0, "cool -k：這個連結，網站到底記不記？", WH)
    c.center(1, "問年級 → 確認登入有效 → 只送 GET → 看頁面裡的訊號", GY)
    y_belt = 4
    bw = max(12, min(46, (c.w - 4) // 3))
    x0 = (c.w - (bw * 3 + 2)) // 2
    by = y_belt + 3
    bh = max(4, c.h - by)
    c.put(x0, y_belt + 1, ("▱▰" * c.w)[int(t * 6) % 2:][: bw * 3 + 2], DK)
    bins: list[list[str]] = [[], [], []]
    for i, (name, b) in enumerate(LINKS):
        start = 0.6 + i * 1.0
        if t >= start + 1.4:
            bins[b].append(name)
        elif t >= start:
            p = (t - start) / 1.4
            target = x0 + b * (bw + 1) + 2
            if p < 0.65:
                c.put(int(x0 - 10 + (target - x0 + 10) * ease(p / 0.65)), y_belt, f"▣ {name}", YE)
            else:
                c.put(target, y_belt + int((by - y_belt) * ease((p - 0.65) / 0.35)) + 1, f"▣ {name}", YE)
            c.put(c.w // 2 - 6, 2, f"{SPIN[int(t * 10) % 4]} 掃描中…", CY)
    for k, (title, col) in enumerate((("影片", CY), ("學習", GR), ("不記錄", RD))):
        x = x0 + k * (bw + 1)
        c.box(x, by, bw, bh, f"{title} {len(bins[k])}", col)
        for j, name in enumerate(bins[k][-(bh - 2):]):
            c.put(x + 2, by + 1 + j, name[: (bw - 4) // 2 + 3], WH)


# ═══════════════════════════ 16 除錯事件簿 ═══════════════════════════
BUGS = [
    ("一點終端機就當機", "從 System32 資料夾啟動時必當", "main() 第一行切換到家目錄"),
    ("假的登入成功", "Google 網址參數裡也有站名", "比對主機名稱，且要看到登出連結"),
    ("秒數不見了", "時間被換算成小數小時", "保存網站原文與秒數"),
    ("解析出來全是錯的", "正規表示式少了一層反斜線", "修正後 11 個案例通過"),
    ("按不到確認鈕", "固定 1280×720 把按鈕切掉", "視窗多大，網頁就多大"),
    ("存檔時權限錯誤", "桌面程式正在讀同一個檔", "重試替換檔案"),
    ("13 個連結黏成一筆", "整段貼上被當成一個網址", "逐一抓出每個網址"),
    ("訪客被當成沒選課", "兩種情況導向同一頁", "認出「請先登入」"),
]


def st_bugs(c: Canvas, t: float) -> None:
    per = 1.9
    i = min(len(BUGS) - 1, int(t / per))
    local = t - i * per
    name, why, fix = BUGS[i]
    c.center(0, f"除錯事件簿  {i + 1}/{len(BUGS)}", WH)
    w = min(c.w - 4, 90)
    x = (c.w - w) // 2
    mid = max(2, (c.h - 11) // 2 + 1)
    if local < 0.45:
        rng = random.Random(int(t * 20))
        for _ in range(int(c.w * c.h * 0.08 * (1 - local))):
            c.put(rng.randrange(c.w), rng.randrange(2, c.h), rng.choice("*#%@!x+"), rng.choice([RD, YE]))
        c.center(c.h // 2, "  ✗ " + name + "  ", bg(150, 30, 30) + WH)
    elif c.h < 12:                                      # 矮畫面：緊湊版
        c.box(x, 1, w, c.h - 2, "事件", RD if local < 1.0 else GR)
        c.put(x + 3, 2, "✗ " + name, RD)
        c.put(x + 3, 4, "原因  " + typing(why, local, 0.5, 40), WH)
        c.put(x + 3, 5, "修法  " + typing(fix, local, 1.0, 40), GR)
    else:
        c.box(x, mid, w, 9, "事件", RD if local < 1.0 else GR)
        c.put(x + 3, mid + 2, "✗ " + name, RD)
        c.put(x + 3, mid + 4, "原因  " + typing(why, local, 0.5, 40), WH)
        c.put(x + 3, mid + 6, "修法  " + typing(fix, local, 1.0, 40), GR)
        bug = [r" \ / ", r"-(o)-", r" / \ "]
        bx = x + int((w - 8) * ease(local / per))
        if local < 1.3:
            for j, ln in enumerate(bug):
                c.put(bx, mid + 9 + j, ln, YE)
        else:
            c.put(bx, mid + 10, "✓ 已解決", GR)
    top = mid + 13
    for k in range(i):                                   # 解決過的事件堆在下面
        if top + k < c.h - 2:
            c.put(x, top + k, f"✓ {BUGS[k][0]}", GR)
            c.put(x + min(26, w // 2), top + k, BUGS[k][2], GY)
    done = "".join("■" if k < i or (k == i and local > 1.2) else "□" for k in range(len(BUGS)))
    c.center(c.h - 1, done, GR)


# ═══════════════════════════ 17 數字 ═══════════════════════════
_DIGITS = {"0": "111101101101111", "1": "010110010010111", "2": "111001111100111", "3": "111001111001111",
           "4": "101101111001001", "5": "111100111001111", "6": "111100111101111", "7": "111001001001001",
           "8": "111101111101111", "9": "111101111001111", ",": "000000000010100"}


def _bignum(c: Canvas, x: int, y: int, text: str, style: str) -> int:
    for ch in text:
        bits = _DIGITS.get(ch)
        if bits:
            for j in range(5):
                for i in range(3):
                    if bits[j * 3 + i] == "1":
                        c.put(x + i * 2, y + j, "██", style)
        x += 8
    return x


_TOTALS: list[tuple[str, int]] = []


def _totals() -> list[tuple[str, int]]:
    if not _TOTALS:
        root = _root()
        native = [p for pat in ("*.cpp", "*.h", "*.inc") for p in root.glob(pat)]
        _TOTALS.extend([("C++", _lines(native)), ("QML", _lines((root / "qml").rglob("*.qml"))),
                        ("Python", _lines((root / "cli").rglob("*.py")))])
    return _TOTALS


def st_numbers(c: Canvas, t: float) -> None:
    data = _totals()
    total = sum(n for _, n in data)
    c.center(0, "現在的大小（剛剛才從硬碟數的）", WH)
    text = f"{int(total * ease(t / 2.2)):,}"
    y = 1
    if c.h >= 16 and c.w >= len(text) * 8:
        _bignum(c, (c.w - len(text) * 8) // 2, y + 1, text, grad(t * 0.15))
        y += 7
    else:
        c.center(y, text, grad(t * 0.15))
        y += 1
    c.center(y, "行程式（不含 xterm.js 等第三方）", GY)
    y += 2 if c.h >= 16 else 1
    top = max(n for _, n in data) or 1
    barw = max(10, min(120, c.w - 24))
    x = (c.w - barw - 18) // 2
    gap = 2 if c.h - y >= 6 else 1
    for i, (name, n) in enumerate(data):
        if y + i * gap >= c.h:
            break
        p = ease((t - 1.0 - i * 0.35) / 1.4)
        units = int(n / top * barw * 8 * p)
        c.put(x, y + i * gap, name, WH)
        c.put(x + 8, y + i * gap, "█" * (units // 8) + (" ▏▎▍▌▋▊▉"[units % 8] if units % 8 else ""), grad(i / 3))
        c.put(x + 10 + barw, y + i * gap, f"{int(n * p):>6,}", GY)
    y += len(data) * gap + 1
    extra = sorted(((f, _count(f)) for f, _ in FILES), key=lambda v: -v[1])
    if c.h - y >= 5:                                     # 還有空間：列最長的檔案
        c.put(x, y, "最長的幾個檔案", CY)
        for k, (name, n) in enumerate(extra[: c.h - y - 1]):
            if t > 2.5 + k * 0.2:
                c.put(x, y + 1 + k, f"{k + 1:>2}. {name}", "")
                c.put(x + 40, y + 1 + k, f"{n:>5,} 行", GY)


# ═══════════════════════════ 18 尾聲 ═══════════════════════════
def st_end(c: Canvas, t: float) -> None:
    stars(c, t, max(20, c.w * c.h // 40), 3)
    rng = random.Random(int(t / 1.1))
    for k in range(3):                                  # 煙火
        cx, cy = rng.randrange(8, max(9, c.w - 8)), rng.randrange(2, max(3, c.h // 2))
        r = ((t + k * 0.35) % 1.1) * 9
        col = grad(rng.random())
        for a in range(0, 360, 24):
            c.put(int(cx + math.cos(math.radians(a)) * r * 2), int(cy + math.sin(math.radians(a)) * r), "*" if r < 5 else "·", col)
    h = len(ART) * logo_scale(c)
    y = max(0, (c.h - h - 6) // 2)
    big_logo(c, y, t)
    lines = [("謝謝看到最後", WH), (f"作者 {AUTHOR} · IG wzhe_1231", YE),
             (REPO, BL), ("試試看：cool -h　/logo　/story", GY)]
    start = y + h + 1
    if start + len(lines) > c.h:                         # 放不下就緊貼標誌，少一句道謝
        start, lines = y + h, lines[1:]
    for i, (text, st) in enumerate(lines):
        c.center(start + i, typing(text, t, 0.8 + i * 0.7, 30), st)


# （標題, 舞台, 動畫秒數, 說明段落）
CHAPTERS = [
    ("開場", st_open, 7.0, [
        "這是 Cool Desktop 和 cool.py 的製作紀錄。",
        "一個管理 coolenglish.edu.tw 帳號、課程連結和學習時數的工作台。",
        "有兩種用法：打指令，或用桌面程式點一點。兩邊共用同一份資料。",
        "按左右鍵可以自己翻頁；不按的話會自動播下去。"]),
    ("起點", st_problem, 8.0, [
        "問題很簡單：同樣的動作每天重做。",
        "登入、切帳號、找連結、開分頁、查時數。",
        "目標是把這些變成一行指令。於是有了 cool.py。",
        "後來指令不夠直覺的部分，再做成桌面介面。"]),
    ("一路走來", st_history, 8.0, [
        "10/25：第一版，Python 指令工具加 Electron 桌面版。",
        "11/24：整個換成 Qt 版本，舊版只留在 git 歷史（最後提交 803c881）。",
        "12 月：連結類型、時數到秒、登入與啟動修正、貼多個網址。",
        "左邊每一行都是實際的提交紀錄。"]),
    ("重寫", st_rewrite, 8.0, [
        "重寫不只是換畫面技術。",
        "舊版桌面端自己有一套邏輯；新版把邏輯全部收進 cool.py。",
        "桌面程式是殼：登入、報表、開課程、Cookie 都是呼叫 CLI 完成。",
        "好處是修一次就兩邊都好。",
        "規矩之一：CLI 看得到的資訊，桌面程式也要看得到，精度不能縮水。"]),
    ("架構", st_arch, 8.0, [
        "最上層是 C++ 和 QML 寫的桌面程式。",
        "中間是 Python 的 cool.py，用子程序啟動，讀它的輸出，需要時自動回答提示。",
        "最下層是瀏覽器和網站。查時數這類事不開瀏覽器，直接送請求。",
        "網路紀錄頁把 CLI 輸出的事件整理成工作階段，可以看排版、原始 JSONL 和 CLI 畫面。"]),
    ("檔案地圖", st_files, 8.5, [
        "一個檔案盡量只管一件事。",
        "青色是 C++，紫色是 QML，綠色是 Python。",
        "QML 和 cli/ 從磁碟載入，改完重開程式就生效，不必重新編譯。",
        "資料放在 %APPDATA%\\cool，程式碼和個人資料分開。"]),
    ("登入", st_login, 9.5, [
        "登入走 Google 帳號，用 Playwright 開瀏覽器。",
        "金鑰和密碼一定由本人操作，程式不代按驗證。",
        "Google 之後的「繼續／完成」確認鈕，程式會幫忙按一次。",
        "最多等 5 分鐘；沒確認登入成功就什麼都不存。",
        "網站工作階段只有 40 分鐘，閒置太久要重新登入。"]),
    ("加密", st_lock, 7.0, [
        "桌面程式存的密碼與 Cookie 用 Windows DPAPI 加密。",
        "金鑰跟著 Windows 使用者帳戶走，那份加密檔複製到別台電腦也解不開。",
        "要注意：給 cool.py 用的 Cookie 副本目前是明文，cli/cookies 資料夾不要分享。",
        "發佈與上傳前，帳號、Cookie、網址清單、報表都排除在外。",
        "畫面上的字串是示意，不是真的 Cookie。"]),
    ("指令", st_terminal, 15.0, [
        "-l 登入、-a 帳號、-g 開課程、-u 管理連結。",
        "-t 時數、-n 改名、-c 顏色、-k 連結類型。",
        "任何指令後面加 -h 都有詳細說明。",
        "打錯字會猜你要哪一個。",
        "多個指令可以用 &&、| 串起來。",
        "畫面上的輸出是示意。"]),
    ("修飾符", st_modifiers, 10.0, [
        "用 > 把設定附加給前面的指令。",
        "開始前：/delay 過多久、/at 幾點幾分。",
        "執行中：/timer 最多開多久、/repeat 幾次、/show 顯示瀏覽器。",
        "結束後：/clear 清畫面、/exit 離開。",
        "Ctrl+C 隨時取消。"]),
    ("桌面介面", st_app, 11.0, [
        "七個頁面：工作台、帳號、課程、報表、網路紀錄、瀏覽器、設定。",
        "瀏覽器頁能把真正的瀏覽器視窗嵌進來，像平鋪視窗管理器一樣分割。",
        "設定頁可換主題、顏色、報表排序和跳轉閃爍色。",
        "畫面是字元示意圖。"]),
    ("色彩", st_color, 7.0, [
        "主題不是一個個手填色碼。",
        "color_engine 用 OKLCH 色彩空間產生色盤，感覺起來明暗一致。",
        "產生後檢查文字對比，避免看不清楚。",
        "內建 24 組預設主題。"]),
    ("內嵌終端機", st_pty, 8.0, [
        "桌面程式裡的終端機是真的終端機。",
        "xterm.js 負責畫字，QWebChannel 傳到 C++，再交給 Windows ConPTY。",
        "支援多分頁、歷史重播、下方或右側停靠。",
        "conpty.dll 與 OpenConsole.exe 來自 Windows Terminal（MIT 授權）。"]),
    ("時數報表", st_report, 12.0, [
        "網站顯示「幾小時幾分幾秒」，這裡就照原樣顯示。",
        "圖表可左右滑動，點月份會跳到下面那一列並閃三下，顏色自訂。",
        "當月還沒有時數時網站不列出來，程式補一列 0。",
        "網站的「平台時數」已經是總和，不能再加影片時間，否則重複計算。"]),
    ("連結類型", st_kind, 11.5, [
        "只送 GET、不執行網頁程式，所以不會產生停留時間或影片事件。",
        "有記錄腳本又有影片算影片；有腳本沒影片算學習；沒有腳本就是不記錄。",
        "有些課程只開放給特定年級，所以先問年級。",
        "放錯分類時，桌面程式會問要不要移動。",
        "這是依頁面推測，實際算進哪種時數以時數報表為準。"]),
    ("除錯事件簿", st_bugs, 15.5, [
        "每個問題都先找原因，再修。",
        "當機那次，第一個猜測是錯的，還讓程式一開就當，撤回重查。",
        "看當機傾印、比對能開和不能開的差別，才找到是工作目錄。",
        "修完要實際重開、實際點一次。"]),
    ("數字", st_numbers, 7.0, [
        "行數不是寫死的，是播放時從硬碟現場數的。",
        "授權是 MIT。",
        "下載版放在 GitHub Releases，解壓縮就能用。",
        f"原始碼：{REPO}"]),
    ("尾聲", st_end, 8.0, [
        f"作者：{AUTHOR}",
        f"原始碼：{REPO}",
        "按 R 重播這章，按 1 從頭看起，按 Q 離開。"]),
]
