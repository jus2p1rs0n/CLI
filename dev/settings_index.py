"""從新介面的設定頁產生搜尋索引（設定頁的搜尋框與 Ctrl+K 都用它）。改過設定頁的標題或說明後執行一次。
用法：python dev/settings_index.py [qml 資料夾，預設 qml]"""
import json, re, sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent / (sys.argv[1] if len(sys.argv) > 1 else "qml")
sections = {"appearance": "Appearance", "terminal": "Terminal", "workspace": "Workspace", "pet": "Pet", "reports": "ReportSettings",
            "cli": "CliColors", "network": "NetworkHistory", "privacy": "Privacy"}


def field(name, text):          # 只收整句都是固定文字的欄位，拼接出來的略過
    m = re.search(r'\b%s:\s*"([^"]+)"\s*(?=[;}\n])' % name, text)
    return m[1] if m else ""


out = []
for key, name in sections.items():
    src = (root / "pages" / "settings" / f"{name}.qml").read_text(encoding="utf-8")
    starts = [(m.start(), m[1]) for m in re.finditer(r"\b(Pref|Block|Dialog)\s*\{", src)] + [(len(src), "")]
    for (at, kind), (end, _) in zip(starts, starts[1:]):
        title = field("title", src[at:end])
        if kind == "Dialog" or not title or any(o["t"] == title and o["s"] == key for o in out):
            continue
        out.append({"t": title, "d": field("desc", src[at:end]), "s": key, "i": field("icon", src[at:end]) if kind == "Pref" else "tune"})
rows = ",\n".join("    " + json.dumps(o, ensure_ascii=False) for o in out)
(root / "pages" / "SettingsIndex.js").write_text(".pragma library\n// 由 dev/settings_index.py 產生，不要手改\nvar all = [\n" + rows + "\n]\n", encoding="utf-8", newline="\n")
print(len(out), "項")
