"""更新：檢查 GitHub Releases、下載、驗證、暫存、套用（失敗會自動復原）。

只用標準函式庫，所以命令列版（/update）和桌面版（按鈕）共用同一份，也能單獨執行：
    python updater.py check [--force]     看有沒有新版（6 小時內用快取）
    python updater.py download            下載、驗證、解壓到暫存區
    python updater.py apply [--pid N] [--restart]   套用暫存區（等 N 號程式結束再換檔）
    python updater.py rollback            還原上一次更新前的檔案

安全：
  * 只連 api.github.com，下載網址必須是這個專案的 Releases（https）。
  * 一定要有 SHA-256（GitHub 會替每個 Release 檔案算好）才會套用，對不上就丟掉。
  * 解壓時擋掉 ..、絕對路徑、不在白名單的位置；帳號、密碼、Cookie 這類個人檔案永遠不碰。
  * 套用過程先備份，任何一步失敗就整批還原。
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
import zipfile
from pathlib import Path

REPO = "jus2p1rs0n/CLI"
_TEST_API = os.environ.get("COOL_UPDATE_API", "")            # 只給測試用：指到本機假的伺服器
API = _TEST_API or f"https://api.github.com/repos/{REPO}/releases/latest"
ALLOWED_PREFIX = f"https://github.com/{REPO}/releases/download/"
UA = "cool-updater"
ROOT = Path(os.environ.get("COOL_UPDATE_ROOT") or Path(__file__).resolve().parent.parent)
STATE = ROOT / ".update"
CACHE_HOURS = 6
MAX_DOWNLOAD = 400 * 1024 * 1024
MAX_EXTRACT = 1024 * 1024 * 1024

ALLOWED_DIRS = ("app/", "cli/", "qml/", "xterm/", "assets/")
ALLOWED_FILES = {"setup-app.bat", "setup-cli.bat", "setup.ps1", "使用說明.txt", "manifest.json", "LICENSE", "THIRD_PARTY_NOTICES.md"}
# 個人資料：就算更新包裡有，也絕不寫入
PROTECTED = re.compile(r"(^|/)(accounts\.json|credentials\.json|urls\.txt|colors\.json|link_kinds\.json|cli_settings\.json|"
                       r"focus_log\.json|reports\.json|\.cool_passwd|cookies|avatars|profiles|__pycache__)(/|$)|\.pyc$")


class UpdateError(Exception):
    pass


def _out(**kw) -> None:
    print(json.dumps(kw, ensure_ascii=False), flush=True)


# ───────────────────────── 版本 ─────────────────────────
def current_version() -> str:
    try:
        m = re.search(r'VERSION\s*=\s*"([^"]+)"', (ROOT / "cli" / "version.py").read_text(encoding="utf-8"))
        return m.group(1) if m else "0"
    except Exception:
        return "0"


def _ver(s: str) -> tuple:
    return tuple(int(x) for x in re.findall(r"\d+", s.split("-")[0])[:3]) or (0,)


def layout() -> dict:
    """這個資料夾能不能自動更新。用 git 抓下來的專案請自己 git pull，不要被覆蓋。"""
    if (ROOT / ".git").exists():
        return {"kind": "git", "ok": False, "why": "這份是用 git 抓下來的，請用 git pull 更新。"}
    if not (ROOT / "cli" / "version.py").is_file():
        return {"kind": "unknown", "ok": False, "why": "找不到安裝資料夾。"}
    return {"kind": "install" if (ROOT / "app" / "coolqml.exe").is_file() else "cli", "ok": True, "why": ""}


# ───────────────────────── 網路 ─────────────────────────
def _open(url: str, timeout: float = 20):
    req = urllib.request.Request(url, headers={"User-Agent": UA, "Accept": "application/vnd.github+json"})
    return urllib.request.urlopen(req, timeout=timeout)


def _url_ok(url: str) -> bool:
    if _TEST_API:
        from urllib.parse import urlparse
        u = urlparse(_TEST_API)
        return url.startswith(f"{u.scheme}://{u.netloc}/")
    return url.startswith(ALLOWED_PREFIX)


def _small(url: str) -> str:
    if not _url_ok(url):
        raise UpdateError("雜湊檔的網址不是這個專案的 Releases。")
    with _open(url) as r:
        return r.read(65536).decode("utf-8", "replace")


def _pick(assets: list, ver: str) -> dict | None:
    """優先用只含程式碼的小更新包，沒有才用完整包。"""
    want = [(f"Cool-Desktop-update-v{ver}.zip", False), (f"Cool-Desktop-win64-v{ver}.zip", True)]
    for name, full in want:
        for a in assets:
            if a.get("name") == name:
                return {"name": name, "url": a.get("browser_download_url", ""), "size": int(a.get("size") or 0),
                        "digest": a.get("digest") or "", "full": full}
    return None


def _sha_for(asset: dict, assets: list) -> str:
    d = asset.get("digest", "")
    if d.lower().startswith("sha256:"):
        return d.split(":", 1)[1].strip().lower()
    for a in assets:                                            # 也接受 Release 附的 .sha256 或 SHA256SUMS.txt
        if a.get("name") in (asset["name"] + ".sha256", "SHA256SUMS.txt"):
            for ln in _small(a.get("browser_download_url", "")).splitlines():
                m = re.match(r"\s*([0-9a-fA-F]{64})\s+\*?(\S+)?", ln)
                if m and (not m.group(2) or m.group(2) == asset["name"]):
                    return m.group(1).lower()
    return ""


def check(force: bool = False) -> dict:
    lay = layout()
    cache = STATE / "cache.json"
    if not force and cache.is_file():
        try:
            c = json.loads(cache.read_text(encoding="utf-8"))
            if time.time() - c.get("checkedAt", 0) < CACHE_HOURS * 3600 and c.get("current") == current_version():
                c["cached"] = True
                c["layout"] = lay
                return c
        except Exception:
            pass
    res = {"current": current_version(), "latest": current_version(), "available": False, "notes": "", "page": "",
           "asset": None, "layout": lay, "checkedAt": int(time.time()), "blocked": ""}
    try:
        with _open(API) as r:
            data = json.loads(r.read(2_000_000).decode("utf-8"))
    except Exception as e:
        raise UpdateError(f"連不上 GitHub：{e}")
    tag = str(data.get("tag_name", ""))
    latest = tag.lstrip("vV")
    res.update(latest=latest or res["current"], notes=str(data.get("body") or "")[:4000], page=str(data.get("html_url") or ""))
    if latest and _ver(latest) > _ver(res["current"]):
        res["available"] = True
        a = _pick(data.get("assets") or [], latest)
        if not a:
            res["blocked"] = "這個版本沒有附更新檔，請到下載頁取得。"
        elif not _url_ok(a["url"]):
            res["blocked"] = "更新檔的網址不是這個專案的 Releases，已拒絕。"
        else:
            try:
                a["sha256"] = _sha_for(a, data.get("assets") or [])
            except Exception as e:
                a["sha256"] = ""
                res["blocked"] = str(e)
            if not a.get("sha256") and not res["blocked"]:
                res["blocked"] = "這個版本沒有可驗證的 SHA-256，為了安全不自動更新。"
            res["asset"] = {k: a[k] for k in ("name", "url", "size", "full", "sha256")}
    if not lay["ok"]:
        res["blocked"] = res["blocked"] or lay["why"]
    try:
        STATE.mkdir(parents=True, exist_ok=True)
        cache.write_text(json.dumps(res, ensure_ascii=False), encoding="utf-8")
    except Exception:
        pass
    return res


def _qt_version() -> str:
    """已安裝的 Qt 執行環境版本；沒有桌面程式或讀不到就回傳空字串。"""
    dll = ROOT / "app" / "Qt6Core.dll"
    if os.name != "nt" or not dll.is_file():
        return ""
    try:
        import ctypes
        api = ctypes.WinDLL("version")
        size = api.GetFileVersionInfoSizeW(str(dll), None)
        buf = ctypes.create_string_buffer(size)
        ptr, n = ctypes.c_void_p(), ctypes.c_uint()
        if not size or not api.GetFileVersionInfoW(str(dll), 0, size, buf) or not api.VerQueryValueW(buf, "\\", ctypes.byref(ptr), ctypes.byref(n)):
            return ""
        info = ctypes.cast(ptr, ctypes.POINTER(ctypes.c_uint32))
        return f"{info[2] >> 16}.{info[2] & 0xFFFF}.{info[3] >> 16}"
    except Exception:
        return ""


def cached_notice() -> str:
    """命令列開頭提示用：只讀快取，不連網。"""
    try:
        c = json.loads((STATE / "cache.json").read_text(encoding="utf-8"))
        if c.get("available") and c.get("current") == current_version() and not c.get("blocked"):
            return f"有新版本 v{c['latest']}（目前 v{c['current']}），輸入 /update 更新。"
    except Exception:
        pass
    return ""


# ───────────────────────── 下載與暫存 ─────────────────────────
def _safe_rel(name: str) -> str | None:
    n = name.replace("\\", "/")
    if not n or n.endswith("/") or n.startswith("/") or re.match(r"^[A-Za-z]:", n) or "\x00" in n:
        return None
    parts = n.split("/")
    if any(p in ("", ".", "..") for p in parts):
        return None
    return n


def download(progress=None) -> dict:
    res = check(force=True)
    if not res["layout"]["ok"]:
        raise UpdateError(res["layout"]["why"])
    if not res["available"]:
        raise UpdateError("已經是最新版。")
    if res["blocked"] or not res["asset"]:
        raise UpdateError(res["blocked"] or "沒有可用的更新檔。")
    a = res["asset"]
    if a["size"] > MAX_DOWNLOAD:
        raise UpdateError("更新檔大得不合理，已拒絕。")
    dl = STATE / "download"
    if STATE.exists():
        shutil.rmtree(STATE / "staged", ignore_errors=True)
        shutil.rmtree(dl, ignore_errors=True)
    dl.mkdir(parents=True, exist_ok=True)
    part = dl / (a["name"] + ".part")
    h = hashlib.sha256()
    got = 0
    with _open(a["url"], timeout=30) as r, open(part, "wb") as f:
        total = int(r.headers.get("Content-Length") or a["size"] or 0)
        while True:
            b = r.read(256 * 1024)
            if not b:
                break
            got += len(b)
            if got > MAX_DOWNLOAD:
                raise UpdateError("下載超過上限，已中止。")
            h.update(b)
            f.write(b)
            if progress:
                progress("download", got, total)
    if h.hexdigest().lower() != a["sha256"]:
        part.unlink(missing_ok=True)
        raise UpdateError("下載的檔案雜湊值對不上，已丟棄（可能被竄改或下載不完整）。")
    if progress:
        progress("verify", got, got)
    zpath = dl / a["name"]
    os.replace(part, zpath)
    staged = STATE / "staged"
    n = _extract(zpath, staged, res["latest"])
    shutil.rmtree(dl, ignore_errors=True)
    (STATE / "ready.json").write_text(json.dumps({"version": res["latest"], "files": n, "from": res["current"]}), encoding="utf-8")
    return {"version": res["latest"], "files": n}


def _extract(zpath: Path, dest: Path, version: str) -> int:
    dest.mkdir(parents=True, exist_ok=True)
    count = total = 0
    with zipfile.ZipFile(zpath) as z:
        infos = [i for i in z.infolist() if not i.is_dir()]
        firsts = {i.filename.replace("\\", "/").split("/")[0] for i in infos}
        strip = ""
        if len(firsts) == 1:                                     # Compress-Archive 會多包一層資料夾
            only = next(iter(firsts))
            if only not in ALLOWED_FILES and (only + "/") not in ALLOWED_DIRS:
                strip = only + "/"
        for i in infos:
            name = i.filename.replace("\\", "/")
            if strip:
                if not name.startswith(strip):
                    continue
                name = name[len(strip):]
            rel = _safe_rel(name)
            if rel is None:
                raise UpdateError(f"更新檔裡有不安全的路徑：{i.filename}")
            if (i.external_attr >> 16) & 0o170000 == 0o120000:
                raise UpdateError(f"更新檔裡有捷徑檔：{i.filename}")
            if not (rel in ALLOWED_FILES or rel.startswith(ALLOWED_DIRS)):
                continue
            if rel.startswith("app/") and not (ROOT / "app" / "coolqml.exe").is_file():
                continue                                         # 只用命令列的安裝沒有桌面程式
            if PROTECTED.search(rel):
                continue
            total += i.file_size
            if total > MAX_EXTRACT:
                raise UpdateError("解壓後大得不合理，已中止。")
            target = (dest / rel)
            if dest.resolve() not in target.resolve().parents:
                raise UpdateError(f"更新檔裡有跳出資料夾的路徑：{i.filename}")
            target.parent.mkdir(parents=True, exist_ok=True)
            with z.open(i) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst, 256 * 1024)
            count += 1
    man = dest / "manifest.json"
    if man.is_file():
        try:
            data = json.loads(man.read_text(encoding="utf-8"))
            v, need = str(data.get("version", "")), str(data.get("qt", ""))
        except Exception:
            v = need = ""
        if v and v.lstrip("vV") != version:
            raise UpdateError("更新檔內的版本與 Release 標示不一致，已拒絕。")
        have = _qt_version()                                     # 小更新包不含 Qt；太舊的話換了執行檔會打不開
        if need and have and _ver(have) < _ver(need):
            raise UpdateError(f"這一版需要新的執行環境（Qt {need}，目前是 {have}），請到專案首頁重新下載 ZIP。你的帳號和設定會留著。")
    if count == 0:
        raise UpdateError("更新檔裡沒有可套用的檔案。")
    return count


# ───────────────────────── 套用與復原 ─────────────────────────
def _wait_pid(pid: int, seconds: float) -> None:
    if pid <= 0:
        return
    end = time.time() + seconds
    while time.time() < end:
        try:
            if os.name == "nt":
                out = subprocess.run(["tasklist", "/FI", f"PID eq {pid}", "/NH"], capture_output=True, text=True, creationflags=0x08000000).stdout
                if str(pid) not in out:
                    return
            else:
                os.kill(pid, 0)
        except ProcessLookupError:
            return
        except Exception:
            return
        time.sleep(0.4)
    raise UpdateError("應用程式沒有結束，無法換檔。請先關閉它再試一次。")


def _replace_retry(src: Path, dst: Path, seconds: float = 20) -> None:
    end = time.time() + seconds
    tmp = dst.with_name(dst.name + ".new")
    while True:
        try:
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, tmp)
            os.replace(tmp, dst)
            return
        except PermissionError:
            if time.time() > end:
                tmp.unlink(missing_ok=True)
                raise UpdateError(f"檔案被佔用，換不掉：{dst.name}（請先關閉應用程式）。")
            time.sleep(0.5)


def apply(pid: int = 0, restart: bool = False) -> dict:
    ready = STATE / "ready.json"
    staged = STATE / "staged"
    if not ready.is_file() or not staged.is_dir():
        raise UpdateError("沒有已下載好的更新。")
    info = json.loads(ready.read_text(encoding="utf-8"))
    _wait_pid(pid, 60)
    backup = STATE / "backup"
    shutil.rmtree(backup, ignore_errors=True)
    backup.mkdir(parents=True)
    done: list[tuple[Path, bool]] = []                           # (目的檔, 原本是否存在)
    files = [p for p in staged.rglob("*") if p.is_file()]
    try:
        for p in files:
            rel = p.relative_to(staged).as_posix()
            dst = ROOT / rel
            existed = dst.is_file()
            if existed:
                b = backup / rel
                b.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(dst, b)
            done.append((dst, existed))
            _replace_retry(p, dst)
    except Exception as e:
        for dst, existed in reversed(done):                       # 整批還原
            try:
                if existed:
                    _replace_retry(backup / dst.relative_to(ROOT).as_posix(), dst, 5)
                else:
                    dst.unlink(missing_ok=True)
            except Exception:
                pass
        raise UpdateError(f"更新失敗，已還原成原本的樣子：{e}")
    # 需要的 Python 套件變了，換檔不會自動安裝，要提醒使用者
    req, old = ROOT / "cli" / "requirements.txt", backup / "cli" / "requirements.txt"
    setup = old.is_file() and req.is_file() and old.read_bytes().split() != req.read_bytes().split()
    _record(info.get("from") or "", info["version"])
    (STATE / "last.json").write_text(json.dumps({"from": info.get("from"), "to": info["version"], "at": int(time.time()), "setup": setup}), encoding="utf-8")
    ready.unlink(missing_ok=True)
    shutil.rmtree(staged, ignore_errors=True)
    (STATE / "cache.json").unlink(missing_ok=True)
    if restart and not os.environ.get("COOL_UPDATE_NORESTART"):
        exe = ROOT / "app" / "coolqml.exe"
        if exe.is_file():
            flags = 0x00000008 | 0x00000200 | 0x08000000 if os.name == "nt" else 0   # DETACHED | NEW_PROCESS_GROUP | NO_WINDOW
            subprocess.Popen([str(exe)], cwd=str(exe.parent), creationflags=flags, close_fds=True)
    return {"version": info["version"], "files": len(files), "from": info.get("from") or "", "setup": setup}


def _record(old: str, new: str, undo: bool = False) -> None:
    """記進這台電腦的更新紀錄。單獨執行與當成套件載入都要能用；記不了也不影響更新。"""
    try:
        try:
            from . import changelog
        except ImportError:
            import changelog
        changelog.record(STATE, old, new, undo)
    except Exception:
        pass


def _relaunch() -> None:
    exe = ROOT / "app" / "coolqml.exe"
    if exe.is_file() and not os.environ.get("COOL_UPDATE_NORESTART"):
        flags = 0x00000008 | 0x00000200 | 0x08000000 if os.name == "nt" else 0
        subprocess.Popen([str(exe)], cwd=str(exe.parent), creationflags=flags, close_fds=True)


def rollback() -> dict:
    backup = STATE / "backup"
    if not backup.is_dir():
        raise UpdateError("沒有可還原的備份。")
    n, was = 0, current_version()
    for p in backup.rglob("*"):
        if p.is_file():
            _replace_retry(p, ROOT / p.relative_to(backup).as_posix())
            n += 1
    (STATE / "cache.json").unlink(missing_ok=True)
    if current_version() != was:
        _record(was, current_version(), True)
    return {"files": n}


# ───────────────────────── 命令列版：/update ─────────────────────────
def run_update(args: list[str]) -> bool:
    Y, C, D, R = "\033[33m", "\033[1;36m", "\033[2m", "\033[0m"
    if args and args[0] in ("rollback", "undo"):
        try:
            r = rollback()
            print(f"已還原 {r['files']} 個檔案，請重新開啟 cool。")
            return True
        except UpdateError as e:
            print(f"{Y}{e}{R}")
            return False
    rest = [a for a in args if a not in ("--check", "--force")]
    if rest:
        print(f"不認得的參數：{' '.join(rest)}（/update -h 看用法）")
        return False
    print(f"{C}檢查更新{R}  目前 v{current_version()}")
    try:
        r = check(True)
    except UpdateError as e:
        print(f"{Y}{e}{R}")
        return False
    if not r["available"]:
        print("已經是最新版。")
        return True
    print(f"有新版本 {Y}v{r['latest']}{R}")
    for ln in [x for x in r["notes"].splitlines() if x.strip()][:8]:
        print(f"  {D}{ln.strip()[:100]}{R}")
    if r["blocked"]:
        print(f"{Y}{r['blocked']}{R}")
        if r["page"]:
            print(f"  下載頁：{r['page']}")
        return False
    if "--check" in args:
        print("輸入 /update 來更新。")
        return True
    mb = r["asset"]["size"] / 1048576
    try:
        ans = input(f"下載 {mb:.1f} MB 並更新？（y/N）").strip().lower()
    except (EOFError, KeyboardInterrupt):
        print()
        return False
    if ans not in ("y", "yes", "是"):
        print("先不更新。")
        return True
    def prog(stage, done, total):
        if stage == "download" and total:
            print(f"\r  下載中 {done * 100 // total}%  ", end="", flush=True)
    try:
        download(prog)
        print("\r  下載完成，驗證通過。")
        out = apply(0, False)
    except UpdateError as e:
        print(f"\n{Y}{e}{R}")
        return False
    print(f"已更新到 v{out['version']}（{out['files']} 個檔案）。請關掉再重新開啟 cool；桌面版請重新開啟應用程式。")
    if out["setup"]:
        print(f"{Y}這一版需要新的 Python 套件，請先執行一次 setup-cli.bat（桌面版是 setup-app.bat）。{R}")
    try:
        from . import changelog                                  # 內容讀的是剛換好的 changelog.json
        print()
        for e in changelog.between(out["from"], out["version"]):
            changelog._print(e)
    except Exception:
        pass
    return True


# ───────────────────────── 單獨執行（桌面版用 JSON 行溝通）─────────────────────────
def main(argv: list[str]) -> int:
    for stream in (sys.stdout, sys.stderr):                      # 輸出一律 UTF-8，桌面版才讀得懂中文
        try:
            stream.reconfigure(encoding="utf-8")
        except Exception:
            pass
    cmd = argv[0] if argv else "check"
    try:
        if cmd == "check":
            _out(stage="result", **check("--force" in argv))
        elif cmd == "download":
            def prog(stage, done, total):
                _out(stage=stage, done=done, total=total)
            _out(stage="result", **download(prog))
        elif cmd == "apply":
            pid = int(argv[argv.index("--pid") + 1]) if "--pid" in argv else 0
            try:
                _out(stage="result", **apply(pid, "--restart" in argv))
            except UpdateError as e:
                try:
                    (STATE / "error.txt").write_text(str(e), encoding="utf-8")
                except Exception:
                    pass
                if "--restart" in argv:
                    _relaunch()
                raise
        elif cmd == "rollback":
            _out(stage="result", **rollback())
        else:
            _out(stage="error", error=f"不認得的指令：{cmd}")
            return 2
    except UpdateError as e:
        _out(stage="error", error=str(e))
        return 1
    except Exception as e:
        _out(stage="error", error=f"{type(e).__name__}: {e}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
