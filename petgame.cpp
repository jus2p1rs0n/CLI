#include "petgame.h"
#include "deskpet.h"
#include "petdash.h"

#include <QApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QNetworkInterface>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QScreen>
#include <QTcpServer>
#include <QTcpSocket>
#include <algorithm>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr int kMaxPeers = 7;
constexpr int kProtocol = 2;                 // 2＝鍵盤玩法；規則不同的版本不能同場比分數
constexpr double kPauseLimit = 180;          // 暫停太久就自動結束
const Sport kSports[] = { Sport::Basket, Sport::Soccer, Sport::Badminton };
using C = CourtSim;

QString clean(QString n) {
    n = n.simplified().left(12);
    return n.isEmpty() ? QStringLiteral("玩家") : n;
}

struct Court { QColor floor, line; };
Court courtOf(Sport s) {
    return s == Sport::Basket ? Court{ QColor("#d9a066"), QColor("#fff3dc") }
         : s == Sport::Soccer ? Court{ QColor("#6fa35a"), QColor("#eef7e6") } : Court{ QColor("#3f8f86"), QColor("#e6f6f3") };
}

struct Hint { const char *move, *up, *down; };
Hint hintOf(Sport s) {
    return s == Sport::Basket ? Hint{ "跑、空中微調", "按住集氣，放開投出", "空中下扣" }
         : s == Sport::Soccer ? Hint{ "帶球跑", "按住放開，踢高球", "按住放開，踢低球" }
                              : Hint{ "跑位，擊球時控制落點", "高遠球", "殺球、平抽球" };
}

void drawBall(QPainter &p, Sport s, const QPointF &c, double r, const QPointF &dir = { 0, 1 }, double turn = 0) {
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

void drawRacket(QPainter &p, const QPointF &hand, double angle) {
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
}

// ───────────────────────── 場地：蓋在桌面上的透明視窗，負責鍵盤與畫面 ─────────────────────────
class GameField : public QWidget {
public:
    enum class Stage { Off, Pick, Count, Play };

    explicit GameField(PetGame *g) : m_g(g) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::NoDropShadowWindowHint | Qt::WindowTransparentForInput);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_InputMethodEnabled, false);           // 中文輸入法不要攔按鍵
        setFocusPolicy(Qt::StrongFocus);
        setWindowTitle(QStringLiteral("cool 小遊戲"));
        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.setInterval(16);
        connect(&m_timer, &QTimer::timeout, this, [this] { frame(); });
#ifdef Q_OS_WIN
        m_hotkey = RegisterHotKey(HWND(winId()), 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'G');
#endif
    }
    ~GameField() override {
#ifdef Q_OS_WIN
        if (m_hotkey) UnregisterHotKey(HWND(winId()), 1);
#endif
    }

    bool hotkey() const { return m_hotkey; }
    Stage stage() const { return m_stage; }
    bool paused() const { return m_paused; }

    void open(Stage s) {
        const QRect a = m_g->m_pet->area();
        m_stage = s;
        m_paused = false;
        m_pausedFor = m_acc = 0;
        m_count = 3;
        m_held = m_tapped = Keys();
        m_parts.clear();
        m_texts.clear();
        m_since.start();
        m_last.start();
        m_look = m_g->m_pet->menuLook();
        m_back = QPixmap();
        m_moved = QRegion();
        m_hud.clear();
        if (s == Stage::Pick) m_pick = int(m_g->m_sport);
        setGeometry(a);
        show();
        grabKeys();
        m_timer.start();
        update();
    }
    void close() {
        m_stage = Stage::Off;
        m_timer.stop();
        m_result.clear();
        hide();
    }
    void setResult(const QStringList &lines) { m_result = lines; }
    bool hasKeys() const {                                        // 開賽時搶不到前景，Qt 仍會以為自己是使用中，所以直接問系統
#ifdef Q_OS_WIN
        return GetForegroundWindow() == HWND(winId());
#else
        return isActiveWindow();
#endif
    }
    void grabKeys() {
        raise();
        activateWindow();
#ifdef Q_OS_WIN
        SetForegroundWindow(HWND(winId()));
#endif
        setFocus();
    }

protected:
    bool nativeEvent(const QByteArray &type, void *msg, qintptr *res) override {
#ifdef Q_OS_WIN
        if (static_cast<MSG *>(msg)->message == WM_HOTKEY) { m_g->summon(); return true; }
#endif
        return QWidget::nativeEvent(type, msg, res);
    }
    bool focusNextPrevChild(bool) override { return false; }

    void keyPressEvent(QKeyEvent *e) override {
        if (e->isAutoRepeat()) return;
        const int k = e->key();
        if (k == Qt::Key_Escape) { m_g->stop(); return; }
        if (m_stage == Stage::Pick) {
            if (m_since.elapsed() < 700) return;                  // 時間到的那一刻手還在按，不要誤開下一局
            update();
            if (k == Qt::Key_Left) m_pick = (m_pick + 2) % 3;
            else if (k == Qt::Key_Right) m_pick = (m_pick + 1) % 3;
            else if ((k == Qt::Key_Up || k == Qt::Key_Return || k == Qt::Key_Enter) && !m_g->joined()) {
                const Sport s = kSports[m_pick];
                if (m_g->hosting()) m_g->startMatch(s); else m_g->start(s);
            }
            return;
        }
        set(k, true);
    }
    void keyReleaseEvent(QKeyEvent *e) override { if (!e->isAutoRepeat()) set(e->key(), false); }

    void paintEvent(QPaintEvent *e) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        if (m_stage == Stage::Off) return;
        if (m_paused) { drawPaused(p); return; }                  // 暫停時讓出整個桌面，只留一條提示
        const QTransform world = this->world();
        if (m_back.isNull() || m_backSport != m_g->m_sport || m_backPick != (m_stage == Stage::Pick)) makeBack(world);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        const qreal dpr = m_back.devicePixelRatio();
        for (const QRect &r : e->region()) p.drawPixmap(QRectF(r), m_back, QRectF(QPointF(r.topLeft()) * dpr, QSizeF(r.size()) * dpr));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setTransform(world);
        if (m_stage == Stage::Pick) { drawPick(p); return; }
        drawPlay(p);
        const QRegion &dirty = e->region();
        if (dirty.intersects(world.mapRect(kTop).toAlignedRect()) || dirty.intersects(world.mapRect(QRectF(0, C::Floor + 16, C::W, 60)).toAlignedRect())) drawHud(p);
        if (m_stage == Stage::Count) {
            p.setFont(font(150, true));
            const QRectF r(0, 190, C::W, 200);
            const QString n = QString::number(int(std::ceil(m_count)));
            p.setPen(QColor(0, 0, 0, 90));
            p.drawText(r.translated(0, 5), Qt::AlignCenter, n);
            p.setPen(Qt::white);
            p.drawText(r, Qt::AlignCenter, n);
        }
    }

private:
    struct Part { QPointF pos, vel; QColor c; double life; };
    struct Txt { QPixmap img; QPointF pos; double life; };

    QFont font(int px, bool bold = false) const { QFont f(m_look.family); f.setPixelSize(px); f.setBold(bold); return f; }

    void set(int key, bool on) {
        bool Keys::*k = key == Qt::Key_Left ? &Keys::left : key == Qt::Key_Right ? &Keys::right : key == Qt::Key_Up ? &Keys::up : key == Qt::Key_Down ? &Keys::down : nullptr;
        if (!k) return;
        m_held.*k = on;
        if (on) m_tapped.*k = true;                               // 比一格還短的輕點也要算
    }

    void frame() {
        const double dt = m_last.restart() / 1000.0;
        const bool focus = hasKeys(), solo = !m_g->hosting() && !m_g->joined();
        if (!m_g->m_pet->m_held) m_g->m_pet->setHeld(true);        // 選單收起時會把桌面上的寵物叫回來，遊戲中牠在場上
        if (m_stage == Stage::Pick) {
            if (focus) m_lost = 0;
            else if ((m_lost += dt) > 0.8) m_g->stop();           // 去做別的事了：收起來
            return;
        }
        if (!focus) {
            m_held = Keys();
            if ((m_lost += dt) < 0.5 && m_stage == Stage::Count) grabKeys();      // 剛從選單開局：把鍵盤要過來
        } else m_lost = 0;
        const bool pause = !focus && solo && m_lost > 0.3;
        if (pause != m_paused) { m_paused = pause; m_pausedFor = 0; update(); }
        if (m_paused) {
            if ((m_pausedFor += dt) > kPauseLimit) m_g->stop();
            return;
        }
        if (m_stage == Stage::Count) {
            if ((m_count -= dt) <= 0) m_stage = Stage::Play;
            m_moved += QRect(QPoint(0, 0), size());
        } else {
            m_g->m_left -= dt;
            m_acc = qMin(m_acc + dt, 0.1);
            while (m_acc >= C::Dt && m_g->m_left > 0) {
                m_acc -= C::Dt;
                Keys k = m_held;
                k.left |= m_tapped.left; k.right |= m_tapped.right; k.up |= m_tapped.up; k.down |= m_tapped.down;
                m_tapped = Keys();
                if (m_g->m_bot) m_g->pressAsBot(CourtSim::bot(m_g->m_sim));
                m_g->m_sim.step(k);
                m_shown = k;
                for (const auto &e : m_g->m_sim.events) {
                    m_texts.push_back({ caption(e.text, e.good), e.at + QPointF(0, -46), 1.3 });
                    if (e.good && (e.pts > 1 || m_g->m_sport != Sport::Badminton)) burst(e.at);
                    m_g->scored(e);
                }
            }
            if (m_g->m_left <= 0) { m_g->finish(); return; }
        }
        for (auto &q : m_parts) { q.pos += q.vel * dt; q.vel.ry() += 900 * dt; q.life -= dt; }
        for (auto &t : m_texts) { t.pos.ry() -= 46 * dt; t.life -= dt; }
        m_parts.erase(std::remove_if(m_parts.begin(), m_parts.end(), [](const Part &q) { return q.life <= 0; }), m_parts.end());
        m_texts.erase(std::remove_if(m_texts.begin(), m_texts.end(), [](const Txt &t) { return t.life <= 0; }), m_texts.end());
        // 只重畫會動的地方：上一格畫過的加上這一格要畫的
        const QRegion now = moving();
        update(now + m_moved);
        m_moved = now;
    }

    QTransform world() const {
        const double s = qMin(width() / C::W, height() / C::H);
        return QTransform::fromTranslate((width() - C::W * s) / 2, height() - C::H * s).scale(s, s);
    }

    QRegion moving() {
        const CourtSim &s = m_g->m_sim;
        const QTransform t = world();
        QRegion out;
        auto add = [&](const QRectF &r) { out += t.mapRect(r).toAlignedRect().adjusted(-2, -2, 2, 2); };
        auto around = [&](const QPointF &c, double w, double h) { add(QRectF(c.x() - w, c.y() - h, w * 2, h * 2)); };
        around(s.pet, 100, 98);
        around({ s.pet.x(), C::Floor + 3 }, 40, 10);
        if (s.sport == Sport::Basket) around({ s.ringX(), s.ringY - 20 }, C::RingIn, 104);
        else {
            around(s.ball, 24, 24);
            around({ s.ball.x(), C::Floor + 3 }, 20, 10);
        }
        if (s.sport == Sport::Soccer) add(QRectF(QPointF(s.right ? s.goalX() - 60 : 0, C::Floor - C::GoalH - 16), QSizeF(C::GoalW + 60, C::GoalH + 30)));
        if (s.sport == Sport::Badminton) {
            around(s.rival, 100, 98);
            if (s.live) around({ s.landing(), C::Floor + 3 }, 34, 12);
        }
        QRectF box;
        for (const QPointF &q : s.aim()) box |= QRectF(q.x() - 7, q.y() - 7, 14, 14);
        for (const Part &q : m_parts) box |= QRectF(q.pos.x() - 6, q.pos.y() - 6, 12, 12);
        if (!box.isNull()) add(box);
        for (const Txt &x : m_texts) add(QRectF(qBound(0.0, x.pos.x() - 200, C::W - 400), x.pos.y() - 26, 400, 52));
        // 時間、分數、按鍵、排行只有變了才重畫
        const QVector<int> hud{ m_g->remaining(), s.score, m_held.left, m_held.right, m_held.up, m_held.down, hasKeys() };
        if (hud != m_hud || m_board != m_g->board()) {
            m_hud = hud;
            m_board = m_g->board();
            add(kTop);
            add(QRectF(0, C::Floor + 16, C::W, 60));
            around({ C::W / 2, 330 }, 300, 40);
        }
        return out;
    }


    QPixmap caption(const QString &t, bool good) const {          // 描邊字很花時間，出現時畫一次就好
        const double k = devicePixelRatioF() * world().m11();
        QPixmap pm(QSizeF(400 * k, 50 * k).toSize());
        pm.setDevicePixelRatio(k);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const QFont f = font(27, true);
        const QFontMetricsF fm(f);
        QPainterPath path;
        path.addText(200 - fm.horizontalAdvance(t) / 2, 25 + fm.ascent() / 2 - 3, f, t);
        p.strokePath(path, QPen(QColor(30, 26, 20, 220), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.fillPath(path, good ? QColor("#ffd54f") : QColor("#ffab9b"));
        return pm;
    }

    void burst(const QPointF &at) {
        auto *r = QRandomGenerator::global();
        static const QColor cols[] = { QColor("#ffcc33"), QColor("#ff6b6b"), QColor("#4dd0e1"), QColor("#9ccc65"), QColor("#ffffff") };
        for (int i = 0; i < 26; ++i) {
            const double a = r->generateDouble() * 6.2832, v = 120 + r->generateDouble() * 330;
            m_parts.push_back({ at, QPointF(std::cos(a) * v, std::sin(a) * v - 120), cols[i % 5], 0.6 + r->generateDouble() * 0.5 });
        }
    }

    // 不會動的部分只畫一次
    void makeBack(const QTransform &world) {
        m_backSport = m_g->m_sport;
        m_backPick = m_stage == Stage::Pick;
        const qreal dpr = devicePixelRatioF();
        m_back = QPixmap(size() * dpr);
        m_back.setDevicePixelRatio(dpr);
        m_back.fill(Qt::transparent);
        QPainter p(&m_back);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient g(0, 0, 0, height());                     // 桌面稍微壓暗，才看得清楚，也知道現在鍵盤歸遊戲用
        g.setColorAt(0, QColor(24, 22, 18, 70));
        g.setColorAt(1, QColor(24, 22, 18, 130));
        p.fillRect(rect(), g);
        if (m_backPick) return;
        p.setTransform(world);
        const Court c = courtOf(m_backSport);
        const QRectF slab(0, C::Floor - 6, C::W, C::H - C::Floor + 40);
        QPainterPath clip;
        clip.addRoundedRect(slab, 26, 26);
        p.setClipPath(clip);
        p.fillRect(slab, c.floor);
        p.fillRect(QRectF(0, C::Floor + 14, C::W, 100), c.floor.darker(118));
        p.setPen(QPen(c.line, 3));
        p.drawLine(QPointF(0, C::Floor + 14), QPointF(C::W, C::Floor + 14));
        p.setPen(QPen(c.line, 4));
        for (double x : { m_backSport == Sport::Badminton ? 60.0 : C::W / 2, m_backSport == Sport::Badminton ? C::W - 60 : C::W / 2 }) p.drawLine(QPointF(x, C::Floor - 6), QPointF(x, C::Floor + 14));
    }

    QPixmap sprite(const QString &species, const QString &action, int tick, bool flip) {
        const QString key = species + action + QString::number(tick) + (flip ? 'L' : 'R');
        auto it = m_sprites.constFind(key);
        if (it != m_sprites.constEnd()) return *it;
        QImage img = m_g->m_pet->portrait(action, tick, species, species.isEmpty() ? QString() : QStringLiteral("auto"));
        if (img.isNull()) img = m_g->m_pet->portrait(QStringLiteral("idle"), 0);
        if (flip) img = img.mirrored(true, false);
        const QPixmap pm = QPixmap::fromImage(img.scaled(img.size() * 8, Qt::IgnoreAspectRatio, Qt::FastTransformation));
        if (m_sprites.size() > 200) m_sprites.clear();
        m_sprites.insert(key, pm);
        return pm;
    }
    // foot＝腳底中央
    void drawPet(QPainter &p, const QString &species, const QString &action, bool flip, const QPointF &foot, double sx = 1, double sy = 1, double turn = 0) {
        const QPixmap pm = sprite(species, action, int(m_g->m_sim.time * 8) % 8, flip);
        p.save();
        p.translate(foot);
        if (turn != 0) { p.translate(0, -32); p.rotate(turn); p.translate(0, 32); }
        p.drawPixmap(QRectF(-40 * sx, -64 * sy, 80 * sx, 64 * sy), pm, QRectF(pm.rect()));
        p.restore();
    }
    void shadow(QPainter &p, double x, double height, double w) {
        const double k = qBound(0.35, 1 - height / 500, 1.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, int(80 * k)));
        p.drawEllipse(QPointF(x, C::Floor + 3), w * k, 6 * k);
    }

    void drawPlay(QPainter &p) {
        const CourtSim &s = m_g->m_sim;
        const QString rival = m_g->m_pet->m_species == QLatin1String("penguin") ? QStringLiteral("panda") : QStringLiteral("penguin");
        const bool moving = m_shown.left != m_shown.right && m_stage == Stage::Play;
        const QPointF foot = s.pet + QPointF(0, C::PetH);

        if (s.sport == Sport::Basket) drawHoop(p, s, false);
        if (s.sport == Sport::Soccer) drawGoal(p, s);
        if (s.sport == Sport::Badminton) drawNet(p);

        // 集氣時的預測路線
        const auto path = s.aim();
        p.setPen(Qt::NoPen);
        for (int i = 0; i < path.size(); ++i) {
            p.setBrush(QColor(255, 255, 255, 235 - 150 * i / qMax(1, int(path.size()))));
            p.drawEllipse(path[i], 5 - 2.5 * i / path.size(), 5 - 2.5 * i / path.size());
        }

        if (s.sport == Sport::Soccer) {
            const double kx = s.goalX() + (s.right ? 16 : -16);
            const bool ready = s.keeperY <= 0 && s.keeperWait < 0.3, up = s.keeperY > 0;
            shadow(p, kx, s.keeperY, 34);
            drawPet(p, rival, up ? QStringLiteral("grab") : QStringLiteral("idle"), s.right, { kx, C::Floor - s.keeperY }, ready ? 1.15 : 1, ready ? 0.72 : up ? 1.18 : 1);
        }
        if (s.sport == Sport::Badminton) {
            shadow(p, s.rival.x(), 0, 34);
            drawPet(p, rival, QStringLiteral("walk"), true, s.rival + QPointF(0, C::PetH));
            drawRacket(p, s.rival + QPointF(-26, 2), -35 - 80 * std::sin(s.rivalSwing / 0.22 * 3.14159));
            if (s.live) {                                         // 球會落在哪：先跑到圈圈裡
                const double x = s.landing();
                p.setPen(QPen(s.side < 0 ? QColor("#ffd54f") : QColor(255, 255, 255, 130), 3));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(QPointF(x, C::Floor + 3), 30, 8);
            }
        }

        shadow(p, s.pet.x(), C::Floor - foot.y(), 34);
        const double sq = s.charge > 0 ? 0.28 * s.charge : 0;
        double turn = 0;
        QString act = moving ? QStringLiteral("walk") : QStringLiteral("idle");
        if (s.air) { act = QStringLiteral("grab"); if (s.sport == Sport::Basket && !s.slam) turn = qBound(-40.0, s.petV.x() * 0.045, 40.0); }
        else if (s.charge >= 0) act = QStringLiteral("sit");
        drawPet(p, QString(), act, s.face < 0, foot, 1 + sq * 0.6, 1 - sq + (s.slam && s.air ? 0.2 : 0), turn);
        if (s.sport == Sport::Badminton) drawRacket(p, s.pet + QPointF(26, 2), 35 + 80 * std::sin(s.swing / 0.22 * 3.14159));
        if (s.sport == Sport::Basket) drawHoop(p, s, true);       // 籃網在前面，寵物穿得過去
        else {
            if (s.sport == Sport::Soccer) shadow(p, s.ball.x(), C::Floor - s.ball.y() - 15, 15);
            drawBall(p, s.sport, s.ball, s.sport == Sport::Soccer ? 15 : 11, s.live ? s.ballV : QPointF(0, 1), s.ball.x() * 3.8);
        }

        if (s.charge >= 0) {                                      // 力道條
            const QRectF r(s.pet.x() - 45, foot.y() - 92, 90, 12);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(30, 26, 20, 190));
            p.drawRoundedRect(r, 6, 6);
            p.setBrush(QColor::fromHsvF(0.33 * (1 - s.charge), 0.75, 0.95));
            p.drawRoundedRect(QRectF(r.x() + 2, r.y() + 2, qMax(8.0, 86 * s.charge), 8), 4, 4);
        }
        p.setPen(Qt::NoPen);
        for (const Part &q : m_parts) { QColor c = q.c; c.setAlphaF(qBound(0.0, q.life * 2.5, 1.0)); p.setBrush(c); p.drawEllipse(q.pos, 4.5, 4.5); }
        for (const Txt &t : m_texts) {
            p.setOpacity(qBound(0.0, t.life * 2.2, 1.0));
            p.drawPixmap(QPointF(qBound(0.0, t.pos.x() - 200, C::W - 400), t.pos.y() - 25), t.img);
            p.setOpacity(1);
        }
    }

    void drawHoop(QPainter &p, const CourtSim &s, bool front) {
        const double x = s.ringX(), y = s.ringY, wall = s.right ? C::W : 0, d = s.right ? 1 : -1;
        if (!front) {
            p.setPen(QPen(QColor("#5c5650"), 3));
            p.setBrush(QColor(255, 255, 255, 235));
            p.drawRoundedRect(QRectF(wall - (s.right ? 20 : 4), y - 118, 24, 142).adjusted(s.right ? 0 : -4, 0, s.right ? 4 : 0, 0), 5, 5);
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

    void drawGoal(QPainter &p, const CourtSim &s) {
        const double gx = s.goalX(), back = s.right ? C::W : 0, top = C::Floor - C::GoalH;
        const QRectF r = QRectF(QPointF(gx, top), QPointF(back, C::Floor)).normalized();
        p.fillRect(r, QColor(255, 255, 255, 45));
        p.setPen(QPen(QColor(255, 255, 255, 130), 1.5));
        for (double x = r.left(); x <= r.right(); x += 15) p.drawLine(QPointF(x, top), QPointF(x, C::Floor));
        for (double y = top; y <= C::Floor; y += 15) p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(QPen(QColor("#fffdf8"), 9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({ QPointF(back, top), QPointF(gx, top), QPointF(gx, C::Floor) }));
        const double box = gx + (s.right ? -C::Box : C::Box);     // 帶球只能到這條線
        p.setPen(QPen(QColor("#eef7e6"), 5));
        p.drawLine(QPointF(box, C::Floor - 6), QPointF(box, C::Floor + 14));
    }

    void drawNet(QPainter &p) {
        p.setPen(QPen(QColor(255, 255, 255, 170), 1.5));
        for (double y = C::NetTop + 8; y < C::Floor - 30; y += 11) p.drawLine(QPointF(C::NetX - 7, y), QPointF(C::NetX + 7, y));
        p.setPen(QPen(QColor("#3c4a48"), 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(C::NetX, C::NetTop), QPointF(C::NetX, C::Floor + 4));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#fffdf8"));
        p.drawRoundedRect(QRectF(C::NetX - 9, C::NetTop - 4, 18, 11), 4, 4);
    }

    void drawHud(QPainter &p) {
        const CourtSim &s = m_g->m_sim;
        // 上方：時間在中間，左邊是項目，右邊是分數
        const QRectF bar(C::W / 2 - 210, 14, 420, 58);
        p.setPen(QPen(m_look.border, 2));
        p.setBrush(m_look.bg);
        p.drawRoundedRect(bar, 29, 29);
        const int left = m_g->remaining();
        p.setPen(m_look.ink);
        p.setFont(font(20, true));
        p.drawText(bar.adjusted(28, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, PetGame::sportName(s.sport));
        p.drawText(bar.adjusted(0, 0, -28, 0), Qt::AlignVCenter | Qt::AlignRight, QStringLiteral("%1 分").arg(s.score));
        p.setFont(font(32, true));
        p.setPen(left <= 10 ? QColor("#d43c2a") : m_look.accent);
        p.drawText(bar, Qt::AlignCenter, QString::number(left));
        auto rows = m_g->board();
        if (rows.size() > 1) {
            std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
            p.setFont(font(16, true));
            double y = 82;
            for (int i = 0; i < rows.size() && i < 8; ++i, y += 29) {
                const bool me = rows[i].first == m_g->m_myName;
                p.setPen(Qt::NoPen);
                p.setBrush(me ? m_look.accent : QColor(30, 26, 20, 170));
                const QRectF r(C::W / 2 - 120, y, 240, 25);
                p.drawRoundedRect(r, 12, 12);
                p.setPen(Qt::white);
                p.drawText(r.adjusted(14, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("%1. %2").arg(i + 1).arg(rows[i].first));
                p.drawText(r.adjusted(0, 0, -14, 0), Qt::AlignVCenter | Qt::AlignRight, QString::number(rows[i].second));
            }
        }
        // 下方：按鍵說明，按著的鍵會亮
        const Hint h = hintOf(s.sport);
        p.setFont(font(18, true));
        const QFontMetricsF fm(p.font());
        const QString t[] = { QString::fromUtf8(h.move), QString::fromUtf8(h.up), QString::fromUtf8(h.down), QStringLiteral("Esc 結束") };
        const double cap = 36, gap = 10, sep = 40;
        double w = cap * 4 + 6 + gap * 3 + sep * 3;
        for (const auto &x : t) w += fm.horizontalAdvance(x);
        double x = (C::W - w) / 2;
        const double y = C::Floor + 27;
        const QColor on = m_look.accent;
        auto label = [&](const QString &v) { p.setPen(Qt::white); p.drawText(QRectF(x, y, 600, cap), Qt::AlignVCenter | Qt::AlignLeft, v); x += fm.horizontalAdvance(v) + sep; };
        keycap(p, { x, y, cap, cap }, Qt::Key_Left, m_held.left, m_look.ink, on); x += cap + 6;
        keycap(p, { x, y, cap, cap }, Qt::Key_Right, m_held.right, m_look.ink, on); x += cap + gap;
        label(t[0]);
        keycap(p, { x, y, cap, cap }, Qt::Key_Up, m_held.up, m_look.ink, on); x += cap + gap;
        label(t[1]);
        keycap(p, { x, y, cap, cap }, Qt::Key_Down, m_held.down, m_look.ink, on); x += cap + gap;
        label(t[2]);
        label(t[3]);
        if (!hasKeys()) pill(p, QPointF(C::W / 2, 330), back());                 // 連線時不能暫停，提醒怎麼拿回鍵盤
    }

    QString back() const { return m_hotkey ? QStringLiteral("按 Ctrl + Alt + G 回到遊戲") : QStringLiteral("從寵物選單的「小遊戲」回到遊戲"); }
    void pill(QPainter &p, const QPointF &c, const QString &t) {
        p.setFont(font(20, true));
        const double w = QFontMetricsF(p.font()).horizontalAdvance(t) + 56;
        const QRectF r(c.x() - w / 2, c.y() - 24, w, 48);
        p.setPen(QPen(m_look.border, 2));
        p.setBrush(m_look.bg);
        p.drawRoundedRect(r, 24, 24);
        p.setPen(m_look.ink);
        p.drawText(r, Qt::AlignCenter, t);
    }
    void drawPaused(QPainter &p) { pill(p, QPointF(width() / 2.0, 40), QStringLiteral("遊戲暫停中，剩 %1 秒。").arg(m_g->remaining()) + back()); }

    // 選項目／這一局的結果
    void drawPick(QPainter &p) {
        const bool guest = m_g->joined();
        const int extra = m_result.isEmpty() ? 0 : 20 + 32 * m_result.size();
        const QRectF card(C::W / 2 - 330, (C::H - 344 - extra) / 2, 660, 344 + extra);
        p.setPen(QPen(m_look.border, 2));
        p.setBrush(m_look.bg);
        p.drawRoundedRect(card, 34, 34);
        double y = card.top() + 26;
        for (int i = 0; i < m_result.size(); ++i, y += 32) {
            p.setFont(font(i ? 20 : 26, true));
            p.setPen(i ? m_look.ink : m_look.accent);
            p.drawText(QRectF(card.left(), y, card.width(), 32), Qt::AlignCenter, m_result[i]);
        }
        if (extra) y += 20;
        p.setFont(font(24, true));
        p.setPen(m_look.ink);
        p.drawText(QRectF(card.left(), y, card.width(), 34), Qt::AlignCenter, guest ? QStringLiteral("等主持人開下一局") : extra ? QStringLiteral("再來一局？") : QStringLiteral("想玩哪一種？"));
        y += 52;
        for (int i = 0; i < 3; ++i) {
            const bool on = i == m_pick && !guest;
            const QRectF r = QRectF(card.left() + 34 + i * 202, y, 188, 186).adjusted(on ? -4 : 4, on ? -4 : 4, on ? 4 : -4, on ? 4 : -4);
            p.setPen(on ? QPen(m_look.accent, 4) : QPen(m_look.line, 2));
            p.setBrush(on ? m_look.hover : m_look.bg.lighter(102));
            p.drawRoundedRect(r, 24, 24);
            drawBall(p, kSports[i], { r.center().x() + (i == 2 ? 6 : 0), r.top() + 64 }, i == 2 ? 26 : 36, { 0.6, 0.8 });
            p.setPen(m_look.ink);
            p.setFont(font(22, true));
            p.drawText(QRectF(r.left(), r.bottom() - 72, r.width(), 30), Qt::AlignCenter, PetGame::sportName(kSports[i]));
            p.setPen(m_look.muted);
            p.setFont(font(16));
            p.drawText(QRectF(r.left(), r.bottom() - 42, r.width(), 24), Qt::AlignCenter, QStringLiteral("最佳 %1 分").arg(m_g->best(kSports[i])));
        }
        y += 208;
        const double cap = 32;
        p.setFont(font(17, true));
        const QFontMetricsF fm(p.font());
        const QString a = QStringLiteral("選擇"), b = QStringLiteral("開始"), c = QStringLiteral("Esc 關閉");
        double x = card.center().x() - (guest ? fm.horizontalAdvance(c) : cap * 3 + 28 + 64 + fm.horizontalAdvance(a + b + c)) / 2;
        auto label = [&](const QString &v) { p.setPen(m_look.ink); p.drawText(QRectF(x, y, 200, cap), Qt::AlignVCenter | Qt::AlignLeft, v); x += fm.horizontalAdvance(v) + 32; };
        if (!guest) {
            keycap(p, { x, y, cap, cap }, Qt::Key_Left, false, m_look.ink, m_look.accent); x += cap + 6;
            keycap(p, { x, y, cap, cap }, Qt::Key_Right, false, m_look.ink, m_look.accent); x += cap + 10;
            label(a);
            keycap(p, { x, y, cap, cap }, Qt::Key_Up, false, m_look.ink, m_look.accent); x += cap + 10;
            label(b);
        }
        label(c);
    }

    PetGame *m_g;
    Stage m_stage = Stage::Off;
    DeskPet::MenuLook m_look;
    QTimer m_timer;
    QElapsedTimer m_last, m_since;
    Keys m_held, m_tapped, m_shown;
    double m_acc = 0, m_count = 3, m_lost = 0, m_pausedFor = 0;
    bool m_paused = false, m_hotkey = false, m_backPick = false;
    int m_pick = 0;
    QPixmap m_back;
    Sport m_backSport = Sport::Basket;
    QHash<QString, QPixmap> m_sprites;
    QVector<Part> m_parts;
    QVector<Txt> m_texts;
    QStringList m_result;
    QRegion m_moved;                                              // 上一格畫過、這一格要蓋掉的範圍
    QVector<int> m_hud;
    QVector<QPair<QString, int>> m_board;
    const QRectF kTop{ C::W / 2 - 220, 8, 440, 310 };
};

// ───────────────────────── 遊戲本體 ─────────────────────────
PetGame::PetGame(DeskPet *pet) : QObject(pet), m_pet(pet), m_field(new GameField(this)) {
    m_bot = qEnvironmentVariableIsSet("COOL_GAME_BOT");                      // 測試用：真的送出上下左右按鍵來玩
    const QString go = qEnvironmentVariable("COOL_GAME_START");              // 測試用：開機後自動開一局
    if (!go.isEmpty()) {
        const int secs = qEnvironmentVariableIntValue("COOL_GAME_SECS");
        QTimer::singleShot(9000, this, [this, go, secs] {
            if (go == "pick") summon();
            else start(go == "soccer" ? Sport::Soccer : go == "badminton" ? Sport::Badminton : Sport::Basket, secs > 0 ? secs : 60);
        });
    }
    if (qEnvironmentVariableIsSet("COOL_GAME_HOST"))                        // 測試用：自動主持並開賽
        QTimer::singleShot(8000, this, [this] { host(); QTimer::singleShot(9000, this, [this] { startMatch(Sport::Basket); }); });
    const QString joinTo = qEnvironmentVariable("COOL_GAME_JOIN");           // 測試用：自動加入
    if (!joinTo.isEmpty()) QTimer::singleShot(12000, this, [this, joinTo] { joinHost(joinTo); });
    m_joinTimeout.setSingleShot(true);
    connect(&m_joinTimeout, &QTimer::timeout, this, [this] { if (m_sock && !m_connected) { leave(); setStatus(QStringLiteral("連線逾時，請確認位址與防火牆。")); } });
}

PetGame::~PetGame() { leave(); delete m_field; }

QString PetGame::sportName(Sport s) { return s == Sport::Basket ? QStringLiteral("投籃") : s == Sport::Soccer ? QStringLiteral("足球") : QStringLiteral("羽球"); }
QString PetGame::sportKey(Sport s) { return s == Sport::Basket ? QStringLiteral("basket") : s == Sport::Soccer ? QStringLiteral("soccer") : QStringLiteral("badminton"); }
bool PetGame::hasHotkey() const { return m_field->hotkey(); }

int PetGame::remaining() const { return m_active ? qMax(0, int(std::ceil(m_left))) : 0; }
int PetGame::points() const { return m_pet->setting("gamePoints", 0).toInt(); }
// 鍵盤玩法的計分跟以前甩寵物不同，最佳紀錄分開記
int PetGame::best(Sport s) const { return m_pet->setting(("gameKeyBest_" + sportKey(s).toLatin1()).constData(), 0).toInt(); }

void PetGame::enter() {
    if (m_pet->m_dash && m_pet->m_dash->isVisible()) m_pet->m_dash->hide();
    m_pet->m_bubble.hide();
    m_pet->setHeld(true);                                    // 桌面上的寵物上場去了
}

void PetGame::summon() {
    if (m_active) { m_field->grabKeys(); return; }
    if (m_field->stage() == GameField::Stage::Pick) { m_field->grabKeys(); return; }
    enter();
    m_field->setResult({});
    m_field->open(GameField::Stage::Pick);
}

void PetGame::start(Sport s, int secs, quint32 seed) {
    m_sport = s;
    m_left = qBound(10, secs, 300);
    m_sim.reset(s, seed ? seed : QRandomGenerator::global()->generate() | 1u);
    m_myName = hosting() || !joined() || m_myName.isEmpty() ? clean(m_pet->m_name) : m_myName;
    m_active = true;
    for (auto &p : m_peers) p.score = 0;
    rebuildBoard();
    enter();
    m_field->setResult({});
    m_field->open(GameField::Stage::Count);
}

void PetGame::stop() {
    m_active = false;
    m_field->close();
    m_pet->setHeld(false);
}

void PetGame::finish() {
    m_active = false;
    const int score = m_sim.score;
    const bool record = score > best(m_sport);
    m_pet->setSetting("gamePoints", points() + score);
    if (record) m_pet->setSetting(("gameKeyBest_" + sportKey(m_sport).toLatin1()).constData(), score);
    QStringList lines{ QStringLiteral("時間到！%1 %2 分").arg(sportName(m_sport)).arg(score) };
    if (m_board.size() > 1) {
        auto rows = m_board;
        std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        for (int i = 0; i < rows.size() && i < 6; ++i) lines << QStringLiteral("%1. %2　%3 分").arg(i + 1).arg(rows[i].first).arg(rows[i].second);
    } else {
        lines << (record && score ? QStringLiteral("新紀錄！累積積分 %1").arg(points()) : QStringLiteral("最佳 %1 分，累積積分 %2").arg(best(m_sport)).arg(points()));
    }
    if (hosting()) {
        QJsonArray arr;
        for (const auto &b : m_board) arr.append(QJsonArray{ b.first, b.second });
        broadcast(QJsonDocument(QJsonObject{ { "t", "board" }, { "players", arr }, { "final", true } }).toJson(QJsonDocument::Compact) + "\n");
    }
    m_field->setResult(lines);
    m_field->open(GameField::Stage::Pick);
}

void PetGame::scored(const CourtSim::Event &e) {
    if (!e.pts) return;
    if (!hosting() && joined()) sendLine(m_sock, QJsonObject{ { "t", "score" }, { "score", m_sim.score } });
    else rebuildBoard();
}

// 測試用：把電腦玩家想按的鍵送成真正的鍵盤事件，走完整條路（系統、視窗焦點、按鍵處理）
void PetGame::pressAsBot(const Keys &k) {
#ifdef Q_OS_WIN
    if (!m_field->hasKeys()) return;
    const std::pair<bool Keys::*, WORD> map[] = { { &Keys::left, VK_LEFT }, { &Keys::right, VK_RIGHT }, { &Keys::up, VK_UP }, { &Keys::down, VK_DOWN } };
    for (const auto &[m, vk] : map) {
        if (k.*m == m_botKeys.*m) continue;
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = vk;
        in.ki.dwFlags = KEYEVENTF_EXTENDEDKEY | (k.*m ? 0 : KEYEVENTF_KEYUP);
        SendInput(1, &in, sizeof(in));
    }
    m_botKeys = k;
#else
    Q_UNUSED(k)
#endif
}

// ───────────────────────── 連線 ─────────────────────────
void PetGame::setStatus(const QString &s) { m_status = s; }

QStringList PetGame::localAddresses() const {
    QStringList out;
    for (const QHostAddress &a : QNetworkInterface::allAddresses())
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.toString().startsWith(QLatin1String("169.254")))
            out << a.toString();
    return out;
}

int PetGame::peers() const { return m_peers.size(); }

void PetGame::sendLine(QTcpSocket *s, const QJsonObject &o) {
    if (s && s->state() == QAbstractSocket::ConnectedState) s->write(QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n");
}

void PetGame::broadcast(const QByteArray &line) {
    for (const Peer &p : m_peers) if (p.sock->state() == QAbstractSocket::ConnectedState) p.sock->write(line);
}

void PetGame::rebuildBoard() {
    if (joined()) return;                                    // 加入者的排行榜來自主持人
    m_board.clear();
    m_board.push_back({ m_myName.isEmpty() ? clean(m_pet->m_name) : m_myName, m_sim.score });
    for (const Peer &p : m_peers) if (!p.name.isEmpty()) m_board.push_back({ p.name, p.score });
    if (hosting()) {
        QJsonArray arr;
        for (const auto &b : m_board) arr.append(QJsonArray{ b.first, b.second });
        broadcast(QJsonDocument(QJsonObject{ { "t", "board" }, { "players", arr }, { "final", false } }).toJson(QJsonDocument::Compact) + "\n");
    }
}

bool PetGame::host() {
    if (m_server) return true;
    leave();
    m_server = new QTcpServer(this);
    if (!m_server->listen(QHostAddress::AnyIPv4, kPort)) {
        setStatus(QStringLiteral("無法主持：%1").arg(m_server->errorString()));
        delete m_server;
        m_server = nullptr;
        return false;
    }
    m_myName = clean(m_pet->m_name);
    connect(m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *s = m_server->nextPendingConnection()) {
            if (m_peers.size() >= kMaxPeers) { s->disconnectFromHost(); s->deleteLater(); continue; }
            m_peers.push_back({ s, QString(), 0, {} });
            connect(s, &QTcpSocket::readyRead, this, [this, s] {
                for (Peer &p : m_peers) {
                    if (p.sock != s) continue;
                    p.buf += s->readAll();
                    if (p.buf.size() > 8192 && !p.buf.contains('\n')) { s->disconnectFromHost(); return; }   // 亂送資料就斷線
                    int i;
                    while ((i = p.buf.indexOf('\n')) >= 0) {
                        const QByteArray line = p.buf.left(i);
                        p.buf.remove(0, i + 1);
                        if (line.size() <= 4096) onHostLine(p, line);
                    }
                    return;
                }
            });
            connect(s, &QTcpSocket::disconnected, this, [this, s] {
                for (int i = 0; i < m_peers.size(); ++i)
                    if (m_peers[i].sock == s) { m_peers.remove(i); break; }
                s->deleteLater();
                rebuildBoard();
            });
        }
    });
    setStatus(QStringLiteral("等待其他人加入"));
    rebuildBoard();
    return true;
}

void PetGame::onHostLine(Peer &p, const QByteArray &line) {
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    const QString t = o.value("t").toString();
    if (t == "hello" && p.name.isEmpty()) {
        if (o.value("v").toInt() != kProtocol) {                 // 舊版是甩寵物的玩法，分數不能一起比
            setStatus(QStringLiteral("%1 的版本不同，要更新到一樣的版本才能一起玩").arg(clean(o.value("name").toString())));
            QTcpSocket *s = p.sock;
            QTimer::singleShot(0, s, [s] { s->disconnectFromHost(); });
            return;
        }
        QString n = clean(o.value("name").toString());
        QString uniq = n;
        for (int k = 2;; ++k) {
            bool dup = uniq == m_myName;
            for (const Peer &q : m_peers) if (q.name == uniq) dup = true;
            if (!dup) break;
            uniq = QStringLiteral("%1#%2").arg(n).arg(k);
        }
        p.name = uniq;
        sendLine(p.sock, QJsonObject{ { "t", "welcome" }, { "name", uniq }, { "v", kProtocol } });
        rebuildBoard();
    } else if (t == "score" && !p.name.isEmpty()) {
        p.score = qBound(0, o.value("score").toInt(), 100000);
        rebuildBoard();
    }
}

void PetGame::joinHost(const QString &addrIn) {
    leave();
    QString host = addrIn.trimmed();
    quint16 port = kPort;
    const int colon = host.lastIndexOf(':');
    if (colon > 0) { port = host.mid(colon + 1).toUShort(); host = host.left(colon); }
    if (host.isEmpty() || port == 0) { setStatus(QStringLiteral("請輸入主持人的位址，例如 192.168.1.5")); return; }
    m_sock = new QTcpSocket(this);
    m_connected = false;
    m_guestBuf.clear();
    connect(m_sock, &QTcpSocket::connected, this, [this] {
        m_connected = true;
        m_joinTimeout.stop();
        m_myName = clean(m_pet->m_name);
        sendLine(m_sock, QJsonObject{ { "t", "hello" }, { "name", m_myName }, { "v", kProtocol } });
        setStatus(QStringLiteral("已連上，等主持人開賽"));
    });
    connect(m_sock, &QTcpSocket::readyRead, this, [this] {
        m_guestBuf += m_sock->readAll();
        if (m_guestBuf.size() > 65536) { leave(); return; }
        int i;
        while (m_sock && (i = m_guestBuf.indexOf('\n')) >= 0) {
            const QByteArray line = m_guestBuf.left(i);
            m_guestBuf.remove(0, i + 1);
            onGuestLine(line);
        }
    });
    connect(m_sock, &QTcpSocket::disconnected, this, [this] { const bool was = m_connected; leave(); if (was) setStatus(QStringLiteral("與主持人的連線中斷了")); });
    connect(m_sock, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (!m_sock || m_connected) return;
        const QString why = m_sock->errorString();
        leave();
        setStatus(QStringLiteral("連線失敗：%1").arg(why));
    });
    m_sock->connectToHost(host, port);
    setStatus(QStringLiteral("連線中…"));
    m_joinTimeout.start(6000);
}

void PetGame::onGuestLine(const QByteArray &line) {
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    const QString t = o.value("t").toString();
    if (t == "welcome") {
        if (o.value("v").toInt() != kProtocol) { leave(); setStatus(QStringLiteral("主持人的版本不同，要更新到一樣的版本才能一起玩")); return; }
        m_myName = clean(o.value("name").toString());
    } else if (t == "start") {
        const QString k = o.value("sport").toString();
        const Sport s = k == "soccer" ? Sport::Soccer : k == "badminton" ? Sport::Badminton : Sport::Basket;
        start(s, o.value("secs").toInt(60), quint32(o.value("seed").toDouble(1)));
    } else if (t == "board") {
        m_board.clear();
        for (const QJsonValue &v : o.value("players").toArray()) {
            const QJsonArray a = v.toArray();
            if (a.size() == 2 && m_board.size() < 16) m_board.push_back({ clean(a.at(0).toString()), a.at(1).toInt() });
        }
    }
}

void PetGame::startMatch(Sport s) {
    if (!hosting()) return;
    const quint32 seed = QRandomGenerator::global()->generate() | 1u;
    start(s, 60, seed);
    broadcast(QJsonDocument(QJsonObject{ { "t", "start" }, { "sport", sportKey(s) }, { "secs", 60 }, { "seed", double(seed) } }).toJson(QJsonDocument::Compact) + "\n");
    rebuildBoard();
}

void PetGame::leave() {
    m_joinTimeout.stop();
    if (m_server) { m_server->close(); m_server->deleteLater(); m_server = nullptr; }
    for (Peer &p : m_peers) { p.sock->disconnect(this); p.sock->abort(); p.sock->deleteLater(); }
    m_peers.clear();
    if (m_sock) { QTcpSocket *s = m_sock; m_sock = nullptr; m_connected = false; s->disconnect(this); s->abort(); s->deleteLater(); }
    m_connected = false;
    m_board.clear();
    m_status.clear();
}
