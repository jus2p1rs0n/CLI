"""互動式 cool> 的單行輸入。

Windows 主控台內建的 input()（cooked read）會記住「提示符號開始的位置」。
終端機視窗縮放、重新折行之後，這個位置就過期了，之後輸入的字會印在舊的那一列、
蓋掉前面的輸出（內嵌終端機拖曳縮放時最明顯）。

這裡改成自己逐鍵讀取、只用「相對游標」輸出，所以縮放後仍然跟著目前游標位置。
功能：左右/Home/End/Delete/Backspace、上下鍵歷史、Ctrl+U/Ctrl+K、Ctrl+C、Ctrl+D。
非 Windows 或 stdin 不是終端機時，直接退回內建 input()。
"""
from __future__ import annotations
import sys
import time
import unicodedata

_history: list[str] = []


def _w(ch: str) -> int:
    """終端機顯示寬度（全形 2、組合字 0）。"""
    if unicodedata.combining(ch):
        return 0
    return 2 if unicodedata.east_asian_width(ch) in ("W", "F") else 1


def _width(s: str) -> int:
    return sum(_w(c) for c in s)


def _visible_len(prompt: str) -> int:
    import re
    return _width(re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", prompt))


def _poke() -> None:
    """告訴常駐小寵物「使用者還在」（牠閒置太久會睡著）。"""
    try:
        from . import pet_strip
        pet_strip.poke()
    except Exception:
        pass


_CSI_KEYS = {"A": "H", "B": "P", "C": "M", "D": "K", "H": "G", "F": "O"}       # → msvcrt 的第二個位元組
_TILDE_KEYS = {"1": "G", "7": "G", "4": "O", "8": "O", "3": "S"}


def _input_begin() -> bool:
    try:
        from . import pet_strip
        return pet_strip.input_begin()
    except Exception:
        return False


def _input_end(active: bool) -> None:
    if active:
        try:
            from . import pet_strip
            pet_strip.input_end()
        except Exception:
            pass


def _read_escape(msvcrt) -> list[str]:
    """讀一段 ESC 開頭的序列。回傳要交給編輯器的字元；滑鼠與看不懂的序列回傳 []（吞掉）。"""
    import time

    def get(wait: float = 0.03):
        t0 = time.monotonic()
        while not msvcrt.kbhit():
            if time.monotonic() - t0 > wait:
                return None
            time.sleep(0.001)
        return msvcrt.getwch()

    c = get()
    if c is None:
        return ["\x1b"]                                   # 單獨的 Esc
    if c == "O":
        c2 = get()
        k = _CSI_KEYS.get(c2 or "")
        return ["\xe0", k] if k else []
    if c != "[":
        return []                                          # Alt+某鍵：忽略
    params = ""
    while True:
        c = get()
        if c is None:
            return []
        if "@" <= c <= "~":
            break
        params += c
    if params.startswith("<") and c in "Mm":
        try:
            b, x, y = (int(v) for v in params[1:].split(";"))
        except ValueError:
            return []
        try:
            from . import pet_strip
            pet_strip.mouse(b, x - 1, y - 1, c == "M")
        except Exception:
            pass
        return []
    k = _TILDE_KEYS.get(params.split(";")[0]) if c == "~" else _CSI_KEYS.get(c)
    return ["\xe0", k] if k else []


def read_line(prompt: str) -> str:
    if sys.platform != "win32" or not (sys.stdin and sys.stdin.isatty()):
        return input(prompt)
    try:
        import msvcrt
    except ImportError:                      # pragma: no cover
        return input(prompt)

    out = sys.stdout
    out.write(prompt)
    out.flush()

    buf: list[str] = []
    pos = 0                                  # 游標在 buf 中的位置
    hist_i = len(_history)
    saved = ""                               # 瀏覽歷史前正在輸入的內容

    def left(n: int):
        if n > 0:
            out.write(f"\x1b[{n}D")

    def right(n: int):
        if n > 0:
            out.write(f"\x1b[{n}C")

    def redraw_tail(old_tail_w: int = 0):
        """從游標處重寫尾端，清掉多出來的舊字，再把游標放回 pos。"""
        tail = "".join(buf[pos:])
        out.write(tail)
        extra = old_tail_w - _width(tail)
        if extra > 0:
            out.write(" " * extra)
            left(extra)
        left(_width(tail))

    def replace_all(text: str):
        nonlocal pos
        left(_width("".join(buf[:pos])))
        old_w = _width("".join(buf))
        buf[:] = list(text)
        pos = len(buf)
        out.write(text)
        extra = old_w - _width(text)
        if extra > 0:
            out.write(" " * extra)
            left(extra)

    mouse_mode = _input_begin()
    pending: list[str] = []

    def nextch() -> str:
        """下一個字元。滑鼠模式（虛擬終端機輸入）時，把方向鍵等跳脫序列轉回舊式的 \xe0＋代碼，滑鼠序列交給小寵物。"""
        if pending:
            return pending.pop(0)
        while True:
            if mouse_mode:
                # 阻塞的 getwch 收不到終端機送來的滑鼠序列（實測），要先用 kbhit 輪詢到有東西再讀
                while not msvcrt.kbhit():
                    time.sleep(0.01)
            ch = msvcrt.getwch()
            if not mouse_mode or ch != "\x1b":
                return ch
            toks = _read_escape(msvcrt)
            if toks:
                pending.extend(toks[1:])
                return toks[0]

    try:
        while True:
            ch = nextch()
            _poke()
            if ch in ("\r", "\n"):
                out.write("\r\n")
                out.flush()
                line = "".join(buf)
                if line.strip() and (not _history or _history[-1] != line):
                    _history.append(line)
                return line
            if ch == "\x03":
                out.write("\r\n")
                out.flush()
                raise KeyboardInterrupt
            if ch == "\x04" or ch == "\x1a":
                if not buf:
                    out.write("\r\n")
                    out.flush()
                    raise EOFError
                continue
            if ch in ("\x00", "\xe0"):
                k = nextch()
                if k == "K" and pos > 0:                     # ←
                    pos -= 1
                    left(_w(buf[pos]))
                elif k == "M" and pos < len(buf):            # →
                    right(_w(buf[pos]))
                    pos += 1
                elif k == "G":                               # Home
                    left(_width("".join(buf[:pos])))
                    pos = 0
                elif k == "O":                               # End
                    right(_width("".join(buf[pos:])))
                    pos = len(buf)
                elif k == "S" and pos < len(buf):            # Delete
                    old = _width("".join(buf[pos:]))
                    del buf[pos]
                    redraw_tail(old)
                elif k == "H" and hist_i > 0:                # ↑
                    if hist_i == len(_history):
                        saved = "".join(buf)
                    hist_i -= 1
                    replace_all(_history[hist_i])
                elif k == "P" and hist_i < len(_history):    # ↓
                    hist_i += 1
                    replace_all(saved if hist_i == len(_history) else _history[hist_i])
                out.flush()
                continue
            if ch in ("\x08", "\x7f"):                       # Backspace
                if pos > 0:
                    pos -= 1
                    w = _w(buf[pos])
                    old = _width("".join(buf[pos:]))
                    del buf[pos]
                    left(w)
                    redraw_tail(old)
            elif ch == "\x15":                               # Ctrl+U：刪到行首
                prefix_w = _width("".join(buf[:pos]))
                left(prefix_w)
                del buf[:pos]
                pos = 0
                tail = "".join(buf)
                out.write(tail + " " * prefix_w)
                left(prefix_w + _width(tail))
            elif ch == "\x0b":                               # Ctrl+K：刪到行尾
                old = _width("".join(buf[pos:]))
                del buf[pos:]
                out.write(" " * old)
                left(old)
            elif ch == "\x1b":                               # Esc：清空整行
                replace_all("")
            elif ch >= " ":
                buf.insert(pos, ch)
                pos += 1
                if pos == len(buf):
                    out.write(ch)
                else:
                    out.write(ch)
                    redraw_tail()
            out.flush()
    finally:
        _input_end(mouse_mode)
