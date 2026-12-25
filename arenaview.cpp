#include "arenaview.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace GameArt {
using C = CourtSim;

Court courtOf(Sport s) {
    switch (s) {
    case Sport::Basket: return { QColor("#d9a066"), QColor("#fff3dc") };
    case Sport::Soccer: return { QColor("#6fa35a"), QColor("#eef7e6") };
    case Sport::Badminton: return { QColor("#3f8f86"), QColor("#e6f6f3") };
    case Sport::Snake: return { QColor("#5d7f4e"), QColor("#e9f3df") };
    case Sport::Coins: return { QColor("#8a6b9c"), QColor("#f4ecfa") };
    case Sport::Rhythm: return { QColor("#5a5f96"), QColor("#e8eafc") };
    case Sport::Run: return { QColor("#c06a4a"), QColor("#fff0e6") };
    default: return { QColor("#55708a"), QColor("#e8f1f8") };
    }
}

void ball(QPainter &p, Sport s, const QPointF &c, double r, const QPointF &dir, double turn) {
    p.save();
    p.translate(c);
    if (s == Sport::Badminton) {
        p.rotate(std::atan2(dir.y(), dir.x()) * 57.29578);        // 球頭朝著飛的方向
        QPainterPath f;
        f.moveTo(r * 0.3, -r * 0.35); f.lineTo(-r * 1.5, -r * 0.95); f.quadTo(-r * 1.25, 0, -r * 1.5, r * 0.95); f.lineTo(r * 0.3, r * 0.35); f.closeSubpath();
        p.setPen(QPen(QColor("#6b7280"), r * 0.13));
        p.setBrush(Qt::white);
        p.drawPath(f);
        for (double y : { -0.45, 0.0, 0.45 }) p.drawLine(QPointF(r * 0.2, y * r * 0.5), QPointF(-r * 1.35, y * r * 1.15));
        p.setBrush(QColor("#e5533d"));
        p.drawEllipse(QPointF(r * 0.45, 0), r * 0.45, r * 0.42);
    } else {
        p.rotate(turn);
        p.setPen(QPen(s == Sport::Basket ? QColor("#6e3413") : QColor("#2f3437"), r * 0.13));
        p.setBrush(s == Sport::Basket ? QColor("#ee8434") : QColor(Qt::white));
        p.drawEllipse(QPointF(), r, r);
        if (s == Sport::Basket) {
            p.setBrush(Qt::NoBrush);
            p.drawLine(QPointF(-r, 0), QPointF(r, 0));
            p.drawLine(QPointF(0, -r), QPointF(0, r));
            for (int d : { -1, 1 }) {
                QPainterPath seam;
                seam.moveTo(d * r * 0.72, -r * 0.69);
                seam.quadTo(d * r * 0.18, 0, d * r * 0.72, r * 0.69);
                p.drawPath(seam);
            }
        } else {
            QPolygonF five;
            for (int i = 0; i < 5; ++i) {
                const double a = (i * 72 - 90) / 57.29578;
                five << QPointF(std::cos(a), std::sin(a)) * r * 0.42;
                p.drawLine(QPointF(std::cos(a), std::sin(a)) * r * 0.42, QPointF(std::cos(a), std::sin(a)) * r);
            }
            p.setBrush(QColor("#2f3437"));
            p.drawPolygon(five);
        }
    }
    p.restore();
}

void racket(QPainter &p, const QPointF &hand, double angle) {
    p.save();
    p.translate(hand);
    p.rotate(angle);
    p.setPen(QPen(QColor("#7a4a22"), 5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(0, 0), QPointF(0, -26));
    p.setPen(QPen(QColor("#e5533d"), 3.5));
    p.setBrush(QColor(255, 255, 255, 120));
    p.drawEllipse(QPointF(0, -44), 14, 19);
    p.setPen(QPen(QColor(90, 90, 90, 150), 1));
    for (int i = -2; i <= 2; ++i) { p.drawLine(QPointF(i * 5, -60 + std::abs(i) * 3), QPointF(i * 5, -28 - std::abs(i) * 3)); p.drawLine(QPointF(-12 + std::abs(i) * 2, -44 + i * 7), QPointF(12 - std::abs(i) * 2, -44 + i * 7)); }
    p.restore();
}

void keycap(QPainter &p, const QRectF &r, int key, bool down, const QColor &ink, const QColor &accent) {
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 70));
    p.drawRoundedRect(r.translated(0, 3), 9, 9);
    const QRectF k = down ? r.translated(0, 2) : r;
    p.setBrush(down ? accent : QColor("#fffdf8"));
    p.drawRoundedRect(k, 9, 9);
    p.save();
    p.translate(k.center());
    p.rotate(key == Qt::Key_Up ? 0 : key == Qt::Key_Right ? 90 : key == Qt::Key_Down ? 180 : 270);
    p.setBrush(down ? QColor(Qt::white) : ink);
    p.drawPolygon(QPolygonF({ QPointF(0, -6.5), QPointF(7, 5), QPointF(-7, 5) }));
    p.restore();
}
void hoop(QPainter &p, double x, double y, bool right, bool front) {
    const double wall = right ? C::W : 0, d = right ? 1 : -1;
    if (!front) {
        p.setPen(QPen(QColor("#5c5650"), 3));
        p.setBrush(QColor(255, 255, 255, 235));
        p.drawRoundedRect(QRectF(wall - (right ? 20 : 4), y - 118, 24, 142).adjusted(right ? 0 : -4, 0, right ? 4 : 0, 0), 5, 5);
        p.setPen(QPen(QColor("#d9480f"), 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(x + d * C::RingHalf, y), QPointF(wall - d * 18, y));
        p.setPen(QPen(QColor("#b63c0c"), 5));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(x - C::RingHalf, y - 8, C::RingHalf * 2, 16), 0, 180 * 16);
        return;
    }
    p.setPen(QPen(QColor(255, 255, 255, 225), 2.5));
    for (int i = 0; i <= 6; ++i) {
        const double t = i / 6.0 * 2 - 1;
        p.drawLine(QPointF(x + t * C::RingHalf, y + 7 * (1 - t * t)), QPointF(x + t * 30, y + 62));
        if (i < 6) p.drawLine(QPointF(x + (t + 1 / 3.0) * C::RingHalf, y + 6), QPointF(x + t * 30, y + 62));
    }
    p.setPen(QPen(QColor("#f4511e"), 7));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(x - C::RingHalf, y - 8, C::RingHalf * 2, 16), 180 * 16, 180 * 16);
}

void goal(QPainter &p, bool right) {
    const double gx = right ? C::W - C::GoalW : C::GoalW, back = right ? C::W : 0, top = C::Floor - C::GoalH;
    const QRectF r = QRectF(QPointF(gx, top), QPointF(back, C::Floor)).normalized();
    p.fillRect(r, QColor(255, 255, 255, 45));
    p.setPen(QPen(QColor(255, 255, 255, 130), 1.5));
    for (double x = r.left(); x <= r.right(); x += 15) p.drawLine(QPointF(x, top), QPointF(x, C::Floor));
    for (double y = top; y <= C::Floor; y += 15) p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    p.setPen(QPen(QColor("#fffdf8"), 9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(QPolygonF({ QPointF(back, top), QPointF(gx, top), QPointF(gx, C::Floor) }));
}

void net(QPainter &p) {
    p.setPen(QPen(QColor(255, 255, 255, 170), 1.5));
    for (double y = C::NetTop + 8; y < C::Floor - 30; y += 11) p.drawLine(QPointF(C::NetX - 7, y), QPointF(C::NetX + 7, y));
    p.setPen(QPen(QColor("#3c4a48"), 6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(C::NetX, C::NetTop), QPointF(C::NetX, C::Floor + 4));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#fffdf8"));
    p.drawRoundedRect(QRectF(C::NetX - 9, C::NetTop - 4, 18, 11), 4, 4);
}

void arrow(QPainter &p, const QPointF &c, double r, int lane, const QColor &fill, const QColor &edge) {
    static const double turn[] = { 270, 180, 0, 90 };
    p.save();
    p.translate(c);
    p.rotate(turn[lane & 3]);
    p.setPen(QPen(edge, r * 0.14, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(fill);
    p.drawPolygon(QPolygonF({ QPointF(0, -r), QPointF(r, 0.05 * r), QPointF(r * 0.42, 0.05 * r), QPointF(r * 0.42, r * 0.9), QPointF(-r * 0.42, r * 0.9), QPointF(-r * 0.42, 0.05 * r), QPointF(-r, 0.05 * r) }));
    p.restore();
}

void coin(QPainter &p, const QPointF &c, double r, int kind) {
    if (kind == 1) {
        p.setPen(QPen(QColor("#0f6f7c"), r * 0.16, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#4dd8e6"));
        p.drawPolygon(QPolygonF({ c + QPointF(-r, -r * 0.3), c + QPointF(-r * 0.5, -r * 0.9), c + QPointF(r * 0.5, -r * 0.9), c + QPointF(r, -r * 0.3), c + QPointF(0, r) }));
        p.drawLine(c + QPointF(-r, -r * 0.3), c + QPointF(r, -r * 0.3));
    } else if (kind == 2) {
        p.setPen(QPen(QColor("#8a6b3a"), r * 0.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c + QPointF(r * 0.4, -r * 0.7), c + QPointF(r * 0.9, -r * 1.2));
        p.setPen(QPen(QColor(255, 255, 255, 190), r * 0.12));
        p.setBrush(QColor("#2d2f36"));
        p.drawEllipse(c, r, r);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#ff7a3d"));
        p.drawEllipse(c + QPointF(r * 0.95, -r * 1.25), r * 0.28, r * 0.28);
    } else {
        p.setPen(QPen(QColor("#a86a08"), r * 0.16));
        p.setBrush(QColor("#ffc93c"));
        p.drawEllipse(c, r, r);
        p.setPen(QPen(QColor("#d99a1c"), r * 0.18, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c + QPointF(0, -r * 0.45), c + QPointF(0, r * 0.45));
    }
}

const QColor kBlock[] = { QColor("#38bdd8"), QColor("#f2c230"), QColor("#a866d9"), QColor("#57b85a"), QColor("#e5533d"), QColor("#4a72d8"), QColor("#ee8434"), QColor("#8d8a86") };
void block(QPainter &p, const QRectF &r, int kind, bool ghost = false) {
    const QColor c = kBlock[std::clamp(kind, 0, 7)];
    p.setPen(ghost ? QPen(QColor(c.red(), c.green(), c.blue(), 200), 2) : QPen(c.darker(135), 1.5));
    p.setBrush(ghost ? QColor(c.red(), c.green(), c.blue(), 45) : c);
    p.drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), 6, 6);
    if (ghost) return;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 80));
    p.drawRoundedRect(QRectF(r.x() + 5, r.y() + 4, r.width() - 10, r.height() * 0.22), 3, 3);
}

void hurdle(QPainter &p, double x, double floor, int kind) {
    if (kind == 2) {
        QPolygonF star;
        for (int i = 0; i < 10; ++i) { const double a = (i * 36 - 90) / 57.29578, r = i % 2 ? 10 : 23; star << QPointF(x + std::cos(a) * r, floor - 112 + std::sin(a) * r); }
        p.setPen(QPen(QColor("#a86a08"), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#ffd23f"));
        p.drawPolygon(star);
    } else if (kind == 0) {
        p.setPen(QPen(QColor("#5c5650"), 5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(x - 12, floor), QPointF(x - 12, floor - 38));
        p.drawLine(QPointF(x + 12, floor), QPointF(x + 12, floor - 38));
        p.setPen(QPen(QColor("#a8321d"), 1.5));
        p.setBrush(QColor("#fffdf8"));
        p.drawRoundedRect(QRectF(x - 20, floor - 48, 40, 15), 5, 5);
        p.fillRect(QRectF(x - 7, floor - 47, 14, 13), QColor("#e5533d"));
    } else {                                                      // 從上面垂下來的橫桿：要蹲下
        p.setPen(QPen(QColor("#5c5650"), 5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(x, floor - 178), QPointF(x, floor - 90));
        p.setPen(QPen(QColor("#1f4e86"), 1.5));
        p.setBrush(QColor("#4a90d9"));
        p.drawRoundedRect(QRectF(x - 20, floor - 96, 40, 48), 9, 9);
        arrow(p, { x, floor - 72 }, 12, 1, QColor(Qt::white), QColor(255, 255, 255, 0));
    }
}

void icon(QPainter &p, Sport s, const QPointF &c, double r) {
    switch (s) {
    case Sport::Basket: case Sport::Soccer: ball(p, s, c, r); break;
    case Sport::Badminton: ball(p, s, c + QPointF(r * 0.2, 0), r * 0.75, { 0.6, 0.8 }); break;
    case Sport::Snake: {
        QPainterPath w;
        w.moveTo(c + QPointF(-r, r * 0.55));
        w.cubicTo(c + QPointF(-r * 0.2, r * 1.3), c + QPointF(-r * 0.3, -r * 1.1), c + QPointF(r * 0.55, -r * 0.35));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#2f5a2a"), r * 0.62, Qt::SolidLine, Qt::RoundCap)); p.drawPath(w);
        p.setPen(QPen(QColor("#7cc46a"), r * 0.44, Qt::SolidLine, Qt::RoundCap)); p.drawPath(w);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#1d2a1a"));
        p.drawEllipse(c + QPointF(r * 0.6, -r * 0.42), r * 0.1, r * 0.1);
        p.setBrush(QColor("#e5533d"));
        p.drawEllipse(c + QPointF(r * 0.75, r * 0.6), r * 0.24, r * 0.24);
        break;
    }
    case Sport::Coins: coin(p, c + QPointF(-r * 0.35, r * 0.2), r * 0.62, 0); coin(p, c + QPointF(r * 0.55, -r * 0.35), r * 0.5, 1); break;
    case Sport::Rhythm: arrow(p, c + QPointF(-r * 0.5, r * 0.1), r * 0.55, 2, QColor("#ff7d9c"), QColor("#8a2645")); arrow(p, c + QPointF(r * 0.6, -r * 0.1), r * 0.55, 3, QColor("#6fb7ff"), QColor("#1f4e86")); break;
    case Sport::Run: p.save(); p.translate(c.x(), c.y() + r * 0.8); p.scale(r / 30, r / 30); hurdle(p, 0, 0, 0); p.restore(); break;
    default: {
        const double q = r * 0.62;
        for (const QPoint &b : Arena::blockCells(2, 0)) block(p, QRectF(c.x() + (b.x() - 1.5) * q, c.y() + (b.y() - 1) * q, q, q), 2);
    }
    }
}
}

using namespace GameArt;
using A = Arena;

void ArenaView::body(QPainter &p, const Arena &a, int i, double floor, const QString &act, double sx, double sy, double turn) const {
    const A::Body &b = a.body[i];
    const double lift = A::Floor - A::PetH - b.pos.y(), k = std::clamp(1 - lift / 500, 0.35, 1.0);
    const QPointF foot(b.pos.x(), floor - lift);
    p.setPen(QPen(side[i], a.players == 2 ? 3 : 0));              // 腳下的圈分得出誰是誰
    if (a.players == 1) p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, int(80 * k)));
    p.drawEllipse(QPointF(foot.x(), floor + 3), 36 * k, 7 * k);
    if (b.safe > 0 && a.players == 2 && std::fmod(a.time, 0.2) < 0.08) p.setOpacity(0.55);      // 剛換手，還不會被碰
    pet(p, i, b.stun > 0 ? QStringLiteral("dizzy") : act, b.face < 0, foot, sx, sy, turn);
    p.setOpacity(1);
}

void ArenaView::back(QPainter &p, const Arena &a) const {
    switch (a.sport) {
    case Sport::Soccer: goal(p, false); goal(p, true); break;
    case Sport::Badminton: net(p); break;
    case Sport::Snake: {
        const QRectF r(0, A::Top, A::W, A::Rows * A::Cell);
        p.setPen(Qt::NoPen);
        for (int y = 0; y < A::Rows; ++y) for (int x = 0; x < A::Cols; ++x) p.fillRect(QRectF(x * A::Cell, A::Top + y * A::Cell, A::Cell, A::Cell), (x + y) % 2 ? QColor(232, 243, 220, 238) : QColor(218, 234, 203, 238));
        p.setPen(QPen(QColor("#5d7f4e"), 6));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r.adjusted(3, 3, -3, 0));
        break;
    }
    case Sport::Coins:
        for (int i = 1; i < A::plats().size(); ++i) {
            const A::Plat &q = A::plats()[i];
            p.setPen(QPen(QColor("#5b4469"), 2));
            p.setBrush(QColor("#a184b3"));
            p.drawRoundedRect(QRectF(q.x0, q.y, q.x1 - q.x0, 20), 10, 10);
            p.setPen(QPen(QColor("#f4ecfa"), 3, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(q.x0 + 12, q.y + 4), QPointF(q.x1 - 12, q.y + 4));
        }
        break;
    case Sport::Rhythm:
        for (int i = 0; i < a.players; ++i) {
            const QRectF r(lane(a, i) - 150, 84, 300, 480);
            p.setPen(QPen(side[i], 3));
            p.setBrush(QColor(28, 26, 40, 232));
            p.drawRoundedRect(r, 26, 26);
            p.setPen(QPen(QColor(255, 255, 255, 28), 2));
            for (int l = 1; l < 4; ++l) p.drawLine(QPointF(lane(a, i) + (l - 2) * 70, 96), QPointF(lane(a, i) + (l - 2) * 70, 552));
        }
        break;
    case Sport::Run:
        if (a.players == 2) {
            const Court c = courtOf(a.sport);
            const double y = ground(a, 0);
            QPainterPath s;
            s.addRoundedRect(QRectF(0, y - 6, A::W, 30), 12, 12);
            p.fillPath(s, c.floor);
            p.setPen(QPen(c.line, 3));
            p.drawLine(QPointF(0, y + 12), QPointF(A::W, y + 12));
        }
        break;
    case Sport::Blocks:
        for (int i = 0; i < a.players; ++i) {
            const double w = A::BW * A::BCell, h = A::BH * A::BCell, x = centre(a, i) - w / 2;
            p.setPen(QPen(side[i], 3));
            p.setBrush(QColor(26, 30, 38, 235));
            p.drawRoundedRect(QRectF(x - 6, A::Top - 4, w + 12, h + 4), 14, 14);
            p.setPen(QPen(QColor(255, 255, 255, 18), 1));
            for (int c = 1; c < A::BW; ++c) p.drawLine(QPointF(x + c * A::BCell, A::Top), QPointF(x + c * A::BCell, A::Top + h));
            for (int r = 1; r < A::BH; ++r) p.drawLine(QPointF(x, A::Top + r * A::BCell), QPointF(x + w, A::Top + r * A::BCell));
            p.setPen(QPen(side[i], 2));
            p.setBrush(QColor(26, 30, 38, 235));
            p.drawRoundedRect(QRectF(x + w + 18, A::Top, 96, 112), 16, 16);
            p.setPen(Qt::white);
            p.setFont(font(16, true));
            p.drawText(QRectF(x + w + 18, A::Top + 8, 96, 22), Qt::AlignCenter, QStringLiteral("下一個"));
        }
        break;
    default: break;
    }
}

void ArenaView::paint(QPainter &p, const Arena &a) const {
    const int n = a.players;
    auto walking = [&](int i) { return std::abs(a.body[i].vel.x()) > 1 && a.hold <= 0; };
    auto action = [&](int i) { return a.body[i].air ? QStringLiteral("grab") : walking(i) ? QStringLiteral("walk") : QStringLiteral("idle"); };
    auto ballShadow = [&](double r) { const double k = std::clamp(1 - (A::Floor - a.ball.y()) / 500, 0.35, 1.0); p.setPen(Qt::NoPen); p.setBrush(QColor(0, 0, 0, int(80 * k))); p.drawEllipse(QPointF(a.ball.x(), A::Floor + 3), r * k, 6 * k); };
    switch (a.sport) {
    case Sport::Basket: {
        for (int h = 0; h < 2; ++h) hoop(p, a.ringX(h), a.ringY, h, false);
        for (int i = 0; i < n; ++i) {
            const auto path = a.aim(i);
            p.setPen(Qt::NoPen);
            for (int q = 0; q < path.size(); ++q) { p.setBrush(QColor(255, 255, 255, 235 - 150 * q / std::max(1, int(path.size())))); p.drawEllipse(path[q], 5 - 2.5 * q / path.size(), 5 - 2.5 * q / path.size()); }
        }
        for (int i = 0; i < n; ++i) {
            const A::Body &b = a.body[i];
            const double sq = b.charge > 0 ? 0.2 * b.charge : 0;
            body(p, a, i, A::Floor, b.charge >= 0 && !b.air ? QStringLiteral("sit") : b.swing > 0 ? QStringLiteral("grab") : action(i), 1 + sq * 0.5, 1 - sq);
            if (b.charge >= 0) {
                const QRectF r(b.pos.x() - 45, b.pos.y() - 74, 90, 12);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(30, 26, 20, 190));
                p.drawRoundedRect(r, 6, 6);
                p.setBrush(QColor::fromHsvF(float(0.33 * (1 - b.charge)), 0.75f, 0.95f));
                p.drawRoundedRect(QRectF(r.x() + 2, r.y() + 2, std::max(8.0, 86 * b.charge), 8), 4, 4);
            } else if (n == 2 && a.owner == i && a.clock > A::ShotClock - 4) {      // 快要超時：倒數
                p.setFont(font(26, true));
                const QRectF r(b.pos.x() - 40, b.pos.y() - 92, 80, 34);
                p.setPen(QColor(0, 0, 0, 160));
                p.drawText(r.translated(0, 2), Qt::AlignCenter, QString::number(int(std::ceil(A::ShotClock - a.clock))));
                p.setPen(QColor("#ff8a70"));
                p.drawText(r, Qt::AlignCenter, QString::number(int(std::ceil(A::ShotClock - a.clock))));
            }
        }
        ballShadow(17);
        ball(p, Sport::Basket, a.ball, A::BallR, { 0, 1 }, a.ball.x() * 3.2);
        for (int h = 0; h < 2; ++h) hoop(p, a.ringX(h), a.ringY, h, true);
        break;
    }
    case Sport::Soccer:
        for (int i = 0; i < n; ++i) body(p, a, i, A::Floor, action(i), 1, 1, a.body[i].swing > 0 ? (i ? 1 : -1) * 22 : 0);
        ballShadow(17);
        ball(p, Sport::Soccer, a.ball, A::BallR, { 0, 1 }, a.ball.x() * 3.2);
        break;
    case Sport::Badminton: {
        for (int i = 0; i < n; ++i) {
            const int d = i ? -1 : 1;
            body(p, a, i, A::Floor, action(i));
            racket(p, a.body[i].pos + QPointF(d * 26, 2), d * (35 + 80 * std::sin(a.body[i].swing / 0.22 * 3.14159)));
        }
        if (a.live) {
            const double x = std::clamp(a.landing(), 0.0, A::W);
            p.setPen(QPen(side[a.side], 4));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF(x, A::Floor + 3), 30, 8);
        }
        ballShadow(12);
        ball(p, Sport::Badminton, a.ball, 11, a.live ? a.ballV : QPointF(0, 1));
        break;
    }
    case Sport::Snake:
        for (const QPoint &f : a.food) {
            const QPointF c = QPointF(f) * A::Cell + QPointF(A::Cell / 2.0, A::Top + A::Cell / 2.0);
            p.setPen(QPen(QColor("#8f2415"), 2));
            p.setBrush(QColor("#e5533d"));
            p.drawEllipse(c + QPointF(0, 2), 12, 11);
            p.setPen(QPen(QColor("#3f7d34"), 4, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(c + QPointF(0, -9), c + QPointF(5, -15));
        }
        for (int i = 0; i < n; ++i) {
            const A::Snake &s = a.snake[i];
            if (s.cells.isEmpty()) continue;
            if (s.dead > 0) p.setOpacity(0.4);
            auto at = [&](const QPoint &c) { return QPointF(c) * A::Cell + QPointF(A::Cell / 2.0, A::Top + A::Cell / 2.0); };
            QPolygonF line;
            for (const QPoint &c : s.cells) line << at(c);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(side[i].darker(170), 30, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(line);
            p.setPen(QPen(side[i], 23, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(line);
            pet(p, i, s.dead > 0 ? QStringLiteral("dizzy") : QStringLiteral("idle"), s.dir.x() < 0, line.first() + QPointF(0, 20), 0.7, 0.7, 0);      // 頭就是寵物
            p.setOpacity(1);
        }
        break;
    case Sport::Coins:
        for (const A::Item &c : a.items) coin(p, c.pos, c.kind == 2 ? 17 : 15, c.kind);
        for (int i = 0; i < n; ++i) {
            const A::Body &b = a.body[i];
            if (b.safe > 0 && b.stun <= 0 && std::fmod(a.time, 0.2) < 0.08) p.setOpacity(0.55);
            p.setPen(n == 2 ? QPen(side[i], 3) : QPen(Qt::NoPen));
            p.setBrush(QColor(0, 0, 0, 60));
            if (!b.air) p.drawEllipse(b.pos + QPointF(0, A::PetH + 1), 32, 5);
            pet(p, i, b.stun > 0 ? QStringLiteral("dizzy") : action(i), b.face < 0, b.pos + QPointF(0, A::PetH), 1, b.air && b.vel.y() > 700 ? 1.15 : 1, 0);
            p.setOpacity(1);
        }
        break;
    case Sport::Rhythm: {
        static const QColor c[] = { QColor("#ff7d9c"), QColor("#7fd18a"), QColor("#ffd05c"), QColor("#6fb7ff") };
        for (int i = 0; i < n; ++i) {
            const double cx = lane(a, i);
            for (int l = 0; l < 4; ++l) arrow(p, { cx + (l - 1.5) * 70, A::HitY }, 25, l, QColor(255, 255, 255, 30), QColor(255, 255, 255, 170));
            for (const A::Note &q : a.notes) {
                const double y = A::HitY - (q.t - a.time) / A::NoteFall * (A::HitY - 110);
                if (y < 112 || y > 552 || (q.hit[i] && q.hit[i] != 3)) continue;
                p.setOpacity(q.hit[i] == 3 ? 0.3 : 1);
                arrow(p, { cx + (q.lane - 1.5) * 70, y }, 25, q.lane, c[q.lane & 3], QColor(20, 18, 30));
                p.setOpacity(1);
            }
            if (a.fog[i] > 0) {                                   // 被干擾：上半段看不到
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(236, 233, 226, int(235 * std::min(1.0, a.fog[i] * 2))));
                for (int q = 0; q < 6; ++q) p.drawEllipse(QPointF(cx - 95 + (q % 3) * 95, 180 + q / 3 * 120 + 14 * std::sin(a.time * 2 + q)), 62, 66);
                p.drawRoundedRect(QRectF(cx - 140, 130, 280, 240), 50, 50);
                p.setPen(QColor("#5a5145"));
                p.setFont(font(20, true));
                p.drawText(QRectF(cx - 140, 230, 280, 40), Qt::AlignCenter, QStringLiteral("被干擾了"));
            }
            if (a.combo[i] >= 5) {
                p.setFont(font(20, true));
                p.setPen(QColor("#ffd05c"));
                p.drawText(QRectF(cx - 140, 92, 280, 28), Qt::AlignCenter, QStringLiteral("連擊 %1").arg(a.combo[i]));
            }
            const double beat = std::abs(std::sin(a.time * 112 / 60 * 3.14159));
            pet(p, i, a.combo[i] >= 5 ? QStringLiteral("happy") : QStringLiteral("idle"), i == 1, { cx + (i == 1 ? -200 : 200), A::Floor - 14 * beat }, 1, 0.9 + 0.1 * beat, 0);
        }
        break;
    }
    case Sport::Run:
        for (int i = 0; i < n; ++i) {
            const double floor = ground(a, i);
            p.setPen(QPen(courtOf(a.sport).line, 4));
            for (double x = -std::fmod(a.dist[i], 160); x < A::W; x += 160) p.drawLine(QPointF(x, floor + 1), QPointF(x + 50, floor + 1));
            const double end = 300 + A::RaceMeters * A::Meter - a.dist[i];
            if (n == 2 && end < A::W + 60) for (int q = 0; q < 24; ++q) p.fillRect(QRectF(end + q % 2 * 12, floor - 168 + q / 2 * 14, 12, 14), (q / 2 + q) % 2 ? QColor(Qt::white) : QColor("#2f2a22"));
            for (const A::Hurdle &h : a.track[i]) {
                const double x = 300 + h.x - a.dist[i];
                if (x < -40 || x > A::W + 40 || (h.done && h.kind == 2)) continue;
                hurdle(p, x, floor, h.kind);
            }
            const A::Body &b = a.body[i];
            const double lift = A::Floor - A::PetH - b.pos.y();
            p.setPen(n == 2 ? QPen(side[i], 3) : QPen(Qt::NoPen));
            p.setBrush(QColor(0, 0, 0, 80));
            p.drawEllipse(QPointF(300, floor + 3), 34, 6);
            pet(p, i, b.stun > 0 ? QStringLiteral("dizzy") : b.air ? QStringLiteral("grab") : b.duck ? QStringLiteral("sit") : QStringLiteral("walk"), false, { 300, floor - lift }, b.duck ? 1.15 : 1, b.duck ? 0.62 : 1, 0);
            const QRectF r(250, floor + (n == 2 && i == 0 ? 30 : -190), 100, 11);      // 體力
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(30, 26, 20, 190));
            p.drawRoundedRect(r, 5.5, 5.5);
            p.setBrush(side[i]);
            p.drawRoundedRect(QRectF(r.x() + 2, r.y() + 2, std::max(7.0, 96 * a.stamina[i]), 7), 3.5, 3.5);
        }
        break;
    case Sport::Blocks:
        for (int i = 0; i < n; ++i) {
            const A::Board &b = a.board[i];
            const double w = A::BW * A::BCell, x0 = centre(a, i) - w / 2;
            auto cell = [&](int x, int y) { return QRectF(x0 + x * A::BCell, A::Top + y * A::BCell, A::BCell, A::BCell); };
            for (int y = 0; y < A::BH; ++y) for (int x = 0; x < A::BW; ++x) if (const int c = b.cell[y * A::BW + x]) block(p, cell(x, y), c - 1);
            const auto shape = A::blockCells(b.kind, b.rot);
            auto fits = [&](int y) { for (const QPoint &q : shape) { const int cx = b.x + q.x(), cy = y + q.y(); if (cy >= A::BH || cx < 0 || cx >= A::BW || (cy >= 0 && b.cell[cy * A::BW + cx])) return false; } return true; };
            int drop = b.y;
            while (drop < A::BH && fits(drop + 1)) ++drop;
            if (drop > b.y) for (const QPoint &q : shape) if (drop + q.y() >= 0) block(p, cell(b.x + q.x(), drop + q.y()), b.kind, true);
            for (const QPoint &q : shape) if (b.y + q.y() >= 0) block(p, cell(b.x + q.x(), b.y + q.y()), b.kind);
            const auto next = A::blockCells(b.next, 0);
            QRectF box;
            for (const QPoint &q : next) box |= QRectF(q.x() * 20, q.y() * 20, 20, 20);
            const QPointF off = QPointF(x0 + w + 66, A::Top + 72) - box.center();
            for (const QPoint &q : next) block(p, QRectF(q.x() * 20, q.y() * 20, 20, 20).translated(off), b.next);
            for (int q = 0; q < b.garbage; ++q) p.fillRect(QRectF(x0 - 20, A::Floor - 16 - q * 26, 10, 22), QColor("#e5533d"));      // 快要長出來的行數
            pet(p, i, a.combo[i] ? QStringLiteral("happy") : QStringLiteral("idle"), i == 1, { x0 + w + 66, A::Floor }, 1, 1, 0);
        }
        break;
    }
}

bool ArenaView::still(const Arena &a) {
    if (a.sport != Sport::Snake && a.sport != Sport::Blocks) return false;
    Arena c = a;                                                  // 時間一直在走，但畫面用不到
    c.time = c.left = 0;
    for (int i = 0; i < 2; ++i) c.snake[i].dead = c.snake[i].dead > 0 ? 1 : 0;
    const QByteArray sig = c.save();
    if (sig == m_sig) return true;
    m_sig = sig;
    return false;
}

QVector<QRectF> ArenaView::moving(const Arena &a) const {
    QVector<QRectF> out;
    auto around = [&](const QPointF &c, double w, double h) { out << QRectF(c.x() - w, c.y() - h, w * 2, h * 2); };
    const bool bodies = a.sport == Sport::Basket || a.sport == Sport::Soccer || a.sport == Sport::Badminton || a.sport == Sport::Coins;
    if (bodies) for (int i = 0; i < a.players; ++i) { around(a.body[i].pos, 100, 98); if (a.sport != Sport::Coins) around({ a.body[i].pos.x(), A::Floor + 3 }, 42, 12); }
    if (bodies && a.sport != Sport::Coins) { around(a.ball, 28, 28); around({ a.ball.x(), A::Floor + 3 }, 22, 10); }
    switch (a.sport) {
    case Sport::Basket:
        if (a.players == 1) for (int h = 0; h < 2; ++h) around({ a.ringX(h), a.ringY - 20 }, A::RingIn, 104);
        for (int i = 0; i < a.players; ++i) { QRectF b; for (const QPointF &q : a.aim(i)) b |= QRectF(q.x() - 7, q.y() - 7, 14, 14); if (!b.isNull()) out << b; }
        break;
    case Sport::Badminton: if (a.live) around({ a.landing(), A::Floor + 3 }, 36, 14); break;
    case Sport::Snake:
        for (const QPoint &f : a.food) out << QRectF(f.x() * A::Cell, A::Top + f.y() * A::Cell, A::Cell, A::Cell);
        for (int i = 0; i < a.players; ++i) {
            for (const QPoint &c : a.snake[i].cells) out << QRectF(c.x() * A::Cell, A::Top + c.y() * A::Cell, A::Cell, A::Cell);
            if (!a.snake[i].cells.isEmpty()) around(QPointF(a.snake[i].cells.first()) * A::Cell + QPointF(20, A::Top + 18), 40, 36);
        }
        break;
    case Sport::Coins: for (const A::Item &c : a.items) around(c.pos, 26, 28); break;
    case Sport::Rhythm: for (int i = 0; i < a.players; ++i) { const double cx = lane(a, i); out << QRectF(cx - 150, 88, 300, 472); around({ cx + (i == 1 ? -200 : 200), A::Floor - 40 }, 46, 50); } break;
    case Sport::Run: for (int i = 0; i < a.players; ++i) out << QRectF(0, ground(a, i) - 196, A::W, a.players == 2 && i == 0 ? 242 : 208); break;
    case Sport::Blocks: for (int i = 0; i < a.players; ++i) out << QRectF(centre(a, i) - A::BW * A::BCell / 2 - 22, A::Top, A::BW * A::BCell + 144, A::BH * A::BCell + 8); break;
    default: break;
    }
    return out;
}
