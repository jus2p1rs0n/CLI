// 對戰的電腦對手（等級 1–5：反應越快、失誤越少），以及連線對打用的狀態打包。
#include "arena.h"

#include <QDataStream>
#include <QIODevice>
#include <algorithm>
#include <cmath>

namespace {
constexpr double kNet = CourtSim::NetX;
double byLevel(const double (&v)[5], int level) { return v[std::clamp(level, 1, 5) - 1]; }
double hash01(double a, quint32 seed) {
    quint32 h = quint32(qint64(a * 1000)) * 2654435761u ^ seed;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return double(h % 10007) / 10007.0;
}
void toward(Keys &k, double x, double goal, double slack) { k.left = x > goal + slack; k.right = x < goal - slack; }
}

Keys Arena::think(int who, int level) {
    if (over) return {};
    switch (sport) {                                              // 這些要抓時間點，每一格都要想
    case Sport::Basket: return aiBasket(who, level);
    case Sport::Rhythm: return aiRhythm(who, level);
    case Sport::Run: return aiRun(who, level);
    case Sport::Snake: return aiSnake(who, level);
    case Sport::Blocks: return aiBlocks(who, level);
    default: break;
    }
    // 其他的有反應時間：隔一小段才重新看一次場上；跳與踢只按一格
    m_aiKeys[who].up = m_aiKeys[who].down = false;
    if ((m_aiT[who] -= Dt) <= 0) {
        m_aiT[who] = byLevel({ 0.2, 0.15, 0.11, 0.07, 0.03 }, level);
        m_aiKeys[who] = sport == Sport::Soccer ? aiSoccer(who, level) : sport == Sport::Badminton ? aiBadminton(who, level) : aiCoins(who, level);
    }
    return m_aiKeys[who];
}

Keys Arena::aiBasket(int who, int level) {
    Keys k;
    const Body &me = body[who], &foe = body[1 - who];
    const Keys &old = m_old[who];
    if (hold > 0) return k;
    if (owner == who) {
        const int h = players == 1 ? (me.pos.x() > W / 2 ? 1 : 0) : 1 - who, d = h ? 1 : -1;
        const double far = std::abs(ringX(h) - me.pos.x());
        if (me.charge >= 0) {                                     // 集氣中：到想要的力道就放開
            k.down = me.charge < m_aiAim[who];
            return k;
        }
        const double gap = (foe.pos.x() - me.pos.x()) * d;
        const bool near = players == 2 && gap > -60 && gap < 150 && foe.stun <= 0;
        const bool pushed = players == 2 && std::abs(gap) < 230 && foe.stun <= 0 && clock < ShotClock - 2;
        if (far > 280 && far < 560 && (!pushed || me.air) && (players == 2 || me.face == d) && chance(who) < byLevel({ 0.05, 0.08, 0.14, 0.25, 0.5 }, level)) {
            double best = -1, miss = 1e9;
            for (double c = 0.1; c <= 1; c += 0.01) {
                QPointF p = me.pos + QPointF(d * 20, -26), v = shotV(who, c);
                for (int i = 0; i < 160; ++i) {
                    v.ry() += 1500 * Dt;
                    p += v * Dt;
                    if (v.y() > 0 && p.y() >= ringY) { const double e = std::abs(p.x() - ringX(h)); if (e < miss) { miss = e; best = c; } break; }
                }
            }
            if (best > 0) {
                m_aiAim[who] = std::clamp(best + (chance(who) - 0.5) * byLevel({ 0.26, 0.19, 0.13, 0.08, 0.02 }, level), 0.05, 0.98);
                k.down = !old.down;
                return k;
            }
        }
        if (far > 500 || (players == 2 && far >= 280)) { k.right = d > 0; k.left = d < 0; }
        else if (far < 300) { k.right = d < 0; k.left = d > 0; }
        else if (me.face != d) { k.right = d > 0; k.left = d < 0; }
        if (near && !old.up && !me.air && chance(who) < byLevel({ 0.03, 0.06, 0.12, 0.25, 0.5 }, level)) k.up = true;      // 有人擋就跳過去
        return k;
    }
    if (owner == 1 - who) {                                       // 防守：追上去碰，對方跳就跟著跳
        const double lag = byLevel({ 90, 60, 30, 10, 0 }, level);
        toward(k, me.pos.x(), foe.pos.x() + dirOf(who) * -lag * (std::sin(time * 1.7) > 0 ? 1 : 0), 6);
        if (chance(who) < byLevel({ 0.3, 0.2, 0.1, 0.03, 0 }, level) && std::abs(foe.pos.x() - me.pos.x()) > 90) k.left = k.right = false;
        if (foe.air && !me.air && !old.up && std::abs(foe.pos.x() - me.pos.x()) < 120 && chance(who) < byLevel({ 0.02, 0.05, 0.1, 0.2, 0.3 }, level)) k.up = true;
        return k;
    }
    const double at = m_shooter == who && players == 2 ? ringX(1 - who) : ball.x() + ballV.x() * 0.25;
    toward(k, me.pos.x(), std::clamp(at, 50.0, W - 50), 10);
    if (m_shooter == 1 - who && !me.air && !old.up && std::abs(ball.x() - me.pos.x()) < 110 && ball.y() < me.pos.y() - 50 && ball.y() > me.pos.y() - 230 && chance(who) < 0.05 * level) k.up = true;
    return k;
}

Keys Arena::aiSoccer(int who, int level) {
    Keys k;
    const int d = dirOf(who);
    const Body &me = body[who];
    if (hold > 0) return k;
    const QPointF b = ball + ballV * 0.16;
    const double ahead = (b.x() - me.pos.x()) * d;
    // 站在球跟自己球門之間；球被吊過頭就趕快回去
    double goal = b.x() - d * 46;
    if (ahead < 0) goal = b.x() - d * 120;
    else if (level >= 3 && ahead > 500) goal = who ? W - 330 : 330;
    toward(k, me.pos.x(), std::clamp(goal, 50.0, W - 50), 10);
    if (chance(who) < byLevel({ 0.35, 0.22, 0.1, 0.03, 0 }, level)) k.left = k.right = false;
    const QPointF v = ball - me.pos;
    if (v.x() * d > -25 && v.x() * d < 92 && std::abs(v.y()) < 64) {
        k.down = !m_old[who].down;
        const double toGoal = who ? me.pos.x() : W - me.pos.x();
        const bool drive = toGoal < 620 || chance(who) < 0.4;
        k.left = drive && d < 0;
        k.right = drive && d > 0;
    } else if (ahead > -80 && ahead < 110 && b.y() < me.pos.y() - 50 && b.y() > me.pos.y() - 240 && !me.air) k.up = !m_old[who].up;
    return k;
}

Keys Arena::aiBadminton(int who, int level) {
    Keys k;
    const Body &me = body[who], &foe = body[1 - who];
    const int d = dirOf(who);
    const double home = who ? W - 330 : 330;
    if (!live) {
        toward(k, me.pos.x(), home, 12);
        if (side == who && hold < 1.9) (chance(who) < 0.3 ? k.down : k.up) = true;
        return k;
    }
    if (side != who) { toward(k, me.pos.x(), home, 12); return k; }
    const double err = (hash01(ballV.x(), m_seed) - 0.5) * byLevel({ 220, 170, 120, 70, 16 }, level);
    toward(k, me.pos.x(), std::clamp(landing() - d * 12 + err, who ? kNet + 50 : 45.0, who ? W - 45 : kNet - 50), 12);
    const double dx = std::abs(ball.x() - me.pos.x()), dy = ball.y() - me.pos.y();
    if (ballV.y() > -40 && dx < 80 && dy < 28 && (kNet - ball.x()) * d > 8) {
        const bool high = dy > -225 && dy < -90;
        const bool smash = high && hash01(ballV.y() + 7, m_seed) < byLevel({ 0.1, 0.25, 0.4, 0.6, 0.8 }, level);
        if (smash) k.down = !m_old[who].down;
        else if (dy > -96) k.up = !m_old[who].up;
        if (k.down || k.up) {                                     // 打到對手離得遠的那一邊
            const bool deep = std::abs(foe.pos.x() - kNet) < 300;
            k.left = deep == (d < 0);
            k.right = !k.left;
        }
    }
    return k;
}

Keys Arena::aiSnake(int who, int level) {
    Keys k;
    const Snake &s = snake[who];
    if (s.dead > 0 || s.cells.isEmpty() || !m_turns[who].isEmpty()) return k;
    const Keys &old = m_old[who];
    if (old.left || old.right || old.up || old.down) return k;      // 先放開才能再轉
    if (m_tick < 0.03) return k;
    if ((m_aiT[who] -= Dt) > 0) return k;
    static const QPoint dirs[] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    const QPoint head = s.cells.first();
    // 從頭往外走一次，找最近的食物，順便知道每個方向還剩多少空間
    int best = -1, bestScore = -(1 << 30);
    for (int n = 0; n < 4; ++n) {
        if (dirs[n] == -s.dir || blocked(head + dirs[n])) continue;
        QVector<int> seen(Cols * Rows, -1);
        QVector<QPoint> q{ head + dirs[n] };
        seen[q[0].y() * Cols + q[0].x()] = 0;
        int near = 400;
        for (int i = 0; i < q.size(); ++i) {
            const int at = seen[q[i].y() * Cols + q[i].x()];
            if (near == 400 && food.contains(q[i])) near = at;
            for (const QPoint &e : dirs) {
                const QPoint c = q[i] + e;
                if (c.x() < 0 || c.x() >= Cols || c.y() < 0 || c.y() >= Rows || seen[c.y() * Cols + c.x()] >= 0 || blocked(c)) continue;
                seen[c.y() * Cols + c.x()] = at + 1;
                q.push_back(c);
            }
        }
        int v = -near;
        if (q.size() < s.cells.size() + 6) v -= 1000 - int(q.size());      // 會把自己關起來
        if (players == 2 && level >= 3 && snake[1 - who].dead <= 0 && !snake[1 - who].cells.isEmpty()) {
            const QPoint o = snake[1 - who].cells.first() - (head + dirs[n]);
            if (std::abs(o.x()) + std::abs(o.y()) == 1) v -= 60;      // 別跟對手搶同一格
        }
        if (dirs[n] == s.dir) v += 1;
        if (v > bestScore) { bestScore = v; best = n; }
    }
    if (best < 0 || dirs[best] == s.dir) return k;
    if (chance(who) < byLevel({ 0.3, 0.2, 0.1, 0.04, 0 }, level)) { m_aiT[who] = 0.16; return k; }      // 看漏了，晚一點才轉
    (best == 0 ? k.left : best == 1 ? k.right : best == 2 ? k.up : k.down) = true;
    return k;
}

Keys Arena::aiCoins(int who, int level) {
    Keys k;
    const Body &me = body[who], &foe = body[1 - who];
    if (me.stun > 0) return k;
    const double foot = me.pos.y() + PetH;
    // 頭上有炸彈就先閃開
    for (const Item &c : items) if (c.kind == 2 && std::abs(c.pos.x() - me.pos.x()) < 70 && c.pos.y() < me.pos.y() && c.pos.y() > me.pos.y() - 330 && level > 1) {
        k.left = c.pos.x() > me.pos.x();
        k.right = !k.left;
        return k;
    }
    if (players == 2 && me.air && me.vel.y() > -100 && foe.safe <= 0 && std::abs(foe.pos.x() - me.pos.x()) < 40 && foe.pos.y() > me.pos.y() + 60 && level >= 2) { k.down = true; return k; }
    const Item *want = nullptr;
    double best = 1e9;
    for (const Item &c : items) {
        if (c.kind == 2) continue;
        const double cost = (std::abs(c.pos.x() - me.pos.x()) + std::abs(c.pos.y() - me.pos.y()) * 1.6 + 60) / (c.kind ? 4 : 1) + ((c.pos.x() - me.pos.x()) * me.face < 0 ? 90 : 0);      // 偏好順路的，才不會站在中間搖擺
        if (cost < best) { best = cost; want = &c; }
    }
    if (!want) return k;
    const double rise = foot - (want->pos.y() + 22);
    if (rise > 40) {                                              // 在上面：先到下一層平台底下再跳
        const Plat *next = nullptr;
        double off = 1e9;
        for (const Plat &p : plats()) {
            if (p.y > foot - 30 || p.y < foot - 200) continue;
            const double x = std::clamp(want->pos.x(), p.x0 + 20, p.x1 - 20), o = std::abs(x - me.pos.x()) + (p.y < want->pos.y() ? 400 : 0) + ((x - me.pos.x()) * me.face < 0 ? 120 : 0);
            if (o < off) { off = o; next = &p; }
        }
        const double x = next ? std::clamp(std::clamp(me.pos.x(), next->x0 + 24, next->x1 - 24), 30.0, W - 30) : want->pos.x();
        if (!me.air) m_aiAim[who] = x;                            // 起跳後就照原本要去的平台飛，不要半路改主意
        toward(k, me.pos.x(), me.air ? m_aiAim[who] : x, 8);
        if (!me.air && std::abs(x - me.pos.x()) < 190) k.up = !m_old[who].up;
        return k;
    }
    if (rise < -60 && !me.air && foot < Floor - 5) {
        toward(k, me.pos.x(), want->pos.x(), 10);
        if (std::abs(want->pos.x() - me.pos.x()) < 160) k.down = !m_old[who].down;
        return k;
    }
    toward(k, me.pos.x(), want->pos.x(), 10);
    return k;
}

Keys Arena::aiRhythm(int who, int level) {
    Keys k;
    bool Keys::*const lanes[] = { &Keys::left, &Keys::down, &Keys::up, &Keys::right };
    const double blind = fog[who] > 0 ? 0.15 : 0;
    for (const Note &n : notes) {
        if (n.hit[who]) continue;
        const double h = hash01(n.t * 3 + n.lane, m_seed + who * 77);
        if (h < byLevel({ 0.34, 0.24, 0.15, 0.07, 0.01 }, level) + blind) continue;
        const double off = (hash01(n.t * 7 + n.lane, m_seed + who * 31) - 0.5) * byLevel({ 0.25, 0.21, 0.17, 0.12, 0.06 }, level);
        if (time + Dt >= n.t + off && !(m_old[who].*lanes[n.lane])) k.*lanes[n.lane] = true;
    }
    return k;
}

Keys Arena::aiRun(int who, int level) {
    Keys k;
    const Body &me = body[who];
    k.right = stamina[who] > (m_old[who].right ? 0.05 : 0.6) && level >= 2;
    for (const Hurdle &h : track[who]) {
        const double gap = h.x - dist[who];
        if (h.done || gap < -50 || gap > 320) continue;
        const double r = hash01(h.x, m_seed + who * 13);
        if (h.kind != 2 && r < byLevel({ 0.3, 0.2, 0.12, 0.05, 0 }, level)) continue;      // 沒看到
        if (h.kind == 1) { if (gap < 110) { k.down = true; k.up = false; } }
        else if (gap < me.vel.x() * (h.kind == 2 ? 0.26 : 0.3) && gap > 0 && !me.air) k.up = !m_old[who].up;
        break;
    }
    return k;
}

Keys Arena::aiBlocks(int who, int level) {
    Keys k;
    const Board &b = board[who];
    if (m_aiPiece[who] != m_index[who]) {                         // 新的一塊：把每種放法都試一次，選最平整的
        m_aiPiece[who] = m_index[who];
        m_aiT[who] = byLevel({ 0.55, 0.4, 0.28, 0.16, 0.05 }, level);
        double best = -1e18;
        for (int r = 0; r < (b.kind == 1 ? 1 : 4); ++r) for (int x = -2; x < BW; ++x) {
            if (!fits(b, b.kind, r, x, 0)) continue;
            int y = 0;
            while (fits(b, b.kind, r, x, y + 1)) ++y;
            QVector<quint8> c = b.cell;
            for (const QPoint &p : blockCells(b.kind, r)) c[(y + p.y()) * BW + x + p.x()] = 1;
            int lines = 0, holes = 0, bump = 0, sum = 0, last = -1;
            for (int row = 0; row < BH; ++row) { bool full = true; for (int i = 0; i < BW; ++i) full = full && c[row * BW + i]; if (full) { ++lines; c.remove(row * BW, BW); c.insert(0, BW, 0); } }
            for (int i = 0; i < BW; ++i) {
                int top = 0;
                while (top < BH && !c[top * BW + i]) ++top;
                for (int row = top; row < BH; ++row) holes += !c[row * BW + i];
                const int height = BH - top;
                sum += height;
                if (last >= 0) bump += std::abs(height - last);
                last = height;
            }
            const double v = -0.51 * sum + 0.76 * lines - 0.6 * holes * 2 - 0.18 * bump + (chance(who) - 0.5) * byLevel({ 5, 3.2, 1.8, 0.7, 0 }, level);
            if (v > best) { best = v; m_aiX[who] = x; m_aiRot[who] = r; }
        }
    }
    if ((m_aiT[who] -= Dt) > 0) return k;
    const Keys &old = m_old[who];
    const double every = byLevel({ 0.2, 0.15, 0.1, 0.06, 0.02 }, level);
    if (b.rot != m_aiRot[who] && b.kind != 1) { if (!old.up) { k.up = true; } else m_aiT[who] = every; }
    else if (b.x != m_aiX[who]) {
        if (old.left || old.right) { m_aiT[who] = every; return k; }
        (b.x > m_aiX[who] ? k.left : k.right) = true;
        const int d = b.x > m_aiX[who] ? -1 : 1;
        if (!fits(b, b.kind, b.rot, b.x + d, b.y)) { k = Keys(); k.down = m_dropReady[who]; }      // 過不去就放這裡
    } else k.down = level >= 2 || b.y > 6;
    return k;
}

// ───────────── 狀態打包 ─────────────
namespace {
struct Out {
    QDataStream d;
    explicit Out(QByteArray *a) : d(a, QIODevice::WriteOnly) { d.setFloatingPointPrecision(QDataStream::SinglePrecision); }
    void operator()(double &v, double, double) { d << v; }
    void operator()(int &v, int, int) { d << qint16(v); }
    void operator()(bool &v) { d << v; }
    template <class T, class F> void list(QVector<T> &v, int max, F each) {
        const int n = std::min<int>(v.size(), max);
        d << quint16(n);
        for (int i = 0; i < n; ++i) each(v[i]);
    }
};
// 對方送來的東西不一定可信：每個數字都要在合理範圍，數量也有上限
struct In {
    QDataStream d;
    bool ok = true;
    explicit In(const QByteArray &a) : d(a) { d.setFloatingPointPrecision(QDataStream::SinglePrecision); }
    void operator()(double &v, double lo, double hi) { d >> v; if (!std::isfinite(v) || v < lo || v > hi) { ok = false; v = lo; } }
    void operator()(int &v, int lo, int hi) { qint16 x = 0; d >> x; v = x; if (v < lo || v > hi) { ok = false; v = lo; } }
    void operator()(bool &v) { quint8 x = 0; d >> x; v = x; }
    template <class T, class F> void list(QVector<T> &v, int max, F each) {
        quint16 n = 0;
        d >> n;
        v.clear();
        if (n > max) { ok = false; return; }
        v.resize(n);
        for (T &t : v) { each(t); if (!ok || d.status() != QDataStream::Ok) { ok = false; return; } }
    }
};
}

template <class S> void Arena::io(S &s) {
    int kind = int(sport);
    s(kind, 0, kSportCount - 1);
    sport = Sport(kind);
    s(players, 1, 2);
    auto pt = [&](QPointF &p, double lim) { double x = p.x(), y = p.y(); s(x, -lim, lim); s(y, -lim, lim); p = { x, y }; };
    auto cellPt = [&](QPoint &p, int lim) { int x = p.x(), y = p.y(); s(x, -lim, lim); s(y, -lim, lim); p = { x, y }; };
    s(time, 0, 1000); s(left, -1, 1000); s(golden); s(over); s(winner, -1, 1);
    s(owner, -1, 1); s(hold, -1, 10); s(clock, 0, 60); s(ringY, 0, Floor); s(live); s(side, 0, 1);
    pt(ball, 5000); pt(ballV, 9000);
    for (int i = 0; i < 2; ++i) {
        s(score[i], 0, 30000); s(combo[i], 0, 30000);
        Body &b = body[i];
        pt(b.pos, 5000); pt(b.vel, 9000);
        s(b.face, -1, 1); s(b.air); s(b.duck); s(b.stun, -1, 10); s(b.safe, -1, 10); s(b.swing, -1, 2); s(b.charge, -1, 1);
        if (sport == Sport::Snake) { s(snake[i].dead, -1, 10); cellPt(snake[i].dir, 1); s.list(snake[i].cells, Cols * Rows, [&](QPoint &p) { cellPt(p, 64); }); }
        if (sport == Sport::Rhythm) s(fog[i], -1, 10);
        if (sport == Sport::Run) {
            s(dist[i], 0, 1e6); s(stamina[i], 0, 1);
            s.list(track[i], 64, [&](Hurdle &h) { s(h.x, 0, 1e6); s(h.kind, 0, 2); s(h.done); });
        }
        if (sport == Sport::Blocks) {
            Board &q = board[i];
            s(q.kind, 0, 6); s(q.rot, 0, 3); s(q.x, -4, BW + 2); s(q.y, -4, BH); s(q.next, 0, 6); s(q.garbage, 0, 20);
            s.list(q.cell, BW * BH, [&](quint8 &c) { int v = c; s(v, 0, 8); c = quint8(v); });
        }
    }
    if (sport == Sport::Snake) s.list(food, 16, [&](QPoint &p) { cellPt(p, 64); });
    if (sport == Sport::Coins) s.list(items, 40, [&](Item &c) { pt(c.pos, 5000); s(c.kind, 0, 2); s(c.vy, -9000, 9000); s(c.wait, -1000, 10); });
    if (sport == Sport::Rhythm) s.list(notes, 64, [&](Note &n) { s(n.t, 0, 1000); s(n.lane, 0, 3); s(n.hit[0], 0, 3); s(n.hit[1], 0, 3); });
}

QByteArray Arena::save() const {
    QByteArray a;
    Out o(&a);
    const_cast<Arena *>(this)->io(o);                             // 只讀，不會改到
    return a;
}

bool Arena::load(const QByteArray &data) {
    Arena next;
    In in(data);
    next.io(in);
    if (!in.ok || in.d.status() != QDataStream::Ok || !in.d.atEnd()) return false;
    if (next.sport == Sport::Blocks) for (const Board &b : next.board) if (b.cell.size() != BW * BH) return false;
    *this = next;
    return true;
}
