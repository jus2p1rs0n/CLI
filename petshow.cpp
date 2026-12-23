#include "petshow.h"
#include "petmenu.h"

#include <QPainter>
#include <QLineF>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace PetShow {
namespace {
double clamp01(double v) { return qBound(0.0, v, 1.0); }
double part(double t, double a, double b) { const double q = clamp01((t - a) / (b - a)); return q * q * (3 - 2 * q); }
double back(double q) { const double k = 1.5, u = q - 1; return 1 + (k + 1) * u * u * u + k * u * u; }   // 稍微超過再彈回來
QColor fade(QColor c, double a) { c.setAlphaF(clamp01(a)); return c; }
QRectF mix(const QRectF &a, const QRectF &b, double t) {
    return QRectF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t, a.width() + (b.width() - a.width()) * t, a.height() + (b.height() - a.height()) * t);
}

// 像素道具：跟寵物同樣大小的格子
void pixels(QPainter &p, const QStringList &rows, QPointF at, double s, const Scene &c) {
    const QHash<QChar, QColor> pal = { { 'O', c.dark }, { 'G', QColor("#d5dbe3") }, { 'H', QColor("#f7f9fc") }, { 'A', c.accent }, { 'L', QColor("#fff6cf") },
                                       { 'W', QColor("#fffaf0") }, { 'R', QColor("#e2553d") }, { 'F', c.fur } };
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    for (int y = 0; y < rows.size(); ++y)
        for (int x = 0; x < rows.at(y).size(); ++x)
            if (pal.contains(rows.at(y).at(x))) p.fillRect(QRectF(qRound(at.x()) + x * s, qRound(at.y()) + y * s, s, s), pal.value(rows.at(y).at(x)));
    p.restore();
}
const QStringList kProjector = { "...LL...", "..OLLO..", ".OOOOOO.", "OHHHHHHO", "OHAAGRGO", "OGGGGGGO", ".OOOOOO." };
const QStringList kRemote = { ".OOO.", "OHRRO", "OHRRO", "OHHGO", "OAHAO", "OHHGO", "OAHAO", "OHHGO", ".OOO." };
const QStringList kPaw = { "OOO", "OFF", "OOO" };

QPointF propAt(const Scene &c, int w, int h) { return QPointF(c.dir > 0 ? c.hand.x() : c.hand.x() - w * c.s, c.hand.y() - h * c.s / 2); }
void paw(QPainter &p, const Scene &c) {
    QStringList r = kPaw;
    if (c.dir > 0) for (QString &row : r) std::reverse(row.begin(), row.end());      // 開口朝身體
    pixels(p, r, QPointF(c.dir > 0 ? c.hand.x() - 2 * c.s : c.hand.x() - c.s, c.hand.y()), c.s, c);
}

// 手對著紙張的哪一邊：寵物在空中時，畫面可能在牠下面或旁邊
struct Edge { QPointF a, b, n; bool ok = true; };                      // 邊的兩端、朝外的方向
Edge edge(const Scene &c) {
    const QRectF &r = c.paper;
    if (c.hand.y() > r.bottom()) return { r.bottomLeft(), r.bottomRight(), QPointF(0, 1) };
    if (c.hand.y() < r.top()) return { r.topLeft(), r.topRight(), QPointF(0, -1) };
    if (c.hand.x() > r.right()) return { r.topRight(), r.bottomRight(), QPointF(1, 0) };
    if (c.hand.x() < r.left()) return { r.topLeft(), r.bottomLeft(), QPointF(-1, 0) };
    return { r.bottomLeft(), r.bottomRight(), QPointF(0, 1), false };       // 換邊途中剛好疊在一起
}
QPointF touch(const Edge &e, const QPointF &from, double out) {        // 邊上離手最近的點，往外推一點
    auto fit = [](double v, double lo, double hi) { return hi - lo < 80 ? (lo + hi) / 2 : qBound(lo + 40, v, hi - 40); };
    const QPointF q = e.n.x() == 0 ? QPointF(fit(from.x(), e.a.x(), e.b.x()), e.a.y()) : QPointF(e.a.x(), fit(from.y(), e.a.y(), e.b.y()));
    return q + e.n * out;
}
// 拿在手上會轉向的道具：正面朝紙張。回傳前端（鏡頭、遙控器頭）的位置
double turn(const Edge &e) { return e.n.y() > 0 ? 0 : e.n.y() < 0 ? 180 : e.n.x() > 0 ? -90 : 90; }
QPointF front(const Scene &c, int w, int h) { return propAt(c, w, h) + QPointF(w, h) * c.s / 2 - edge(c).n * (h * c.s / 2); }
void held(QPainter &p, const QStringList &rows, const Scene &c) {
    const int w = rows.first().size(), h = rows.size();
    const QPointF mid = propAt(c, w, h) + QPointF(w, h) * c.s / 2;
    p.save();
    p.translate(qRound(mid.x()), qRound(mid.y()));
    p.rotate(turn(edge(c)));
    pixels(p, rows, QPointF(-w * c.s / 2, -h * c.s / 2), c.s, c);
    p.restore();
}
QPointF lens(const Scene &c) { return front(c, 8, 7); }
QPointF tip(const Scene &c) { return front(c, 5, 9); }

void rod(QPainter &p, const QRectF &r, const Scene &c) {               // 捲軸的木桿
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, c.accent.lighter(135));
    g.setColorAt(1, c.accent.darker(125));
    p.setPen(Qt::NoPen);
    p.setBrush(c.dark);
    p.drawRoundedRect(QRectF(r.left() - 12, r.top() + 1, r.width() + 24, r.height() - 2), 6, 6);
    p.setBrush(g);
    p.drawRoundedRect(r, 7, 7);
}
}

bool hasProps(const QString &s) { return s == "project" || s == "tv" || s == "sign" || s == "think" || s == "scroll"; }

Room room(const QString &s) {
    if (s == "project") return { 22, 22, 22, 2, 2, 40, 92 };
    if (s == "tv") return { 34, 54, 42, 40, 26, 30, 52 };
    if (s == "sign") return { 28, 28, 28, 11, 11, 22, 46 };
    if (s == "think") return { 36, 36, 36, 18, 18, 34, 52 };
    if (s == "scroll") return { 38, 34, 34, 15, 15, 16, 30 };
    return { 20, 20, 20, 0, 0, -4, -4 };
}

QRect bounds(const Scene &c) {
    const Edge e = edge(c);
    QRectF r = c.pet.adjusted(-14 * c.s, -6 * c.s, 14 * c.s, 0);
    if (!e.ok) return r.toAlignedRect();
    auto add = [&](const QPointF &q) { r.setCoords(qMin(r.left(), q.x()), qMin(r.top(), q.y()), qMax(r.right(), q.x()), qMax(r.bottom(), q.y())); };
    if (c.show == "project") { add(e.a - e.n * 2); add(e.b - e.n * 2); }
    else for (double d : { -14.0, 14.0 }) add(touch(e, c.hand, -2) + QPointF(d, d) - e.n * d * 0.9);
    return r.toAlignedRect();
}

void frame(QPainter &p, const QString &show, const QRectF &r, const Scene &c) {
    if (show == "project") {                                       // 光投出來的畫面：邊緣發亮，帶一點掃描線
        PetPaint::shadow(p, r, 18, c.accent.lighter(150), 20, 1.0);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, fade(c.light, 0.97));
        g.setColorAt(1, fade(c.line.lighter(112), 0.97));
        QPainterPath path;
        path.addRoundedRect(r, 18, 18);
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawPath(path);
        p.save();
        p.setClipPath(path);
        p.setPen(QPen(fade(c.accent, 0.05), 1));
        for (double y = r.top() + 2; y < r.bottom(); y += 4) p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.restore();
        p.setPen(QPen(QColor(255, 255, 255, 230), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 17, 17);
        return;
    }
    if (show == "tv") {
        const QRectF b = r.adjusted(-14, -14, 14, 14);
        const double cx = b.center().x();
        p.setPen(QPen(c.dark, 4, Qt::SolidLine, Qt::RoundCap));    // 天線和腳
        p.drawLine(QPointF(cx - 6, b.top() + 4), QPointF(cx - 46, b.top() - 20));
        p.drawLine(QPointF(cx + 6, b.top() + 4), QPointF(cx + 46, b.top() - 20));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#e2553d"));
        p.drawEllipse(QPointF(cx - 46, b.top() - 20), 5, 5);
        p.drawEllipse(QPointF(cx + 46, b.top() - 20), 5, 5);
        p.setPen(QPen(c.dark, 9, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(b.left() + 58, b.bottom() - 2), QPointF(b.left() + 48, b.bottom() + 6));
        p.drawLine(QPointF(b.right() - 58, b.bottom() - 2), QPointF(b.right() - 48, b.bottom() + 6));
        PetPaint::shadow(p, b, 34, c.ink, 16, 0.6);
        PetPaint::pearl(p, b, 34, c.accent.lighter(130), c.accent.darker(118));
        p.setPen(QPen(c.dark, 3));
        p.setBrush(c.light);
        p.drawRoundedRect(r.adjusted(-1, -1, 1, 1), 23, 23);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#ff6a4d"));                             // 電源燈
        p.drawEllipse(QPointF(b.right() - 34, b.bottom() - 6.5), 3, 3);
        return;
    }
    if (show == "sign") {
        const QRectF b = r.adjusted(-11, -11, 11, 11);
        PetPaint::shadow(p, b, 26, c.ink, 16, 0.6);
        QLinearGradient g(b.topLeft(), b.bottomLeft());
        g.setColorAt(0, QColor("#d9ad72"));
        g.setColorAt(1, QColor("#a87440"));
        p.setPen(QPen(QColor("#7a4f28"), 2));
        p.setBrush(g);
        p.drawRoundedRect(b, 26, 26);
        p.setPen(QPen(QColor(122, 79, 40, 130), 1.5));
        p.setBrush(c.light);
        p.drawRoundedRect(r, 18, 18);
        p.setPen(Qt::NoPen);
        for (const QPointF &n : { b.topLeft() + QPointF(24, 5.5), b.topRight() + QPointF(-24, 5.5), b.bottomLeft() + QPointF(24, -5.5), b.bottomRight() + QPointF(-24, -5.5) }) {
            p.setBrush(QColor("#6b4524"));
            p.drawEllipse(n, 3, 3);
            p.setBrush(QColor("#f3dcb8"));
            p.drawEllipse(n + QPointF(-0.8, -0.8), 1.2, 1.2);
        }
        return;
    }
    if (show == "think") {                                         // 一圈圓弧拼成的雲
        QVector<QPair<QPointF, double>> puffs;
        const auto along = [&](QPointF a, QPointF b2) {
            const double len = QLineF(a, b2).length();
            const int n = qMax(2, int(len / 38));
            for (int i = 0; i <= n; ++i) puffs.append({ a + (b2 - a) * (double(i) / n), 26 + ((i * 7) % 3) * 3.0 });
        };
        const QRectF q = r.adjusted(12, 12, -12, -12);
        along(q.topLeft(), q.topRight()); along(q.topRight(), q.bottomRight()); along(q.bottomRight(), q.bottomLeft()); along(q.bottomLeft(), q.topLeft());
        PetPaint::shadow(p, r.adjusted(-8, -8, 8, 8), 40, c.ink, 16, 0.5);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c.line, 4));
        for (const auto &f : puffs) p.drawEllipse(f.first, f.second, f.second);
        p.setPen(Qt::NoPen);
        p.setBrush(c.light);
        for (const auto &f : puffs) p.drawEllipse(f.first, f.second, f.second);
        p.drawRoundedRect(r, 24, 24);
        return;
    }
    if (show == "scroll") {
        PetPaint::shadow(p, r, 6, c.ink, 16, 0.6);
        QLinearGradient g(r.topLeft(), r.topRight());
        g.setColorAt(0, c.line);
        g.setColorAt(0.04, c.light);
        g.setColorAt(0.96, c.light);
        g.setColorAt(1, c.line);
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawRect(r);
        rod(p, QRectF(r.left() - 12, r.top() - 14, r.width() + 24, 16), c);
        rod(p, QRectF(r.left() - 12, r.bottom() - 2, r.width() + 24, 16), c);
    }
}

void props(QPainter &p, const Scene &c, double open, double sec, double press) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const double s = c.s;
    const Edge e = edge(c);
    if (c.show == "project") {
        const QPointF l = lens(c);
        const double on = part(open, 0.1, 0.4);
        if (on > 0 && e.ok) {
            const double hum = 0.94 + 0.06 * std::sin(sec * 9) * std::sin(sec * 2.3);
            const QPointF mid = (e.a + e.b) / 2, along = (e.b - e.a) / QLineF(e.a, e.b).length();
            const double len = QLineF(e.a, e.b).length();
            auto cone = [&](double inset, const QColor &k, double a0, double a1) {
                QPolygonF f{ l - along * s, e.a + along * inset, e.b - along * inset, l + along * s };
                QLinearGradient g(l, touch(e, l, 0));
                g.setColorAt(0, fade(k, a0 * on * hum));
                g.setColorAt(1, fade(k, a1 * on * hum));
                p.setPen(Qt::NoPen);
                p.setBrush(g);
                p.drawPolygon(f);
            };
            cone(10, c.accent.lighter(150), 0.55, 0.20);
            cone(10 + len * 0.16, QColor("#fff6d8"), 0.80, 0.24);
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 9; ++i) {                          // 光裡的灰塵
                const double k = std::fmod(sec * (0.05 + 0.012 * (i % 4)) + i * 0.137, 1.0), side = std::sin(i * 2.4 + sec * 0.3) * 0.42;
                const QPointF at = l + (mid - l) * k + along * (side * len * k);
                p.setBrush(fade(Qt::white, 0.75 * on * std::sin(k * M_PI)));
                p.drawEllipse(at, 1.6, 1.6);
            }
            QRadialGradient glow(l, 5 * s);
            glow.setColorAt(0, fade(QColor("#fffbe8"), 0.95 * on));
            glow.setColorAt(1, fade(QColor("#fffbe8"), 0));
            p.setBrush(glow);
            p.drawEllipse(l, 5 * s, 5 * s);
        }
        p.setOpacity(part(open, 0, 0.15));
        held(p, kProjector, c);
        paw(p, c);
    } else if (c.show == "tv") {
        p.setOpacity(part(open, 0, 0.12));
        const double down = press > 0 ? std::sin(press * M_PI) * s : 0;
        Scene k = c;
        k.hand -= e.n * down;
        held(p, kRemote, k);
        paw(p, k);
        p.setOpacity(1);
        const double go = press > 0 ? press : (open < 1 ? clamp01(open / 0.45) : 0);
        if (go > 0 && go < 1) {                                    // 訊號一圈一圈往電視飛
            p.setBrush(Qt::NoBrush);
            const QPointF t = tip(k);
            for (int i = 0; i < 3; ++i) {
                const double q = go * 1.5 - i * 0.22;
                if (q <= 0 || q >= 1) continue;
                const double rr = 5 + q * 26;
                p.setPen(QPen(fade(QColor("#ff6a4d"), 1 - q), 3, Qt::SolidLine, Qt::RoundCap));
                p.drawArc(QRectF(t.x() - rr, t.y() - rr, 2 * rr, 2 * rr), int(50 - turn(e)) * 16, 80 * 16);
            }
        }
    } else if (c.show == "sign") {
        const QPointF h = c.hand + QPointF(c.dir * s * 0.5, s) + e.n * 3 * s, q = touch(e, c.hand + QPointF(c.dir * s * 0.5, 0), 9);
        if (e.ok) {
            p.setPen(QPen(QColor("#7a4f28"), 2 * s + 1.5, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(q, h);
            p.setPen(QPen(QColor("#c4935a"), 2 * s - 1.5, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(q, h);
        }
        paw(p, c);
    } else if (c.show == "think") {
        const QPointF a = e.n.y() > 0 ? QPointF(c.pet.center().x() + c.dir * 5 * s, c.pet.top() + 1.5 * s)
                          : e.n.y() < 0 ? QPointF(c.pet.center().x() + c.dir * 5 * s, c.pet.bottom() + s) : c.hand - e.n * 2 * s,
                      b = touch(e, a, 24) + (e.n.y() ? QPointF(c.dir * 16, 0) : QPointF());
        const double at[] = { 0.0, 0.42, 0.95 }, rad[] = { 4, 6.5, 10 };
        for (int i = 0; i < 3 && e.ok; ++i) {
            const double q = back(part(open, i * 0.14, i * 0.14 + 0.2));
            if (part(open, i * 0.14, i * 0.14 + 0.2) <= 0) continue;
            const QPointF o = a + (b - a) * at[i] + QPointF(std::sin(sec * 1.7 + i) * 2, 0);
            p.setPen(QPen(c.line, 2));
            p.setBrush(c.light);
            p.drawEllipse(o, rad[i] * q, rad[i] * q);
        }
    } else if (c.show == "scroll") {                               // 拉著下面那根桿子的繩子
        const QPointF h(c.hand.x() + c.dir * s * 0.5, c.hand.y() + s), r = touch(e, h, 12);
        p.setPen(QPen(QColor("#c0392b"), qMax(2.0, s * 0.7), Qt::SolidLine, Qt::RoundCap));
        if (e.ok) p.drawLine(r, h);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#e2553d"));
        if (e.ok) p.drawEllipse(r, s, s);
        p.drawRoundedRect(QRectF(h.x() - s, h.y() + 1.5 * s, 2 * s, 3 * s), 2, 2);
        paw(p, c);
    }
    p.restore();
}

// 開場（t 由 0 到 1）；收起時倒著播
std::function<void(QPainter &, double)> opening(const QPixmap &pm, const QRect &card, const Scene &c) {
    const Room m = room(c.show);
    return [pm, card, c, m](QPainter &p, double t) {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF full(card), src(0, 0, pm.width(), pm.height());
        const double sec = t * 0.6, dpr = pm.devicePixelRatio();
        Scene k = c;
        auto paperOf = [&](const QRectF &r) {
            const double sx = r.width() / full.width(), sy = r.height() / full.height();
            return QRectF(r.left() + m.side * sx, r.top() + m.top * sy, c.paper.width() * sx, c.paper.height() * sy);
        };
        if (c.show == "project") {                                 // 畫面從鏡頭裡飛出來，越飛越大
            const double q = part(t, 0.25, 1);
            const QPointF l = lens(c);
            const QRectF r = mix(QRectF(l.x() - 3, l.y() - 8, 6, 4), full, q);
            k.paper = paperOf(r);
            props(p, k, t, sec, 0);
            if (q <= 0) return;
            p.setOpacity(clamp01(0.3 + q));
            p.drawPixmap(r, pm, src);
            p.setPen(Qt::NoPen);
            p.setBrush(fade(QColor("#fffbe8"), (1 - q) * 0.9));    // 剛亮的時候過曝
            p.drawRoundedRect(k.paper, 18 * q, 18 * q);
        } else if (c.show == "tv") {                               // 電視彈出來，再像舊電視一樣開機
            const double q = part(t, 0.2, 0.6), g = back(q);
            const QPointF foot(full.center().x(), full.bottom() - m.bottom);
            const QRectF r(foot.x() - full.width() * g / 2, foot.y() - (full.height() - m.bottom) * g, full.width() * g, full.height() * g);
            if (q > 0) {
                p.setOpacity(clamp01(q * 2));
                p.drawPixmap(r, pm, src);
                const QRectF scr = paperOf(r);
                const double wide = part(t, 0.58, 0.74), tall = part(t, 0.72, 0.98);
                const QRectF lit(scr.center().x() - scr.width() / 2 * wide, scr.center().y() - qMax(1.5, scr.height() / 2 * tall), scr.width() * wide, qMax(3.0, scr.height() * tall));
                QPainterPath off, on;
                off.addRoundedRect(scr.adjusted(-1, -1, 1, 1), 23, 23);
                if (wide > 0) on.addRect(lit);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor("#1b1713"));
                p.drawPath(tall >= 1 ? QPainterPath() : off.subtracted(on));
                p.setBrush(fade(Qt::white, wide > 0 ? 1 - tall : 0));
                p.drawPath(on.intersected(off));
                p.setOpacity(1);
            }
            props(p, k, t, sec, 0);
        } else if (c.show == "sign") {                             // 從身後把牌子揮上來，晃兩下
            const double q = part(t, 0, 0.8), scale = 0.2 + 0.8 * q;
            const QPointF h(c.hand.x(), c.hand.y() + 3 * c.s);
            p.translate(h);
            p.rotate(c.dir * (62 * (1 - q) * std::cos(q * 2) - std::sin(part(t, 0.55, 1) * 2 * M_PI) * 2.2));
            p.scale(scale, scale);
            p.translate(-h);
            p.setOpacity(clamp01(t * 4));
            props(p, k, 1, sec, 0);
            p.drawPixmap(full, pm, src);
        } else if (c.show == "think") {                            // 小泡泡一顆一顆冒，最後鼓成一朵雲
            props(p, k, t, sec, 0);
            const double q = part(t, 0.35, 1);
            if (q <= 0) return;
            const double g = back(q);
            const QPointF o(qBound(full.left(), c.pet.center().x() + c.dir * 24, full.right()), full.bottom() - m.bottom + 18);
            p.setOpacity(clamp01(q * 1.6));
            p.drawPixmap(QRectF(o.x() + (full.left() - o.x()) * g, o.y() + (full.top() - o.y()) * g, full.width() * g, full.height() * g), pm, src);
        } else {                                                   // 捲軸往下拉開
            const double q = part(t, 0.12, 1), ph = c.paper.height() * q;
            const double topH = m.top + ph - 1, bot = m.bottom + 2;
            p.setOpacity(clamp01(t * 6));
            p.drawPixmap(QRectF(full.left(), full.top(), full.width(), topH), pm, QRectF(0, 0, pm.width(), topH * dpr));
            p.drawPixmap(QRectF(full.left(), full.top() + m.top + ph - 2, full.width(), bot), pm, QRectF(0, pm.height() - bot * dpr, pm.width(), bot * dpr));
            k.paper.setHeight(ph);
            props(p, k, 1, sec, 0);
        }
    };
}

Stage::Stage() {
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::NoDropShadowWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_clock.start();
    connect(&m_timer, &QTimer::timeout, this, [this] {
        const bool pressing = m_press.isValid() && m_press.elapsed() < 420;
        if (!pressing && m_press.isValid()) { m_press.invalidate(); update(); return; }
        if (pressing || m_c.show == "project" || m_c.show == "think") update();
    });
}

void Stage::set(const Scene &c, bool lively) {
    const bool same = c.show == m_c.show && c.pet == m_c.pet && c.paper == m_c.paper && c.dir == m_c.dir && c.fur == m_c.fur && c.accent == m_c.accent;
    m_c = c;
    if (lively != m_timer.isActive()) { if (lively) m_timer.start(80); else m_timer.stop(); }
    if (same) return;
    const QRect g = bounds(c);
    if (g != geometry()) setGeometry(g);
    update();
}

void Stage::press() { if (m_timer.isActive()) { m_press.start(); update(); } }

void Stage::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.translate(-pos());
    props(p, m_c, 1, m_clock.elapsed() / 1000.0, m_press.isValid() ? clamp01(m_press.elapsed() / 420.0) : 0);
}
}
