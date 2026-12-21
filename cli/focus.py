"""/focus：專注鐘（番茄鐘）。專注一段、休息一段，終端機裡有大字倒數、進度條和小寵物陪你。

這只是「你自己的計時器」：它不會碰 Cool English 網站，也不會幫你累積網站上的學習時數；
記錄只存在本機（focus_log.json），用來算今天專注了多久、連續幾天達標。
"""
from __future__ import annotations
import json
import random
import shutil
import sys
import time
from datetime import date, datetime, timedelta

from . import settings as cfg
from . import term_input as ti
from .fullscreen import fullscreen
from .paths import _BASE, _atomic_write
from .story_canvas import Canvas, width, wrap, CY, GR, YE, WH, GY, DK, RD, MG, fg

LOG = _BASE / "focus_log.json"
MAX_LOG = 2000
MIN_LOG_SECONDS = 60                       # 專注不到 1 分鐘就中止的不記
DIGITS = {
    "0": ("###", "#.#", "#.#", "#.#", "###"), "1": (".#.", "##.", ".#.", ".#.", "###"),
    "2": ("###", "..#", "###", "#..", "###"), "3": ("###", "..#", "###", "..#", "###"),
    "4": ("#.#", "#.#", "###", "..#", "..#"), "5": ("###", "#..", "###", "..#", "###"),
    "6": ("###", "#..", "###", "#.#", "###"), "7": ("###", "..#", "..#", "..#", "..#"),
    "8": ("###", "#.#", "###", "#.#", "###"), "9": ("###", "#.#", "###", "..#", "###"),
    ":": (".", "#", ".", "#", "."),
}
PHASES = {"work": ("專注", CY), "rest": ("休息", GR), "long": ("長休息", GR)}
REST_TIPS = ["站起來伸展一下肩膀和脖子", "喝杯水", "看看遠方 20 秒，讓眼睛放鬆", "深呼吸三次", "把剛剛學的內容用自己的話說一遍"]
WEEKDAY = "一二三四五六日"


# ───────────────────────────── 記錄 ─────────────────────────────
def load_log() -> list[dict]:
    try:
        data = json.loads(LOG.read_text(encoding="utf-8"))
        return [e for e in data if isinstance(e, dict) and isinstance(e.get("minutes"), (int, float)) and isinstance(e.get("ts"), str)]
    except Exception:
        return []


def add_log(seconds: float, done: bool, now: datetime | None = None) -> None:
    """記一筆專注（不滿 1 分鐘的不記）。"""
    if seconds < MIN_LOG_SECONDS:
        return
    now = now or datetime.now()
    data = load_log()
    data.append({"ts": now.isoformat(timespec="seconds"), "minutes": round(seconds / 60, 1), "done": bool(done)})
    try:
        _atomic_write(LOG, json.dumps(data[-MAX_LOG:], ensure_ascii=False, indent=1))
    except Exception:
        pass


def per_day(entries: list[dict]) -> dict[date, float]:
    out: dict[date, float] = {}
    for e in entries:
        try:
            d = datetime.fromisoformat(e["ts"]).date()
        except ValueError:
            continue
        out[d] = out.get(d, 0.0) + float(e["minutes"])
    return out


def today_minutes(entries: list[dict] | None = None, today: date | None = None) -> float:
    return per_day(load_log() if entries is None else entries).get(today or date.today(), 0.0)


def streak(days: dict[date, float], goal: int, today: date | None = None) -> int:
    """連續幾天達標（goal=0 就算「有專注」）。今天還沒達標不算斷，從昨天往回數。"""
    today = today or date.today()
    need = max(goal, 1)
    d = today if days.get(today, 0) >= need else today - timedelta(days=1)
    n = 0
    while days.get(d, 0) >= need:
        n += 1
        d -= timedelta(days=1)
    return n


def stats_text(w: int = 80, entries: list[dict] | None = None, today: date | None = None) -> str:
    entries = load_log() if entries is None else entries
    today = today or date.today()
    days = per_day(entries)
    goal = int(cfg.get("study.day_goal"))
    last7 = [today - timedelta(days=i) for i in range(6, -1, -1)]
    top = max([goal, *(days.get(d, 0) for d in last7), 1])
    barw = max(10, min(32, w - 34))
    lines = [f"{CY}\033[1m專注統計{chr(27)}[0m　{GY}（只記本機的 /focus 計時，不是網站上的學習時數）\033[0m", ""]
    for d in last7:
        m = days.get(d, 0)
        n = round(m / top * barw)
        col = GR if goal and m >= goal else CY if m else DK
        mark = "←今天" if d == today else ""
        goalpos = round(goal / top * barw) if goal else -1
        bar = "".join(("█" if i < n else "░") if i != goalpos - 1 else (col + "┃" if i < n else DK + "┃") for i in range(barw))
        lines.append(f"  {d.month:>2}/{d.day:<2} 週{WEEKDAY[d.weekday()]}  {col}{bar}\033[0m {m:5.0f} 分 {GY}{mark}\033[0m")
    total = sum(days.values())
    done = sum(1 for e in entries if e.get("done"))
    best_d, best_m = (max(days.items(), key=lambda kv: kv[1]) if days else (None, 0))
    lines += ["", f"  今天　{days.get(today, 0):.0f} / {goal} 分鐘" + ("　" + GR + "已達標 ✓\033[0m" if goal and days.get(today, 0) >= goal else ""),
              f"  連續　{streak(days, goal, today)} 天" + (f"達標（每天 {goal} 分鐘）" if goal else "有專注"),
              f"  累計　{total / 60:.1f} 小時，{done} 個完整的專注段" + (f"，最多的一天是 {best_d.month}/{best_d.day}（{best_m:.0f} 分）" if best_d else ""),
              f"  {GY}目標在 /set → 學習 → 學習目標；開始專注：/focus\033[0m"]
    return "\n".join(lines)


# ───────────────────────────── 計時器 ─────────────────────────────
class Session:
    """純邏輯的專注／休息輪替（不碰終端機，方便測試）。"""

    def __init__(self, work: int, rest: int, long_rest: int, rounds: int, auto_next: bool = True) -> None:
        self.work, self.rest, self.long_rest, self.rounds, self.auto_next = work, rest, long_rest, max(1, rounds), auto_next
        self.round = 1
        self.paused = False
        self.waiting = False            # 階段結束後等你按空白鍵
        self.events: list[str] = []
        self.logged = 0.0               # 這次整個專注裡累計記下的秒數
        self._set("work")

    def _set(self, phase: str) -> None:
        self.phase = phase
        self.total = float({"work": self.work, "rest": self.rest, "long": self.long_rest}[phase] * 60)
        self.remaining = self.total

    @property
    def worked(self) -> float:
        """目前這一段專注已經過的秒數（休息階段為 0）。"""
        return self.total - self.remaining if self.phase == "work" else 0.0

    def _finish_work(self, done: bool) -> None:
        secs = self.worked
        if secs >= MIN_LOG_SECONDS:
            add_log(secs, done)
            self.logged += secs

    def advance(self) -> None:
        """換到下一階段（時間到或按 S 跳過）。"""
        if self.phase == "work":
            self._finish_work(self.remaining <= 0)
            self._set("long" if self.round % self.rounds == 0 else "rest")
        else:
            self.round += 1
            self._set("work")
        self.waiting = not self.auto_next

    def tick(self, dt: float) -> None:
        if self.paused or self.waiting or dt <= 0:
            return
        self.remaining -= dt
        if self.remaining <= 0:
            self.remaining = 0.0
            ended = self.phase
            self.events.append(ended)
            self.advance()

    def close(self) -> None:
        """離開時：專注到一半的那一段也記下來。"""
        if self.phase == "work":
            self._finish_work(False)


def digit_canvas(text: str, scale: int, style: str) -> Canvas:
    """大字：每個像素 2 欄 × 1 列，再乘以 scale。"""
    cols = [DIGITS[ch] for ch in text]
    px_w = sum(len(g[0]) for g in cols) + len(cols) - 1
    c = Canvas(px_w * 2 * scale, 5 * scale)
    x = 0
    for g in cols:
        for r, row in enumerate(g):
            for k, ch in enumerate(row):
                if ch == "#":
                    for dy in range(scale):
                        c.put((x + k) * 2 * scale, r * scale + dy, "█" * (2 * scale), style)
        x += len(g[0]) + 1
    return c


def pick_scale(w: int, h: int) -> int:
    for s in (3, 2, 1):
        if 17 * 2 * s <= w - 4 and 5 * s <= h - 13:
            return s
    return 0


def mmss(seconds: float) -> str:
    s = max(0, int(seconds + 0.999))
    return f"{s // 60:02d}:{s % 60:02d}" if s < 6000 else f"{s // 3600}:{s % 3600 // 60:02d}"


def render(w: int, h: int, s: Session, t: float, today_min: float, tip: str = "") -> Canvas:
    from .pet import make_sprite, palette_for
    c = Canvas(w, h)
    label, col = PHASES[s.phase]
    style = fg(255, 200, 80) if s.paused else col
    c.center(0, f"{label}　第 {s.round} 輪", "\033[1m" + style)
    dots = "".join(("●" if i < (s.round - 1) % s.rounds else "◉" if i == (s.round - 1) % s.rounds and s.phase == "work" else "○") + " " for i in range(s.rounds))
    c.center(1, dots.strip(), GY)
    scale = pick_scale(w, h)
    y = 3
    if scale:
        big = digit_canvas(mmss(s.remaining), scale, "\033[1m" + style)
        c.blit(big, (w - big.w) // 2, y)
        y += big.h + 1
    else:
        c.center(y, mmss(s.remaining), "\033[1m" + style)
        y += 2
    bar_w = min(w - 8, 60)
    ratio = 1 - s.remaining / s.total if s.total else 1
    n = int(ratio * bar_w)
    bx = (w - bar_w) // 2
    for i in range(bar_w):
        c.put(bx + i, y, "█" if i < n else "░", style if i < n else DK)
    y += 1
    state = "已暫停" if s.paused else "按空白鍵開始" if s.waiting else f"已過 {mmss(s.total - s.remaining)} / {mmss(s.total)}"
    c.center(y, state, GY)
    y += 2
    goal = int(cfg.get("study.day_goal"))
    if goal:
        c.center(y, f"今天已專注 {today_min:.0f} / {goal} 分鐘" + ("　已達標 ✓" if today_min >= goal else ""), GR if today_min >= goal else WH)
        y += 1
    else:
        c.center(y, f"今天已專注 {today_min:.0f} 分鐘", WH)
        y += 1
    if tip and h - y >= 4:
        for k, part in enumerate(wrap(tip, min(w - 8, 70))[:2]):
            c.center(y + 1 + k, part, GY)
    if cfg.get("focus.pet") and w >= 50 and h >= 22:
        state_name = "sit" if s.phase == "work" and not s.paused else "sleep" if s.paused else "walk" if s.waiting else "idle"
        face = "blink" if int(t * 1.5) % 9 == 0 else "c"
        art = make_sprite(state_name if state_name != "walk" else "idle", "happy" if s.waiting else face, 1, t)
        c.pixels(w - 17, h - 8, art, palette_for(cfg.get("pet.color")))
    keys = "空白 暫停 · S 跳過這一段 · R 重來這一段 · Q 結束並記錄" if w >= 60 else "空白 暫停 · S 跳過 · Q 結束"
    c.center(h - 1, keys, "\033[2m")
    return c


def _size() -> tuple[int, int]:
    z = shutil.get_terminal_size((80, 24))
    return z.columns - 1, z.lines


def summary(s: Session) -> str:
    mins = s.logged / 60
    t = today_minutes()
    return (f"這次專注 {mins:.0f} 分鐘" if mins >= 1 else "這次不到 1 分鐘，沒有記錄") + f"；今天累計 {t:.0f} 分鐘。" + (f"（{int(cfg.get('study.day_goal'))} 分鐘的每日目標" + ("已達成 ✓）" if t >= cfg.get("study.day_goal") else f"還差 {cfg.get('study.day_goal') - t:.0f} 分）") if cfg.get("study.day_goal") else "")


@fullscreen
def run_session(work: int, rest: int) -> bool:
    out = sys.stdout
    s = Session(work, rest, int(cfg.get("focus.long_rest")), int(cfg.get("focus.rounds")), bool(cfg.get("focus.auto_next")))
    w, h = _size()
    if not out.isatty() or w < 30 or h < 10:
        print("專注鐘需要在終端機裡跑（至少 31×10）。")
        return True
    ti.enable_vt_input()
    out.write("\033[?1049h\033[?25l\033[2J")
    last = time.monotonic()
    t0 = last
    tip, quit_ = random.choice(["專注時把手機放遠一點", "一次只做一件事", "寫下一個這一段想完成的小目標"]), False
    base_today = today_minutes()
    try:
        while not quit_:
            now = time.monotonic()
            s.tick(now - last)
            last = now
            for ended in s.events:
                if cfg.get("focus.bell"):
                    out.write("\a")
                tip = random.choice(REST_TIPS) if ended == "work" else random.choice(["回到專注：先從最簡單的一步開始", "上一段休息得夠嗎？深呼吸，再開始"])
            s.events.clear()
            nw, nh = _size()
            if (nw, nh) != (w, h):
                w, h = nw, nh
                out.write("\033[2J")
            shown = base_today + s.logged / 60 + s.worked / 60
            out.write("\033[H" + "\n".join(render(w, h, s, now - t0, shown, tip).lines()))
            out.flush()
            time.sleep(0.1)
            for ev in ti.read_events():
                if ev[0] == "char":
                    ch = ev[1].lower()
                    if ch in ("q", "\x03"):
                        quit_ = True
                    elif ch == " ":
                        if s.waiting:
                            s.waiting = False
                        else:
                            s.paused = not s.paused
                    elif ch == "s":
                        s.advance()
                    elif ch == "r":
                        s.remaining = s.total
                elif ev == ("key", "esc"):
                    quit_ = True
    except KeyboardInterrupt:
        pass
    finally:
        s.close()
        out.write("\033[0m\033[?25h\033[?1049l")
        out.flush()
        ti.restore_input()
    print(summary(s))
    return True


def run_focus(args: list[str]) -> bool:
    """/focus［專注分鐘［休息分鐘］］｜/focus stats"""
    if args and args[0].lower() in ("stats", "stat", "log", "統計"):
        print(stats_text(max(40, shutil.get_terminal_size((80, 24)).columns - 1)))
        return True
    nums = []
    for a in args:
        if not a.isdigit() or not (1 <= int(a) <= 240):
            print(f"用法：/focus［專注分鐘［休息分鐘］］　或　/focus stats（分鐘要是 1～240 的整數，不認得「{a}」）")
            return False
        nums.append(int(a))
    if len(nums) > 2:
        print("用法：/focus［專注分鐘［休息分鐘］］")
        return False
    return run_session(nums[0] if nums else int(cfg.get("focus.work")), nums[1] if len(nums) > 1 else int(cfg.get("focus.rest")))


__all__ = ["run_focus", "Session", "stats_text", "load_log", "add_log"]
