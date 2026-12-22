"""把 cli/pet_art.py 的寵物畫成桌面寵物用的 assets/pet/sprites.json。改了寵物畫法後重跑一次。"""
import json
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(root))
from cli import pet_art  # noqa: E402

# 動作名稱 → (state, face, [取樣時間…])
ACTIONS = {
    "idle": ("idle", "c", [0.0, 0.5, 1.0]), "blink": ("idle", "blink", [0.0]),
    "walk": ("walk", "c", [0.0, 0.2, 0.34, 0.5]), "sit": ("sit", "c", [0.0, 0.5]),
    "sleep": ("sleep", "sleep", [0.0]), "happy": ("happy", "happy", [0.0, 0.2, 0.4]),
    "grab": ("grab", "grab", [0.0, 0.3]), "dizzy": ("dizzy", "dizzy", [0.0, 0.3]),
}
out = {"species": {}}
for key in pet_art.SPECIES:
    label, _, _, tintable, names = pet_art.SPECIES[key]
    frames = {}
    for action, (state, face, times) in ACTIONS.items():
        for suffix, direction in (("R", 1), ("L", -1)):
            frames[action + suffix] = [pet_art.render(key, state, face, direction, t, "large") for t in times]
    colors = {tint: {k: list(v) for k, v in pet_art.palette(key, tint).items()} for tint, _ in pet_art.TINT_LABELS}
    out["species"][key] = {"label": label, "name": names[0], "tintable": tintable, "frames": frames, "colors": colors}
out["order"] = list(pet_art.SPECIES)
out["tints"] = [[k, v] for k, v in pet_art.TINT_LABELS]
path = root / "assets" / "pet" / "sprites.json"
path.write_text(json.dumps(out, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
print(path, path.stat().st_size, "bytes,", len(out["species"]), "species")
