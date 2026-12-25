"""CLI 設定（/set）：每一項都有預設值、範圍檢查與說明，存在 cli_settings.json。

桌面程式自己的 settings.json 是另一個檔案，這裡不碰它。
"""
from __future__ import annotations
import difflib
import json
import os
import time
from dataclasses import dataclass, field

from .paths import _BASE

FILE = _BASE / "cli_settings.json"


@dataclass(frozen=True)
class Item:
    key: str
    kind: str                       # bool | choice | int | text（text 的 hi＝最多幾個字）
    default: object
    label: str
    desc: str
    choices: tuple = ()             # choice：((值, 顯示名稱), ...)
    lo: int = 0
    hi: int = 0
    step: int = 1
    unit: str = ""


@dataclass(frozen=True)
class Node:
    """設定樹的一個分類；children 可以是 Node（子分類）或 Item（設定項）。"""
    title: str
    desc: str
    children: tuple = ()


from .pet_art import SPECIES, SPECIES_ORDER, TINT_LABELS

SPECIES_CHOICES = tuple((k, SPECIES[k][0]) for k in SPECIES_ORDER)
PET_SIZES = (("auto", "自動（依視窗高度）"), ("small", "小"), ("medium", "中"), ("large", "大"))
SPEEDS = ((0.5, "0.5×"), (0.75, "0.75×"), (1.0, "1×"), (1.5, "1.5×"), (2.0, "2×"))
PET_SPEEDS = (("slow", "慢慢走"), ("normal", "一般"), ("fast", "小跑步"))
PROMPTS = (("cool", "cool>"), ("arrow", "❯"), ("learn", "學習>"), ("star", "✦ cool>"))
AUDIENCES = (("ask", "每次詢問"), ("國小", "國小"), ("國中", "國中"), ("普高", "普高"), ("技高", "技高"))

TREE: tuple[Node, ...] = (
    Node("一般", "整個 CLI 共通的行為", (
        Node("互動模式 cool>", "進入 cool 之後看到的畫面與提示", (
            Item("repl.prompt", "choice", "cool", "提示符號", "輸入指令那一行最前面的符號", choices=PROMPTS),
            Item("repl.typo_hint", "bool", True, "打錯字建議", "輸入錯誤的指令時，提示最接近的指令（你是不是要 -t？）"),
            Item("repl.clear_start", "bool", False, "啟動時清畫面", "進入互動模式時先清掉畫面"),
            Item("startup.logo", "bool", False, "啟動時播放標誌", "進入互動模式時先播一次 /logo"),
            Item("startup.tip", "bool", True, "啟動時一句小語", "進入互動模式時顯示一句學習小語"),
            Item("repl.show_clock", "bool", False, "提示符號前顯示時間", "cool> 前面加上現在時間（[22:41]），一眼看出學了多久"),
            Item("repl.show_elapsed", "bool", False, "指令跑完顯示用時", "每個超過 1 秒的指令跑完後，顯示它花了多久"),
            Item("repl.notify_after", "int", 0, "久任務完成通知", "指令跑超過這麼多秒才結束時，響一聲並提示（0＝關閉；適合 -g 這類要等很久的）", lo=0, hi=600, step=5, unit="秒"),
        )),
        Node("外觀", "顏色與滑鼠", (
            Item("ui.apply_colors", "bool", True, "套用終端機配色", "啟動時把 cool -c 設定的文字、背景、游標顏色套到終端機（關掉就維持終端機原本的配色）"),
            Item("ui.mouse", "bool", True, "動畫支援滑鼠", "/story、/pet、/set 會接管滑鼠（抓小寵物、點選項目）；關掉後滑鼠只做一般的選取、複製"),
        )),
        Node("網路", "連線等待時間", (
            Item("net.check_timeout", "int", 10, "Cookie 檢查逾時", "檢查登入是否仍有效時，最多等網站幾秒（cool -a 等）", lo=3, hi=60, step=1, unit="秒"),
            Item("net.page_timeout", "int", 30, "讀頁面逾時", "cool -k 讀取課程頁面時，最多等幾秒", lo=5, hi=120, step=5, unit="秒"),
        )),
    )),
    Node("帳號與登入", "cool -l 的行為", (
        Node("登入 -l", "開瀏覽器登入 coolenglish 時", (
            Item("login.wait", "int", 5, "等待驗證時間", "登入時最多等你完成金鑰／雙重驗證幾分鐘，超過就放棄（什麼都不存）", lo=1, hi=30, step=1, unit="分"),
            Item("login.autoconfirm", "bool", True, "代按「繼續」", "你完成金鑰驗證後，Google 頁面的「繼續／完成」由程式代按；關掉就自己按"),
            Item("login.keep_profile", "bool", True, "記住登入環境", "每個帳號用自己固定的瀏覽器環境登入，Google 記得這台電腦，下次通常不用再驗證；公用電腦請關掉（下次登入時會刪掉該帳號留下的環境）"),
        )),
    )),
    Node("課程與連結", "cool -g、cool -k", (
        Node("開啟課程 -g", "一次開多組連結時", (
            Item("go.timer", "int", 0, "預設開啟時間", "沒寫 /timer 時，瀏覽器開多久就自動關（0＝不限；寫了 /timer 仍以你寫的為準）", lo=0, hi=600, step=5, unit="分"),
            Item("go.show", "bool", False, "預設顯示瀏覽器", "沒寫 /show 也顯示瀏覽器視窗"),
        )),
        Node("連結類型 -k", "判斷連結是影片、學習還是不記錄", (
            Item("kind.audience", "choice", "ask", "預設年級", "選了年級就不再詢問；「每次詢問」則每次執行 -k 都問", choices=AUDIENCES),
            Item("kind.deep", "int", 0, "預設檢查活動頁數", "課程頁會再往下看幾個活動頁（0＝只看首頁；注意檢視活動頁可能讓網站記下「已檢視」）", lo=0, hi=10, step=1, unit="頁"),
        )),
    )),
    Node("學習", "幫你把時間用在學習上", (
        Node("學習目標", "給自己一個看得到的目標", (
            Item("study.month_goal", "int", 12, "每月目標時數", "cool -t 時數表裡，「停留平台時間」低於這個小時數就標「未達標」，並顯示本月達成率", lo=1, hi=200, step=1, unit="小時"),
            Item("study.day_goal", "int", 30, "每日專注目標", "/focus 與 /focus stats 用來計算今天達成率", lo=0, hi=600, step=5, unit="分"),
        )),
        Node("專注鐘 /focus", "番茄鐘：專注一段、休息一段", (
            Item("focus.work", "int", 25, "專注時間", "每一輪專注幾分鐘（/focus 45 可臨時改）", lo=5, hi=120, step=5, unit="分"),
            Item("focus.rest", "int", 5, "短休息", "每輪之後休息幾分鐘", lo=1, hi=60, step=1, unit="分"),
            Item("focus.long_rest", "int", 15, "長休息", "連續專注滿幾輪後，休息久一點", lo=5, hi=60, step=5, unit="分"),
            Item("focus.rounds", "int", 4, "幾輪一次長休息", "專注滿這麼多輪才換長休息", lo=2, hi=8, step=1, unit="輪"),
            Item("focus.auto_next", "bool", True, "自動接下一階段", "專注結束自動開始休息、休息結束自動開始下一輪；關掉就按空白鍵才繼續"),
            Item("focus.bell", "bool", True, "階段結束響鈴", "每個階段結束時響一聲（終端機的提示音）"),
            Item("focus.pet", "bool", True, "畫面顯示小寵物", "專注鐘畫面裡有小寵物陪你（專注時坐著，休息時玩）"),
        )),
        Node("休息提醒", "避免一直盯著螢幕", (
            Item("break.minutes", "int", 0, "休息提醒間隔", "每隔幾分鐘提醒你休息、喝水、看遠方（0＝關閉；會在指令跑完後才提示）",
                 lo=0, hi=180, step=5, unit="分"),
            Item("break.bell", "bool", False, "提醒時響鈴", "休息提醒出現時響一聲"),
        )),
    )),
    Node("趣味", "小寵物與製作故事", (
        Node("小寵物 Bit", "住在 CLI 裡的小貓", (
            Item("pet.always", "bool", False, "常駐漫遊", "小寵物一直待在 cool> 最下面自己散步、睡覺（等於 /pet always；會佔最下面 4 列）"),
            Item("pet.ambient", "bool", True, "偶爾路過", "沒有常駐時，在 cool> 指令跑完後偶爾有小寵物跑過一行"),
            Item("pet.species", "choice", "cat", "品種", "貓、狗、兔、狐狸、熊貓、企鵝、小雞、史萊姆（/pet species 可以看每一種的樣子）", choices=SPECIES_CHOICES),
            Item("pet.name", "text", "", "名字", "幫牠取個名字（Enter 輸入，最多 12 個字）；留空就用這個品種的預設名字。/pet name 可以看建議、/pet name random 隨機取", hi=12),
            Item("pet.size", "choice", "auto", "大小", "常駐時的點陣大小：越大越細緻也越佔列數（小 5 列、中 7 列、大 9 列）；自動＝依視窗高度挑", choices=PET_SIZES),
            Item("pet.grab", "bool", True, "滑鼠可以抓牠", "在 cool> 輸入時用滑鼠抓起小寵物，拖過分隔線拉到上層空間丟著玩。注意：打開時終端機不會自己處理滑鼠，要選取文字請按住 Shift，滾輪捲動紀錄也暫時不能用（指令執行中不受影響）"),
            Item("pet.eat", "bool", True, "上層空間會吃字", "小寵物在上層空間遇到畫面上的字會吃掉（只是畫面上的遊戲效果，離開之後所有字都還在）"),
            Item("pet.speed", "choice", "normal", "走路速度", "常駐漫遊時的步伐", choices=PET_SPEEDS),
            Item("pet.sleep_after", "int", 120, "閒置多久睡著", "你這麼久沒打字、沒下指令，常駐的小寵物就會睡著（一打字就醒）", lo=20, hi=900, step=10, unit="秒"),
            Item("pet.react", "bool", True, "反應指令結果", "指令成功時開心、失敗時失落，並冒出對話泡泡；關掉就只是安靜散步"),
            Item("pet.gap", "int", 150, "出現間隔", "互動模式裡兩次出現至少相隔幾秒", lo=30, hi=3600, step=30, unit="秒"),
            Item("pet.story", "bool", True, "/story 裡自動出現", "播放製作故事到一半，牠會自己跑進來（關掉仍可按 C 叫牠）"),
            Item("pet.color", "choice", "auto", "毛色", "小寵物的顏色，/story、/pet 與互動模式都會用（熊貓、企鵝固定原色）", choices=TINT_LABELS),
        )),
        Node("製作故事 /story", "終端機動畫版的製作紀錄", (
            Item("story.auto", "bool", True, "自動播放", "開頭就自動播放；關掉則一開始是手動翻頁（空白鍵可切回自動）"),
            Item("story.speed", "choice", 1.0, "播放速度", "動畫與說明的速度，數字越大越快", choices=SPEEDS),
            Item("story.page", "int", 5, "說明每頁停留", "右側（或下方）說明每一頁停留幾秒，想慢慢讀就調大", lo=3, hi=15, step=1, unit="秒"),
            Item("story.owl", "bool", True, "貓頭鷹老師", "寬畫面右下角的學習提示"),
            Item("story.loop", "bool", False, "播完從頭重播", "最後一章播完後回到第一章繼續（預設停在最後一章）"),
            Item("story.ticker", "bool", True, "學習小語跑馬燈", "標題下方會流動的一行學習小語"),
        )),
    )),
)


def walk(nodes=None, path: tuple = ()):
    """依序走過整棵樹，產生 (深度, 節點或設定項, 路徑)。"""
    for n in (TREE if nodes is None else nodes):
        yield len(path), n, path
        if isinstance(n, Node):
            yield from walk(n.children, path + (n,))


def leaves(node: "Node") -> list[Item]:
    return [n for _, n, _ in walk(node.children) if isinstance(n, Item)]


ITEMS: dict[str, Item] = {n.key: n for _, n, _ in walk() if isinstance(n, Item)}
_cache: dict | None = None


def _load() -> dict:
    global _cache
    if _cache is None:
        data: dict = {}
        try:
            raw = json.loads(FILE.read_text(encoding="utf-8"))
            data = raw if isinstance(raw, dict) else {}
        except (OSError, ValueError):
            old = _BASE / "pet.json"                         # 舊版的 /pet on|off
            try:
                if "ambient" in json.loads(old.read_text(encoding="utf-8")):
                    data = {"pet.ambient": bool(json.loads(old.read_text(encoding="utf-8"))["ambient"])}
            except (OSError, ValueError):
                pass
        _cache = data
    return _cache


def clean_text(s: str) -> bool:
    """文字設定不能含控制字元（避免把跳脫碼寫進畫面）。"""
    return all(ch.isprintable() for ch in s)


def _valid(it: Item, v):
    if it.kind == "bool":
        return v if isinstance(v, bool) else None
    if it.kind == "choice":
        return v if any(v == c[0] for c in it.choices) else None
    if it.kind == "text":
        return v if isinstance(v, str) and len(v) <= it.hi and clean_text(v) else None
    if isinstance(v, int) and not isinstance(v, bool) and it.lo <= v <= it.hi:
        return v
    return None


def get(key: str):
    it = ITEMS[key]
    if key == "pet.ambient" and os.environ.get("COOL_PET", "") == "0":
        return False
    v = _valid(it, _load().get(key))
    return it.default if v is None else v


def save() -> None:
    try:
        FILE.parent.mkdir(parents=True, exist_ok=True)
        tmp = FILE.with_suffix(".tmp")
        tmp.write_text(json.dumps(_load(), ensure_ascii=False, indent=2), encoding="utf-8")
        tmp.replace(FILE)
    except OSError:
        pass


def put(key: str, value) -> None:
    data = _load()
    if value == ITEMS[key].default:
        data.pop(key, None)                                   # 等於預設就不用存
    else:
        data[key] = value
    save()


def reset(key: str | None = None) -> None:
    if key is None:
        _load().clear()
    else:
        _load().pop(key, None)
    save()


def show(it: Item, v=None) -> str:
    v = get(it.key) if v is None else v
    if it.kind == "bool":
        return "開" if v else "關"
    if it.kind == "choice":
        return next(lbl for val, lbl in it.choices if val == v)
    if it.kind == "text":
        return v if v else "（預設）"
    return "關閉" if it.key == "break.minutes" and v == 0 else f"{v}{it.unit}"


def parse(it: Item, text: str):
    """把使用者輸入轉成設定值；不合法就丟 ValueError（訊息直接給人看）。"""
    if it.kind == "text":
        raw = text.strip()
        if raw.lower() in ("-", "default", "預設", "清除"):
            return ""
        if len(raw) > it.hi:
            raise ValueError(f"最多 {it.hi} 個字（你輸入了 {len(raw)} 個）")
        if not clean_text(raw):
            raise ValueError("不能包含控制字元")
        return raw
    t = text.strip().lower()
    if it.kind == "bool":
        if t in ("on", "1", "true", "yes", "y", "開", "是"):
            return True
        if t in ("off", "0", "false", "no", "n", "關", "否"):
            return False
        raise ValueError("請輸入 on 或 off")
    if it.kind == "choice":
        for val, lbl in it.choices:
            if t in (str(val).lower(), lbl.lower(), lbl.lower().rstrip("×x")):
                return val
        raise ValueError("可選：" + "、".join(f"{v}（{lbl}）" for v, lbl in it.choices))
    try:
        n = int(t.rstrip("秒分"))
    except ValueError:
        raise ValueError(f"請輸入 {it.lo}～{it.hi} 的整數") from None
    if not it.lo <= n <= it.hi:
        raise ValueError(f"範圍是 {it.lo}～{it.hi}{it.unit}")
    return n


def nudge(it: Item, direction: int):
    """方向鍵微調：開關切換、選項輪替、數字加減一步。回傳新值。"""
    v = get(it.key)
    if it.kind == "bool":
        return not v
    if it.kind == "choice":
        vals = [c[0] for c in it.choices]
        return vals[(vals.index(v) + direction) % len(vals)]
    if it.kind == "text":
        return v
    return max(it.lo, min(it.hi, v + direction * it.step))


def find(name: str) -> Item | None:
    name = name.lower()
    if name in ITEMS:
        return ITEMS[name]
    tail = [it for k, it in ITEMS.items() if k.split(".")[-1] == name]
    return tail[0] if len(tail) == 1 else None


def suggest_key(name: str) -> str | None:
    m = difflib.get_close_matches(name.lower(), list(ITEMS), n=1, cutoff=0.5)
    return m[0] if m else None


__all__ = ["get", "put", "reset", "show", "parse", "nudge", "find", "ITEMS", "TREE", "Node", "walk", "leaves", "Item"]
