"""打包程式內更新用的 zip：python packaging/make_update.py 1.2.0（只收 git 追蹤中的檔案，個人資料進不來）"""
import hashlib
import json
import re
import subprocess
import sys
import zipfile
from pathlib import Path

QT = "6.9.3"      # dev/rebuild.cmd 用的 Qt；使用者的執行環境比它舊就不會套用更新
root = Path(__file__).resolve().parent.parent
version = sys.argv[1]
have = re.search(r'VERSION\s*=\s*"([^"]+)"', (root / "cli/version.py").read_text(encoding="utf-8")).group(1)
if have != version:
    sys.exit(f"cli/version.py 是 {have}，跟標籤 {version} 不一致")
files = subprocess.run(["git", "-C", str(root), "ls-files", "-z", "--", "cli", "qml", "xterm", "app/coolqml.exe"],
                       capture_output=True, check=True).stdout.decode("utf-8").split("\0")
files = [f for f in files if f and not f.endswith(".full.ttf") and f != "xterm/test.html"]
if "app/coolqml.exe" not in files:
    sys.exit("少了 app/coolqml.exe")
out = root / "dist" / f"Cool-Desktop-update-v{version}.zip"
out.parent.mkdir(exist_ok=True)
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for f in files:
        z.write(root / f, f)
    z.writestr("manifest.json", json.dumps({"version": version, "qt": QT}))
digest = hashlib.sha256(out.read_bytes()).hexdigest()
Path(f"{out}.sha256").write_text(f"{digest}  {out.name}\n", encoding="ascii")
print(out.name, len(files) + 1, out.stat().st_size, digest)
