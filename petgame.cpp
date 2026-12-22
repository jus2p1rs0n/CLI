#include "petgame.h"
#include "deskpet.h"
#include "petdash.h"

#include <QApplication>
#include <QDateTime>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QScreen>
#include <QTcpServer>
#include <QTcpSocket>
#include <algorithm>
#include <cmath>

namespace {
constexpr double kRing = 38;                 // 籃框半寬
constexpr int kGoalW = 95, kGoalH = 130;     // 球門
constexpr int kNetH = 170;                   // 羽球網高度
constexpr double kGravity = 1.6, kDrag = 0.99;   // 與寵物掉落時的物理一致
constexpr int kMaxPeers = 7;

QString clean(QString n) {
    n = n.simplified().left(12);
    return n.isEmpty() ? QStringLiteral("玩家") : n;
}
}

// ───────────────────────── 場地（全螢幕透明、滑鼠穿透）─────────────────────────
class GameField : public QWidget {
public:
    explicit GameField(PetGame *g) : m_g(g) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::NoDropShadowWindowHint
                       | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void begin(const QRect &a) {
        m_result.clear();
        m_resultUntil = 0;
        setGeometry(a);
        show();
        update();
    }
    void showResult(const QStringList &lines) {
        m_result = lines;
        m_resultUntil = QDateTime::currentMSecsSinceEpoch() + 6000;
        if (!isVisible()) { setGeometry(m_g->m_a); show(); }
        update();
    }
    void pop(const QString &text, const QPointF &at, const QColor &c) { m_texts.push_back({ text, at, c, 40 }); }
    void burst(const QPointF &at) {
        auto *r = QRandomGenerator::global();
        static const QColor cols[] = { QColor("#ffcc33"), QColor("#ff6b6b"), QColor("#4dd0e1"), QColor("#9ccc65"), QColor("#ba68c8") };
        for (int i = 0; i < 26; ++i) {
            const double ang = r->generateDouble() * 6.2832, sp = 3 + r->generateDouble() * 7;
            m_parts.push_back({ at, QPointF(std::cos(ang) * sp, std::sin(ang) * sp - 3), cols[i % 5], 28 + int(r->bounded(14)) });
        }
    }
    void tick() {
        if (!isVisible()) return;
        for (auto &p : m_parts) { p.pos += p.vel; p.vel.ry() += 0.5; --p.life; }
        for (auto &t : m_texts) { t.pos.ry() -= 1.4; --t.life; }
        m_parts.erase(std::remove_if(m_parts.begin(), m_parts.end(), [](const Part &p) { return p.life <= 0; }), m_parts.end());
        m_texts.erase(std::remove_if(m_texts.begin(), m_texts.end(), [](const Txt &t) { return t.life <= 0; }), m_texts.end());
        if (!m_g->active() && QDateTime::currentMSecsSinceEpoch() > m_resultUntil && m_parts.isEmpty() && m_texts.isEmpty()) {
            hide();
            return;
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(-geometry().topLeft());
        if (m_g->active()) drawTargets(p);
        drawHud(p);
        for (const Part &q : m_parts) { p.setPen(Qt::NoPen); p.setBrush(q.c); p.drawEllipse(q.pos, 4, 4); }
        QFont f(QStringLiteral("Microsoft JhengHei UI"));
        f.setPixelSize(24);
        f.setBold(true);
        p.setFont(f);
        for (const Txt &t : m_texts) {
            const QRectF r(t.pos.x() - 120, t.pos.y() - 16, 240, 32);
            p.setPen(QColor(0, 0, 0, 150));
            p.drawText(r.translated(1.5, 1.5), Qt::AlignCenter, t.s);
            p.setPen(t.c);
            p.drawText(r, Qt::AlignCenter, t.s);
        }
    }

private:
    struct Part { QPointF pos, vel; QColor c; int life; };
    struct Txt { QString s; QPointF pos; QColor c; int life; };

    void drawTargets(QPainter &p) {
        const QRect a = m_g->m_a;
        switch (m_g->m_sport) {
        case PetGame::Sport::Basket: {
            const bool r = m_g->m_right;
            const double hx = r ? a.right() - 62 : a.left() + 62, hy = m_g->m_hy;
            const double bx = r ? a.right() - 12 : a.left() + 2;
            p.setPen(QPen(QColor(90, 90, 90), 2));
            p.setBrush(QColor(255, 255, 255, 235));
            p.drawRoundedRect(QRectF(bx, hy - 88, 10, 118), 3, 3);
            p.setPen(QPen(QColor("#e53935"), 2));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(bx + 1, hy - 28, 8, 26));
            p.setPen(QPen(QColor("#ff7043"), 5, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(hx - kRing, hy), QPointF(hx + kRing, hy));
            p.drawLine(QPointF(r ? hx + kRing : hx - kRing, hy), QPointF(bx + 5, hy));
            p.setPen(QPen(QColor(255, 255, 255, 215), 2));
            for (int i = 0; i <= 6; ++i) p.drawLine(QPointF(hx - kRing + i * (2 * kRing) / 6, hy + 2), QPointF(hx - 26 + i * 52.0 / 6, hy + 50));
            p.drawLine(QPointF(hx - 34, hy + 20), QPointF(hx + 34, hy + 20));
            p.drawLine(QPointF(hx - 30, hy + 36), QPointF(hx + 30, hy + 36));
            break;
        }
        case PetGame::Sport::Soccer: {
            const bool r = m_g->m_right;
            const double gx = r ? a.right() + 1 - kGoalW : a.left(), gy = a.bottom() + 1 - kGoalH;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 38));
            p.drawRect(QRectF(gx, gy, kGoalW, kGoalH));
            p.setPen(QPen(QColor(255, 255, 255, 120), 1));
            for (double x = gx; x <= gx + kGoalW; x += 12) p.drawLine(QPointF(x, gy), QPointF(x, gy + kGoalH));
            for (double y = gy; y <= gy + kGoalH; y += 12) p.drawLine(QPointF(gx, y), QPointF(gx + kGoalW, y));
            p.setPen(QPen(QColor(250, 250, 250), 6, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            QPolygonF frame;
            if (r) frame << QPointF(gx + kGoalW, gy) << QPointF(gx, gy) << QPointF(gx, gy + kGoalH);
            else frame << QPointF(gx, gy) << QPointF(gx + kGoalW, gy) << QPointF(gx + kGoalW, gy + kGoalH);
            p.drawPolyline(frame);
            break;
        }
        case PetGame::Sport::Badminton: {
            const double nx = a.center().x(), top = a.bottom() + 1 - kNetH;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 70));
            p.drawRect(QRectF(nx - 3, top, 6, kNetH));
            p.setPen(QPen(QColor(255, 255, 255, 150), 1));
            for (double y = top; y <= top + kNetH; y += 10) p.drawLine(QPointF(nx - 3, y), QPointF(nx + 3, y));
            p.setPen(QPen(QColor(70, 70, 70), 5, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(nx, top - 6), QPointF(nx, a.bottom() + 1));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(250, 250, 250));
            p.drawRoundedRect(QRectF(nx - 6, top - 8, 12, 9), 2, 2);
            break;
        }
        }
    }

    void drawHud(QPainter &p) {
        const QRect a = m_g->m_a;
        QFont f(QStringLiteral("Microsoft JhengHei UI"));
        f.setPixelSize(15);
        f.setBold(true);
        p.setFont(f);
        const double cx = a.center().x();
        if (m_g->active()) {
            const QString t = QStringLiteral("%1　剩 %2 秒　分數 %3").arg(PetGame::sportName(m_g->m_sport)).arg(m_g->remaining()).arg(m_g->m_score);
            const int w = QFontMetrics(f).horizontalAdvance(t) + 36;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(30, 30, 30, 200));
            p.drawRoundedRect(QRectF(cx - w / 2.0, a.top() + 10, w, 32), 16, 16);
            p.setPen(Qt::white);
            p.drawText(QRectF(cx - w / 2.0, a.top() + 10, w, 32), Qt::AlignCenter, t);
            QFont s = f;
            s.setPixelSize(13);
            p.setFont(s);
            auto rows = m_g->board();
            std::sort(rows.begin(), rows.end(), [](const auto &x, const auto &y) { return x.second > y.second; });
            if (rows.size() > 1) {
                int y = a.top() + 48;
                for (int i = 0; i < rows.size() && i < 8; ++i, y += 22) {
                    const QString line = QStringLiteral("%1. %2　%3").arg(i + 1).arg(rows[i].first).arg(rows[i].second);
                    const int lw = QFontMetrics(s).horizontalAdvance(line) + 24;
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(30, 30, 30, rows[i].first == m_g->m_myName ? 210 : 150));
                    p.drawRoundedRect(QRectF(cx - lw / 2.0, y, lw, 20), 10, 10);
                    p.setPen(rows[i].first == m_g->m_myName ? QColor("#ffd54f") : Qt::white);
                    p.drawText(QRectF(cx - lw / 2.0, y, lw, 20), Qt::AlignCenter, line);
                }
            }
        }
        if (!m_result.isEmpty() && QDateTime::currentMSecsSinceEpoch() < m_resultUntil) {
            const int h = 56 + m_result.size() * 26;
            const QRectF r(cx - 190, a.center().y() - h / 2.0 - 40, 380, h);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(30, 30, 30, 225));
            p.drawRoundedRect(r, 18, 18);
            QFont t = f;
            t.setPixelSize(22);
            p.setFont(t);
            p.setPen(QColor("#ffd54f"));
            p.drawText(QRectF(r.left(), r.top() + 8, r.width(), 36), Qt::AlignCenter, m_result.first());
            p.setFont(f);
            p.setPen(Qt::white);
            for (int i = 1; i < m_result.size(); ++i) p.drawText(QRectF(r.left(), r.top() + 40 + i * 26, r.width(), 24), Qt::AlignCenter, m_result[i]);
        }
    }

    PetGame *m_g;
    QVector<Part> m_parts;
    QVector<Txt> m_texts;
    QStringList m_result;
    qint64 m_resultUntil = 0;
};

// ───────────────────────── 遊戲本體 ─────────────────────────
PetGame::PetGame(DeskPet *pet) : QObject(pet), m_pet(pet), m_field(new GameField(this)) {
    const QString ap = qEnvironmentVariable("COOL_GAME_AUTOPLAY");           // 測試用：自己投
    m_auto = ap == "basket" ? 0 : ap == "soccer" ? 1 : ap == "badminton" ? 2 : -1;
    const QString go = qEnvironmentVariable("COOL_GAME_START");              // 測試用：開機後自動開一局
    if (!go.isEmpty()) {
        const int secs = qEnvironmentVariableIntValue("COOL_GAME_SECS");
        QTimer::singleShot(9000, this, [this, go, secs] {
            m_pet->setSetting("petEnabled", true);
            start(go == "soccer" ? Sport::Soccer : go == "badminton" ? Sport::Badminton : Sport::Basket, secs > 0 ? secs : 60);
        });
    }
    if (qEnvironmentVariableIsSet("COOL_GAME_HOST"))                        // 測試用：自動主持並開賽
        QTimer::singleShot(8000, this, [this] { host(); QTimer::singleShot(9000, this, [this] { startMatch(Sport::Basket); }); });
    const QString joinTo = qEnvironmentVariable("COOL_GAME_JOIN");           // 測試用：自動加入
    if (!joinTo.isEmpty()) QTimer::singleShot(8000, this, [this, joinTo] { joinHost(joinTo); });
    m_joinTimeout.setSingleShot(true);
    connect(&m_joinTimeout, &QTimer::timeout, this, [this] { if (m_sock && !m_connected) { leave(); setStatus(QStringLiteral("連線逾時，請確認位址與防火牆。")); } });
}

PetGame::~PetGame() { leave(); delete m_field; }

QString PetGame::sportName(Sport s) { return s == Sport::Basket ? QStringLiteral("投籃") : s == Sport::Soccer ? QStringLiteral("足球") : QStringLiteral("羽球"); }
QString PetGame::sportKey(Sport s) { return s == Sport::Basket ? QStringLiteral("basket") : s == Sport::Soccer ? QStringLiteral("soccer") : QStringLiteral("badminton"); }

int PetGame::remaining() const { return m_active ? qMax(0, m_secs - int(m_clock.elapsed() / 1000)) : 0; }
int PetGame::points() const { return m_pet->setting("gamePoints", 0).toInt(); }
int PetGame::best(Sport s) const { return m_pet->setting(("gameBest_" + sportKey(s).toLatin1()).constData(), 0).toInt(); }

QPointF PetGame::center() const { return m_pet->m_pos + QPointF(m_pet->width() / 2.0, m_pet->height() / 2.0); }

void PetGame::layout() {
    auto next = [this] { m_rng = m_rng * 1664525u + 1013904223u; return m_rng >> 8; };
    m_right = next() & 1;
    m_hy = m_a.bottom() - 230 - double(next() % 150);
}

void PetGame::start(Sport s, int secs, quint32 seed) {
    if (m_pet->m_dash && m_pet->m_dash->isVisible()) m_pet->m_dash->hide();
    m_a = m_pet->area();
    m_sport = s;
    m_secs = qBound(10, secs, 300);
    m_seed = seed ? seed : QRandomGenerator::global()->generate() | 1u;
    m_rng = m_seed;
    m_score = m_combo = m_lastDir = 0;
    m_myName = hosting() || m_myName.isEmpty() ? clean(m_pet->m_name) : m_myName;
    layout();
    m_flying = m_scored = false;
    m_active = true;
    m_clock.start();
    m_restSince = QDateTime::currentMSecsSinceEpoch();
    m_pet->m_bubble.hide();
    m_pet->setMode(DeskPet::Mode::Idle, 1500);
    m_prev = center();
    for (auto &p : m_peers) p.score = 0;
    rebuildBoard();
    m_field->begin(m_a);
    m_pet->raise();
}

void PetGame::stop() {
    if (!m_active) return;
    m_active = false;
    m_field->hide();
}

void PetGame::finish() {
    m_active = false;
    saveResult();
    QStringList lines{ QStringLiteral("時間到！ %1").arg(sportName(m_sport)) };
    if (m_board.size() > 1) {
        auto rows = m_board;
        std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        for (int i = 0; i < rows.size() && i < 6; ++i) lines << QStringLiteral("%1. %2　%3 分").arg(i + 1).arg(rows[i].first).arg(rows[i].second);
        const bool won = !rows.isEmpty() && rows.first().first == m_myName;
        m_pet->say(won ? QStringLiteral("我們贏了！") : QStringLiteral("下次再來！"), -1);
    } else {
        lines << QStringLiteral("得分 %1　最佳 %2").arg(m_score).arg(best(m_sport)) << QStringLiteral("累積積分 %1").arg(points());
        m_pet->say(QStringLiteral("%1 分！累積 %2 分。").arg(m_score).arg(points()), -1);
    }
    m_field->showResult(lines);
    if (hosting()) {
        QJsonArray arr;
        for (const auto &b : m_board) arr.append(QJsonArray{ b.first, b.second });
        broadcast(QJsonDocument(QJsonObject{ { "t", "board" }, { "players", arr }, { "final", true } }).toJson(QJsonDocument::Compact) + "\n");
    }
}

void PetGame::saveResult() {
    m_pet->setSetting("gamePoints", points() + m_score);
    if (m_score > best(m_sport)) m_pet->setSetting(("gameBest_" + sportKey(m_sport).toLatin1()).constData(), m_score);
}

// 判斷這一小段飛行有沒有得分；不改變任何狀態（測試自動投籃也用它試算）
PetGame::Hit PetGame::rule(const QPointF &prev, const QPointF &cur, const QPointF &launch) const {
    Hit h;
    switch (m_sport) {
    case Sport::Basket: {
        const double hx = m_right ? m_a.right() - 62 : m_a.left() + 62;
        if (prev.y() < m_hy && cur.y() >= m_hy) {
            const double t = (m_hy - prev.y()) / (cur.y() - prev.y());
            const double x = prev.x() + (cur.x() - prev.x()) * t;
            if (std::abs(x - hx) <= kRing) {
                const bool far = std::abs(launch.x() - hx) > 600;
                h.pts = far ? 3 : 2;
                h.text = far ? QStringLiteral("三分球 +3") : QStringLiteral("進！ +2");
            }
        }
        break;
    }
    case Sport::Soccer: {
        const QRectF goal(m_right ? m_a.right() + 1 - kGoalW : m_a.left(), m_a.bottom() + 1 - kGoalH, kGoalW, kGoalH);
        if (goal.contains(cur) && !m_scored) {
            const bool far = std::abs(launch.x() - goal.center().x()) > 700;
            h.pts = far ? 2 : 1;
            h.text = far ? QStringLiteral("遠射破門 +2") : QStringLiteral("GOAL +1");
        }
        break;
    }
    case Sport::Badminton: {
        const double nx = m_a.center().x(), top = m_a.bottom() + 1 - kNetH;
        if ((prev.x() - nx) * (cur.x() - nx) < 0) {
            const double t = (nx - prev.x()) / (cur.x() - prev.x());
            const double y = prev.y() + (cur.y() - prev.y()) * t;
            if (y < top - 20) { h.pts = 1; h.text = QStringLiteral("過網 +1"); }
            else h.netTouch = true;
        }
        break;
    }
    }
    return h;
}

void PetGame::award(const Hit &h, const QPointF &where) {
    int pts = h.pts;
    QString text = h.text;
    if (m_sport == Sport::Badminton) {                       // 來回對打：連續過網有連擊加成
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const int dir = center().x() > m_a.center().x() ? 1 : -1;
        m_combo = (dir == -m_lastDir && now - m_lastCross < 10000) ? m_combo + 1 : 1;
        m_lastDir = dir;
        m_lastCross = now;
        pts += m_combo / 3;
        text = m_combo > 1 ? QStringLiteral("連擊 x%1  +%2").arg(m_combo).arg(pts) : QStringLiteral("過網 +%1").arg(pts);
    }
    m_score += pts;
    m_field->pop(text, where + QPointF(0, -50), QColor("#ffd54f"));
    m_field->burst(where);
    if (m_sport != Sport::Badminton) { m_scored = true; layout(); }
    // 連線：把分數告訴大家
    if (hosting()) { rebuildBoard(); }
    else if (joined()) sendLine(m_sock, QJsonObject{ { "t", "score" }, { "score", m_score } });
    else rebuildBoard();
}

void PetGame::step() {
    if (!m_active) { m_field->tick(); return; }
    if (m_clock.elapsed() >= qint64(m_secs) * 1000) { finish(); m_field->tick(); return; }
    const QPointF c = center();
    const QPointF v = m_pet->m_velocity;
    const bool flying = m_pet->m_mode == DeskPet::Mode::Fall && std::abs(v.x()) + std::abs(v.y()) > 4;
    if (flying && !m_flying) { m_launch = c; m_scored = false; }
    if (flying) {
        const Hit h = rule(m_prev, c, m_launch);
        if (h.netTouch) {                                    // 打到網：彈回來，連擊歸零
            m_pet->m_velocity.setX(-v.x() * 0.4);
            m_pet->m_pos.rx() += -v.x() * 2;
            m_combo = 0;
            m_field->pop(QStringLiteral("觸網"), c + QPointF(0, -40), QColor("#ef5350"));
        } else if (h.pts > 0) award(h, c);
    } else {
        m_scored = false;
    }
    m_flying = flying;
    m_prev = c;
    if (m_auto >= 0) autoplay();
    m_field->tick();
}

// 試算：從 start（寵物左上角）以 (vx, vy) 甩出去，會不會得分。物理與 DeskPet::tick 的 Fall 一致。
bool PetGame::simulate(double vx, double vy, const QPointF &start) const {
    const double w = m_pet->width(), hgt = m_pet->height();
    const double floor = m_a.bottom() + 1 - hgt;
    QPointF pos = start, vel(vx, vy);
    const QPointF launch = pos + QPointF(w / 2, hgt / 2);
    QPointF prev = launch;
    for (int i = 0; i < 220; ++i) {
        vel.ry() += kGravity;
        vel.rx() *= kDrag;
        pos += vel;
        if (pos.x() < m_a.left()) { pos.setX(m_a.left()); vel.setX(-vel.x() * 0.6); }
        if (pos.x() > m_a.right() + 1 - w) { pos.setX(m_a.right() + 1 - w); vel.setX(-vel.x() * 0.6); }
        if (pos.y() < m_a.top()) { pos.setY(m_a.top()); vel.setY(0); }
        const bool landed = pos.y() >= floor;
        if (landed) pos.setY(floor);
        const QPointF cur = pos + QPointF(w / 2, hgt / 2);
        const Hit h = rule(prev, cur, launch);
        if (h.pts > 0) return true;
        if (h.netTouch) return false;
        if (landed) return false;
        prev = cur;
    }
    return false;
}

void PetGame::autoplay() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_pet->m_mode == DeskPet::Mode::Fall || m_pet->m_mode == DeskPet::Mode::Grab) { m_restSince = now; return; }
    if (now - m_restSince < 900) return;
    QVector<QPointF> ok;
    for (int vy = -40; vy <= -6; ++vy)
        for (int vx = -40; vx <= 40; ++vx)
            if (simulate(vx, vy, m_pet->m_pos)) ok.push_back(QPointF(vx, vy));
    m_restSince = now;
    if (ok.isEmpty()) {                                      // 這個位置投不進：換個位置站
        m_pet->m_pos.setX(m_a.left() + QRandomGenerator::global()->bounded(qMax(1, m_a.width() - m_pet->width())));
        m_pet->move(m_pet->m_pos.toPoint());
        return;
    }
    const QPointF pick = ok.at(int(QRandomGenerator::global()->bounded(ok.size())));
    m_pet->m_velocity = pick;
    m_pet->m_dragged = true;
    m_pet->setMode(DeskPet::Mode::Fall, 0);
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
    m_board.push_back({ m_myName.isEmpty() ? clean(m_pet->m_name) : m_myName, m_score });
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
        QString n = clean(o.value("name").toString());
        QString uniq = n;
        for (int k = 2;; ++k) {
            bool dup = uniq == m_myName;
            for (const Peer &q : m_peers) if (q.name == uniq) dup = true;
            if (!dup) break;
            uniq = QStringLiteral("%1#%2").arg(n).arg(k);
        }
        p.name = uniq;
        sendLine(p.sock, QJsonObject{ { "t", "welcome" }, { "name", uniq } });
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
        sendLine(m_sock, QJsonObject{ { "t", "hello" }, { "name", m_myName } });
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
