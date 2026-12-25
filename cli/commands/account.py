"""Account, login, status, and deletion commands."""
from __future__ import annotations
from .._compat import *
from ..paths import *
from ..colors import *
from ..security import *
from ..accounts import *
from ..ui import *
from ..playwright_log import attach_context_logging, open_login_context
from ..modifiers import get_current as _current_mods
from .. import settings as _cfg
from .urls import load_course_groups, load_urls, save_course_groups, _arrow_pick, _is_windows_tty

def _looks_like_profile_verification(html: str, url: str) -> bool:
    """Detect a profile-completion page instead of treating it as a login success."""
    if "user/profile.php" not in url.lower():
        return False
    text = html.lower()
    if "logout.php" in text or "登出" in text or "個人檔案" in text:
        return False
    form_markers = (
        "firstname", "lastname", 'input type="text"',
        "gender", "birthday", "phone", "mobile", "email",
        "請填寫", "verify", "verification", "確認資料",
        "complete profile", "profile form",
    )
    return "<form" in text and any(marker in text for marker in form_markers)

def _has_valid_moodle_session(cookies: list[dict]) -> bool:
    """Require a live MoodleSession cookie for a successful login."""
    now = time.time()
    for cookie in cookies:
        if str(cookie.get("name", "")).strip() != "MoodleSession":
            continue
        domain = str(cookie.get("domain", "")).lower()
        if "coolenglish.edu.tw" not in domain:
            continue
        expires = cookie.get("expires")
        if not isinstance(expires, (int, float)) or expires <= 0 or expires > now:
            return True
    return False


def _on_site(url: str) -> bool:
    """只看主機名稱。Google 登入頁的網址參數裡也帶著 coolenglish.edu.tw，用字串包含會誤判。"""
    from urllib.parse import urlsplit
    host = (urlsplit(url).hostname or "").lower()
    return host == "coolenglish.edu.tw" or host.endswith(".coolenglish.edu.tw")


def _is_logged_in(page) -> bool:
    """登入成功的唯一依據：人在 coolenglish 且頁面有登出連結。
    訪客也拿得到 MoodleSession cookie，所以 cookie 不能當依據。"""
    try:
        return _on_site(page.url) and page.locator("a[href*='logout.php']").count() > 0
    except Exception:
        return False


_CONFIRM_BUTTON = re.compile(r"^\s*(繼續|完成|Continue|Done)\s*$", re.I)


def _press_confirm(page, pressed: set) -> None:
    """通行密鑰等驗證完成後，幫使用者按下 Google 頁面的「繼續／完成」。同一頁只按一次。"""
    from urllib.parse import urlsplit
    if not _cfg.get("login.autoconfirm"):
        return
    try:
        u = urlsplit(page.url)
        if not (u.hostname or "").startswith("accounts.google.") or (u.hostname, u.path) in pressed:
            return
        button = page.get_by_role("button", name=_CONFIRM_BUTTON)
        if button.count() > 0 and button.first.is_visible() and button.first.is_enabled():
            button.first.click(timeout=2000)
            pressed.add((u.hostname, u.path))
    except Exception:
        pass


class _Done(Exception):
    """Google 還記得帳號，密碼那一步整段跳過。"""


def _open_google(page, context, link, email: str) -> None:
    """前往 Google 登入，並指名是哪個帳號：登入環境裡就算還有別的 Google 帳號，也不會拿錯。"""
    from urllib.parse import parse_qsl, urlencode, urljoin, urlsplit, urlunsplit
    try:
        reply = context.request.get(urljoin(page.url, link.get_attribute("href")), max_redirects=0, timeout=20000)
        u = urlsplit(reply.headers.get("location", ""))
        if (u.hostname or "").startswith("accounts.google."):
            query = [(k, v) for k, v in parse_qsl(u.query, keep_blank_values=True) if k != "login_hint"]
            page.goto(urlunsplit(u._replace(query=urlencode(query + [("login_hint", email)]))),
                      wait_until="domcontentloaded", timeout=25000)
            return
    except Exception:
        pass
    link.click()


def _google_stage(page, email: str, seconds: int = 20) -> str:
    """Google 停在哪一步：site＝已經回到網站、password、email，或 other（要使用者自己處理的驗證）。"""
    pressed: set = set()
    on_site = 0
    for _ in range(seconds * 2):
        try:
            if _is_logged_in(page):
                return "site"
            on_site = on_site + 1 if _on_site(page.url) else 0
            if on_site >= 6:                    # 回到網站了，但停在綁定或補資料的頁面，後面的步驟會處理
                return "site"
            if page.locator('input[name="Passwd"][type="password"]').is_visible():
                return "password"
            if page.locator("#identifierId").is_visible():
                return "email"
            row = page.locator(f'[data-identifier="{email.lower()}" i]')
            if row.count() > 0 and row.first.is_visible():
                row.first.click(timeout=2000)
            else:
                _press_confirm(page, pressed)
        except Exception:
            pass
        try:
            page.wait_for_timeout(500)
        except Exception:
            break
    return "other"


def _wait_for_login(page, seconds: int | None = None) -> bool:
    """等使用者在可見的瀏覽器完成驗證；完成立即返回，視窗被關掉就放棄。"""
    pressed: set = set()
    if seconds is None:
        seconds = int(_cfg.get("login.wait")) * 60
    for _ in range(seconds * 2):
        if _is_logged_in(page):
            return True
        try:
            if page.is_closed():
                return False
            _press_confirm(page, pressed)
            page.wait_for_timeout(500)
        except Exception:
            return False
    return False


_AVATAR_JS = """() => {
    const out = [];
    for (const i of document.querySelectorAll('img')) {
        const src = i.currentSrc || i.src || '';
        if (!/googleusercontent\\.com|gstatic\\.com\\/images\\/branding/.test(src)) continue;
        const r = i.getBoundingClientRect();
        const cs = getComputedStyle(i);
        out.push({
            src, alt: i.alt || '', cls: i.className || '',
            nw: i.naturalWidth, nh: i.naturalHeight, w: Math.round(r.width), h: Math.round(r.height),
            x: Math.round(r.left), y: Math.round(r.top),
            round: (parseFloat(cs.borderRadius) || 0) >= Math.min(r.width, r.height) / 2 - 1 || /50%/.test(cs.borderRadius),
            visible: r.width > 0 && r.height > 0 && cs.visibility !== 'hidden' && cs.display !== 'none'
        });
    }
    return out;
}"""

_AVATAR_PAGES = (
    "https://myaccount.google.com/",
    "https://myaccount.google.com/personal-info",
    "https://www.google.com/",
)


def _score_avatar(c: dict) -> int:
    """替候選圖片評分：個人頭像是「小而圓、網址是 /a/ 或 /ogw/、alt 提到帳戶」，不是頁面上的大插圖。"""
    src = c.get("src", "")
    if not c.get("visible"):
        return -999
    score = 0
    if re.search(r"googleusercontent\.com/(a|a-|ogw)/", src):
        score += 60
    if re.search(r"(google account|google 帳戶|google 帳號|帳戶|帳號|account)", c.get("alt", ""), re.I):
        score += 25
    if c.get("round"):
        score += 20
    if 24 <= c.get("w", 0) <= 220:
        score += 10
    if c.get("nw", 0) > 600 or c.get("w", 0) > 400:      # 大型插圖／封面
        score -= 80
    if "default-user" in src:
        score -= 40
    return score


def _fetch_google_avatar(context, debug_dir=None):
    """登入後瀏覽器仍帶著 Google 登入狀態：到 Google 帳戶頁挑出個人頭像並下載。
    回傳 (bytes, 副檔名)；找不到回傳 None（頭像是加分項，不影響登入結果）。
    每一步都會寫下原因；找不到時另外存下候選清單與頁面截圖到 avatars/_debug，方便查原因。"""
    import json as _json
    page = None
    report = {"pages": []}
    best = None
    try:
        page = context.new_page()
        for url in _AVATAR_PAGES:
            entry = {"url": url}
            report["pages"].append(entry)
            try:
                page.goto(url, wait_until="domcontentloaded", timeout=25000)
                try:
                    page.wait_for_load_state("networkidle", timeout=8000)
                except Exception:
                    pass
                page.wait_for_timeout(1000)
                entry["final_url"] = page.url
                candidates = page.evaluate(_AVATAR_JS)
            except Exception as exc:
                entry["error"] = str(exc)[:200]
                continue
            for c in candidates:
                c["score"] = _score_avatar(c)
            entry["candidates"] = candidates
            ranked = sorted(candidates, key=lambda c: c["score"], reverse=True)
            if ranked and ranked[0]["score"] >= 60:
                best = ranked[0]
                entry["picked"] = best["src"]
                break
            if debug_dir is not None:
                try:
                    debug_dir.mkdir(parents=True, exist_ok=True)
                    page.screenshot(path=str(debug_dir / f"page{len(report['pages'])}.png"))
                except Exception:
                    pass
        if not best:
            note("WARN", "Google 頁面上找不到頭像圖片（已把候選清單存到 avatars/_debug）")
            return None
        src = re.sub(r"=s\d+(-[A-Za-z0-9-]+)?$", "", best["src"]) + "=s256-c"
        response = context.request.get(src, timeout=15000)
        report["download"] = {"url": src, "status": response.status}
        if not response.ok:
            note("WARN", f"頭像下載失敗：HTTP {response.status}")
            return None
        body = response.body()
        ctype = (response.headers.get("content-type") or "").lower()
        report["download"].update({"bytes": len(body), "type": ctype})
        if len(body) < 200:
            note("WARN", "頭像檔案太小，已略過")
            return None
        if "png" in ctype and len(body) < 3000:
            # 沒設定照片的帳號，Google 會回傳預設剪影；仍然儲存（使用者要求：不論是否為預設照片都保存）
            report["download"]["placeholder"] = True
            note("INFO", "這個 Google 帳號沒有自訂照片，已儲存 Google 提供的預設頭像")
        ext = "png" if "png" in ctype else "webp" if "webp" in ctype else "gif" if "gif" in ctype else "jpg"
        return body, ext
    except Exception as exc:
        note("WARN", f"取得頭像時發生錯誤：{exc}")
        return None
    finally:
        if debug_dir is not None:
            try:
                debug_dir.mkdir(parents=True, exist_ok=True)
                (debug_dir / "last.json").write_text(_json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
            except Exception:
                pass
        try:
            if page:
                page.close()
        except Exception:
            pass


def cmd_login(mgr: AccountManager, args: list[str] | None = None):
    from playwright.sync_api import sync_playwright

    _mods = _current_mods()

    username = None
    display_name = None
    password = None
    if mgr.list_accounts():
        choice = _choose_login_target(mgr)
        if choice == "cancel":
            note("INFO", "已返回上一部")
            return
        elif choice is None:
            pass
        else:
            if choice["email"].startswith("unknown"):
                note("WARN", "該帳號為舊版遷移，無 Email，請重新輸入新帳號")
            else:
                username = choice["email"]
                display_name = choice["name"]
                note("INFO", f"將為已登入帳號 {display_name} ({username}) 重新登入")
                stored = get_stored_password(choice)
                if stored:
                    password = stored
                    note("INFO", "已透過 sudo 解密並自動帶入密碼，無需再次輸入")
                else:
                    keep = _cfg.get("login.keep_profile") and profile_path(username).is_dir()
                    hint = "，上次的 Google 登入還在的話可直接 Enter" if keep else ""
                    password = getpass.getpass(f"密碼（{username}{hint}）: ")
                    if not password and not keep:
                        note("WARN", "已取消")
                        return

    if username is None:
        username = input("帳號 (Google Email): ").strip()
        if not username:
            note("WARN", "帳號不可為空")
            return
        if len(username) > 254:
            note("WARN", "帳號過長，已截斷")
            username = username[:254]
        if "\n" in username or "\t" in username or " " in username:
            if " " in username:
                note("WARN", "帳號包含空白，已去除")
                username = username.replace(" ", "")
        password = getpass.getpass("密碼: ")
        if not password:
            note("WARN", "密碼不可為空，已取消")
            return
        if len(password) > 512:
            note("WARN", "密碼過長")
            return
        default_name = username.split("@")[0] if "@" in username else username
        custom_name = input(f"帳號名稱 (預設: {default_name}) 直接 Enter 使用預設，或輸入新名稱: ").strip()
        display_name = custom_name if custom_name else default_name
        if mgr.find(display_name):
            note("WARN", f"名稱 '{display_name}' 已存在，將自動處理重複命名")
        if mgr.find(username):
            note("NOTICE", f"帳號 {username} 已存在，登入後將更新 cookie")

    pwd_for_save = password

    profile = profile_path(username)
    if not _cfg.get("login.keep_profile"):
        remove_profile(username)
        profile = None
    returning = profile is not None and profile.is_dir()

    status_line("啟動瀏覽器", "WORK")
    with sync_playwright() as p:
        try:
            show_browser = _mods.show
            browser, context, kept = open_login_context(p, not show_browser, profile)
        except Exception as e:
            note("WARN", f"Playwright 瀏覽器啟動失敗（{e}），改用 headless=True")
            show_browser = False
            browser, context, kept = open_login_context(p, True, profile)
        attach_context_logging(context)
        if kept:
            # 只留 Google 的登入狀態；網站本身每次都重新登入，才拿得到新的 cookie
            context.clear_cookies(domain=re.compile(r"(^|\.)coolenglish\.edu\.tw$"))
        page = context.pages[0] if context.pages else context.new_page()
        status_line("啟動瀏覽器", "OK")
        if profile is not None and not kept:
            note("WARN", "這個帳號的登入環境打不開（可能還有登入視窗開著），這次改用一次性的環境")
        elif returning:
            note("INFO", "使用這個帳號上次的登入環境")

        def show_browser_for_interaction(reason: str) -> bool:
            nonlocal browser, context, page, show_browser, kept
            if show_browser:
                return True
            note("NOTICE", f"{reason}，切換為可見瀏覽器供你完成操作")
            try:
                state = context.storage_state()
                current_url = page.url
                browser.close()
                browser, context, kept = open_login_context(p, False, profile)
                context.add_cookies(state["cookies"])      # 關掉瀏覽器會丟掉驗證進行中的暫時 cookie，補回去
                attach_context_logging(context)
                page = context.pages[0] if context.pages else context.new_page()
                page.goto(current_url, wait_until="domcontentloaded", timeout=20000)
                show_browser = True
                status_line("切換可見瀏覽器", "OK")
                return True
            except Exception as exc:
                status_line("切換可見瀏覽器", "FAILED")
                note("ERR", f"無法顯示瀏覽器：{exc}")
                return False

        status_line("前往登入頁", "WORK")
        try:
            page.goto(LOGIN_URL, wait_until="domcontentloaded")
        except Exception as e:
            status_line("前往登入頁", "FAILED")
            note("ERR", f"無法載入登入頁：{e}")
            try:
                browser.close()
            except Exception:
                pass
            return
        status_line("前往登入頁", "OK")

        status_line("確認頁面結構", "WORK")
        google_link = page.locator('a[href*="oauth2/login.php?id=2"]')
        if google_link.count() == 0:
            status_line("確認頁面結構", "FAILED")
            note("ERR", "找不到 Google 登入按鈕，網站結構可能已變更")
            try:
                browser.close()
            except Exception:
                pass
            return
        status_line("確認頁面結構", "OK")

        status_line("點擊 Google 登入", "WORK")
        try:
            _open_google(page, context, google_link.first, username)
            page.wait_for_load_state("domcontentloaded")
            stage = _google_stage(page, username)
        except Exception as e:
            status_line("點擊 Google 登入", "FAILED")
            note("ERR", f"點擊後導頁失敗：{e}")
            try:
                browser.close()
            except Exception:
                pass
            return
        status_line("點擊 Google 登入", "OK")

        if stage == "site":
            note("INFO", "Google 還記得這個帳號，不用再輸入密碼")
        if stage == "email":
            status_line("輸入 Google 帳號", "WORK")
            try:
                email_input = page.locator("#identifierId")
                email_input.wait_for(state="visible", timeout=15000)
                email_input.wait_for(state="visible", timeout=5000)
                for _ in range(5):
                    if email_input.is_enabled() and email_input.is_editable():
                        break
                    page.wait_for_timeout(400)
                email_input.click(timeout=5000)
                email_input.fill(username)
                for _ in range(3):
                    try:
                        if email_input.input_value(timeout=2000) == username:
                            break
                    except Exception:
                        pass
                    page.wait_for_timeout(300)
                    email_input.fill(username)
                if email_input.input_value(timeout=2000) != username:
                    raise RuntimeError("帳號欄位驗證失敗，可能是頁面尚未就緒")
                page.locator("#identifierNext").click()
            except Exception as e:
                status_line("輸入 Google 帳號", "FAILED")
                note("ERR", f"找不到帳號輸入框或填入失敗：{e}")
                try:
                    browser.close()
                except Exception:
                    pass
                return
            status_line("輸入 Google 帳號", "OK")

        _skip_password = stage == "site"
        if not _skip_password:
            status_line("等待密碼輸入框", "WORK")
        try:
            if _skip_password:
                raise _Done
            if not password:
                raise RuntimeError("這次沒有輸入密碼，而 Google 要求重新輸入")
            password_input = page.locator('input[name="Passwd"][type="password"]')
            password_input.wait_for(state="visible", timeout=20000)
            for _ in range(10):
                try:
                    if password_input.is_visible() and password_input.is_enabled() and password_input.is_editable():
                        break
                except Exception:
                    pass
                page.wait_for_timeout(500)
            page.wait_for_timeout(800)
            password_input.click(timeout=5000)
        except _Done:
            pass
        except Exception as e:
            status_line("等待密碼輸入框", "FAILED")
            if show_browser_for_interaction("偵測到額外登入驗證"):
                note("NOTICE", "請在瀏覽器完成驗證（2FA／安全金鑰／通行密鑰）；程式會自動偵測登入完成，最多等待 5 分鐘")
                _skip_password = True
                _wait_for_login(page)
            else:
                note("ERR", f"沒有出現密碼欄位（可能需 2FA 或帳號不存在）：{e}")
                try:
                    browser.close()
                except Exception:
                    pass
                return
        if not _skip_password:
            status_line("等待密碼輸入框", "OK")

        if not _skip_password:
            status_line("輸入密碼", "WORK")
            _fill_ok = False
            try:
                for attempt in range(1, 4):
                    try:
                        password_input.click(timeout=3000)
                    except Exception:
                        pass
                    try:
                        password_input.fill("")
                    except Exception:
                        pass
                    page.wait_for_timeout(200)
                    try:
                        password_input.fill(password)
                    except Exception as e:
                        try:
                            password_input.press("Control+A")
                            password_input.press("Backspace")
                            password_input.type(password, delay=30)
                        except Exception:
                            raise e
                    page.wait_for_timeout(400)
                    try:
                        actual = password_input.input_value(timeout=2000)
                        if actual == password:
                            _fill_ok = True
                            break
                        else:
                            note("WARN", f"密碼欄位驗證失敗 (嘗試 {attempt}/3)：實際長度 {len(actual)} ≠ 預期 {len(password)}，重試...")
                            continue
                    except Exception as ve:
                        note("WARN", f"讀取密碼欄位失敗 (嘗試 {attempt}/3)：{ve}")
                        continue
                if not _fill_ok:
                    raise RuntimeError("密碼欄位多次填入後仍為空或不符，可能是頁面未就緒或被遮擋")
            except Exception as e:
                status_line("輸入密碼", "FAILED")
                note("ERR", f"填入密碼失敗：{e}")
                try:
                    del password
                except Exception:
                    pass
                try:
                    browser.close()
                except Exception:
                    pass
                return
            finally:
                pass
            status_line("輸入密碼", "OK")

            status_line("送出密碼", "WORK")
            try:
                try:
                    _v = password_input.input_value(timeout=1000)
                    if not _v:
                        raise RuntimeError("送出前偵測到密碼欄位仍為空，已阻擋送出，請重試")
                except RuntimeError:
                    raise
                except Exception:
                    pass
                password_input.press("Enter")
                page.wait_for_load_state("domcontentloaded")
            except Exception as e:
                status_line("送出密碼", "FAILED")
                note("ERR", f"送出後發生問題：{e}")
                try:
                    del password
                except Exception:
                    pass
                try:
                    browser.close()
                except Exception:
                    pass
                return
            finally:
                try:
                    del password
                except Exception:
                    pass
            status_line("送出密碼", "OK")

        status_line("檢查登入後導向", "WORK")
        _reached = False
        for _ in range(20):
            cur_url = page.url
            try:
                html_snip = page.content()[:8000]
                challenge_text = html_snip.lower()
                has_challenge = any(
                    marker in challenge_text
                    for marker in (
                        "2-step verification", "two-step verification",
                        "two factor", "雙重驗證", "驗證碼",
                        "verification code", "security key",
                        "choose how you want to verify",
                    )
                )
                if has_challenge and not _reached:
                    show_browser_for_interaction("偵測到雙重驗證或額外安全確認")
                has_logout = (
                    "logout.php" in html_snip
                    or "登出" in html_snip
                    or "個人檔案" in html_snip
                    or "time_view_detail" in html_snip
                    or page.locator("a[href*='logout.php']").count() > 0
                )
                if not has_logout:
                    try:
                        page.wait_for_selector("a[href*='logout.php']", timeout=400)
                        has_logout = True
                    except Exception:
                        pass
            except Exception:
                has_logout = False
            if _on_site(cur_url) and has_logout:
                _reached = True
                break
            if _on_site(cur_url):
                try:
                    cont = page.locator('a:has-text("繼續"), button:has-text("繼續"), a:has-text("Continue"), button:has-text("Continue"), a:has-text("綁定"), button:has-text("綁定"), a:has-text("確認")')
                    if cont.count() > 0 and cont.first.is_visible():
                        cont.first.click()
                        page.wait_for_load_state("domcontentloaded")
                        page.wait_for_timeout(400)
                        continue
                except Exception:
                    pass
                try:
                    acc_choice = page.locator('div:has-text("選擇帳號") a, div.account a')
                    if acc_choice.count() > 0 and acc_choice.first.is_visible():
                        acc_choice.first.click()
                        page.wait_for_load_state("domcontentloaded")
                except Exception:
                    pass
            else:
                try:
                    cont2 = page.locator('a:has-text("繼續"), button:has-text("繼續")')
                    if cont2.count() > 0 and cont2.first.is_visible():
                        cont2.first.click()
                except Exception:
                    pass
            page.wait_for_timeout(300)
        if not _reached and show_browser_for_interaction("偵測到額外頁面（雙重綁定／帳號選擇／2FA）"):
            note("NOTICE", "請在瀏覽器視窗完成驗證（安全金鑰／通行密鑰／手機確認等）；完成後自動繼續，最多等待 5 分鐘")
            _reached = _wait_for_login(page)
        try:
            final_is_profile_gate = _looks_like_profile_verification(page.content(), page.url)
        except Exception:
            final_is_profile_gate = False
        if final_is_profile_gate:
            show_browser_for_interaction("偵測到需要填寫的帳號驗證資料")
            note("NOTICE", "請在 Playwright 瀏覽器完成驗證或補填資料；程式會自動等待")
            completed = False
            for _ in range(600):
                try:
                    current_html = page.content()
                    current_cookies = context.cookies()
                    still_profile_gate = _looks_like_profile_verification(
                        current_html, page.url
                    )
                    if not still_profile_gate and (
                        "logout.php" in current_html
                        or "登出" in current_html
                        or _has_valid_moodle_session(current_cookies)
                    ):
                        completed = True
                        break
                except Exception:
                    pass
                page.wait_for_timeout(500)
            if not completed:
                note("ERR", "驗證資料尚未完成，未儲存 cookie；請完成後重新執行 cool -l")
                return
        if not (_is_logged_in(page) or _wait_for_login(page, 5)):
            status_line("檢查登入後導向", "FAILED")
            from urllib.parse import urlsplit
            where = urlsplit(page.url)
            note("ERR", f"登入沒有完成（停在 {where.hostname}{where.path}），未儲存任何資料")
            note("NOTICE", "請用 cool -l > /show 重試，並在瀏覽器視窗完成驗證")
            try:
                browser.close()
            except Exception:
                pass
            return
        status_line("檢查登入後導向", "OK")

        _detected_uid = None
        try:
            html_for_id = page.content()
            m = re.search(r'time_view_detail_by_people\.php\?id=(\d+)', html_for_id)
            if m:
                _detected_uid = m.group(1)
            else:
                m2 = re.search(r'"userId"\s*:\s*(\d+)', html_for_id)
                if m2 and m2.group(1) not in ("0","1"):
                    _detected_uid = m2.group(1)
        except Exception:
            _detected_uid = None
        _avatar = None
        try:
            cookies = context.cookies()
            status_line("取得 Google 頭像", "WORK")
            _avatar = _fetch_google_avatar(context, PROJECT_DIR / "avatars" / "_debug")
            status_line("取得 Google 頭像", "OK" if _avatar else "SKIP")
        finally:
            try:
                browser.close()
            except Exception:
                pass

    coolenglish_cookies = [c for c in cookies if "coolenglish.edu.tw" in c["domain"]]
    if not coolenglish_cookies:
        status_line("擷取登入 cookie", "FAILED")
        note("ERR", "沒有抓到 cookie，登入可能未成功，請重試 login")
        return
    if not _has_valid_moodle_session(coolenglish_cookies):
        status_line("擷取登入 cookie", "FAILED")
        note("ERR", "未偵測到有效的 MoodleSession cookie；目前可能停在驗證或補填頁，請完成後重試")
        return

    status_line("擷取登入 cookie", "OK")

    COOKIE_DIR.mkdir(parents=True, exist_ok=True)
    safe_email = _sanitize_filename(username)
    cookie_file = COOKIE_DIR / f"{safe_email}.txt"
    try:
        cookie_file.resolve().relative_to(COOKIE_DIR.resolve())
    except Exception:
        safe_email = "user_" + hashlib.sha256(username.encode()).hexdigest()[:12]
        cookie_file = COOKIE_DIR / f"{safe_email}.txt"
    save_netscape_cookies(coolenglish_cookies, cookie_file)
    acc = mgr.add_or_update(username, cookie_file, display_name, password=pwd_for_save, user_id=_detected_uid)
    if _avatar:
        try:
            avatar_dir = PROJECT_DIR / "avatars"
            avatar_dir.mkdir(parents=True, exist_ok=True)
            for old in avatar_dir.glob(f"{safe_email}.*"):
                old.unlink()
            avatar_path = avatar_dir / f"{safe_email}.{_avatar[1]}"
            avatar_path.write_bytes(_avatar[0])
            acc["avatar_file"] = f"avatars/{avatar_path.name}"
            mgr._save()
            note("INFO", f"已儲存 Google 頭像：{avatar_path.name}")
        except Exception as exc:
            note("WARN", f"頭像儲存失敗：{exc}")
    if _detected_uid:
        note("INFO", f"已記錄 userId：{_detected_uid}，供 cool -t 直接使用")
    try:
        mgr.path.chmod(0o600)
    except Exception:
        pass
    try:
        PASSWD_FILE.chmod(0o600)
    except Exception:
        pass
    try:
        cookie_file.chmod(0o600)
    except Exception:
        pass
    try:
        del pwd_for_save
    except Exception:
        pass
    status_line("儲存帳號資訊", "DONE")
    note("INFO", f"已儲存帳號：{acc['name']} ({acc['email']}) -> {cookie_file} ({len(coolenglish_cookies)} 筆 cookie)")
    note("NOTICE", "可用 cool -a 管理帳號，cool -t 顯示時數")
    status_line("全部完成", "OK")

def cmd_show(mgr: AccountManager, mode: str = "account"):
    accounts = mgr.list_accounts()
    if not accounts:
        status_line("帳號清單", "WARN")
        note("INFO", "尚未登入任何帳號，請執行： -l / --login")
        if LEGACY_COOKIE.exists():
            note("INFO", f"發現舊版 {LEGACY_COOKIE}，將於下次 login 時自動遷移")
        return

    if mode == "url":
        saved_groups = load_course_groups()
        print(f"\n{CYAN}=== 已儲存的課程連結組 ==={RESET}\n")
        if saved_groups:
            for group in saved_groups:
                print(f"{YELLOW}[{group['name']}]{RESET}")
                for url in group["urls"]:
                    print(f"  {url}")
            print(f"\n{DIM}使用 cool -g 執行連結組，或 cool -u 新增/刪除連結{RESET}\n")
        else:
            print(f"  {YELLOW}(目前清單為空){RESET}")
            print(f"  {DIM}請使用 cool -u 新增課程連結。{RESET}\n")
        return

    # mode == "account" (預設帳號管理模式)
    print(f"\n{CYAN}=== 帳號管理清單 (cool -A / cool --ALL) ==={RESET}\n")
    print(f"{CYAN}共 {len(accounts)} 個已儲存帳號：{RESET}\n")
    for idx, acc in enumerate(accounts, 1):
        try:
            cookie_path = (PROJECT_DIR / acc["cookie_file"]).resolve()
            _allowed = [PROJECT_DIR.resolve(), _BASE.resolve()]
            if not any(str(cookie_path).startswith(str(a)) for a in _allowed):
                note("WARN", f"帳號 {acc['name']} 的 cookie 路徑異常，已略過")
                continue
        except Exception:
            cookie_path = PROJECT_DIR / acc.get("cookie_file","")
        exists = cookie_path.exists()
        expiry_info = ""
        if exists:
            try:
                mtime = datetime.fromtimestamp(cookie_path.stat().st_mtime).strftime("%Y-%m-%d %H:%M")
                expiry_info = f"{DIM}更新: {mtime}{RESET}"
            except Exception:
                pass
            status = f"{GREEN}● 正常{RESET}"
        else:
            status = f"{RED}● 缺少 cookie 檔{RESET}"
            expiry_info = f"{RED}{acc['cookie_file']} 不存在{RESET}"

        print(f"  {YELLOW}[{idx}]{RESET} {MAGENTA}{acc['name']}{RESET}  {status}  {expiry_info}")
        print(f"      {DIM}帳號:{RESET} {acc['email']}")
        if acc.get("password_enc"):
            pwd_len = acc.get("password_len")
            if pwd_len is None:
                try:
                    pwd_len = len(decrypt_password(acc["password_enc"]))
                except Exception:
                    pwd_len = 3
            masked = "*" * pwd_len
            if has_sudo_cached():
                try:
                    pwd_plain = decrypt_password(acc["password_enc"])
                    print(f"      {DIM}密碼:{RESET} {pwd_plain} {DIM}(sudo 解密){RESET}")
                except Exception:
                    print(f"      {DIM}密碼:{RESET} {masked} {DIM}(解密失敗){RESET}")
            else:
                print(f"      {DIM}密碼:{RESET} {masked} {DIM}(需 sudo 才顯示){RESET}")
        else:
            print(f"      {DIM}密碼:{RESET} {DIM}未儲存（舊帳號請 cool -l 重登）{RESET}")
        print(f"      {DIM}檔案:{RESET} {acc['cookie_file']}")
        if acc.get("created_at"):
            print(f"      {DIM}建立:{RESET} {acc['created_at']}")
        print()
    print(f"{DIM}提示：cool -n 可重新命名，cool -t 顯示時數{RESET}\n")

def cmd_account(mgr: AccountManager, args: list[str] = None):
    """帳號管理與切換選單 (-a)，保留原本的帳號操作流程。"""
    if args:
        note("WARN", f"cool -a 不接受額外參數：{' '.join(args)}")
        return

    accounts = mgr.list_accounts()
    if not accounts:
        status_line("帳號清單", "WARN")
        note("INFO", "尚未登入任何帳號，請先執行： cool -l")
        return

    chosen = _choose_account_interactive(mgr, "已儲存的帳號列表 (選擇以切換/檢視)")
    if not chosen:
        return

    cmd_status(mgr, [chosen])
    print(f"\n{CYAN}目前選定帳號：{RESET}{MAGENTA}{chosen['name']}{RESET} ({chosen['email']})")
    note("INFO", f"Cookie 檔案：{chosen['cookie_file']}")

def cmd_name(mgr: AccountManager, args: list[str]):
    if args:
        note("WARN", "cool -n 不接受額外參數，請直接使用 cool -n 並選擇重新命名對象")
        return

    picked = _arrow_pick(["帳號", "連結組"], f"{CYAN}重新命名對象{RESET}")
    if _is_windows_tty():
        if picked is None:
            note("INFO", "已取消")
            return
        target = str(picked + 1)
    else:
        print("\n重新命名對象：")
        print("  1. 帳號")
        print("  2. 連結組")
        try:
            target = input("請選擇 1/2（Enter 返回）：").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            return
    if target == "1":
        if not mgr.list_accounts():
            note("INFO", "尚未登入任何帳號，請先 cool -l。")
            return
        account = _choose_account_interactive(mgr, "請選擇要重新命名的帳號")
        if not account:
            return
        try:
            new_name = input(f"請輸入新名稱（原：{account['name']}，Enter 取消）：").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            return
        if not new_name:
            note("INFO", "已取消。")
            return
        renamed, old_name = mgr.rename(account["name"], new_name)
        if renamed is None:
            status_line("重新命名", "FAILED")
            note("ERR", old_name)
            return
        status_line("帳號重新命名", "DONE")
        note("INFO", f"已將「{old_name}」重新命名為「{renamed['name']}」。")
        return

    if target != "2":
        return
    groups = load_course_groups()
    if not groups:
        note("INFO", "尚未儲存連結組，請先 cool -u 新增連結。")
        return
    if _is_windows_tty():
        sel = _arrow_pick(
            [f"[{str(g.get('category') or g['name'])}] {g['name']} ({len(g['urls'])} 個連結)" for g in groups],
            f"{CYAN}選擇要重新命名的連結組{RESET}",
        )
        if sel is None:
            note("INFO", "已取消")
            return
        picked_index = sel
    else:
        picked_index = None
        print("\n已儲存連結組：")
        for index, group in enumerate(groups, 1):
            category = str(group.get("category") or group["name"])
            print(f"  {index}. [{category}] {group['name']} ({len(group['urls'])} 個連結)")
    try:
        index = picked_index if picked_index is not None else int(input("選擇要重新命名的連結組：").strip()) - 1
        if not 0 <= index < len(groups):
            raise ValueError
        old_name = groups[index]["name"]
        new_name = input(f"請輸入新名稱（原：{old_name}，Enter 取消）：").strip()
    except (ValueError, EOFError, KeyboardInterrupt):
        print()
        note("INFO", "已取消或選項無效。")
        return
    if not new_name:
        note("INFO", "已取消。")
        return
    if any(group["name"] == new_name for i, group in enumerate(groups) if i != index):
        note("ERR", "已有同名連結組，請使用不同名稱。")
        return
    groups[index]["name"] = new_name
    save_course_groups(groups)
    status_line("連結組重新命名", "DONE")
    note("INFO", f"已將「{old_name}」重新命名為「{new_name}」。")

def cmd_status(mgr: AccountManager, selected=None):
    """Check every stored cookie against the live website."""
    import urllib.error
    import urllib.request

    accounts = mgr.list_accounts()
    if not accounts:
        status_line("整體狀態", "WARN")
        note("INFO", "無帳號，請 -l 登入")
        return
    if selected is not None:
        accounts = selected
    for acc in accounts:
        raw = acc.get("cookie_file","")
        p = None
        for base in [_BASE, PROJECT_DIR]:
            try:
                cand = base / raw
                if cand.exists():
                    p = cand
                    break
            except Exception:
                continue
        if p is None:
            try:
                p = Path(raw)
            except Exception:
                p = PROJECT_DIR / raw
        if not p.exists():
            status_line(f"帳號 {acc['name']}", "FAILED")
            note("ERR", f"  遺失檔案: {acc['cookie_file']}")
            continue

        try:
            cookie_pairs = []
            for line in p.read_text(encoding="utf-8").splitlines():
                if line.startswith("#HttpOnly_"):
                    line = line[len("#HttpOnly_"):]
                if not line or line.startswith("#"):
                    continue
                fields = line.split("\t")
                if len(fields) >= 7:
                    cookie_pairs.append(f"{fields[5]}={fields[6]}")
            if not cookie_pairs:
                raise ValueError("cookie 檔案沒有可用內容")

            target_url = f"{BASE_URL}/user/profile.php"
            stored_uid = acc.get("user_id")
            if stored_uid and str(stored_uid) not in ("0", "1"):
                target_url = f"{BASE_URL}/time/time_view_detail_by_people.php?id={stored_uid}"
            request = urllib.request.Request(
                target_url,
                headers={"User-Agent": UA, "Cookie": "; ".join(cookie_pairs)},
            )
            class _NoRedirect(urllib.request.HTTPRedirectHandler):
                def redirect_request(self, req, fp, code, msg, headers, newurl):
                    return None
            opener = urllib.request.build_opener(_NoRedirect)
            try:
                response = opener.open(request, timeout=int(_cfg.get("net.check_timeout")))
                final_url = response.geturl()
                body = response.read(4096).decode("utf-8", errors="replace")
                valid = "login" not in final_url.lower() and "logintoken" not in body[:3000]
                reason = "網站接受 cookie" if valid else "網站要求重新登入"
            except urllib.error.HTTPError as error:
                location = error.headers.get("Location", "") if error.headers else ""
                valid = error.code not in (301, 302, 303, 307, 308)
                reason = f"HTTP {error.code}" if valid else f"導向登入頁：{location or 'login'}"
        except Exception as error:
            valid = False
            reason = str(error)

        status_line(
            f"帳號 {acc['name']} ({acc['email']})",
            "OK" if valid else "FAILED",
        )
        note("INFO" if valid else "WARN", f"  cookie：{reason}")

__all__ = [name for name in globals() if not name.startswith("__")]
