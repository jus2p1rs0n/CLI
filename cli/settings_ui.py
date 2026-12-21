"""/set 的畫面：設定樹。↑↓ 選擇，←→ 調整（分類則收合／展開），改了立刻存檔。"""
from __future__ import annotations
import shutil
import sys
import time

from . import settings as st
from . import term_input as ti
from .fullscreen import fullscreen
from .story_canvas import Canvas, width, wrap, CY, GR, YE, WH, DK, RD, MG, bg
from .story_scenes import grad
from .logo import ART
from .pet import make_sprite, palette_for

HILITE = bg(55, 100, 125) + "\033[1m" + WH
VALUE_COL = 36                      # 值的起始欄


def visible(collapsed: set) -> list[tuple[int, object, str]]:
    """攤平成目前看得到的列：(深度, 節點或設定項, 樹狀前綴)。"""
    rows: list[tuple[int, object, str]] = []

    def go(children, depth: int, guide: str) -> None:
        for k, n in enumerate(children):
            last = k == len(children) - 1
            rows.append((depth, n, guide + ("" if depth == 0 else ("└─ " if last else "├─ "))))
            if isinstance(n, st.Node) and id(n) not in collapsed:
                go(n.children, depth + 1, guide + ("" if depth == 0 else ("   " if last else "│  ")))

    go(st.TREE, 0, "")
    return rows


def window(n_rows: int, focus: int, shown: int) -> int:
    return max(0, min(focus - shown // 2, n_rows - shown))


def header_rows(w: int, h: int) -> int:
    return len(ART) + 1 if h >= 22 and w >= 60 else 0


def render(w: int, h: int, cursor, t: float, collapsed: set | None = None, note: str = "", entry: str | None = None) -> Canvas:
    collapsed = collapsed or set()
    c = Canvas(w, h)
    top = header_rows(w, h)
    for i, line in enumerate(ART if top else []):
        for j, ch in enumerate(line):
            if ch != " ":
                c.put(1 + j, i, ch, grad(j / 45 + i * 0.03 - t * 0.2))
    rows = visible(collapsed)
    objs = [r[1] for r in rows]
    cur = cursor if any(cursor is o for o in objs) else objs[0]
    focus = next(i for i, o in enumerate(objs) if o is cur)
    wide = w >= 110
    lw = min(w - 2, 74) if wide else w - 2
    shown = max(3, h - top - 3)
    first = window(len(rows), focus, shown)
    y = top
    for depth, node, prefix in rows[first:first + shown]:
        on = node is cur
        if on:
            c.put(0, y, " " * (lw + 1), HILITE)
        style = HILITE if on else ""
        if isinstance(node, st.Node):
            mark = "▸" if id(node) in collapsed else "▾"
            c.put(1, y, prefix, DK if not on else style)
            c.put(1 + width(prefix), y, f"{mark} {node.title}", style if on else ("\033[1m" + (YE if depth == 0 else CY)))
            if id(node) in collapsed:
                c.put(lw - 8, y, f"{len(st.leaves(node))} 項", style if on else DK)
        else:
            v = st.get(node.key)
            c.put(1, y, prefix, DK if not on else style)
            c.put(1 + width(prefix), y, node.label, style)
            if node.kind == "text":
                txt = f"✎ {entry}▌" if (entry is not None and on) else f"✎ {st.show(node, v)}"
            else:
                txt = ("● 開" if v else "○ 關") if node.kind == "bool" else f"‹ {st.show(node, v)} ›"
            c.put(VALUE_COL, y, txt, style if on else (GR if (node.kind == "bool" and v) else CY if node.kind != "bool" else ""))
            if node.kind == "int" and node.hi > node.lo and lw >= 64:
                frac = (v - node.lo) / (node.hi - node.lo)
                c.put(VALUE_COL + 13, y, "█" * round(frac * 14) + "░" * (14 - round(frac * 14)), GR if on else DK)
            if v != node.default:
                c.put(lw - 4, y, "已改", style if on else MG)
        y += 1
    if first > 0:
        c.put(lw - 2, top, "▲", YE)
    if first + shown < len(rows):
        c.put(lw - 2, top + shown - 1, "▼", YE)
    # 說明與預覽
    detail: list[str] = []
    if isinstance(cur, st.Node):
        items = st.leaves(cur)
        detail = [cur.desc, f"包含 {len(items)} 項設定", f"其中 {sum(1 for i in items if st.get(i.key) != i.default)} 項已改", "",
                  "← 收合　→ 展開　Enter 切換", "r 把這個分類全部還原"]
    else:
        detail = [cur.desc, "", f"預設：{st.show(cur, cur.default)}", f"設定值：{cur.key}"]
        if cur.kind in ("int", "choice"):
            detail.append("範圍：" + (f"{cur.lo}～{cur.hi}{cur.unit}" if cur.kind == "int" else "、".join(l for _, l in cur.choices)))
        elif cur.kind == "text":
            detail.append(f"輸入文字（最多 {cur.hi} 個字）；Enter 確認、Esc 取消、- 清掉改回預設")
    if wide:
        px = lw + 3
        for j in range(top, h - 2):
            c.put(px - 2, j, "│", DK)
        c.put(px, top, cur.title if isinstance(cur, st.Node) else cur.label, "\033[1m" + CY)
        yy = top + 2
        for ln in detail:
            for part in (wrap(ln, w - px - 1) or [""]):
                c.put(px, yy, part, WH if ln is detail[0] else "")
                yy += 1
        pet_related = (isinstance(cur, st.Item) and cur.key.startswith("pet.")) or (isinstance(cur, st.Node) and "Bit" in cur.title)
        if pet_related and h - yy >= 8:
            c.pixels(px + 4, yy + 1, make_sprite("idle", "c" if int(t) % 4 else "blink", 1, t), palette_for(st.get("pet.color")))
    elif h - top >= 8:
        c.put(1, h - 3, (detail[0] if detail else "")[: (w - 3) // 2], "")
    if note:
        c.put(1, h - 2, note, YE)
    keys = "↑↓ 選擇 · ←→ 調整/收合 · 空白 Enter 切換 · R 還原 · Q 離開（改了就已存檔）"
    if width(keys) > w - 2:
        keys = "↑↓選擇 ←→調整 R還原 Q離開"
    c.center(h - 1, keys, "\033[2m")
    return c


@fullscreen
def edit() -> bool:
    out = sys.stdout
    s = shutil.get_terminal_size((80, 24))
    w, h = s.columns - 1, s.lines
    if not out.isatty() or w < 44 or h < 14:
        return list_all()
    collapsed: set = set()
    cursor = st.TREE[0]
    note, note_until, t0, quit_ = "", 0.0, time.monotonic(), False
    entry: str | None = None                                  # 文字設定正在輸入的內容
    ti.enable_vt_input()
    out.write("\033[?1049h\033[?25l\033[2J" + ti.mouse_on())
    try:
        while not quit_:
            s = shutil.get_terminal_size((80, 24))
            nw, nh = s.columns - 1, s.lines
            if (nw, nh) != (w, h):
                w, h = nw, nh
                out.write("\033[2J")
            now = time.monotonic()
            out.write("\033[H" + "\n".join(render(w, h, cursor, now - t0, collapsed, note if now < note_until else "", entry).lines()))
            out.flush()
            time.sleep(0.05)
            for ev in ti.read_events():
                rows = visible(collapsed)
                objs = [r[1] for r in rows]
                idx = next((i for i, o in enumerate(objs) if o is cursor), 0)
                changed_item, msg = None, ""
                if entry is not None:                          # 正在輸入文字：所有按鍵都歸輸入框
                    if ev[0] == "char":
                        ch = ev[1]
                        if ch in ("\r", "\n"):
                            try:
                                st.put(cursor.key, st.parse(cursor, entry))
                                msg = f"{cursor.label}：{st.show(cursor)}"
                            except ValueError as e:
                                msg = f"{cursor.label}：{e}"
                            entry = None
                        elif ch in ("\x08", "\x7f"):
                            entry = entry[:-1]
                        elif ch == "\x03":
                            entry = None
                        elif ch.isprintable() and len(entry) < cursor.hi:
                            entry += ch
                    elif ev == ("key", "esc"):
                        entry = None
                    if msg:
                        note, note_until = msg, now + 2.5
                    continue
                act = None                                   # "toggle" | "left" | "right" | "reset"
                if ev[0] == "key":
                    k = ev[1]
                    if k == "up":
                        cursor = objs[(idx - 1) % len(objs)]
                    elif k == "down":
                        cursor = objs[(idx + 1) % len(objs)]
                    elif k == "prev":
                        act = "left"
                    elif k == "next":
                        act = "right"
                    elif k == "esc":
                        quit_ = True
                elif ev[0] == "char":
                    ch = ev[1].lower()
                    if ch in ("q", "\x03"):
                        quit_ = True
                    elif ch in (" ", "\r"):
                        act = "toggle"
                    elif ch == "r":
                        act = "reset"
                elif ev[0] == "mouse" and ev[1] == 0 and ev[4]:      # 左鍵：選取；點值的位置 = 切換／展開
                    top = header_rows(w, h)
                    shown = max(3, h - top - 3)
                    first = window(len(rows), idx, shown)
                    pick = first + ev[3] - top
                    if 0 <= pick < len(rows) and ev[3] - top < shown:
                        cursor = objs[pick]
                        if ev[2] >= VALUE_COL - 1 or isinstance(cursor, st.Node):
                            act = "toggle"
                if act and isinstance(cursor, st.Node):
                    if act == "reset":
                        for it in st.leaves(cursor):
                            st.reset(it.key)
                        msg = f"{cursor.title} 已還原成預設"
                    elif act == "left" or (act == "toggle" and id(cursor) not in collapsed):
                        collapsed.add(id(cursor))
                    else:
                        collapsed.discard(id(cursor))
                elif act and isinstance(cursor, st.Item):
                    if cursor.kind == "text" and act in ("toggle", "right"):
                        entry = st.get(cursor.key)
                    elif act == "reset":
                        st.reset(cursor.key)
                        msg = f"{cursor.label} 已還原成預設"
                    else:
                        v = st.nudge(cursor, -1 if act == "left" else 1)
                        st.put(cursor.key, v)
                        msg = f"{cursor.label}：{st.show(cursor)}"
                if msg:
                    note, note_until = msg, now + 2.5
    except KeyboardInterrupt:
        pass
    finally:
        out.write(ti.MOUSE_OFF + "\033[0m\033[?25h\033[?1049l")
        out.flush()
        ti.restore_input()
    return True


def list_all() -> bool:
    for depth, n, _ in st.walk():
        if isinstance(n, st.Node):
            print(("\n" if depth == 0 else "") + "  " * depth + ("■ " if depth == 0 else "▸ ") + n.title)
        else:
            mark = "*" if st.get(n.key) != n.default else " "
            print("  " * depth + f"{mark} {n.key:<18} {st.show(n):<8} {n.label}：{n.desc}")
    print("\n（* 表示已改過；用 /set 鍵 值 修改，例如 /set pet.color black）")
    return True


def run_set(args: list[str]) -> bool:
    if not args:
        return edit()
    a = args[0].lower()
    if a in ("list", "ls"):
        return list_all()
    if a == "reset":
        if len(args) == 1:
            st.reset()
            print("全部設定已還原成預設。")
            return True
        it = st.find(args[1])
        if not it:
            print(f"沒有這個設定：{args[1]}")
            return False
        st.reset(it.key)
        print(f"{it.key} 已還原成預設：{st.show(it)}")
        return True
    it = st.find(a)
    if not it:
        hint = st.suggest_key(a)
        print(f"沒有這個設定：{args[0]}" + (f"，你是不是要 {hint}？" if hint else "，/set list 看全部"))
        return False
    if len(args) == 1:
        print(f"{it.key} = {st.show(it)}（預設 {st.show(it, it.default)}）　{it.label}：{it.desc}")
        return True
    try:
        val = st.parse(it, " ".join(args[1:]))
    except ValueError as e:
        print(f"{it.key}：{e}")
        return False
    st.put(it.key, val)
    print(f"{it.key} = {st.show(it)}")
    return True


# ── 設定生效的地方：互動模式啟動與休息提醒 ──
_last_break = time.monotonic()


def startup() -> None:
    """進入互動模式時：依設定清畫面、播標誌、顯示一句學習小語。"""
    if not sys.stdout.isatty():
        return
    if st.get("repl.clear_start"):
        sys.stdout.write("\033[2J\033[H")
    if st.get("startup.logo"):
        from .logo import show_logo
        show_logo()
    if st.get("startup.tip"):
        import random
        from .story_extras import TIPS
        print(f"\033[2m✦ {random.choice(TIPS)}\033[0m")


def break_reminder() -> None:
    """每隔 break.minutes 分鐘，在指令跑完後輕輕提醒一次。"""
    global _last_break
    mins = st.get("break.minutes")
    if not mins or not sys.stdout.isatty() or time.monotonic() - _last_break < mins * 60:
        return
    _last_break = time.monotonic()
    print(f"\033[1;33m☕ 已經學了一陣子了：站起來動一動、喝口水、看看遠方，再繼續吧。\033[0m" + ("\a" if st.get("break.bell") else ""))
    from . import pet_strip
    pet_strip.notify("break")


def _span(seconds: float) -> str:
    s = int(round(seconds))
    return (f"{s // 3600} 小時 " if s >= 3600 else "") + (f"{s % 3600 // 60} 分 " if s >= 60 else "") + f"{s % 60} 秒"


def after_command(seconds: float, failed: bool) -> None:
    """每個指令跑完後：顯示用時、久任務響鈴通知、讓常駐的小寵物反應。"""
    from . import pet_strip
    if not sys.stdout.isatty():
        return
    limit = st.get("repl.notify_after")
    long_job = bool(limit) and seconds >= limit
    if long_job:
        print(f"\033[1;32m✓ 指令結束（用時 {_span(seconds)}）\033[0m\a")
    elif st.get("repl.show_elapsed") and seconds >= 1:
        print(f"\033[2m⏱ 用時 {_span(seconds)}\033[0m")
    pet_strip.notify("fail" if failed else "ok")
