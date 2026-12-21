"""/pet always：小寵物常駐在互動模式 cool> 的最下面，自己漫遊；用滑鼠可以把牠抓起來拉過分隔線，丟到上層空間玩。

兩個地方：
  ① 底下的「家」：用終端機的捲動區域（DECSTBM）把最下面幾列留給小寵物，上面照常輸入、輸出、捲動。
     最上面一列是「分隔線」（也是牠的水面），下面是點陣寵物（小 4 列、中 6 列、大 8 列）。
  ② 上層空間（遊樂場）：把牠往上拉、頭碰到分隔線時，線會泛起波紋，牠被「拉出來」。這時畫面會切到替代螢幕，
     背景是剛剛那一屏的備份（用主控台 API 讀回文字與 16 色），所以看起來像牠在你的終端機上面。
     可以隨意拖、甩出去（會落地、撞牆反彈、頭暈）、站在線上散步；碰到字會把字吃掉（只是畫面上的效果）。
     離開（打任何一個鍵、把牠拖回線下面、或放著不管 90 秒）時就切回原本的畫面，所有字都還在。
滑鼠只有在「等你輸入」的時候才會接管（輸入完成、指令開始執行就還給終端機）。
"""
from __future__ import annotations
import atexit
import math
import random
import shutil
import sys
import threading
import time

from . import pet_art
from . import settings as cfg
from .story_canvas import Canvas, GY, WH, fg, width as cwidth

MIN_W, MIN_H = 50, 16             # 太小的視窗不啟動
SPEEDS = {"slow": 3.0, "normal": 6.0, "fast": 12.0}     # 每秒走幾欄
GRAV = 42.0                       # 列／秒²（一列比一欄高，所以數值大）
PLAY_IDLE = 90.0                  # 上層空間放著不管這麼久就自己回家
STATE_NAMES = {"idle": "發呆", "walk": "散步", "sleep": "睡覺", "happy": "開心", "sad": "失落", "munch": "嚼嚼",
               "grab": "被抓住了", "air": "飛行中", "dizzy": "頭暈", "dive": "回家"}
PHRASES = {
    "ok": ["做完了！", "好棒～", "繼續加油", "下一個？"],
    "fail": ["沒關係，再試一次", "別氣餒", "看看提示？"],
    "break": ["休息一下吧", "喝口水～"],
    "start": ["我來了", "嗨～"],
    "focus": ["專注結束，辛苦了！"],
    "wake": ["嗯？"],
    "grab": ["哇～", "放我下來！", "咦？", "好高！"],
    "pat": ["呼嚕～", "好舒服", "嘿嘿"],
}
MOUSE_ON = "\033[?1000h\033[?1002h\033[?1006h"          # 只要點擊與拖曳，不要沒按鍵的移動
MOUSE_OFF = "\033[?1002l\033[?1000l\033[?1006l"


# ───────────────────────────── 主控台備份 ─────────────────────────────
def _sgr(attr: int) -> str:
    """Windows 主控台屬性 → ANSI 色碼（用 16 色，跟著終端機配色走）。預設的灰底黑回傳空字串。"""
    f, b = attr & 0xF, (attr >> 4) & 0xF
    if attr & 0x4000:
        f, b = b, f
    if f == 7 and b == 0:
        return ""

    def ansi(i: int) -> int:
        return ((i & 1) << 2) | (i & 2) | ((i & 4) >> 2) | (i & 8)
    fa, ba = ansi(f), ansi(b)
    parts = [str(30 + fa if fa < 8 else 90 + fa - 8)]
    if b:
        parts.append(str(40 + ba if ba < 8 else 100 + ba - 8))
    return "\033[" + ";".join(parts) + "m"


def canvas_from_cells(cells: list[list[tuple[str, int]]], w: int, h: int) -> Canvas:
    """cells[r][c] = (字元, 主控台屬性)，屬性的 0x100／0x200 是寬字元的前半／後半。"""
    c = Canvas(w, h)
    for r, row in enumerate(cells[:h]):
        col = 0
        for ch, attr in row:
            if col >= w:
                break
            if attr & 0x200:                                   # 寬字元後半：前面已經放過了
                col += 1
                continue
            if ch and (ch.isprintable() and not 0xD800 <= ord(ch) <= 0xDFFF):
                c.put(col, r, ch, _sgr(attr))
            col += 1
    return c


def read_console(w: int, h: int) -> Canvas | None:
    """把目前這一屏（文字＋16 色）讀回來；失敗回傳 None。"""
    if sys.platform != "win32":
        return None
    try:
        import ctypes
        from ctypes import wintypes

        class CSBI(ctypes.Structure):
            _fields_ = [("size", wintypes._COORD), ("cur", wintypes._COORD), ("attr", wintypes.WORD),
                        ("win", wintypes.SMALL_RECT), ("maxsize", wintypes._COORD)]

        class CHAR_INFO(ctypes.Structure):
            _fields_ = [("ch", wintypes.WCHAR), ("attr", wintypes.WORD)]
        k = ctypes.windll.kernel32
        hnd = k.GetStdHandle(-11)
        info = CSBI()
        if not k.GetConsoleScreenBufferInfo(hnd, ctypes.byref(info)):
            return None
        win = info.win
        cols, rows = win.Right - win.Left + 1, win.Bottom - win.Top + 1
        cells: list[list[tuple[str, int]]] = []
        for r in range(rows):                                  # 一列一列讀，避免緩衝區太大
            buf = (CHAR_INFO * cols)()
            region = wintypes.SMALL_RECT(win.Left, win.Top + r, win.Right, win.Top + r)
            if not k.ReadConsoleOutputW(hnd, buf, wintypes._COORD(cols, 1), wintypes._COORD(0, 0), ctypes.byref(region)):
                return None
            cells.append([(buf[i].ch, buf[i].attr) for i in range(cols)])
        return canvas_from_cells(cells, w, h)
    except Exception:
        return None


# ───────────────────────────── 寵物 ─────────────────────────────
class Strip:
    def __init__(self) -> None:
        self.lock = threading.RLock()
        self.kick = threading.Event()
        self.thread: threading.Thread | None = None
        self.running = False
        self.paused = 0
        self.size = (0, 0)
        self.armed = False
        self.pic, self.sw, self.sh, self.rows = "medium", 14, 6, 7
        self.x, self.y, self.vx, self.vy = 6.0, 0.0, 0.0, 0.0
        self.direction = 1
        self.state, self.state_until = "idle", 0.0
        self.target = self.x
        self.bubble = ("", 0.0)
        self.t0 = time.monotonic()
        self.last_activity = self.t0
        self.held: tuple[float, float] | None = None
        self.trail: list[tuple[float, float, float]] = []
        self.press: tuple[int, int, float] | None = None
        self.air = False
        self.play = False
        self.backdrop: Canvas | None = None
        self.ripples: list[tuple[float, float, float]] = []
        self.crumbs: list[list] = []
        self.eaten = 0
        self.eat_budget = 0.0
        self.full_until = 0.0
        self.munch_until = 0.0
        self.dizzy_until = 0.0
        self.dive_until = 0.0
        self.play_last = 0.0
        self.said: set[int] = set()
        self.mouse_on = False
        self.errors = 0
        self.hinted = False
        self.why = "等輸入時才可抓"
        self.last_error = ""

    # ── 幾何 ──
    def _geom(self, h: int) -> None:
        size = cfg.get("pet.size")
        if size == "auto":
            size = "small" if h < 24 else "medium" if h < 44 else "large"
        if h - (1 + pet_art.rows_for(size)) < 8:
            size = "small"
        self.pic = size
        self.sh = pet_art.rows_for(size)
        self.sw = pet_art.SIZES[size][0]
        self.rows = 1 + self.sh

    @property
    def membrane(self) -> int:
        return self.size[1] - self.rows

    @property
    def home_y(self) -> float:
        return float(self.size[1] - self.sh)

    def display_name(self) -> str:
        return cfg.get("pet.name") or pet_art.default_name(cfg.get("pet.species"))

    # ── 狀態機（不碰終端機，方便測試） ──
    def say(self, text: str, secs: float = 3.0) -> None:
        if cfg.get("pet.react"):
            self.bubble = (text, time.monotonic() + secs)

    def notify(self, kind: str) -> None:
        """kind：ok／fail／break／start／focus。"""
        if not cfg.get("pet.react") or self.play:
            return
        now = time.monotonic()
        with self.lock:
            self.last_activity = now
            if kind == "ok":
                self.state, self.state_until = "happy", now + 2.2
            elif kind == "fail":
                self.state, self.state_until = "sad", now + 2.0
            elif kind in ("break", "focus", "start"):
                self.state, self.state_until = "happy", now + 1.6
            if kind in PHRASES:
                self.say(random.choice(PHRASES[kind]))

    def poke(self) -> None:
        """使用者按了鍵：牠醒來；在上層空間玩的話，立刻回家（讓出畫面給輸入）。"""
        now = time.monotonic()
        with self.lock:
            if self.play:
                self._leave_play()
            if self.state == "sleep":
                self.state, self.state_until = "idle", now + 1.0
                self.say(random.choice(PHRASES["wake"]), 1.5)
            self.last_activity = now

    def _walk_logic(self, dt: float, limit: int, now: float) -> None:
        if self.state == "idle":
            if now >= self.state_until and limit > 0:
                far = [random.uniform(0, limit) for _ in range(4)]
                self.target = max(far, key=lambda v: abs(v - self.x)) if random.random() < 0.8 else self.x
                if abs(self.target - self.x) > 4:
                    self.state = "walk"
                    self.direction = 1 if self.target > self.x else -1
                else:
                    self.state_until = now + random.uniform(1.5, 4.0)
        elif self.state == "walk":
            step = SPEEDS.get(cfg.get("pet.speed"), 6.0) * dt
            if abs(self.target - self.x) <= step:
                self.x = self.target
                self.state, self.state_until = "idle", now + random.uniform(1.5, 5.0)
            else:
                self.x += step if self.target > self.x else -step

    def update(self, dt: float, w: int, h: int | None = None) -> None:
        now = time.monotonic()
        if h is not None and self.size[1] != h:
            self.size = (w, h)
            self._geom(h)
        limit = max(0, w - self.sw)
        self.ripples = [r for r in self.ripples if now - r[1] < 1.8]
        self.crumbs = [c for c in self.crumbs if now < c[4]]
        for c in self.crumbs:
            c[3] += GRAV * 0.5 * dt
            c[0] += c[2] * dt
            c[1] += c[3] * dt
        self.x = min(max(self.x, -2.0), float(limit) + 2.0) if self.held else min(max(self.x, 0.0), float(limit))
        if self.held:
            self.state = "grab"
            self.last_activity = now
            self.play_last = now
            self._eat(dt, now)
            return
        if self.play:
            m = self.membrane
            floor_y = float(m - self.sh)
            if now < self.dive_until:                              # 沉回線下面
                self.state = "dive"
                self.y += (self.home_y - self.y) * min(1.0, dt * 7)
                return
            if self.dive_until and now >= self.dive_until:
                self._leave_play()
                return
            if now - self.play_last > PLAY_IDLE:
                self._begin_dive(self.x + self.sw / 2)
                return
            if self.air:
                self.vy += GRAV * dt
                self.x += self.vx * dt
                self.y += self.vy * dt
                self.state = "air"
                if self.x < 0:
                    self.x, self.vx = 0.0, abs(self.vx) * 0.6
                elif self.x > limit:
                    self.x, self.vx = float(limit), -abs(self.vx) * 0.6
                if self.y < 0:
                    self.y, self.vy = 0.0, abs(self.vy) * 0.5
                if self.y >= floor_y and self.vy > 0:
                    self.y = floor_y
                    if self.vy > 9:
                        self.vy, self.vx = -self.vy * 0.4, self.vx * 0.8
                    else:
                        self.vy = self.vx = 0.0
                        self.air = False
                        self.state, self.state_until = "idle", now + 1.5
            else:
                self.y = floor_y
                if self.state in ("air", "grab", "dive"):
                    self.state, self.state_until = "idle", now + 1.0
                if self.state in ("happy", "sad"):
                    if now >= self.state_until:
                        self.state, self.state_until = "idle", now + random.uniform(1.0, 3.0)
                else:
                    self._walk_logic(dt, limit, now)
            self._eat(dt, now)
            return
        self.y = self.home_y
        if self.state != "sleep" and now - self.last_activity > float(cfg.get("pet.sleep_after")):
            self.state, self.state_until = "sleep", 1e18
            return
        if self.state in ("happy", "sad"):
            if now >= self.state_until:
                self.state, self.state_until = "idle", now + random.uniform(1.0, 3.0)
            elif self.state == "happy":
                self.direction = 1 if int(now * 4) % 2 else -1
            return
        if self.state in ("sleep",):
            return
        if self.state in ("grab", "air", "dive", "munch", "dizzy"):
            self.state, self.state_until = "idle", now + 1.0
        self._walk_logic(dt, limit, now)

    # ── 吃字 ──
    def _eat(self, dt: float, now: float) -> None:
        if not self.play or self.backdrop is None or not cfg.get("pet.eat") or now < self.full_until:
            return
        self.eat_budget = min(self.eat_budget + 16 * dt, 6.0)
        if self.eat_budget < 1:
            return
        w, h = self.size
        m = self.membrane
        x0, x1 = int(self.x + self.sw * 0.22), int(self.x + self.sw * 0.78)
        y0, y1 = int(self.y + self.sh * 0.42), int(self.y + self.sh * 0.88)
        cx, cy = self.x + self.sw / 2, self.y + self.sh * 0.65
        cand = []
        for r in range(max(0, y0), min(m, y1 + 1)):
            row = self.backdrop.cells[r]
            for c in range(max(0, x0), min(w, x1 + 1)):
                if row[c][0] not in (" ", ""):
                    cand.append((abs(c - cx) + abs(r - cy) * 2, r, c))
        cand.sort()
        for _, r, c in cand:
            if self.eat_budget < 1:
                break
            self.eat_budget -= 1
            row = self.backdrop.cells[r]
            ch, style = row[c]
            if ch == "" and c > 0:                                 # 寬字元的後半：連前半一起吃
                c -= 1
                ch, style = row[c]
            span = max(1, cwidth(ch))
            for k in range(span):
                if c + k < w:
                    row[c + k] = (" ", "")
            self.eaten += 1
            self.munch_until = now + 0.35
            for _k in range(2):
                self.crumbs.append([c + random.random(), r + 0.3, random.uniform(-6, 6), random.uniform(-9, -2),
                                    now + random.uniform(0.4, 0.8), random.choice("·∙.,"), style])
            if self.eaten in (8, 30, 80):
                self.say({8: "好吃！", 30: "還要還要", 80: "嗝～ 吃好多"}[self.eaten], 2.0)
            if self.eaten and self.eaten % 120 == 0:
                self.full_until = now + 4.0
                self.say("吃飽了…（字都會還給你）", 3.5)
                self.state, self.state_until = "happy", now + 3.0
                break

    # ── 滑鼠（由 lineedit 在等輸入時呼叫） ──
    def _hit(self, x: int, y: int) -> bool:
        px, py = self.x, (self.y if (self.play or self.held) else self.home_y)
        return px <= x < px + self.sw and py <= y < py + self.sh

    def mouse(self, b: int, x: int, y: int, pressed: bool) -> None:
        now = time.monotonic()
        with self.lock:
            if not self.running or self.paused or (b & 64):
                return
            btn, motion = b & 3, bool(b & 32)
            w, h = self.size
            m = self.membrane
            if self.held and btn == 3:                            # 放開的訊號漏掉了：沒按鍵的移動＝已經放手
                self._release(x, y, now)
                return
            if pressed and btn != 0:
                return
            if pressed and not motion:
                if self.held:
                    self._release(x, y, now)
                self.play_last = now
                if self._hit(x, y):
                    self.held = (x - self.x, y - self.y)
                    self.trail = [(now, self.x, self.y)]
                    self.press = (x, y, now)
                    self.air, self.vx, self.vy = False, 0.0, 0.0
                    self.dive_until = 0.0
                    self.state = "grab"
                    self.say(random.choice(PHRASES["grab"]), 4.0)
                elif self.play and not self.air and self.held is None:
                    self.target = max(0.0, min(w - self.sw, x - self.sw / 2))
                    self.direction = 1 if self.target > self.x else -1
                    self.state = "walk"
            elif pressed and motion and self.held:
                gx, gy = self.held
                self.x = max(-2.0, min(w - self.sw + 2.0, x - gx))
                ny = y - gy
                self.direction = 1 if self.x > (self.trail[-1][1] if self.trail else self.x) + 0.3 else \
                    -1 if self.x < (self.trail[-1][1] if self.trail else self.x) - 0.3 else self.direction
                if self.play:
                    self.y = max(0.0, min(float(h - self.sh), ny))
                else:
                    self.y = max(float(m), min(self.home_y, ny))
                self.trail.append((now, self.x, self.y))
                self.trail = [p for p in self.trail if now - p[0] < 0.25]
                self.play_last = now
                if not self.play and self.y <= m + 0.01 and self.size[0] >= MIN_W:
                    self._enter_play()
                elif self.play and self.y > m + 2:                    # 頭已經沉到線下面 2 列：拉回家
                    self._begin_dive(self.x + self.sw / 2)
            elif not pressed and self.held:
                self._release(x, y, now)
            self.kick.set()

    def _release(self, x: int, y: int, now: float) -> None:
        self.held = None
        click = self.press is None or (abs(x - self.press[0]) + abs(y - self.press[1]) < 2 and now - self.press[2] < 0.5)
        if click:                                                  # 沒拖動：摸摸
            self.state, self.state_until = "happy", now + 1.8
            self.say(random.choice(PHRASES["pat"]), 2.0)
            if self.play:
                self.air = True
            return
        if not self.play:
            self.state, self.state_until = "idle", now + 1.0
            self.y = self.home_y
            return
        if len(self.trail) >= 2:
            t0, x0, y0 = self.trail[0]
            t1, x1, y1 = self.trail[-1]
            dt = max(0.05, t1 - t0)
            self.vx = max(-80.0, min(80.0, (x1 - x0) / dt))
            self.vy = max(-60.0, min(60.0, (y1 - y0) / dt))
        else:
            self.vx = self.vy = 0.0
        self.air = True
        if math.hypot(self.vx, self.vy) > 45:
            self.dizzy_until = now + 2.2
            self.say("好暈～", 2.2)

    # ── 進出上層空間 ──
    def _enter_play(self) -> None:
        w, h = self.size
        m = self.membrane
        now = time.monotonic()
        back = read_console(w, h) or Canvas(w, h)
        for r in range(m, h):                                      # 下面那幾列是牠的家，之後自己畫
            back.cells[r] = [(" ", "")] * w
        self.backdrop, self.play = back, True
        self.eaten, self.eat_budget, self.full_until, self.said = 0, 0.0, 0.0, set()
        self.crumbs = []
        self.dive_until = 0.0
        self.play_last = now
        self.ripples.append((self.x + self.sw / 2, now, 1.0))
        out = sys.stdout
        out.write("\033[?1049h\033[?25l\033[2J")
        out.flush()
        self.say("哇～上來了！", 2.5)

    def _begin_dive(self, xc: float) -> None:
        now = time.monotonic()
        self.held = None
        self.air = False
        self.vx = self.vy = 0.0
        self.dive_until = now + 0.9
        self.ripples.append((xc, now, 1.3))
        self.state = "dive"

    def _leave_play(self) -> None:
        self.held = None
        if not self.play:
            return
        self.play = False
        self.backdrop = None
        self.crumbs = []
        self.held = None
        self.air = False
        self.dive_until = 0.0
        self.vx = self.vy = 0.0
        self.y = self.home_y
        self.state, self.state_until = "idle", time.monotonic() + 1.0
        out = sys.stdout
        out.write("\033[?1049l\033[?25h")
        out.flush()

    # ── 畫面 ──
    def _render_state(self, now: float, t: float) -> tuple[str, str]:
        st = self.state
        if now < self.munch_until and self.play:
            st = "munch"
        face = "c"
        if st == "sleep":
            face = "sleep"
        elif st == "happy":
            face = "happy"
        elif st == "sad":
            face = "sad"
        elif st == "grab":
            face = "grab"
        elif now < self.dizzy_until and st in ("idle", "walk"):
            st, face = "idle", "dizzy"
        elif st == "dive":
            st = "air"
        elif st in ("idle", "walk") and (t * 2.2) % 7 < 0.3:
            face = "blink"
        return st, face

    def _membrane(self, c: Canvas, oy: int, w: int, now: float) -> None:
        m = self.membrane
        disp = [0.0] * w
        for x0, t0, amp in self.ripples:
            tau = now - t0
            if tau < 0:
                continue
            a, front = amp * math.exp(-tau * 2.0), tau * 34.0
            for col in range(w):
                d = abs(col - x0)
                if d > front:
                    continue
                env = min(1.0, (front - d) / 5.0)
                disp[col] += a * math.exp(-d / 22.0) * math.sin(d * 0.55 - tau * 16.0) * env * 1.6
        prev = None
        for col in range(w):
            p = m + 0.5 - disp[col]
            r = math.floor(p)
            f = p - r
            glyph = "▔" if f < 0.34 else "─" if f < 0.67 else "▁"
            k = min(1.0, abs(disp[col]) * 0.9)
            style = fg(int(80 + (90 - 80) * k), int(90 + (225 - 90) * k), int(105 + (245 - 105) * k))
            c.put(col, r - oy, glyph, style)
            if prev is not None and abs(prev - r) > 1:
                for rr in range(min(prev, r) + 1, max(prev, r)):
                    c.put(col, rr - oy, "│", style)
            prev = r

    def _draw(self, c: Canvas, oy: int, w: int, now: float) -> None:
        from .pet_art import palette
        t = now - self.t0
        st, face = self._render_state(now, t)
        art = pet_art.render(cfg.get("pet.species"), st, face, self.direction, t, self.pic)
        px, py = int(round(self.x)), int(round(self.y if (self.play or self.held) else self.home_y))
        for cr in self.crumbs:
            c.put(int(cr[0]), int(cr[1]) - oy, cr[5], cr[6])
        c.pixels(px, py - oy, art, palette(cfg.get("pet.species"), cfg.get("pet.color")))
        text, until = self.bubble
        if text and now < until:
            mid = py - oy + max(0, self.sh // 3)
            if px + self.sw + 2 + cwidth(text) + 2 <= w:
                c.put(px + self.sw + 1, mid, "‹ " + text, "\033[1m" + WH)
            elif px >= cwidth(text) + 4:
                c.put(px - cwidth(text) - 3, mid, text + " ›", "\033[1m" + WH)
        self._membrane(c, oy, w, now)
        name = f" {self.display_name()} · {STATE_NAMES.get(self.state, '')} · 滑鼠:{self.why} "
        c.put(max(0, w - cwidth(name) - 2), self.membrane - oy, name, GY)
        if self.play:
            hint = f" 拖回這條線下面、或按任何鍵回家 · 吃了 {self.eaten} 個字 " if cfg.get("pet.eat") else " 拖回這條線下面、或按任何鍵回家 "
            c.put(1, self.membrane - oy, hint, GY)

    def frame(self, w: int, h: int | None = None, now: float | None = None) -> list[str]:
        """底下的家（rows 列）；在上層空間時回傳整個畫面。"""
        now = time.monotonic() if now is None else now
        h = self.size[1] if h is None else h
        if (w, h) != self.size and self.size[0] == 0:
            self.size = (w, h)
        if self.sh == 0 or self.rows != 1 + self.sh:
            self._geom(h)
        if self.play and self.backdrop is not None:
            c = Canvas(w, h)
            c.cells = [row[:] for row in self.backdrop.cells]
            self._draw(c, 0, w, now)
            return c.lines()
        c = Canvas(w, self.rows)
        self._draw(c, self.membrane, w, now)
        return c.lines()

    # ── 終端機 ──
    def _region(self, h: int) -> str:
        return f"\033[1;{h - self.rows}r"

    def _paint(self, w: int, h: int) -> str:
        rows = self.frame(w, h)
        if self.play:
            return "\033[?2026h" + "".join(f"\033[{i + 1};1H{line}" for i, line in enumerate(rows)) + "\033[?2026l"
        parts = ["\0337", self._region(h)]
        for i, line in enumerate(rows):
            parts.append(f"\033[{h - self.rows + 1 + i};1H\033[2K{line}\033[0m")
        parts.append("\0338")
        return "".join(parts)

    def _loop(self) -> None:
        last = time.monotonic()
        while self.running:
            moving = self.play or self.held or self.state in ("walk", "happy", "sad", "dive") or bool(self.ripples)
            self.kick.wait(0.04 if (self.play or self.held) else 0.07 if moving else 0.2)
            self.kick.clear()
            now = time.monotonic()
            dt, last = min(0.1, now - last), now
            with self.lock:
                if not self.running or self.paused:
                    continue
                try:
                    s = shutil.get_terminal_size((80, 24))
                    w, h = s.columns - 1, s.lines
                    if (w, h) != self.size:
                        if not self._resize(w, h):
                            return
                    self.update(dt, w, h)
                    out = sys.stdout
                    out.write(self._paint(w, h))
                    out.flush()
                except Exception as e:
                    self.errors += 1
                    self.last_error = repr(e)
            time.sleep(0.012)

    def _resize(self, w: int, h: int) -> bool:
        """視窗大小變了：先離開上層空間，重新留列。太小就放棄。"""
        self._leave_play()
        if w < MIN_W or h < MIN_H:
            self._off()
            self.running = False
            return False
        old_rows, old_h = self.rows, self.size[1]
        if self.armed and old_h:                               # 舊位置的那幾列要先擦掉，不然視窗拉大會留下殘影
            sys.stdout.write("\0337\033[r" + "".join(f"\033[{r};1H\033[2K" for r in range(old_h - old_rows + 1, min(old_h, h) + 1)) + "\0338")
        self.size = (w, h)
        self._geom(h)
        if self.armed and self.rows != old_rows:
            self.rows = old_rows
            self._off()
            self.rows = 1 + self.sh
            self._arm(h)
        try:
            cr = _cursor_row()
            if cr is not None and cr >= h - self.rows:
                sys.stdout.write(f"\033[{h - self.rows};1H")
        except Exception:
            pass
        return True

    def start(self) -> bool:
        out = sys.stdout
        if self.running or not out.isatty() or sys.platform != "win32":
            return self.running
        s = shutil.get_terminal_size((80, 24))
        w, h = s.columns - 1, s.lines
        if w < MIN_W or h < MIN_H:
            return False
        with self.lock:
            self.size = (w, h)
            self._geom(h)
            self.x = float(min(6, max(0, w - self.sw)))
            self.y = self.home_y
            self.last_activity = time.monotonic()
            self._arm(h)
            self.running = True
            self.paused = 0
            self.thread = threading.Thread(target=self._loop, name="pet-strip", daemon=True)
            self.thread.start()
            self.notify("start")
        atexit.register(self.stop)
        return True

    def _arm(self, h: int) -> None:
        """留出 rows 列：先讓內容往上捲到游標不在保留區，再設捲動區域。"""
        out = sys.stdout
        out.write("\n" * self.rows + f"\033[{self.rows}A" + "\0337" + self._region(h) + "\0338")
        out.flush()
        self.armed = True

    def _off(self) -> None:
        if not self.armed:
            return
        out = sys.stdout
        h = shutil.get_terminal_size((80, 24)).lines
        clear = "".join(f"\033[{h - self.rows + 1 + i};1H\033[2K" for i in range(self.rows))
        out.write("\0337\033[r" + clear + "\0338")
        out.flush()
        self.armed = False

    def stop(self) -> None:
        with self.lock:
            was = self.running
            self.running = False
            self._leave_play()
            if self.mouse_on:
                self.input_end()
            self._off()
        self.kick.set()
        if was and self.thread and self.thread is not threading.current_thread():
            self.thread.join(timeout=0.5)

    def pause(self) -> None:
        with self.lock:
            if not self.running:
                return
            self.paused += 1
            if self.paused == 1:
                self._leave_play()
                self._off()

    def resume(self) -> None:
        with self.lock:
            if not self.running or self.paused == 0:
                return
            self.paused -= 1
            if self.paused == 0:
                s = shutil.get_terminal_size((80, 24))
                self.size = (s.columns - 1, s.lines)
                if self.size[0] < MIN_W or self.size[1] < MIN_H:
                    self.running = False
                    return
                self._geom(s.lines)
                self._arm(s.lines)

    # ── 輸入模式：只有在等你打字時才接管滑鼠 ──
    def input_begin(self) -> bool:
        with self.lock:
            if not self.running or self.paused:
                self.why = "未常駐"
                return False
            if not cfg.get("pet.grab") or not cfg.get("ui.mouse"):
                self.why = "設定已關"
                return False
            try:
                from . import term_input
                term_input.enable_vt_input()
                sys.stdout.write(MOUSE_ON)
                sys.stdout.flush()
            except Exception as e:
                self.why = "失敗 " + type(e).__name__
                return False
            self.why = "可抓"
            self.mouse_on = True
            if not self.hinted:
                self.hinted = True
                self.say("用滑鼠按住我，往上拉！", 6.0)
            return True

    def input_end(self) -> None:
        with self.lock:
            if not self.mouse_on:
                return
            self.mouse_on = False
            self.why = "等輸入時才可抓"
            self._leave_play()
            try:
                from . import term_input
                sys.stdout.write(MOUSE_OFF)
                sys.stdout.flush()
                term_input.restore_input()
                time.sleep(0.03)
                import msvcrt
                while msvcrt.kbhit():                               # 滑鼠關掉前還在路上的序列，別讓它變成亂碼
                    msvcrt.getwch()
            except Exception:
                pass


def _cursor_row() -> int | None:
    """目前游標在視窗中的列（0 起算）；取不到回傳 None。"""
    try:
        import ctypes
        from ctypes import wintypes

        class _CSBI(ctypes.Structure):
            _fields_ = [("size", wintypes._COORD), ("cur", wintypes._COORD), ("attr", wintypes.WORD),
                        ("win", wintypes.SMALL_RECT), ("maxsize", wintypes._COORD)]
        info = _CSBI()
        k = ctypes.windll.kernel32
        if not k.GetConsoleScreenBufferInfo(k.GetStdHandle(-11), ctypes.byref(info)):
            return None
        return info.cur.Y - info.win.Top
    except Exception:
        return None


STRIP = Strip()
REPL_ACTIVE = False


def start() -> bool:
    return STRIP.start()


def stop() -> None:
    STRIP.stop()


def pause() -> None:
    STRIP.pause()


def resume() -> None:
    STRIP.resume()


def notify(kind: str) -> None:
    if STRIP.running:
        STRIP.notify(kind)


def poke() -> None:
    if STRIP.running:
        STRIP.poke()


def mouse(b: int, x: int, y: int, pressed: bool) -> None:
    if STRIP.running:
        STRIP.mouse(b, x, y, pressed)


def input_begin() -> bool:
    return STRIP.input_begin() if STRIP.running else False


def input_end() -> None:
    if STRIP.running or STRIP.mouse_on:
        STRIP.input_end()


__all__ = ["Strip", "STRIP", "start", "stop", "pause", "resume", "notify", "poke", "mouse", "input_begin", "input_end",
           "read_console", "canvas_from_cells"]
