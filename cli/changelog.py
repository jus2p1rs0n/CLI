"""更新紀錄：每一版改了什麼，以及這台電腦是哪一天更新的。

內容只寫在 changelog.json，命令列（/changelog）、桌面版、CHANGELOG.md 和 GitHub 發布說明都從它產生：
    python cli/changelog.py --md            產生整份 CHANGELOG.md 的內容
    python cli/changelog.py --notes 1.2.0   產生某一版的 GitHub 發布說明
"""
from __future__ import annotations

import json
import os
import re
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
KINDS = (("new", "新增", "+", "\033[32m"), ("better", "改進", "~", "\033[36m"), ("fixed", "修正", "!", "\033[33m"))


def _ver(s: str) -> tuple:
    return tuple(int(x) for x in re.findall(r"\d+", str(s))[:3]) or (0,)


def load() -> list[dict]:
    try:
        data = json.loads((HERE / "changelog.json").read_text(encoding="utf-8"))
        return sorted((e for e in data if isinstance(e, dict) and e.get("version")), key=lambda e: _ver(e["version"]), reverse=True)
    except Exception:
        return []


def _state() -> Path:
    from_env = os.environ.get("COOL_UPDATE_ROOT")
    return (Path(from_env) if from_env else HERE.parent) / ".update"


def _read(path: Path, default):
    try:
        v = json.loads(path.read_text(encoding="utf-8"))
        return v if isinstance(v, type(default)) else default
    except Exception:
        return default


def history(state: Path | None = None) -> list[dict]:
    """這台電腦更新過的紀錄，舊的在前。1.1.1 以前的更新程式只留最後一次（last.json），一併算進來。"""
    state = state or _state()
    rows = [r for r in _read(state / "history.json", []) if isinstance(r, dict) and r.get("to")]
    last = _read(state / "last.json", {})
    if last.get("to") and not any(r.get("at") == last.get("at") and r.get("to") == last["to"] for r in rows):
        rows.append({k: last[k] for k in ("from", "to", "at") if k in last})
    return sorted(rows, key=lambda r: r.get("at") or 0)


def record(state: Path, old: str, new: str, undo: bool = False) -> None:
    """更新或還原之後記一筆；寫不進去也不影響更新本身。"""
    try:
        rows = history(state)
        row = {"from": old, "to": new, "at": int(time.time())}
        if undo:
            row["undo"] = True
        rows.append(row)
        tmp = state / "history.json.new"
        tmp.write_text(json.dumps(rows[-200:], ensure_ascii=False), encoding="utf-8")
        os.replace(tmp, state / "history.json")
    except Exception:
        pass


def between(old: str, new: str) -> list[dict]:
    return [e for e in load() if _ver(old) < _ver(e["version"]) <= _ver(new)]


# ───────────────────────── 命令列 ─────────────────────────
def _print(e: dict, when: str = "", mark: str = "") -> None:
    Y, D, B, R = "\033[33m", "\033[2m", "\033[1m", "\033[0m"
    print(f"{Y}v{e['version']}{R}  {B}{e.get('title', '')}{R}  {D}{e.get('date', '')}{R}{mark}")
    if when:
        print(f"  {D}{when}{R}")
    for key, label, sign, color in KINDS:
        for item in e.get(key) or []:
            print(f"  {color}{sign} {label}{R}  {item}")
    print()


def show(args: list[str]) -> bool:
    from .updater import current_version
    entries, cur = load(), current_version()
    if not entries:
        print("找不到更新紀錄（cli/changelog.json）。")
        return False
    if args and args[0] in ("history", "mine"):
        rows = history()
        if not rows:
            print(f"這台電腦還沒有更新過，目前是 v{cur}。")
            return True
        for r in rows:
            t = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(r.get("at") or 0))
            print(f"  {t}  v{r.get('from') or '?'} {'還原成' if r.get('undo') else '更新到'} v{r['to']}")
        return True
    pick = entries if args and args[0] in ("all", "--all") else entries[:2]
    if args and pick is not entries:
        pick = [e for e in entries if _ver(e["version"]) == _ver(args[0])] if re.fullmatch(r"[vV]?\d+(\.\d+){0,2}", args[0]) else []
        if not pick:
            print(f"沒有 {args[0]} 這一版。有的版本：{'、'.join('v' + e['version'] for e in entries)}")
            return False
    when = {r["to"]: r.get("at") for r in history() if not r.get("undo")}
    print()
    for e in pick:
        at = when.get(e["version"])
        _print(e, time.strftime("你在 %Y-%m-%d %H:%M:%S 更新到這一版", time.localtime(at)) if at else "", "  \033[32m目前版本\033[0m" if e["version"] == cur else "")
    if len(pick) < len(entries) and not args:
        print("\033[2m/changelog all 看全部，/changelog 1.1.0 看某一版，/changelog history 看你的更新時間\033[0m")
    return True


def notice() -> str:
    """更新後第一次開 cool 時提示一次。"""
    from .updater import current_version
    path = _state() / "last.json"
    last = _read(path, {})
    if not last.get("to") or last.get("seenCli") or _ver(last["to"]) != _ver(current_version()):
        return ""
    last["seenCli"] = True
    try:
        path.write_text(json.dumps(last), encoding="utf-8")
    except Exception:
        return ""
    return f"已更新到 v{last['to']}，輸入 /changelog 看這次改了什麼。"


# ───────────────────────── 產生文件 ─────────────────────────
def _md(e: dict, head: str = "") -> str:
    out = [head] if head else []
    for key, label, _, _ in KINDS:
        if e.get(key):
            out += [f"### {label}", "", *(f"- {x}" for x in e[key]), ""]
    return "\n".join(out)


def main(argv: list[str]) -> int:
    sys.stdout.reconfigure(encoding="utf-8", newline="\n")
    if argv[:1] == ["--md"]:
        print("# 更新紀錄\n\n這份檔案由 `python cli/changelog.py --md` 從 `cli/changelog.json` 產生，請改那一份。\n")
        print("\n".join(_md(e, f"## v{e['version']}（{e['date']}）{e.get('title', '')}\n") for e in load()).rstrip())
        return 0
    if argv[:1] == ["--notes"] and len(argv) == 2:
        for e in load():
            if e["version"] == argv[1].lstrip("vV"):
                print(_md(e))
                print("### 怎麼更新\n\n- 桌面版：「設定」的「隱私與更新」，按「檢查更新」\n- 命令列：輸入 /update\n- 第一次安裝：到專案首頁按 Code，選 Download ZIP")
                return 0
        print("沒有這一版", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
