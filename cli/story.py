"""/story：終端機動畫版的製作紀錄（播放器）。

版面跟著終端機大小走：寬視窗把說明放右邊，窄視窗放下面；放不下的說明自動分頁。
預設自動播放，按左右鍵後改成手動翻頁（按空白或 A 回到自動）。章節內容在 story_scenes.py。
"""
from __future__ import annotations
import os
import shutil
import sys
import time

from .story_canvas import Canvas, width, wrap, CY, GR, YE, WH, GY, DK
from .story_scenes import grad
from .story_extras import ORDER as CHAPTERS, ticker, owl, dissolve, menu

from . import term_input as ti
from .fullscreen import fullscreen
from . import settings as cfg
from .pet import Pet
from .story_brand import header_rows, big_word, badge, highlight, BIG_WIDTH

OWL_ROWS = 7                # 寬版面右下角留給吉祥物的列數

MIN_COLS, MIN_ROWS = 50, 18
HOLD = 3.0                  # 動畫與說明都播完後再停一下


def layout(w: int, h: int) -> dict:
    """依畫布大小切版面。回傳舞台與說明欄的位置。"""
    top = header_rows(w, h)
    body = h - top - 2                              # 上面是標題、下 2 列是進度與按鍵
    if w >= 104:
        pw = max(34, min(54, int(w * 0.34)))
        return {"wide": True, "stage": (0, top, w - pw - 3, body),
                "panel": (w - pw, top, pw, body)}
    ph = max(4, min(12, int(body * 0.3)))
    return {"wide": False, "stage": (0, top, w, body - ph - 1),
            "panel": (1, top + body - ph, w - 2, ph)}


def page_seconds() -> float:
    return float(cfg.get("story.page"))


def has_owl(lay: dict) -> bool:
    return lay["wide"] and lay["panel"][3] >= 22 and bool(cfg.get("story.owl"))


def panel_room(lay: dict) -> tuple[int, int]:
    """說明文字可用的寬與列數（寬版面扣掉小標題 3 列，再留 1 列放頁碼）。"""
    _, _, pw, ph = lay["panel"]
    return pw, max(2, ph - (3 if lay["wide"] else 0) - 1 - (OWL_ROWS if has_owl(lay) else 0))


def pages(facts: list[str], w: int, h: int) -> list[list[str]]:
    """把說明段落排成數頁；同一段盡量不拆開。"""
    out: list[list[str]] = [[]]
    for para in facts:
        lines = wrap(para, max(10, w - 2))
        block = ["• " + lines[0]] + ["  " + x for x in lines[1:]]
        cur = out[-1]
        if cur and len(cur) + 1 + len(block) > h:
            out.append([])
            cur = out[-1]
        if cur:
            cur.append("")
        for ln in block:
            if len(cur) >= h:
                out.append([])
                cur = out[-1]
            cur.append(ln)
    return out


def duration(index: int, w: int, h: int) -> float:
    _, _, secs, facts = CHAPTERS[index]
    return max(secs, len(pages(facts, *panel_room(layout(w, h)))) * page_seconds()) + HOLD


def render(index: int, t: float, w: int, h: int, auto: bool = True, paused: bool = False,
           menu_at: int | None = None) -> Canvas:
    title, stage, secs, facts = CHAPTERS[index]
    n = len(CHAPTERS)
    c = Canvas(w, h)
    lay = layout(w, h)

    # 標題列
    top_rows = header_rows(w, h)
    mode = "暫停" if paused else "自動播放 ▶" if auto else "手動翻頁"
    mode_style = YE if paused or not auto else GR
    if top_rows > 2:
        big_word(c, 1, 0, t)
        x = BIG_WIDTH + 3
        c.put(x, 1, f"{index + 1}/{n}  {title}", WH)
        c.put(x, 3, "cool.py × 學習工作台", GY)
        c.put(x, 4, "把時間留給英文", GY)
    else:
        x = badge(c, 1, 0, t) + 2
        c.put(x, 0, f"{index + 1}/{n}  {title}", WH)
    c.put(w - width(mode) - 2, 0, mode, mode_style)
    if cfg.get("story.ticker"):
        ticker(c, top_rows - 1, t + index * 7)
    else:
        for i in range(w):
            c.put(i, top_rows - 1, "─", DK)

    # 舞台
    sx, sy, sw, sh = lay["stage"]
    inner = Canvas(sw, sh)
    stage(inner, t)
    c.blit(inner, sx, sy)

    # 說明欄
    px, py, pw, ph = lay["panel"]
    if lay["wide"]:
        for j in range(ph):
            c.put(px - 2, py + j, "│", DK)
        c.put(px, py, title, CY)
        c.put(px, py + 1, "━" * min(pw - 1, width(title) + 6), grad(index / n))
    else:
        for i in range(w):
            c.put(i, py - 1, "┄", DK)
    top = py + (3 if lay["wide"] else 0)
    all_pages = pages(facts, *panel_room(lay))
    turn = int(t / page_seconds())
    page = turn % len(all_pages) if not auto else min(len(all_pages) - 1, turn)
    budget = int((t - turn * page_seconds() if len(all_pages) > 1 and (not auto or turn < len(all_pages)) else t) * 60)
    for j, line in enumerate(all_pages[page]):
        if budget <= 0:
            break
        c.put(px, top + j, line[:budget], WH if line.startswith("•") else "")
        budget -= len(line)
    if len(all_pages) > 1:
        c.put(px + pw - 8, py + ph - 1 - (OWL_ROWS if has_owl(lay) else 0), f"{page + 1}/{len(all_pages)} 頁", GY)
    if has_owl(lay):
        owl(c, px, py + ph - OWL_ROWS + 1, pw, t, index)
    highlight(c, top_rows - 1 if top_rows == 2 else 0, h)
    dissolve(c, t, top_rows, h - 2, index)

    # 進度與按鍵
    done = min(1.0, t / duration(index, w, h))
    barw = w - 2
    for i in range(barw):
        filled = i / barw * n < index + done
        mark = int((i + 1) * n / barw) != int(i * n / barw)
        c.put(1 + i, h - 2, "┃" if mark and i < barw - 1 else "━" if filled else "─",
              grad(i / barw * 0.8) if filled else DK)
    keys = "←→ 翻頁(轉手動) · 空白 暫停/繼續 · A 自動 · M 目錄 · C 寵物 · R 重播 · 1 從頭 · Q 離開"
    if width(keys) > w - 2:
        keys = "←→翻頁 空白暫停 A自動 M目錄 C寵物 Q離開"
    c.center(h - 1, keys, GY)
    if menu_at is not None:
        menu(c, CHAPTERS, menu_at)
        highlight(c, top_rows, h - 2)
    return c


class Player:
    """播放狀態機：和畫面、鍵盤分開，方便測試。"""

    def __init__(self, chapter: int = 1) -> None:
        self.index = min(len(CHAPTERS), max(1, chapter)) - 1
        self.auto, self.paused, self.t, self.quit = bool(cfg.get("story.auto")), False, 0.0, False
        self.menu: int | None = None                # 目錄開著時的游標位置

    def go(self, index: int) -> None:
        self.index, self.t, self.paused = index % len(CHAPTERS), 0.0, False

    def key(self, k: str, rows: int = 8) -> None:
        if self.menu is not None:                   # 目錄開著：方向鍵移動游標，動畫暫停
            step = {"prev": -rows, "next": rows, "up": -1, "down": 1}.get(k)
            if step is not None:
                self.menu = (self.menu + step) % len(CHAPTERS)
            elif k == "enter":
                self.go(self.menu)
                self.menu = None
            elif k in ("menu", "esc"):
                self.menu = None
            elif k == "quit":
                self.quit = True
            return
        if k == "menu":
            self.menu = self.index
            return
        k = {"enter": "next", "esc": "quit", "down": "next", "up": "prev"}.get(k, k)
        if k == "quit":
            self.quit = True
        elif k in ("next", "prev"):                 # 一按左右鍵就改成手動
            self.auto = False
            self.go(self.index + (1 if k == "next" else -1))
        elif k == "pause":
            if not self.auto:
                self.auto, self.paused = True, False
            else:
                self.paused = not self.paused
        elif k == "auto":
            self.auto, self.paused = True, False
        elif k == "again":
            self.go(self.index)
        elif k == "home":
            self.auto = True
            self.go(0)

    def tick(self, dt: float, w: int, h: int) -> None:
        if self.paused or self.menu is not None:
            return
        self.t += dt * float(cfg.get("story.speed"))
        # 最後一章停住，不自動關掉
        if self.auto and self.index + 1 < len(CHAPTERS) and self.t > duration(self.index, w, h):
            self.go(self.index + 1)
        elif self.auto and self.index + 1 == len(CHAPTERS) and cfg.get("story.loop") and self.t > duration(self.index, w, h):
            self.go(0)


_CHARS = {"q": "quit", "\x03": "quit", " ": "pause", "\r": "enter", "n": "next", "m": "menu",
          "p": "prev", "r": "again", "a": "auto", "1": "home", "c": "pet"}


def _events() -> list:
    """把輸入事件轉成播放器的按鍵名稱，滑鼠事件原樣保留。"""
    out = []
    for ev in ti.read_events():
        if ev[0] == "key":
            out.append(ev[1])
        elif ev[0] == "char":
            k = _CHARS.get(ev[1].lower())
            if k:
                out.append(k)
        else:
            out.append(ev)
    return out


def menu_rows(w: int) -> int:
    cols = max(1, min(4, (w - 4) // 22))
    return (len(CHAPTERS) + cols - 1) // cols


def _size() -> tuple[int, int]:
    s = shutil.get_terminal_size((80, 24))
    return s.columns - 1, s.lines               # 最後一欄留空，避免自動換行把畫面推走


def _print_text(start: int, color: bool, w: int) -> None:
    """不能播動畫時：每章印舞台最後畫面和全部說明。"""
    for i, (title, stage, secs, facts) in enumerate(CHAPTERS[start:], start):
        c = Canvas(w, 20)
        stage(c, secs)
        lines = [x.rstrip() for x in c.lines(color)]
        while lines and not lines[-1]:
            lines.pop()
        print(f"\n=== {i + 1}. {title} ===")
        print("\n".join(lines))
        for para in facts:
            print("\n".join(wrap("• " + para, w - 2)))


@fullscreen
def show_story(chapter: int = 1) -> bool:
    out = sys.stdout
    player = Player(chapter)
    w, h = _size()
    if not out.isatty():
        if hasattr(out, "reconfigure"):
            out.reconfigure(encoding="utf-8")           # 導向檔案時 Windows 預設是 cp950，裝不下點陣字元
        _print_text(player.index, False, 76)
        return True
    if w < MIN_COLS or h < MIN_ROWS:
        print(f"視窗至少要 {MIN_COLS + 1}×{MIN_ROWS} 才能播動畫（目前 {w + 1}×{h}），改印文字版。")
        _print_text(player.index, True, max(40, w))
        return True

    pet = Pet(w, h, auto=bool(cfg.get("pet.story")))
    ti.enable_vt_input()
    out.write("\033[?1049h\033[?25l\033[2J" + ti.mouse_on())   # 替代畫面：播完原本的內容還在
    last, size = time.monotonic(), (w, h)
    try:
        while not player.quit:
            w, h = _size()
            if (w, h) != size:                          # 視窗被拉動：清掉重畫
                size = (w, h)
                out.write("\033[2J")
            if w < MIN_COLS or h < MIN_ROWS:
                out.write(f"\033[H\033[2J視窗太小（{w + 1}×{h}），請拉大到 {MIN_COLS + 1}×{MIN_ROWS}，或按 Q 離開")
            else:
                pet.set_area(w, h)
                canvas = render(player.index, player.t, w, h, player.auto, player.paused, player.menu)
                pet.draw(canvas)
                out.write("\033[H" + "\n".join(canvas.lines()))
            out.flush()
            time.sleep(0.05)
            now = time.monotonic()
            player.tick(now - last, max(w, MIN_COLS), max(h, MIN_ROWS))
            pet.update(now - last)
            last = now
            for k in _events():
                if isinstance(k, tuple):
                    pet.mouse(k[1], k[2], k[3], k[4])
                elif k == "pet":
                    pet.toggle()
                else:
                    player.key(k, menu_rows(w))
    except KeyboardInterrupt:
        pass
    finally:
        out.write(ti.MOUSE_OFF + "\033[0m\033[?25h\033[?1049l")
        out.flush()
        ti.restore_input()
    return True


__all__ = ["show_story", "Player", "render", "CHAPTERS"]
