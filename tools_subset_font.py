"""把 15 MB 的 Material Symbols Rounded 縮成只含專案實際用到的圖示（省約 100+ MB 記憶體）。
用法：python tools_subset_font.py   （需要 fonttools；只在開發機執行，不是執行期相依）"""
import re, glob, os, sys
from fontTools.ttLib import TTFont
from fontTools import subset

root = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(root, 'assets', 'fonts', 'MaterialSymbolsRounded.full.ttf')
dst = os.path.join(root, 'qml', 'fonts', 'MaterialSymbolsRounded.ttf')      # 放在 qml 底下，應用程式內更新才會一起換掉

font = TTFont(src, lazy=True)
glyphs = set(font.getGlyphOrder())
# 圖示名稱 → 字形。要看連字表，不能只看字形的名字：像 system_update 是別名，字形叫另一個名字
letters = {g: chr(c) for c, g in font.getBestCmap().items()}
names = {}
for lookup in font['GSUB'].table.LookupList.Lookup:
    for st in lookup.SubTable:
        st = getattr(st, 'ExtSubTable', st)
        if st.LookupType != 4: continue
        for first, group in st.ligatures.items():
            for lig in group:
                if first in letters and all(c in letters for c in lig.Component):
                    names[''.join(letters[g] for g in [first] + lig.Component)] = lig.LigGlyph
tokens, asked = set(), set()
paths = [p for ext in ('*.qml', '*.js') for p in glob.glob(os.path.join(root, 'qml', '**', ext), recursive=True)]
for path in paths + glob.glob(os.path.join(root, '*.cpp')) + glob.glob(os.path.join(root, '*.inc')):
    text = open(path, encoding='utf-8', errors='ignore').read()
    tokens.update(re.findall(r'"([a-z][a-z0-9_]*)"', text))
    asked.update(re.findall(r'\bicon\s*:\s*"([a-z][a-z0-9_]*)"', text))
icons = sorted(t for t in tokens if t in names)
missing = sorted(asked - set(names))
if missing: print('找不到這些圖示，畫面上會變成文字：', missing)
keep = {names[i] for i in icons}
for i in sorted(keep):
    if i + '.fill' in glyphs: keep.add(i + '.fill')
# 作為 ligature 元件的字元字形
chars = 'abcdefghijklmnopqrstuvwxyz0123456789_'
cmap = font.getBestCmap()
for ch in chars:
    g = cmap.get(ord(ch))
    if g: keep.add(g)
print('icons kept:', len(icons))
opts = subset.Options()
opts.layout_features = ['*']
opts.glyph_names = True
opts.notdef_outline = True
opts.hinting = False
opts.layout_closure = False
opts.drop_tables += ['STAT']
sub = subset.Subsetter(opts)
sub.populate(glyphs=sorted(keep), unicodes=[ord(c) for c in chars])
f2 = TTFont(src)
sub.subset(f2)
f2.save(dst)
print('size:', os.path.getsize(dst) // 1024, 'KB')
