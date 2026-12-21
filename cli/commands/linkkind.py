"""cool -k：判斷已儲存的課程連結是「影片」「學習」還是「不記錄」。

只做 GET、不執行頁面的 JavaScript（所以不會產生停留時間或影片事件）。
結果存到 link_kinds.json（和 urls.txt 同資料夾），桌面程式讀它來顯示標籤並提醒移動連結。
"""
from __future__ import annotations
from .._compat import *
from ..paths import *
from ..colors import *
from ..security import *
from ..accounts import *
from ..ui import *
from .urls import load_course_groups
from .account import _choose_account_interactive
from .. import settings as _cfg
from html.parser import HTMLParser
from urllib.parse import urlparse, urljoin

KINDS_FILE = URLS_FILE.parent / "link_kinds.json"
KIND_LABEL = {
    "video": "影片", "learning": "學習", "both": "影片+學習", "none": "不記錄",
    "need_login": "需登入", "need_enrol": "需選課", "unknown": "不確定", "error": "錯誤", "skipped": "略過",
}
_HOSTS = {"www.coolenglish.edu.tw", "coolenglish.edu.tw"}
_MAX_BODY = 3 * 1024 * 1024

# 看起來會「做事」而不是「看」的連結：一律不碰
_BLOCKED = re.compile(
    r"(logout|delete|remove|unenrol|unenrolself|enrolself|"
    r"/mod/quiz/(attempt|startattempt|processattempt|summary|review)\.php|"
    r"/mod/[a-z_]+/(add|edit|delete|post|submit|save|upload)[a-z_]*\.php|"
    r"/login/(logout|change_password)\.php|/user/(edit|editadvanced|preferences)|"
    r"/message/|/calendar/export|/course/(delete|edit|modedit)\.php|/files/|/draftfile\.php|pluginfile\.php)",
    re.IGNORECASE,
)
_ACTION_QS = {"action", "delete", "sesskey", "confirm", "hide", "show", "duplicate", "moveto", "unenrol"}
_TRACK_SCRIPTS = {"learning.js", "bigdata.js"}
_NOTICE = re.compile(r"(外掛式課程|無法(紀錄|記錄)學習時數|不認列)")


class _Page(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.title = ""
        self._in_title = False
        self.script_srcs: list[str] = []
        self.inline_js: list[str] = []
        self._in_script = False
        self._buf: list[str] = []
        self.videos = 0
        self.audios = 0
        self.links: list[str] = []
        self.has_logintoken = False
        self.body_class = ""
        self._skip = 0
        self.text: list[str] = []

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag in ("script", "style"):
            self._skip += 1
        if tag == "title":
            self._in_title = True
        elif tag == "script":
            if a.get("src"):
                self.script_srcs.append(a["src"])
            else:
                self._in_script = True
                self._buf = []
        elif tag == "video":
            self.videos += 1
        elif tag == "audio":
            self.audios += 1
        elif tag == "a" and a.get("href"):
            self.links.append(a["href"])
        elif tag == "input" and a.get("name") == "logintoken":
            self.has_logintoken = True
        elif tag == "body":
            self.body_class = a.get("class", "")

    def handle_endtag(self, tag):
        if tag in ("script", "style") and self._skip:
            self._skip -= 1
        if tag == "title":
            self._in_title = False
        elif tag == "script" and self._in_script:
            self.inline_js.append("".join(self._buf))
            self._in_script = False

    def handle_data(self, data):
        if self._in_title:
            self.title += data
        if self._in_script:
            self._buf.append(data)
        elif not self._skip:
            self.text.append(data)


def kind_of_signals(signals: list[str]) -> str:
    """從頁面訊號推測：影片／學習／不記錄。
    不記錄＝頁面沒有記錄腳本（有影片也不會被記錄）。
    影片＝有記錄腳本，而且頁面有 <video>（影片頁同時會累積頁面停留，但主要內容是影片）。
    學習＝有記錄腳本，沒有影片（閱讀、聽力、口說、測驗等；音訊練習也算學習）。
    這是依頁面 HTML 的推測，實際算進哪種時數要對照 cool -t 的報表。"""
    has_video = any(s.startswith("video×") for s in signals)
    tracks = bool({"learning_js", "bigdata_js", "bigdataURL", "pageData"} & set(signals))
    if not tracks:
        return "none"
    return "video" if has_video else "learning"


def analyze_html(html: str, final_url: str = "", authenticated: bool = True) -> dict:
    """分析一頁 HTML：回傳 {kind, signals, title, detail, activities}。不連線。"""
    p = _Page()
    p.feed(html)
    out = {"kind": "unknown", "signals": [], "title": " ".join(p.title.split()), "detail": "", "activities": []}
    if p.has_logintoken and "notloggedin" in p.body_class:
        out.update(kind="need_login", detail="頁面是登入表單（Cookie 沒帶或已過期）")
        return out
    sig: list[str] = []
    for src in p.script_srcs:
        name = urlparse(src).path.rsplit("/", 1)[-1]
        if name == "learning.js":
            sig.append("learning_js")
        elif name == "bigdata.js":
            sig.append("bigdata_js")
    inline = "\n".join(p.inline_js)
    if re.search(r"\bbigdataURL\b", inline):
        sig.append("bigdataURL")
    if re.search(r"\bpageData\b", inline):
        sig.append("pageData")
    if "video_event.php" in html or "xapi" in html.lower():
        sig.append("xapi_video")
    if p.videos:
        sig.append(f"video×{p.videos}")
    if p.audios:
        sig.append(f"audio×{p.audios}")
    if "sentences_time" in html or re.search(r"\basr\b", inline):
        sig.append("asr")
    text = " ".join("".join(p.text).split())
    m = _NOTICE.search(text)
    out["signals"] = sig
    if m:
        i = text.rfind("*", 0, m.start())
        start = i if i != -1 and m.start() - i < 40 else max(0, m.start() - 12)
        out.update(kind="none", detail="網站聲明：" + text[start:start + 80])
        out["signals"].append("notice:no_hours")
    else:
        k = kind_of_signals(sig)
        out["kind"] = k
        if k == "none":
            if re.search(r"/course/view\.php", final_url or ""):
                out["kind"] = "unknown"
                out["detail"] = "課程首頁沒有記錄腳本，內容在活動頁（用 cool -k --deep 3 看活動頁）"
            else:
                out["detail"] = "頁面沒有任何記錄腳本"
    acts: list[str] = []
    for href in p.links:
        full = urljoin(final_url or "https://www.coolenglish.edu.tw/", href)
        if re.search(r"/mod/[a-z_0-9]+/view\.php\?id=\d+", full) and full not in acts:
            acts.append(full)
    out["activities"] = acts
    return out


def _check_url(url: str) -> str | None:
    p = urlparse(url)
    if p.scheme != "https":
        return "只允許 https"
    if p.netloc not in _HOSTS:
        return "不在 coolenglish.edu.tw"
    if _BLOCKED.search(p.path + ("?" + p.query if p.query else "")):
        return "看起來會執行動作（登出／刪除／提交／作答…），不碰"
    qs = {k.lower() for k in urllib.parse.parse_qs(p.query)}
    if qs & _ACTION_QS:
        return "網址帶有動作參數，不碰"
    return None


class _Fetcher:
    def __init__(self, cookie_file: Path, delay: float = 1.2) -> None:
        import http.cookiejar
        import urllib.request
        self.jar = http.cookiejar.CookieJar()
        # cookie 檔是 UTF-8 的 Netscape 格式（標頭含中文，不能直接用 MozillaCookieJar.load）
        for raw in Path(cookie_file).read_text(encoding="utf-8").splitlines():
            line = raw[len("#HttpOnly_"):] if raw.startswith("#HttpOnly_") else raw
            if not line or (line.startswith("#") and not raw.startswith("#HttpOnly_")):
                continue
            seg = line.split("\t")
            if len(seg) < 7:
                continue
            domain, _, path, secure, expires, name, value = seg[:7]
            self.jar.set_cookie(http.cookiejar.Cookie(
                0, name, value, None, False, domain, True, domain.startswith("."), path, True,
                secure.upper() == "TRUE", int(expires) if expires.isdigit() and int(expires) > 0 else None,
                not (expires.isdigit() and int(expires) > 0), None, None, {}))
        self.has_cookies = len(self.jar) > 0
        # 用 cookie jar 而不是固定的 Cookie 標頭：伺服器在跳轉中會發新的 Cookie，固定標頭會造成重新導向迴圈
        self.opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(self.jar))
        self.delay = max(1.0, delay)
        self._last = 0.0
        self.count = 0

    def get(self, url: str) -> tuple[int, str, str]:
        import urllib.request
        gap = time.monotonic() - self._last
        if gap < self.delay:
            time.sleep(self.delay - gap)
        self._last = time.monotonic()
        req = urllib.request.Request(url, headers={"User-Agent": UA, "Accept-Language": "zh-TW,zh;q=0.9"}, method="GET")
        with self.opener.open(req, timeout=int(_cfg.get("net.page_timeout"))) as resp:
            self.count += 1
            return resp.status, resp.geturl(), resp.read(_MAX_BODY).decode("utf-8", "replace")


def session_alive(fetch: "_Fetcher") -> bool:
    """用時數報表頁確認這個 Cookie 還登入著：失效時會被導到 /login/。
    （不能只看課程頁：沒登入時，訪客會被導到選課頁，看起來像「需選課」，會讓人誤判。）"""
    try:
        _, final, html = fetch.get(DEFAULT_TARGET)
    except Exception:
        return False
    return "/login/" not in final and "sort-table" in html


def check_one(fetch: _Fetcher, url: str, deep: int = 0) -> dict:
    """檢查一個連結。deep>0 時，課程頁會再看前 deep 個活動頁（檢視活動頁可能讓 Moodle 記下「已檢視」）。"""
    item = {"kind": "error", "label": "", "detail": "", "title": "", "signals": [], "checkedAt": datetime.now().isoformat(timespec="seconds")}
    why = _check_url(url)
    if why:
        item.update(kind="skipped", detail=why)
        item["label"] = KIND_LABEL[item["kind"]]
        return item
    try:
        status, final, html = fetch.get(url)
    except Exception as exc:
        item.update(detail=f"連線失敗：{exc}"[:160])
        item["label"] = KIND_LABEL["error"]
        return item
    if "/login/" in final and "/mod/" not in url:
        item.update(kind="need_login", detail="被導向登入頁")
    elif "/enrol/index.php" in final:
        if "訪客無法存取此課程" in html or "請先登入" in html:
            # 沒登入（或登入已失效）時，網站也是導到這一頁；不是「沒選課」
            item.update(kind="need_login", detail="訪客無法存取此課程，請先登入（Cookie 沒帶或已失效）")
        else:
            item.update(kind="need_enrol", detail="被導向選課頁（要加入課程才能看）")
    else:
        a = analyze_html(html, final)
        item.update(kind=a["kind"], detail=a["detail"], title=a["title"], signals=a["signals"])
        if deep > 0 and a["activities"] and "/course/view.php" in final:
            kinds = []
            for act in a["activities"][:deep]:
                if _check_url(act):
                    continue
                try:
                    _, f2, h2 = fetch.get(act)
                    kinds.append(analyze_html(h2, f2)["kind"])
                except Exception:
                    continue
            real = [k for k in kinds if k in ("video", "learning", "both", "none")]
            if real:
                has_v = any(k in ("video", "both") for k in real)
                has_l = any(k in ("learning", "both") for k in real)
                item["kind"] = "both" if (has_v and has_l) else "video" if has_v else "learning" if has_l else "none"
                item["detail"] = f"依前 {len(real)} 個活動頁判斷：" + " ".join(KIND_LABEL[k] for k in real)
    item["label"] = KIND_LABEL.get(item["kind"], item["kind"])
    return item


def load_kinds() -> dict:
    try:
        return json.loads(KINDS_FILE.read_text(encoding="utf-8"))
    except Exception:
        return {}


AUDIENCES = ["國小", "國中", "普高", "技高"]
AUDIENCE_FILE = Path(__file__).resolve().parent.parent / "data" / "audience_courses.json"


def audience_urls(audience: str) -> list[str]:
    """某個年級看得到的課程網址（由公開課程目錄整理；有些課程只開放給特定年級）。"""
    try:
        ids = json.loads(AUDIENCE_FILE.read_text(encoding="utf-8"))["audiences"].get(audience, [])
    except Exception:
        return []
    return [f"https://www.coolenglish.edu.tw/course/view.php?id={i}" for i in ids]


def _ask_choice(title: str, options: list[str], default: int = 1) -> int | None:
    """顯示編號選單；回傳 1 起算的編號，Enter 用預設，輸入 q 取消（回傳 None）。"""
    print(f"{CYAN}{title}{RESET}")
    for i, o in enumerate(options, 1):
        print(f"  {YELLOW}{i}.{RESET} {o}")
    try:
        raw = input(f"輸入編號 (Enter＝{default}，q 取消): ").strip()
    except (EOFError, KeyboardInterrupt):
        print()
        return None
    if raw.lower() in ("q", "quit"):
        return None
    if not raw:
        return default
    return int(raw) if raw.isdigit() and 1 <= int(raw) <= len(options) else None


def cmd_kind(mgr: AccountManager, args: list[str]):
    deep = int(_cfg.get("kind.deep"))
    only_file = None
    audience = None
    scope = None
    rest = list(args)
    while rest:
        a = rest.pop(0)
        if a == "--deep" and rest and rest[0].isdigit():
            deep = min(10, int(rest.pop(0)))
        elif a == "--file" and rest:
            only_file = rest.pop(0)
        elif a == "--audience" and rest and rest[0] in AUDIENCES:
            audience = rest.pop(0)
        elif a == "--scope" and rest and rest[0] in ("saved", "all"):
            scope = rest.pop(0)
        else:
            note("WARN", f"不認得的參數：{a}（cool -k -h 看用法）")
            return
    if not mgr.list_accounts():
        note("ERR", "尚未登入，請先執行： cool -l")
        return
    # 先問年級：有些課程只開放給特定年級，國小、國中的人在技高區找不到
    last = load_kinds().get("audience")
    preset = _cfg.get("kind.audience")
    if audience is None and preset in AUDIENCES and not only_file:
        audience = preset                                    # 設定裡已經選好年級，就不再問
        note("INFO", f"年級：{audience}（來自 /set kind.audience）")
    if audience is None and not only_file:
        d = AUDIENCES.index(last) + 1 if last in AUDIENCES else 1
        pick = _ask_choice("你是哪個年級？（決定要檢查哪些課程）", [a + (f"（上次）" if a == last else "") for a in AUDIENCES], d)
        if pick is None:
            note("WARN", "已取消")
            return
        audience = AUDIENCES[pick - 1]
    if scope is None and not only_file:
        n = len(audience_urls(audience)) if audience else 0
        pick = _ask_choice("要檢查哪些連結？", ["cool -u 已儲存的連結", f"{audience}全部課程（{n} 個，約 {n * 1.2 / 60:.0f} 分鐘）"], 1)
        if pick is None:
            note("WARN", "已取消")
            return
        scope = "saved" if pick == 1 else "all"
    if len(mgr.list_accounts()) == 1:
        account = mgr.list_accounts()[0]
        note("INFO", f"僅一個帳號，自動使用：{account['name']}")
    else:
        account = _choose_account_interactive(mgr, "請選擇用哪個帳號的 Cookie 檢查連結")
        if not account:
            return
    cookie_path = mgr.get_cookie_path(account["name"])
    if cookie_path is None or not cookie_path.exists():
        note("ERR", "找不到這個帳號的 cookie 檔案，請重新 cool -l 登入")
        return
    try:
        fetch = _Fetcher(cookie_path)
    except Exception as exc:
        note("ERR", f"讀取 cookie 失敗：{exc}，請重新 cool -l 登入")
        return
    if not fetch.has_cookies:
        note("ERR", "cookie 檔案是空的，請重新 cool -l 登入")
        return
    if only_file:
        urls = [u.strip() for u in Path(only_file).read_text(encoding="utf-8").splitlines() if u.strip().startswith("https://")]
    elif scope == "all":
        urls = audience_urls(audience or "")
        if not urls:
            note("ERR", "找不到這個年級的課程清單（cli/data/audience_courses.json）")
            return
        if deep == 0:
            deep = 1      # 課程首頁沒有記錄腳本，至少要看 1 個活動頁才判斷得出來
    else:
        urls = [u for g in load_course_groups() for u in g["urls"]]
    urls = list(dict.fromkeys(urls))
    if not urls:
        note("WARN", "沒有可檢查的連結，請先用 cool -u 新增")
        return
    note("INFO", f"年級：{audience or '（不限）'}；使用帳號：{account['name']}；檢查 {len(urls)} 個連結；只做 GET，每次間隔 1.2 秒"
         + (f"；課程頁會再看前 {deep} 個活動頁" if deep else ""))
    if not session_alive(fetch):
        note("ERR", f"帳號 {account['name']} 的 Cookie 已被網站判定失效（時數報表頁被導到登入頁），不檢查，避免把訪客看到的結果當成真的。")
        note("INFO", "請先 cool -l 重新登入這個帳號，或換一個仍有效的帳號。")
        return
    data = load_kinds()
    items = data.get("items", {}) if not only_file else {}
    tally: dict[str, int] = {}
    for i, url in enumerate(urls, 1):
        it = check_one(fetch, url, deep)
        items[url] = it
        tally[it["kind"]] = tally.get(it["kind"], 0) + 1
        short = re.sub(r"(sesskey=)[^&]+", r"\1…", url)
        print(f"[{i:>3}/{len(urls)}] {it['label']:<8} {short[:78]}")
        if it["detail"]:
            print(f"        {it['detail']}")
    if not only_file:
        KINDS_FILE.write_text(json.dumps({"checkedAt": datetime.now().isoformat(timespec="seconds"), "account": account["email"], "audience": audience, "items": items},
                                         ensure_ascii=False, indent=1), encoding="utf-8")
    print()
    print("  ".join(f"{KIND_LABEL[k]} {v}" for k, v in sorted(tally.items(), key=lambda x: -x[1])))
    note("INFO", f"共送出 {fetch.count} 個 GET" + ("" if only_file else f"，結果已存到 {KINDS_FILE.name}"))


__all__ = [n for n in globals() if not n.startswith("__")]
