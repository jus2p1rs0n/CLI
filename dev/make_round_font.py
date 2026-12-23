"""產生介面用的圓體字型 qml/fonts/CoolRound-*.ttf。

來源是 Windows 內建的 Noto Sans TC 可變字型（SIL OFL 1.1，允許改作與散布，但不能沿用 'Source' 這個名稱）。
做法：把筆畫外插到幾乎只剩骨架，再用圓筆描粗。每個字描多粗，是照原字型同字重的墨量算的，
所以筆畫多的字會自動描細一點，不會糊成一團。

用法：python dev/make_round_font.py [輸出資料夾]     只在開發機執行，需要 fonttools、numpy、opencv、PySide6。
"""
import glob, math, os, sys, time
from multiprocessing import Pool

SRC = 'C:/Windows/Fonts/NotoSansTC-VF.ttf'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAMILY = 'Cool Round TC'
SKELETON = -0.10                       # 往比最細還細的方向外插：端點才會接近半圓
STYLES = [('Regular', 400, 440), ('Bold', 700, 640)]      # 名稱、OS/2 字重、參考原字型的哪個字重
NAMES = '妤瑄翊睿晟姵琇玟倢喆堃綵琦璟瑀珈昀昱晞祐祺禎薇蓁蓉芷芸茜苡萱葳蕎緹緁綺鈺鑫鋐銨沛妍婕媗嫻嬅曉暐煒燁瑋璇瓅甯皓盈碩筠紘紜絜翎耘舜蔆蕙詠誼諭謙豫賢逸郁鄞鈞銓錡靖韋頡頤馨駿騏驊鴻麒黛齊彧恩惟愷懿捷敏旻晏暘曜柏栩桓梓森榆槿樺櫻欣沁泓泱洺浚涵淇淳渝湘湧溱漪潔澄澔瀅灝炘炫烜煥熙燊爾玥珊珞琁琪瑜瑩璿' 
DIGITS = '0123456789:.%時分秒天小 +-/'                      # 首頁大數字另外做一個更粗的子集
DISPLAY = ('Display', 800, 800)
ASCENT, DESCENT = 980, 220             # 中文字面的正中央剛好在行高中央，圖示和文字才對得齊


def charset():
    s = set(range(0x20, 0x7f)) | set(range(0xa0, 0x100)) | set(range(0x3000, 0x3030)) | set(range(0x3105, 0x312e)) | set(range(0xff01, 0xff5f))
    s |= {ord(c) for c in '–—‘’“”…‧•·′″‹›←↑→↓↔↵⇧×÷±≤≥≈∞€¥①②③④⑤⑥⑦⑧⑨⑩▲▼◆●○★☆✓✕✦'}
    s |= {ord(c) for c in NAMES}                          # 人名常用、但不在常用字表裡的字
    for hi in range(0xa4, 0xc7):                          # Big5 第一字面：常用 5401 字
        for lo in list(range(0x40, 0x7f)) + list(range(0xa1, 0xff)):
            try: s.add(ord(bytes([hi, lo]).decode('big5')))
            except UnicodeDecodeError: pass
    for pat in ('qml/**/*.qml', 'qml/**/*.js', '*.cpp', '*.inc', '*.h', 'cli/*.py'):      # 程式裡真的寫到的字
        for p in glob.glob(os.path.join(ROOT, pat), recursive=True):
            s |= {ord(c) for c in open(p, encoding='utf-8', errors='ignore').read() if ord(c) > 0x2000}
    return s


def outlines(chars, want):
    """回傳 {字: {字重: (寬, [輪廓=[(x, y, 在線上)]…])}}；同一個字在各字重的點一一對應，才能外插。"""
    from fontTools import subset
    from fontTools.ttLib import TTFont
    from fontTools.varLib import instancer
    f = TTFont(SRC)
    o = subset.Options(); o.layout_features = []; o.hinting = False; o.notdef_outline = True
    s = subset.Subsetter(o); s.populate(unicodes=chars); s.subset(f)
    tmp = os.path.join(os.environ.get('TEMP', '.'), 'coolround-src.ttf'); f.save(tmp)
    out = {}
    for w in want:
        inst = instancer.instantiateVariableFont(TTFont(tmp), {'wght': w})
        glyf, hmtx, cmap = inst['glyf'], inst['hmtx'], inst.getBestCmap()
        for u, g in cmap.items():
            if u not in chars: continue
            c, ends, flags = glyf[g].getCoordinates(glyf)
            cs, a = [], 0
            for e in ends:
                cs.append([(c[i][0], c[i][1], flags[i] & 1) for i in range(a, e + 1)]); a = e + 1
            out.setdefault(u, {})[w] = (hmtx[g][0], cs)
    os.remove(tmp)
    return out


def to_path(contours):
    from PySide6.QtCore import Qt
    from PySide6.QtGui import QPainterPath
    p = QPainterPath(); p.setFillRule(Qt.WindingFill)
    for c in contours:
        n = len(c)
        if n < 2: continue
        start = next((i for i in range(n) if c[i][2]), None)
        if start is None:                                  # 全是曲線控制點：起點取中點
            c = [((c[0][0] + c[-1][0]) / 2, (c[0][1] + c[-1][1]) / 2, 1)] + c; n += 1; start = 0
        c = c[start:] + c[:start]
        p.moveTo(c[0][0], c[0][1]); i = 1
        while i <= n:
            x, y, on = c[i % n]
            if on: p.lineTo(x, y); i += 1; continue
            x2, y2, on2 = c[(i + 1) % n]
            if on2: p.quadTo(x, y, x2, y2); i += 2
            else: p.quadTo(x, y, (x + x2) / 2, (y + y2) / 2); i += 1
        p.closeSubpath()
    return p


def poly_area(pts):
    return sum(pts[i - 1][0] * pts[i][1] - pts[i][0] * pts[i - 1][1] for i in range(len(pts))) / 2


def ink(contours):
    """墨量與輪廓總長。"""
    a = l = 0
    for poly in to_path(contours).toSubpathPolygons():
        pts = [(q.x(), q.y()) for q in poly]
        a += poly_area(pts); l += sum(math.dist(pts[i - 1], pts[i]) for i in range(len(pts)))
    return abs(a), l


def thicken(path, r, k):
    """描粗：用直徑 2r 的圓筆把骨架畫成點陣，再取灰階正好一半的等高線。回傳 [(是否為洞, n×2 點列)]，單位是字型單位。
    不用向量布林運算，是因為 Qt 的版本大約每八個字就會切壞一個；點陣填色永遠是對的。"""
    import cv2, numpy as np
    from PySide6.QtCore import Qt
    from PySide6.QtGui import QImage, QPainter, QPen, QTransform
    cv2.setNumThreads(1)
    box = path.boundingRect(); m = r + 6
    x0, y0 = box.left() - m, box.top() - m
    w, h = int((box.width() + 2 * m) * k) + 2, int((box.height() + 2 * m) * k) + 2
    img = QImage(w, h, QImage.Format_Grayscale8); img.fill(0)
    p = QPainter(img); p.setRenderHint(QPainter.Antialiasing)
    p.setTransform(QTransform(k, 0, 0, k, -x0 * k, -y0 * k))
    p.setPen(QPen(Qt.white, 2 * r, Qt.SolidLine, Qt.RoundCap, Qt.RoundJoin)); p.setBrush(Qt.white); p.drawPath(path); p.end()
    a = np.frombuffer(img.constBits(), np.uint8).reshape(h, img.bytesPerLine())[:, :w]
    cs, tree = cv2.findContours((a > 127).astype(np.uint8), cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    f = a.astype(np.float32) / 255
    out = []
    for i, c in enumerate(cs):
        c = c[:, 0, :]
        hole = tree[0][i][3] >= 0
        if len(c) < 12 or cv2.contourArea(c) < (260 if hole else 90) * k * k: continue        # 塞住的小洞與碎屑
        x, y = c[:, 0], c[:, 1]
        gx = (f[y, np.minimum(x + 1, w - 1)] - f[y, np.maximum(x - 1, 0)]) / 2
        gy = (f[np.minimum(y + 1, h - 1), x] - f[np.maximum(y - 1, 0), x]) / 2
        g = np.maximum(gx * gx + gy * gy, 0.04)
        off = np.clip((f[y, x] - 0.5) / g, 0, 4)                                              # 往外推到 50% 的位置（次像素）
        q = np.stack([x + 0.5 - gx * off, y + 0.5 - gy * off], 1).astype(float)
        q = (np.roll(q, 1, 0) + 2 * q + np.roll(q, -1, 0)) / 4
        out.append((hole, q / k + [x0, y0]))
    return out


def fit_curve(P, t0, t1, tol, out):
    """Schneider 最小平方擬合：一段點列 → 一到多段三次曲線（或直線）。"""
    import numpy as np
    a, b = P[0], P[-1]
    ch = b - a; L = np.hypot(*ch)
    if len(P) < 3 or L > 0 and np.abs(ch[0] * (P - a)[:, 1] - ch[1] * (P - a)[:, 0]).max() / L < tol * 0.62:
        out.append(('l', a, b)); return
    s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(P, axis=0).T))]); u = s / s[-1]
    for it in range(4):
        v = 1 - u
        b0, b1, b2, b3 = v ** 3, 3 * u * v * v, 3 * u * u * v, u ** 3
        c00, c01, c11 = (b1 * b1).sum() , (b1 * b2).sum() * (t0 @ t1), (b2 * b2).sum()
        T = P - np.outer(b0 + b1, a) - np.outer(b2 + b3, b)
        x0, x1 = (T @ t0 * b1).sum(), (T @ t1 * b2).sum()
        det = c00 * c11 - c01 * c01
        al, be = ((x0 * c11 - x1 * c01) / det, (c00 * x1 - c01 * x0) / det) if abs(det) > 1e-9 else (0, 0)
        if al < 0.02 * L or be < 0.02 * L: al = be = s[-1] / 3
        c1, c2 = a + t0 * al, b + t1 * be
        Q = np.outer(b0, a) + np.outer(b1, c1) + np.outer(b2, c2) + np.outer(b3, b)
        e = ((Q - P) ** 2).sum(1); i = int(e.argmax())
        if e[i] < tol * tol: out.append(('c', a, c1, c2, b)); return
        if e[i] > tol * tol * 30: break
        d1 = 3 * (np.outer(v * v, c1 - a) + np.outer(2 * u * v, c2 - c1) + np.outer(u * u, b - c2))
        d2 = 6 * (np.outer(v, c2 - 2 * c1 + a) + np.outer(u, b - 2 * c2 + c1))
        num = ((Q - P) * d1).sum(1); den = (d1 * d1).sum(1) + ((Q - P) * d2).sum(1); den[np.abs(den) < 1e-9] = 1
        u = np.clip(u - num / den, 0, 1); u[0], u[-1] = 0, 1
        if (np.diff(u) <= 0).any(): break
    i = min(max(i, 2), len(P) - 3) if len(P) > 5 else len(P) // 2
    lo, hi = max(0, i - 3), min(len(P) - 1, i + 3)
    t = P[lo] - P[hi]; n = np.hypot(*t); t = t / n if n else -t0
    fit_curve(P[:i + 1], t0, t, tol, out); fit_curve(P[i:], -t, t1, tol, out)


def contour_to_quads(P, hole, r, tol):
    """點列 → TrueType 二次曲線點 [(x, y, 在線上)]。先在尖角、以及「直線接圓端」的地方切開，擬合出來的點最少。"""
    import numpy as np
    from fontTools.cu2qu import curve_to_quadratic
    step = np.hypot(*(np.roll(P, -1, 0) - P).T).mean()
    n = len(P); w = max(3, int(round(min(6.0, r * 0.42) / step)))
    f, b = np.roll(P, -w, 0) - P, P - np.roll(P, w, 0)
    turn = np.arctan2(b[:, 0] * f[:, 1] - b[:, 1] * f[:, 0], (b * f).sum(1))
    mag = np.abs(turn); sharp = mag > max(0.75, 1.9 * w * step / r)
    cuts = {}
    i = 0
    while i < n:                                                      # 尖角：每一串取最尖的那點
        if sharp[i]:
            j = i
            while j + 1 < n and sharp[j + 1]: j += 1
            cuts[i + int(mag[i:j + 1].argmax())] = True; i = j + 1
        else: i += 1
    rnd = mag > 0.5 * w * step / r
    near = np.zeros(n, bool)
    for c in cuts: near[np.arange(c - w - 1, c + w + 2) % n] = True
    for i in np.nonzero(rnd != np.roll(rnd, 1))[0]:
        if not near[i] and not any(min((i - c) % n, (c - i) % n) < 2 * w for c in cuts): cuts[int(i)] = False
    if not cuts: cuts = {0: False, n // 2: False}
    if len(cuts) == 1: c = next(iter(cuts)); cuts[(c + n // 2) % n] = False
    ks = sorted(cuts); segs = []
    def tangent(i, d, corner):
        a = P[i] if corner else P[(i - d * w) % n]
        t = P[(i + d * w) % n] - a; l = np.hypot(*t)
        return t / l if l else np.array([1.0, 0.0])
    for a, b in zip(ks, ks[1:] + [ks[0] + n]):
        idx = np.arange(a, b + 1) % n
        if len(idx) > 48: idx = idx[np.unique(np.linspace(0, len(idx) - 1, 48).round().astype(int))]
        fit_curve(P[idx], tangent(a % n, 1, cuts[a % n]), tangent(b % n, -1, cuts[b % n]), tol, segs)
    pts = []
    for s in segs:
        pts.append((*s[1], 1))
        if s[0] == 'c': pts += [(x, y, 0) for x, y in curve_to_quadratic([tuple(map(float, q)) for q in s[1:]], tol)[1:-1]]
    pts = [(int(round(x)), int(round(y)), on) for x, y, on in pts]
    uniq = [q for i, q in enumerate(pts) if not (q[2] and pts[i - 1][2] and abs(q[0] - pts[i - 1][0]) + abs(q[1] - pts[i - 1][1]) < 3)]
    keep = []
    for i, (x, y, on) in enumerate(uniq):
        p, q = keep[-1] if keep else uniq[-1], uniq[(i + 1) % len(uniq)]
        if on and not p[2] and not q[2] and abs(p[0] + q[0] - 2 * x) <= 1 and abs(p[1] + q[1] - 2 * y) <= 1: continue      # 中點可以省略
        if on and p[2] and q[2] and abs((x - p[0]) * (q[1] - y) - (y - p[1]) * (q[0] - x)) < 1.2 * math.dist(p[:2], q[:2]): continue      # 直線中間的點
        keep.append((x, y, on))
    if len(keep) < 3: return None
    if (poly_area(keep) > 0) != hole: keep.reverse()                  # 外圈順時針、洞逆時針
    return keep


def make(job):
    u, data, styles = job
    w0, thin = data[100]; _, heavy = data[900]
    skel = [[(a[0] + SKELETON * (b[0] - a[0]), a[1] + SKELETON * (b[1] - a[1]), a[2]) for a, b in zip(ca, cb)] for ca, cb in zip(thin, heavy)]
    out = {}
    for name, _, ref in styles:
        t = (ref - 100) / 800
        target = [[(a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2]) for a, b in zip(ca, cb)] for ca, cb in zip(thin, heavy)]
        A1, _p = ink(target); A0, L0 = ink(skel)
        if not L0: out[name] = (w0, [], 0, 0); continue
        r = max(9.0, min(62.0, (A1 - A0) / L0))
        full = w0 >= 1000
        z = 1 - max(0, 2 * r - 44) / 1000 if full else 1.0                  # 粗體的全形字略縮，才不會黏到隔壁
        cx, cy = 500, 380
        extra = 0 if full else round(2 * r * 0.86)
        sk = [[((x - cx) * z + cx, (y - cy) * z + cy, on) if full else (x + extra / 2, y, on) for x, y, on in c] for c in skel]
        k = 2.2 if name == DISPLAY[0] else 1.25
        quads = [contour_to_quads(p, hole, r, 0.7 if name == DISPLAY[0] else 1.0) for hole, p in thicken(to_path(sk), r, k)]
        out[name] = (w0 + extra, [q for q in quads if q], r, 0)
    return u, out


def build(style, weight, glyphs, folder, family=FAMILY):
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    from fontTools.ttLib import newTable
    from fontTools.ttLib.tables._g_l_y_f import Glyph, GlyphCoordinates
    from fontTools.ttLib.tables import ttProgram
    import array
    order = ['.notdef'] + ['u%04X' % u for u in sorted(glyphs)]
    def glyph(contours):
        if not contours: return TTGlyphPen(None).glyph()
        g = Glyph(); g.numberOfContours = len(contours)
        g.coordinates = GlyphCoordinates([(x, y) for c in contours for x, y, _ in c])
        g.flags = array.array('B', [on for c in contours for _, _, on in c])
        g.endPtsOfContours = []; n = -1
        for c in contours: n += len(c); g.endPtsOfContours.append(n)
        g.program = ttProgram.Program(); g.program.fromBytecode(b'')
        return g
    fb = FontBuilder(1000, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap({u: 'u%04X' % u for u in glyphs})
    fb.setupGlyf({'.notdef': glyph([[(80, 0, 1), (80, 720, 1), (420, 720, 1), (420, 0, 1)]]), **{'u%04X' % u: glyph(v[1]) for u, v in glyphs.items()}})
    glyf = fb.font['glyf']
    fb.setupHorizontalMetrics({'.notdef': (500, 80), **{'u%04X' % u: (v[0], getattr(glyf['u%04X' % u], 'xMin', 0) or 0) for u, v in glyphs.items()}})
    fb.setupHorizontalHeader(ascent=ASCENT, descent=-DESCENT)
    bold = weight >= 700
    fb.setupOS2(sTypoAscender=ASCENT, sTypoDescender=-DESCENT, sTypoLineGap=0, usWinAscent=ASCENT + 80, usWinDescent=DESCENT + 60, usWeightClass=weight,
                fsSelection=(0x20 if bold else 0x40) | 0x80, version=4, sxHeight=500, sCapHeight=740, achVendID='COOL')
    sub = style if style in ('Regular', 'Bold') else 'Regular'
    fam = family if style in ('Regular', 'Bold') else family + ' ' + style
    fb.setupNameTable(dict(familyName=fam, styleName=sub, uniqueFontIdentifier='1.0;COOL;CoolRoundTC-' + style, fullName=fam + ('' if sub == 'Regular' else ' ' + sub),
        psName='CoolRoundTC-' + style, version='Version 1.0',
        copyright="Copyright 2014-2021 Adobe (http://www.adobe.com/), with Reserved Font Name 'Source'. Rounded derivative of Noto Sans TC made for the cool project.",
        licenseDescription='This Font Software is licensed under the SIL Open Font License, Version 1.1.', licenseInfoURL='https://openfontlicense.org'))
    fb.setupPost(keepGlyphNames=False)
    g = newTable('gasp'); g.gaspRange = {0xFFFF: 0x000F}; g.version = 1; fb.font['gasp'] = g
    fb.font['head'].macStyle = 1 if bold else 0
    path = os.path.join(folder, 'CoolRound-%s.ttf' % style); fb.save(path)
    return path


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'qml', 'fonts')
    only = {ord(c) for c in os.environ.get('CHARS', '')}
    os.makedirs(folder, exist_ok=True)
    t0 = time.time(); chars = only or charset()
    src = outlines(chars, (100, 900))
    print('outlines', len(src), 'of', len(chars), round(time.time() - t0, 1), 's', flush=True)
    jobs = [(u, d, STYLES + ([DISPLAY] if chr(u) in DIGITS else [])) for u, d in src.items()]
    done = {}
    with Pool(max(2, (os.cpu_count() or 4) // 2)) as pool:
        for i, (u, o) in enumerate(pool.imap_unordered(make, jobs, chunksize=24)):
            done[u] = o
            if i % 1000 == 999: print(i + 1, round(time.time() - t0, 1), 's', flush=True)
    for name, weight, _ in STYLES + [DISPLAY]:
        g = {u: o[name] for u, o in done.items() if name in o}
        if not g: continue
        p = build(name, weight, g, folder)
        print(name, len(g), 'glyphs', os.path.getsize(p) // 1024, 'KB', round(sum(len(c) for v in g.values() for c in v[1]) / len(g)), 'points/glyph', flush=True)
    print('done', round(time.time() - t0, 1), 's')


if __name__ == '__main__':
    main()
