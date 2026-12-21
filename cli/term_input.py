"""終端機輸入：不等待地讀按鍵與滑鼠（SGR 1006 滑鼠座標），給 /story、/pet 用。

事件是 ("key", 名稱)、("char", 字元) 或 ("mouse", 按鍵碼, x, y, 是否按下)；座標從 0 開始。
Windows 要先打開「虛擬終端機輸入」模式，滑鼠與方向鍵才會以跳脫序列送進來；結束時會還原。
"""
from __future__ import annotations
import os
import re

MOUSE_ON = "\033[?1000h\033[?1002h\033[?1003h\033[?1006h"
MOUSE_OFF = "\033[?1003l\033[?1002l\033[?1000l\033[?1006l"
_MOUSE = re.compile(r"\x1b\[<(\d+);(\d+);(\d+)([Mm])")
_KEYSEQ = re.compile(r"\x1b[\[O]([ABCD])")
_ARROW = {"A": "up", "B": "down", "C": "next", "D": "prev"}
_LEGACY = {"K": "prev", "M": "next", "H": "up", "P": "down"}
_saved: tuple | None = None


def mouse_on() -> str:
    """要不要接管滑鼠由設定 ui.mouse 決定；關掉時滑鼠維持一般的選取、複製。"""
    from . import settings
    return MOUSE_ON if settings.get("ui.mouse") else ""


def enable_vt_input() -> None:
    """打開虛擬終端機輸入，並關掉會搶滑鼠的快速編輯模式；用 restore_input() 還原。"""
    global _saved
    if os.name != "nt" or _saved is not None:
        return
    try:
        import ctypes
        k32 = ctypes.windll.kernel32
        handle = k32.GetStdHandle(-10)
        mode = ctypes.c_uint()
        if k32.GetConsoleMode(handle, ctypes.byref(mode)):
            _saved = (handle, mode.value)
            k32.SetConsoleMode(handle, (mode.value | 0x0200 | 0x0080 | 0x0010) & ~0x0040)   # 0x10 = ENABLE_MOUSE_INPUT：ConPTY 靠它才會叫終端機回報滑鼠
    except Exception:
        _saved = None


def restore_input() -> None:
    global _saved
    if _saved is None:
        return
    try:
        import ctypes
        ctypes.windll.kernel32.SetConsoleMode(*_saved)
    except Exception:
        pass
    _saved = None


def parse(buf: str) -> list[tuple]:
    out: list[tuple] = []
    i = 0
    while i < len(buf):
        ch = buf[i]
        if ch == "\x00":                                    # 舊式特殊鍵前綴
            k = _LEGACY.get(buf[i + 1:i + 2])
            if k:
                out.append(("key", k))
            i += 2
        elif ch == "\x1b":
            m = _MOUSE.match(buf, i)
            if m:
                b, x, y, f = m.groups()
                out.append(("mouse", int(b), int(x) - 1, int(y) - 1, f == "M"))
                i = m.end()
                continue
            m = _KEYSEQ.match(buf, i)
            if m:
                out.append(("key", _ARROW[m.group(1)]))
                i = m.end()
            elif buf.startswith("\x1b[<", i):               # 被截斷的滑鼠序列：丟掉，免得變成亂按鍵
                break
            else:
                out.append(("key", "esc"))
                i += 1
        else:
            out.append(("char", ch))
            i += 1
    return out


def read_events() -> list[tuple]:
    if os.name != "nt":
        return []
    import msvcrt
    buf = ""
    while msvcrt.kbhit():
        ch = msvcrt.getwch()
        buf += "\x00" + msvcrt.getwch() if ch in ("\x00", "\xe0") else ch
    return parse(buf)
