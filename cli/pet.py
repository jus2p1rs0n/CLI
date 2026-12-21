"""CLI 小寵物「Bit」：會在 /story 播到一半時跑進來，也可以用 /pet 專心玩。

滑鼠：左鍵按住牠可以抓起來拖著走，放開時依甩的速度丟出去（會落地、撞牆反彈）；
點一下牠是摸摸；點空地牠會跑過去。REPL 裡只有跑過一小段的陪伴動畫（不抓滑鼠，免得影響選取文字）。
"""
from __future__ import annotations
import json
import os
import random
import shutil
import sys
import time

from .story_canvas import Canvas, CY, GR, YE, RD, MG, WH, GY, DK
from . import term_input as ti
from . import settings as cfg
from .fullscreen import fullscreen

W, H = 14, 6                  # 格子數；每格上下各一個像素，所以畫面是 14×12 像素
GRAV = 42.0                 # 列／秒²（終端機的一列比一欄高，所以數值比較大）
FACES = {"c": "( o.o )", "l": "(o.o  )", "r": "(  o.o)", "blink": "( -.- )", "happy": "( ^.^ )",
         "grab": "( O.O )", "dizzy": "( @.@ )", "sleep": "( -.- )"}
GREET = ["來啦～", "在學什麼？", "加油！", "嗨～", "我來陪你"]
CHEER = ["你好棒", "繼續！", "再一下下", "好厲害"]
FUR = "\033[1m\033[38;2;120;220;235m"


class Pet:
    def __init__(self, w: int, h: int, floor: int | None = None, auto: bool = True, here: bool = False) -> None:
        self.w, self.h = w, h
        self.floor = h - 3 if floor is None else floor      # 腳站的那一列
        self.auto = auto
        self.rng = random.Random()
        self.t = 0.0
        self.x = self.y = 0.0
        self.vx = self.vy = 0.0
        self.dir = 1
        self.state, self.st = "idle", 0.0
        self.dur = 2.0
        self.active = False
        self.leaving = False
        self.target = None
        self.grab = None                                    # (抓點偏移 x, y)
        self.press = None                                   # (按下位置, 時間)
        self.trail: list[tuple[float, float, float]] = []
        self.mouse_xy: tuple[int, int] | None = None
        self.said, self.said_until = "", 0.0
        self.arrived = 0.0
        self.stay = 50.0
        self.next_visit = self.t + self.rng.uniform(15, 35)
        if here:
            self.enter(from_edge=False)

    # ── 設定與狀態 ──
    def set_area(self, w: int, h: int, floor: int | None = None) -> None:
        self.w, self.h = w, h
        self.floor = h - 3 if floor is None else floor
        self.x = min(max(-W, self.x), max(0, w - W) + W)
        self.y = min(self.y, self.floor - H + 1)

    @property
    def stand_y(self) -> float:
        return float(self.floor - H + 1)

    def say(self, text: str, secs: float = 2.0) -> None:
        self.said, self.said_until = text, self.t + secs

    def enter(self, from_edge: bool = True) -> None:
        self.active, self.leaving = True, False
        if from_edge:
            self.dir = self.rng.choice((1, -1))
            self.x = -W - 1.0 if self.dir > 0 else self.w + 1.0
            self.state = "walk"
            self.dur = 99.0
        else:
            self.x, self.state, self.dur = self.w / 2 - W / 2, "idle", 1.5
        self.y, self.vx, self.vy, self.st = self.stand_y, 0.0, 0.0, 0.0
        self.arrived, self.stay = self.t, self.rng.uniform(35, 70)
        self.say(self.rng.choice(GREET), 2.5)

    def toggle(self) -> None:
        """C 鍵：不在就叫牠來，在就請牠離開。"""
        if self.active and not self.leaving:
            self.leaving = True
            self.say("掰掰～", 1.5)
        elif not self.active:
            self.enter()

    def hit(self, x: int, y: int) -> bool:
        return self.x - 1 <= x <= self.x + W and self.y - 1 <= y <= self.y + H

    def go(self, state: str, dur: float) -> None:
        self.state, self.st, self.dur = state, 0.0, dur

    # ── 滑鼠 ──
    def mouse(self, b: int, x: int, y: int, press: bool) -> None:
        if b & 64:                                          # 滾輪
            return
        btn, motion = b & 3, bool(b & 32)
        if motion and btn == 3:                             # 沒按鍵的移動：用來看向游標、叫醒
            self.mouse_xy = (x, y)
            if self.state == "sleep" and abs(x - (self.x + W / 2)) < 10:
                self.go("idle", 1.0)
                self.say("嗯？", 1.2)
            return
        if btn != 0:
            return
        if press and not motion:                            # 左鍵按下
            self.press = ((x, y), self.t)
            if self.active and self.hit(x, y):
                self.grab = (x - self.x, y - self.y)
                self.trail = [(self.t, self.x, self.y)]
                self.state, self.vx, self.vy = "grab", 0.0, 0.0
                self.say(self.rng.choice(("哇～", "放我下來！", "咦？")), 5.0)
            elif self.active and not self.leaving:
                self.target = max(0.0, min(self.w - W, x - W / 2))
                self.go("goto", 99.0)
        elif press and motion and self.grab:                # 拖曳
            self.x, self.y = x - self.grab[0], y - self.grab[1]
            self.x = max(-2.0, min(self.w - W + 2.0, self.x))
            self.y = max(0.0, min(self.stand_y, self.y))
            self.trail.append((self.t, self.x, self.y))
            self.trail = [p for p in self.trail if self.t - p[0] < 0.25]
        elif not press and self.grab:                       # 放開
            self.grab = None
            moved = self.press is None or abs(x - self.press[0][0]) + abs(y - self.press[0][1]) < 2
            if moved:                                       # 沒拖動 = 摸摸
                self.y = self.stand_y
                self.go("happy", 2.2)
                self.say(self.rng.choice(("呼嚕～", "好舒服", "嘿嘿")), 2.2)
            else:
                if len(self.trail) >= 2:
                    t0, x0, y0 = self.trail[0]
                    t1, x1, y1 = self.trail[-1]
                    dt = max(0.05, t1 - t0)
                    self.vx = max(-70.0, min(70.0, (x1 - x0) / dt))
                    self.vy = max(-45.0, min(45.0, (y1 - y0) / dt))
                self.go("air", 99.0)
                self.say("呀啊～", 1.5)
            self.trail = []

    # ── 每一幀 ──
    def update(self, dt: float) -> None:
        dt = min(dt, 0.2)
        self.t += dt
        self.st += dt
        if self.said and self.t > self.said_until:
            self.said = ""
        if not self.active:
            if self.auto and self.t >= self.next_visit:
                self.enter()
            return
        if self.state == "grab":
            return
        if self.state == "air" or self.y < self.stand_y - 0.01:
            self._fly(dt)
            return
        self.y = self.stand_y
        if self.auto and not self.leaving and self.t - self.arrived > self.stay and self.state in ("idle", "walk", "sit"):
            self.leaving = True
            self.say("我先走囉", 1.5)
        s = self.state
        if s == "walk":
            self.x += self.dir * (7.0 if not self.leaving else 11.0) * dt
            if self.leaving:
                self.dir = 1 if self.x > self.w / 2 else -1
                if self.x < -W - 1 or self.x > self.w + 1:
                    self.active, self.leaving = False, False
                    self.next_visit = self.t + self.rng.uniform(45, 90)
                    return
            elif self.x < 0 or self.x > self.w - W:
                self.dir = -self.dir
                self.x = max(0.0, min(self.w - W, self.x))
            if self.st > self.dur or (not self.leaving and self.dur < 90 and self.st > self.dur):
                self.go("idle", self.rng.uniform(1, 3))
            elif self.dur >= 90 and self.t - self.arrived > 6 and not self.leaving and 0 <= self.x <= self.w - W:
                self.go("idle", 1.0)                         # 進場走進畫面後就開始自由活動
        elif s == "goto" and self.target is not None:
            d = self.target - self.x
            self.dir = 1 if d > 0 else -1
            step = 15.0 * dt
            if abs(d) <= step:
                self.x, self.target = self.target, None
                self.go("happy", 1.2)
                self.say(self.rng.choice(CHEER), 1.5)
            else:
                self.x += self.dir * step
        elif self.leaving and s in ("idle", "sit", "sleep", "happy", "dizzy", "goto"):
            self.go("walk", 99.0)
            self.dir = 1 if self.x > self.w / 2 else -1
        elif s == "idle" and self.st > self.dur:
            r = self.rng.random()
            if r < 0.5:
                self.dir = self.rng.choice((1, -1))
                self.go("walk", self.rng.uniform(1.5, 4))
            elif r < 0.65:
                self.go("sit", self.rng.uniform(2, 4))
            elif r < 0.78:
                self.vx, self.vy = self.dir * 6.0, -12.0
                self.go("air", 99.0)
            elif r < 0.9:
                self.go("sleep", self.rng.uniform(5, 9))
                self.say("zZ", 3.0)
            else:
                self.go("idle", self.rng.uniform(1, 3))
        elif s in ("sit", "sleep", "happy", "dizzy") and self.st > self.dur:
            self.go("idle", self.rng.uniform(1, 2.5))

    def _fly(self, dt: float) -> None:
        self.state = "air"
        self.vy += GRAV * dt
        self.x += self.vx * dt
        self.y += self.vy * dt
        if self.x < 0 or self.x > self.w - W:                # 撞牆反彈（離場中的就讓牠出去）
            if not self.leaving or self.x > -1:
                self.x = max(0.0, min(self.w - W, self.x))
                self.vx = -self.vx * 0.6
        if self.y < 0:
            self.y, self.vy = 0.0, abs(self.vy) * 0.4
        if self.y >= self.stand_y:
            hard = self.vy > 14
            self.y, self.vx = self.stand_y, 0.0
            if self.vy > 9:                                   # 還有力氣就彈一下
                self.vy = -self.vy * 0.35
                return
            self.vy = 0.0
            if hard or self.st > 0.0 and self.said == "呀啊～":
                self.go("dizzy", 1.8)
                self.say("暈…", 1.8)
            else:
                self.go("idle", 1.0)

    # ── 畫出來 ──
    def face(self) -> str:
        s = self.state
        if s == "grab":
            return "grab"
        if s in ("happy", "dizzy"):
            return s
        if s == "sleep" or (self.t % 3.4) > 3.25:
            return "blink"
        if self.mouse_xy and s in ("idle", "walk", "sit"):
            mx = self.mouse_xy[0]
            return "l" if mx < self.x else "r" if mx > self.x + W else "c"
        if s in ("walk", "goto"):
            return "r" if self.dir > 0 else "l"
        return "c"

    def sprite(self) -> list[str]:
        return make_sprite(self.state, self.face(), self.dir, self.t)

    def draw(self, c: Canvas) -> None:
        if not self.active:
            return
        x, y = int(round(self.x)), int(round(self.y))
        c.pixels(x, y, self.sprite(), palette_for(cfg.get("pet.color")))
        cx = x + W // 2
        if self.state == "happy":
            for k in range(3):
                c.put(cx - 3 + k * 3, y - 1 - int((self.st * 3 + k) % 2), "♥", RD)
        elif self.state == "sleep":
            c.put(x + W - 1, y - int(self.t * 2) % 2, "z", GY)
            c.put(x + W + 1, y - 1 - int(self.t * 2) % 2, "Z", GY)
        elif self.state == "dizzy":
            for k in range(3):
                c.put(cx - 3 + (int(self.t * 6) + k * 2) % 7, y, "*", YE)
        elif self.state == "grab":
            c.put(cx, y - 1, "!", "\033[1m" + RD)
        if self.said:
            bx = max(0, min(c.w - 2 - 2 * len(self.said), cx - len(self.said)))
            by = y - 1 if y >= 1 else y + H
            c.put(bx, by, self.said, "\033[1m" + WH)


# ── 像素小寵物：由 pet_art 依品種（pet.species）程序式畫出，這裡只是舊介面的轉接 ──
def palette_for(color: str | None = None) -> dict:
    from . import pet_art
    return pet_art.palette(cfg.get("pet.species"), cfg.get("pet.color") if color is None else color)


def make_sprite(state: str, face: str, direction: int, t: float, size: str = "medium") -> list[str]:
    from . import pet_art
    return pet_art.render(cfg.get("pet.species"), state, face, direction, t, size)


# ─────────────────────────── 玩耍模式：/pet ───────────────────────────
def ambient_enabled() -> bool:
    return bool(cfg.get("pet.ambient"))


def set_ambient(on: bool) -> None:
    cfg.put("pet.ambient", on)


def _size() -> tuple[int, int]:
    s = shutil.get_terminal_size((80, 24))
    return s.columns - 1, s.lines


@fullscreen
def play() -> bool:
    out = sys.stdout
    w, h = _size()
    if not out.isatty() or w < 30 or h < 10:
        print("小寵物需要在終端機裡玩（至少 31×10）。")
        return True
    pet = Pet(w, h, here=True, auto=False)
    pet.stay = 1e9
    ti.enable_vt_input()
    out.write("\033[?1049h\033[?25l\033[2J" + ti.mouse_on())
    last, size, quit_ = time.monotonic(), (w, h), False
    try:
        while not quit_:
            w, h = _size()
            if (w, h) != size:
                size = (w, h)
                out.write("\033[2J")
            pet.set_area(w, h)
            c = Canvas(w, h)
            for x in range(0, w, 4):
                c.put(x, h - 2, "▔", DK)
            c.put(1, 0, "Bit 的遊樂場", CY)
            tip = "滑鼠：按住抓起來、拖動、放開丟出去 · 點牠摸摸 · 點空地叫牠過來 · Q 離開"
            c.put(1, 1, tip if len(tip) * 2 < w else "按住抓起來 · 點牠摸摸 · Q 離開", GY)
            pet.draw(c)
            out.write("\033[H" + "\n".join(c.lines()))
            out.flush()
            time.sleep(0.04)
            now = time.monotonic()
            pet.update(now - last)
            last = now
            for ev in ti.read_events():
                if ev[0] == "mouse":
                    pet.mouse(ev[1], ev[2], ev[3], ev[4])
                elif ev == ("char", "q") or ev == ("char", "Q") or ev == ("key", "esc") or ev == ("char", "\x03"):
                    quit_ = True
    except KeyboardInterrupt:
        pass
    finally:
        out.write(ti.MOUSE_OFF + "\033[0m\033[?25h\033[?1049l")
        out.flush()
        ti.restore_input()
    return True


_last_visit = time.monotonic()


def ambient_visit() -> None:
    """REPL 的陪伴：指令跑完後偶爾有小寵物從一邊跑到另一邊，跑完會把那一行清掉。"""
    global _last_visit
    out = sys.stdout
    if not out.isatty() or not ambient_enabled() or time.monotonic() - _last_visit < cfg.get("pet.gap"):
        return
    from . import pet_strip
    if pet_strip.STRIP.running:
        return                                   # 已經常駐了，不用再跑過去
    if random.random() > 0.5:
        return
    w, _ = _size()
    if w < 40:
        return
    _last_visit = time.monotonic()
    left = random.random() < 0.5
    frames = ("^.^", "^_^")
    try:
        out.write("\033[?25l")
        steps = w - 6
        for i in range(0, steps, 2):
            x = steps - i if left else i
            pal = palette_for(cfg.get("pet.color"))
            body = "\033[48;2;%d;%d;%dm\033[38;2;38;32;50m" % pal["B"]
            tail = "\033[48;2;%d;%d;%dm \033[0m" % pal["D"]
            cat = body + " " + frames[(i // 2) % 2] + " \033[0m"
            out.write("\r\033[K" + " " * x + (cat + tail if left else tail + cat))
            out.flush()
            time.sleep(0.03)
    except KeyboardInterrupt:
        pass
    finally:
        out.write("\r\033[K\033[?25h")
        out.flush()


def _pet_name() -> str:
    from . import pet_art
    return cfg.get("pet.name") or pet_art.default_name(cfg.get("pet.species"))


def _preview_sheet(color: bool) -> list[str]:
    """每個品種畫一隻（中等大小）排成一張圖，附名字。"""
    from . import pet_art
    per_row, cw, rh = 4, 18, 8
    order = pet_art.SPECIES_ORDER
    lines: list[str] = []
    for start in range(0, len(order), per_row):
        chunk = order[start:start + per_row]
        c = Canvas(cw * len(chunk), rh)
        for k, sp in enumerate(chunk):
            art = pet_art.render(sp, "idle", "c", 1, 0.1, "medium")
            c.pixels(k * cw + 2, 0, art, pet_art.palette(sp, "auto"))
            label = f"{pet_art.SPECIES[sp][0]}（{sp}）"
            c.put(k * cw + max(0, (cw - 2 - sum(2 if ord(ch) > 127 else 1 for ch in label)) // 2), 7, label, "\033[1m")
        lines += c.lines(color)
    return lines


def _species(args: list[str]) -> bool:
    """/pet species［品種］：不帶參數列出全部品種（含樣子），帶品種就換。"""
    from . import pet_art
    if not args:
        print("\n".join(_preview_sheet(sys.stdout.isatty())))
        print(f"目前是：{pet_art.SPECIES[cfg.get('pet.species')][0]}　名字：{_pet_name()}")
        print("換品種：/pet species 狗　（可用：" + "、".join(f"{v[0]}" for v in pet_art.SPECIES.values()) + "）")
        return True
    sp = pet_art.resolve(" ".join(args))
    if not sp:
        print(f"沒有「{' '.join(args)}」這個品種。可用：" + "、".join(f"{v[0]}（{k}）" for k, v in pet_art.SPECIES.items()))
        return False
    cfg.put("pet.species", sp)
    print(f"好，現在是{pet_art.SPECIES[sp][0]}，名字：{_pet_name()}" + ("" if cfg.get("pet.name") else "（品種預設名；/pet name 可以自己取）"))
    return True


def _name(args: list[str]) -> bool:
    """/pet name［名字｜random｜-］：看目前名字與建議、自己取名、隨機取、改回預設。"""
    import random as _r
    from . import pet_art
    sp = cfg.get("pet.species")
    pool = pet_art.SPECIES[sp][4]
    if not args:
        print(f"現在的名字：{_pet_name()}" + ("" if cfg.get("pet.name") else "（{}的預設名）".format(pet_art.SPECIES[sp][0])))
        print("這個品種的建議名字：" + "、".join(pool))
        print("自己取：/pet name 小白　　隨機：/pet name random　　改回預設：/pet name -")
        return True
    text = " ".join(args).strip()
    if text.lower() in ("random", "隨機"):
        text = _r.choice([n for n in pool if n != _pet_name()] or pool)
    from . import settings as st
    try:
        val = st.parse(st.ITEMS["pet.name"], text)
    except ValueError as e:
        print(f"名字：{e}")
        return False
    cfg.put("pet.name", val)
    print(f"好，牠叫「{_pet_name()}」" + ("（預設名）" if not val else ""))
    return True


def _setting(key: str, args: list[str]) -> bool:
    """/pet size｜grab｜eat［值］：快速改對應的設定。"""
    from . import settings as st
    it = st.ITEMS["pet." + key]
    if not args:
        print(f"{it.label}：{st.show(it)}　{it.desc}")
        return True
    try:
        val = st.parse(it, " ".join(args))
    except ValueError as e:
        print(f"{it.label}：{e}")
        return False
    st.put(it.key, val)
    print(f"{it.label}：{st.show(it)}" + ("（下次進 cool> 或調整視窗後生效）" if key == "size" else ""))
    return True


def _always(args: list[str]) -> bool:
    """/pet always［off］：常駐漫遊。在互動模式裡立刻生效；一次性指令只是記住設定。"""
    from . import pet_strip
    off = bool(args) and args[0].lower() in ("off", "stop", "no", "0")
    if args and not off and args[0].lower() not in ("on", "yes", "1"):
        print("用法：/pet always［on｜off］")
        return False
    if off:
        cfg.put("pet.always", False)
        pet_strip.stop()
        print("好，小寵物不再常駐了（/pet always 可以再請牠回來）。")
        return True
    cfg.put("pet.always", True)
    grab = bool(cfg.get("pet.grab") and cfg.get("ui.mouse"))
    tip = ("\n用滑鼠按住牠往上拉，過了分隔線牠就會被拉出來，可以甩、可以丟、還會吃字。"
           "（開了滑鼠抓取後，在 cool> 輸入時要選取文字請按住 Shift；不想要就 /pet grab off）") if grab else ""
    if not pet_strip.REPL_ACTIVE:
        print("好，已記住：之後進入互動模式 cool> 時，小寵物會常駐在最下面自己漫遊。（現在不是在 cool> 裡，所以沒有馬上出現）" + tip)
        return True
    if pet_strip.start():
        print(f"{_pet_name()} 來了，會一直待在最下面。/pet always off 請牠離開。" + tip)
        return True
    print("目前的視窗太小（至少 51×16）或不是終端機，常駐小寵物放不下；已記住設定，視窗夠大時進入 cool> 就會出現。")
    return True


def run_pet(args: list[str]) -> bool:
    """/pet、/pet on、/pet off、/pet status。"""
    if not args:
        return play()
    a = args[0].lower()
    if a == "always":
        return _always(args[1:])
    if a in ("species", "品種", "adopt"):
        return _species(args[1:])
    if a in ("name", "名字"):
        return _name(args[1:])
    if a in ("size", "grab", "eat"):
        return _setting(a, args[1:])
    if a in ("on", "off"):
        set_ambient(a == "on")
        if a == "off":
            cfg.put("pet.always", False)
            from . import pet_strip
            pet_strip.stop()
        print("好，小寵物會在指令之間偶爾跑過來。" if a == "on" else "好，小寵物不會自己跑出來了（/pet 仍可玩）。")
    elif a == "status":
        print("常駐漫遊：" + ("開" if cfg.get("pet.always") else "關") + "　偶爾路過：" + ("開" if ambient_enabled() else "關") + "（更多：/set）")
    else:
        print("用法：/pet［on｜off｜status］，/pet -h 看說明")
        return False
    return True


__all__ = ["Pet", "play", "ambient_visit", "run_pet", "ambient_enabled"]
