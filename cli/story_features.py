"""/story 的「上手與新功能」章節：第一次使用、一鍵安裝、設定與診斷、專注鐘、小寵物。"""
from __future__ import annotations

from .story_canvas import Canvas, width, CY, GR, YE, RD, MG, BL, WH, GY, DK
from .story_scenes import grad, typing, stars


def _steps(c: Canvas, t: float, title: str, steps: list[tuple[str, str]], tail: str) -> None:
    """一行一步，依序打字出現；舞台太矮時省掉空行。"""
    gap = 2 if c.h >= len(steps) * 2 + 4 else 1
    y = max(0, (c.h - len(steps) * gap - 3) // 2)
    c.center(y, title, WH)
    w = max(width(a) + width(b) for a, b in steps) + 8
    x = max(0, (c.w - w) // 2)
    for i, (cmd, desc) in enumerate(steps):
        start = 0.5 + i * 0.8
        if t < start:
            break
        row = y + 2 + i * gap
        c.put(x, row, f"{i + 1}.", GY)
        c.put(x + 3, row, typing(cmd, t, start, 30), CY)
        c.put(x + 3 + width(cmd) + 2, row, typing(desc, t, start + 0.3, 40), WH)
    end = y + 3 + len(steps) * gap
    if t > 0.8 + len(steps) * 0.8:
        c.center(min(end, c.h - 1), tail, YE)


def st_first(c: Canvas, t: float) -> None:
    stars(c, t, max(8, c.w * c.h // 90), 5)
    _steps(c, t, "第一次使用，照這四步", [
        ("cool -l", "登入帳號"), ("cool -u -w", "貼上課程連結"),
        ("cool -g", "開課程，開始學"), ("cool -t", "看這個月的時數")],
        "每個指令後面加 -h 都有說明")


def st_setup(c: Canvas, t: float) -> None:
    _steps(c, t, "換一台電腦：雙擊一個檔案就好", [
        ("setup-cli.bat", "命令列版的環境"), ("setup-app.bat", "再補齊桌面程式"),
        ("Python", "沒有就自動安裝"), ("瀏覽器", "檢查 Edge 或 Chrome")],
        "裝好直接開啟")


def st_settings(c: Canvas, t: float) -> None:
    _steps(c, t, "調成你的習慣，出問題先診斷", [
        ("/set", "48 項設定，上下選、左右調"), ("/set list", "列出目前的值"),
        ("/doctor", "檢查這台電腦的環境"), ("/doctor --net", "連網站看通不通")],
        "診斷只讀取，不修改任何東西")


def st_focus(c: Canvas, t: float) -> None:
    total = 25 * 60
    left = total - int(t * 90) % total                     # 示意：時間加速
    y = max(1, c.h // 2 - 3)
    c.center(y, "專注鐘", WH)
    c.center(y + 2, f"{left // 60:02d}:{left % 60:02d}", grad((t * 0.12) % 1))
    bar = min(40, c.w - 6)
    done = int(bar * (1 - left / total))
    x = (c.w - bar) // 2
    c.put(x, y + 4, "█" * done, GR)
    c.put(x + done, y + 4, "░" * (bar - done), DK)
    c.center(y + 6, "/focus　/focus 45 10　/focus stats", CY)


def st_petfun(c: Canvas, t: float) -> None:
    from . import pet_art
    from . import settings as cfg
    species = cfg.get("pet.species")
    line = max(3, c.h - 8)
    for i in range(c.w):
        c.put(i, line, "─", DK)
    art = pet_art.render(species, "walk", "happy", 1, t, "medium")
    x = int(t * 8) % max(1, c.w - 16)
    c.pixels(x, max(0, min(c.h - 6, line + 1)), art, pet_art.palette(species, cfg.get("pet.color")))
    c.center(0, "/pet always：牠住在最下面", WH)
    c.center(1, typing("用滑鼠把牠往上拉，丟著玩", t, 1.0), YE)
    for i, name in enumerate(("/pet species 換品種", "/pet name 取名字")):
        if line > 4 + i:
            c.center(3 + i, name, GY)


FIRST = ("第一次用", st_first, 9.0, [
    "第一次使用，照畫面上的四步走。",
    "登入一定由你本人完成驗證；成功才會保存。",
    "桌面程式也有同樣詳細的使用導覽：右上角「？」或 F1。",
    "這份介紹隨時可以打 /story 再看。左右鍵翻頁，按 Q 離開。"])
SETUP = ("一鍵安裝", st_setup, 8.0, [
    "下載原始碼解壓縮後，只要雙擊一個 .bat。",
    "setup-cli.bat 準備命令列版；setup-app.bat 再補上桌面程式。",
    "新電腦沒有 Python 會自動安裝，套件也一起裝好。"])
SETTINGS = ("設定與診斷", st_settings, 8.0, [
    "/set 是一棵設定樹：提示符號、時間顯示、通知、專注鐘、小寵物都能調。",
    "改了立刻生效，下次也記得。",
    "/doctor 檢查 Python、瀏覽器、Cookie 和終端機能力，有問題會寫怎麼修。"])
FOCUS = ("專注鐘", st_focus, 8.0, [
    "/focus 預設專注 25 分、休息 5 分，滿 4 輪換長休息。",
    "空白暫停、s 跳過、r 重來、q 結束並記錄。",
    "它只是你自己的計時器：不碰網站，也不會累積網站上的時數。"])
PETFUN = ("小寵物", st_petfun, 9.0, [
    "八種小寵物：貓、狗、兔、狐狸、熊貓、企鵝、小雞、史萊姆。",
    "/pet always 讓牠常駐；在提示列可以用滑鼠抓起來，拖過分隔線丟著玩。",
    "不想被打擾：/pet grab off 或 /pet off。"])
