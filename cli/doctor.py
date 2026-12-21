"""/doctor：檢查這台電腦的環境，哪裡會出問題、怎麼修，一次看完。只讀取、不修改任何東西（--net 會對網站發一次 GET）。"""
from __future__ import annotations
import json
import os
import platform
import shutil
import sys
import time

from . import settings as cfg
from .paths import _BASE, BASE_URL

OK, WARN, FAIL = "ok", "warn", "fail"
MARK = {OK: "\033[32m✓\033[0m", WARN: "\033[33m!\033[0m", FAIL: "\033[31m✗\033[0m"}


def _vt_output_enabled() -> bool | None:
    try:
        import ctypes
        k = ctypes.windll.kernel32
        mode = ctypes.c_uint()
        if not k.GetConsoleMode(k.GetStdHandle(-11), ctypes.byref(mode)):
            return None
        return bool(mode.value & 0x0004)
    except Exception:
        return None


def _w(text: str) -> int:
    from .story_canvas import width
    return width(text)


def checks(net: bool = False) -> list[tuple[str, str, str, str]]:
    """每項 (狀態, 名稱, 結果, 怎麼修)。"""
    r: list[tuple[str, str, str, str]] = []

    def add(state: str, name: str, detail: str, fix: str = "") -> None:
        r.append((state, name, detail, fix))

    from .version import VERSION
    add(OK, "cool 版本", f"{VERSION}　Python {platform.python_version()}　{platform.system()} {platform.release()}")
    add(OK if sys.version_info >= (3, 9) else FAIL, "Python 版本", platform.python_version(), "" if sys.version_info >= (3, 9) else "需要 Python 3.9 以上")

    z = shutil.get_terminal_size((80, 24))
    tty = sys.stdout.isatty()
    if not tty:
        add(WARN, "終端機", "輸出不是終端機（被導向檔案或管線），動畫類指令會改印文字", "直接在終端機視窗執行")
    elif z.columns < 80 or z.lines < 24:
        add(WARN, "視窗大小", f"{z.columns}×{z.lines}", "放大到 80×24 以上，/story、/set 才有完整畫面（常駐小寵物要 51×16 以上）")
    else:
        add(OK, "視窗大小", f"{z.columns}×{z.lines}")
    truecolor = os.environ.get("COLORTERM", "").lower() in ("truecolor", "24bit") or bool(os.environ.get("WT_SESSION"))
    add(OK if truecolor else WARN, "24 位元色彩", "支援" if truecolor else "無法確認（沒有 WT_SESSION／COLORTERM）",
        "" if truecolor else "建議用 Windows Terminal；舊的主控台視窗漸層與小寵物顏色會不準")
    enc = (getattr(sys.stdout, "encoding", "") or "").lower()
    add(OK if "utf" in enc else WARN, "輸出編碼", enc or "未知", "" if "utf" in enc else "導向檔案時是 cp950 之類，裝不下方塊與點陣字元；在終端機直接看就沒問題")
    if tty and os.name == "nt":
        vt = _vt_output_enabled()
        add(OK if vt else WARN, "虛擬終端機輸出", "已啟用" if vt else "沒有啟用" if vt is False else "無法取得",
            "" if vt else "跳脫碼會顯示成亂碼；改用 Windows Terminal")

    try:
        import playwright
        ver = getattr(playwright, "__version__", "")
        add(OK, "Playwright", f"已安裝 {ver}".strip())
        from .playwright_log import installed_browser_channel
        ch = installed_browser_channel()
        add(OK if ch else WARN, "瀏覽器", {"msedge": "Microsoft Edge", "chrome": "Google Chrome"}.get(ch, "找不到 Edge／Chrome"),
            "" if ch else "安裝 Edge 或 Chrome，或執行 python -m playwright install chromium")
    except ImportError:
        add(FAIL, "Playwright", "沒有安裝", "pip install playwright；python -m playwright install chromium")

    try:
        from .accounts import AccountManager
        mgr = AccountManager()
        accounts = mgr.list_accounts()
        if not accounts:
            add(WARN, "帳號", "還沒有登入任何帳號", "cool -l 登入")
        else:
            add(OK, "帳號", f"{len(accounts)} 個：" + "、".join(a["name"] for a in accounts[:5]) + ("…" if len(accounts) > 5 else ""))
            for a in accounts:
                p = mgr.get_cookie_path(a["name"])
                if not p or not p.is_file() or p.stat().st_size == 0:
                    add(FAIL, f"  Cookie：{a['name']}", "找不到或是空的", f"cool -l 重新登入 {a['name']}")
                else:
                    days = (time.time() - p.stat().st_mtime) / 86400
                    add(OK if days < 14 else WARN, f"  Cookie：{a['name']}", f"{days:.0f} 天前登入",
                        "" if days < 14 else "放太久可能過期；cool -a 檢查是否還有效，過期就 cool -l")
    except Exception as e:
        add(FAIL, "帳號", f"讀取失敗：{e}", "檢查 accounts.json 是否損壞")

    f = _BASE / "cli_settings.json"
    if not f.exists():
        add(OK, "CLI 設定檔", "還沒有改過任何設定（全部是預設值）")
    else:
        try:
            data = json.loads(f.read_text(encoding="utf-8"))
            unknown = [k for k in data if k not in cfg.ITEMS]
            bad = [k for k in data if k in cfg.ITEMS and cfg.ITEMS[k].kind != "bool" and not cfg._valid(cfg.ITEMS[k], data[k])]
            if unknown or bad:
                add(WARN, "CLI 設定檔", f"{len(data)} 項；未知 {len(unknown)}、值不合法 {len(bad)}（會自動用預設值）", "/set reset 全部還原")
            else:
                add(OK, "CLI 設定檔", f"已改 {len(data)} 項")
        except Exception as e:
            add(FAIL, "CLI 設定檔", f"讀不懂：{e}", "刪掉 cli_settings.json 或 /set reset")

    try:
        t = _BASE / ".doctor.tmp"
        t.write_text("x", encoding="utf-8")
        t.unlink()
        add(OK, "資料夾可寫入", str(_BASE))
    except Exception as e:
        add(FAIL, "資料夾可寫入", f"{e}", "換個有寫入權限的位置，或用系統管理員身分執行")

    try:
        from .commands.urls import load_course_groups
        g = load_course_groups()
        add(OK if g else WARN, "已儲存連結", f"{len(g)} 組" if g else "還沒有任何連結組", "" if g else "cool -u 新增")
    except Exception as e:
        add(WARN, "已儲存連結", f"讀取失敗：{e}")
    from .commands.linkkind import AUDIENCE_FILE
    add(OK if AUDIENCE_FILE.is_file() else WARN, "年級課程清單", "存在" if AUDIENCE_FILE.is_file() else "缺少 data/audience_courses.json", "" if AUDIENCE_FILE.is_file() else "cool -k 的「全部課程」會用不了")

    if net:
        import ssl
        import urllib.request
        t0 = time.monotonic()
        try:
            req = urllib.request.Request(BASE_URL + "/", method="GET")
            with urllib.request.urlopen(req, timeout=int(cfg.get("net.check_timeout")), context=ssl.create_default_context()) as resp:
                ms = (time.monotonic() - t0) * 1000
                add(OK if ms < 3000 else WARN, "連線 Cool English", f"HTTP {resp.status}，{ms:.0f} 毫秒")
        except Exception as e:
            add(FAIL, "連線 Cool English", f"{type(e).__name__}", "檢查網路、代理或防火牆")
    else:
        add(OK, "連線 Cool English", "沒有檢查（/doctor --net 會對網站發一次 GET）")
    return r


def run_doctor(args: list[str]) -> bool:
    net = "--net" in args
    rest = [a for a in args if a != "--net"]
    if rest:
        print(f"不認得的參數：{' '.join(rest)}（/doctor -h 看用法）")
        return False
    rows = checks(net)
    print("\033[1;36m環境檢查\033[0m")
    for state, name, detail, fix in rows:
        print(f" {MARK[state]} {name}{' ' * max(1, 22 - _w(name))}{detail}")
        if fix and state != OK:
            print(f"     \033[2m→ {fix}\033[0m")
    n = {s: sum(1 for x in rows if x[0] == s) for s in (OK, WARN, FAIL)}
    print(f"\n{n[OK]} 項正常，{n[WARN]} 項提醒，{n[FAIL]} 項需要處理。")
    return n[FAIL] == 0


__all__ = ["run_doctor", "checks"]
