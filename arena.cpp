#include "arena.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kG = 1500, kRad = 3.14159265358979 / 180;
constexpr double kRun = 440, kJump = 800;
constexpr double kNet = CourtSim::NetX, kNetTop = CourtSim::NetTop;
constexpr double kSnakeTick = 0.115;
constexpr double kWindow = 0.14, kPerfect = 0.06;                 // 跟節拍的判定
constexpr double kRunG = 2200, kRunJump = 700;

double wave(double t) { t = std::fmod(t, 2.0); return t < 1 ? t : 2 - t; }      // 力道一秒到滿，再一秒降回來
}

int Arena::target(Sport s) {
    switch (s) {
    case Sport::Basket: return 11;
    case Sport::Soccer: return 5;
    case Sport::Badminton: return 7;
    case Sport::Snake: return 20;
    default: return 0;
    }
}

double Arena::duelSecs(Sport s) { return s == Sport::Rhythm ? 60 : 90; }

double Arena::rnd(double a, double b) {
    m_rng = m_rng * 1664525u + 1013904223u;
    return a + (b - a) * double(m_rng >> 8) / double(0xffffff);
}

double Arena::chance(int who) {
    m_airng[who] = m_airng[who] * 1664525u + 1013904223u;
    return double(m_airng[who] >> 8) / double(0xffffff);
}

void Arena::reset(Sport s, int count, quint32 seed, double secs) {
    *this = Arena();
    sport = s;
    players = count;
    left = secs;
    m_rng = m_seed = seed;
    m_airng[0] = seed ^ 0x5bd1e995u;
    m_airng[1] = seed ^ 0x9e3779b9u;
    for (int i = 0; i < 2; ++i) {
        body[i].pos = { count == 1 ? W / 2 : i ? W - 320 : 320, Floor - PetH };
        body[i].face = i ? -1 : 1;
    }
    switch (s) {
    case Sport::Basket: ball = { count == 1 ? W * 0.35 : W / 2, Floor - 330 }; break;
    case Sport::Soccer: kickoff(-1); break;
    case Sport::Badminton: side = rnd(0, 1) > 0.5; hold = 3; break;
    case Sport::Snake:
        for (int i = 0; i < count; ++i) spawnSnake(i);
        for (int i = 0; i < 3; ++i) addFood();
        break;
    case Sport::Coins: for (int i = 0; i < 6; ++i) addCoin(); m_bomb = 4; break;
    case Sport::Rhythm: m_nextNote = 2.2; break;
    case Sport::Run: m_nextHurdle = 900; break;
    case Sport::Blocks: for (int i = 0; i < count; ++i) { board[i].next = bag(0); spawnBlock(i); } break;
    }
}

void Arena::step(const Keys k[2]) {
    events.clear();
    if (over) return;
    time += Dt;
    left -= Dt;
    for (Body &b : body) {
        b.stun = std::max(0.0, b.stun - Dt);
        b.safe = std::max(0.0, b.safe - Dt);
        b.swing = std::max(0.0, b.swing - Dt);
    }
    const int s0 = score[0], s1 = score[1];
    switch (sport) {
    case Sport::Basket: stepBasket(k); break;
    case Sport::Soccer: stepSoccer(k); break;
    case Sport::Badminton: stepBadminton(k); break;
    case Sport::Snake: stepSnake(k); break;
    case Sport::Coins: stepCoins(k); break;
    case Sport::Rhythm: stepRhythm(k); break;
    case Sport::Run: stepRun(k); break;
    case Sport::Blocks: stepBlocks(k); break;
    }
    m_old[0] = k[0];
    m_old[1] = k[1];
    bool done = false;
    if (players == 2) {
        const int t = target(sport);
        done = (t && std::max(score[0], score[1]) >= t && score[0] != score[1]) || (golden && (score[0] != s0 || score[1] != s1) && score[0] != score[1]);
        if (sport == Sport::Run && std::max(dist[0], dist[1]) >= RaceMeters * Meter) done = true;
    }
    if (left <= 0) {
        if (players == 2 && !golden && score[0] == score[1] && sport != Sport::Rhythm && sport != Sport::Run) {
            golden = true;                                        // 平手：再 30 秒，先得分的贏
            left = 30;
            say(QStringLiteral("平手，先得分就贏"), { W / 2, 260 }, true, true);
        } else done = true;
    }
    if (done) {
        over = true;
        left = std::max(0.0, left);
        const double d = sport == Sport::Run ? dist[0] - dist[1] : score[0] - score[1];
        winner = players == 1 || d == 0 ? -1 : d > 0 ? 0 : 1;
    }
}

void Arena::walk(int i, const Keys &k, double run, double jump, double lo, double hi) {
    Body &b = body[i];
    const int dir = b.stun > 0 ? 0 : int(k.right) - int(k.left);
    if (dir) b.face = dir;
    b.vel.setX(dir * run);
    b.pos.setX(std::clamp(b.pos.x() + b.vel.x() * Dt, lo, hi));
    if (jump > 0 && !b.air && b.stun <= 0 && k.up && !m_old[i].up) { b.vel.setY(-jump); b.air = true; }
    if (b.air) {
        b.vel.ry() += kG * Dt;
        b.pos.ry() += b.vel.y() * Dt;
        if (b.pos.y() >= Floor - PetH) { b.pos.setY(Floor - PetH); b.vel.setY(0); b.air = false; }
    }
}

// ───────────── 籃球：撿球、運球、投籃；拿著球被碰到就換對方 ─────────────
void Arena::give(int who, bool restart) {
    owner = who;
    clock = 0;
    m_shooter = -1;
    body[0].charge = body[1].charge = -1;
    ballV = {};
    body[who].safe = 1.0;
    if (restart) {                                                // 進球後：失分的人在自己這一側拿球
        const int d = dirOf(who);
        body[who].pos = { W / 2 - d * 330, Floor - PetH };
        body[1 - who].pos = { W / 2 + d * 150, Floor - PetH };
        for (int i = 0; i < 2; ++i) { body[i].vel = {}; body[i].air = false; body[i].stun = 0; body[i].face = dirOf(i); }
        hold = 0.8;
    }
}

QPointF Arena::shotV(int who, double power) const {
    const int d = hoopOf(who) ? 1 : -1;
    const double far = std::abs(ringX(hoopOf(who)) - body[who].pos.x());
    const double deg = (far < 260 ? 76 : 60) * kRad, v = 480 + 860 * power;      // 在籃下就投高一點
    return { d * v * std::cos(deg), -v * std::sin(deg) };
}

QVector<QPointF> Arena::aim(int who) const {
    QVector<QPointF> out;
    const Body &b = body[who];
    if (sport != Sport::Basket || owner != who || b.charge < 0) return out;
    QPointF p = b.pos + QPointF((hoopOf(who) ? 1 : -1) * 20, -26), v = shotV(who, b.charge);
    const int n = int(1.2 * -v.y() / kG / Dt);                    // 只畫到剛過最高點
    for (int i = 1; i <= n; ++i) {
        v.ry() += kG * Dt;
        p += v * Dt;
        if (i % 4 == 0) out.push_back(p);
    }
    return out;
}

void Arena::basketScored(int who, int pts, const QString &what, const QPointF &at) {
    score[who] += pts;
    ++combo[who];
    combo[1 - who] = 0;
    QString t = what;
    if (players == 1 && combo[0] >= 3) { ++score[0]; ++pts; t += QStringLiteral(" 連進 %1 球").arg(combo[0]); }
    say(QStringLiteral("%1 +%2").arg(t).arg(pts), at, true, true);
    if (players == 2) { if (!over) give(1 - who, true); return; }
    ++m_made;
    owner = m_shooter = -1;
    ballV = { ballV.x() * 0.15, std::max(120.0, ballV.y() * 0.4) };
}

void Arena::stepBasket(const Keys k[2]) {
    if (players == 1 && m_made >= 5) ringY = 345 + 45 * std::sin(time * 1.6);      // 單人：進五球後籃框會上下移動
    if (hold > 0) {
        hold -= Dt;
        if (owner >= 0) ball = body[owner].pos + QPointF(body[owner].face * 30, 8);
        return;
    }
    for (int i = 0; i < players; ++i) {
        Body &b = body[i];
        const bool mine = owner == i;
        walk(i, k[i], mine ? (b.charge >= 0 ? 230 : 400) : kRun, kJump, 40, W - 40);
        if (!mine) { b.charge = -1; continue; }
        const int h = hoopOf(i);
        if (pressed(k, i, &Keys::down) && b.stun <= 0) {
            if (b.air && std::abs(b.pos.x() - ringX(h)) < 95 && b.pos.y() < ringY + 60) {
                ball = { ringX(h), ringY };
                b.vel.setY(150);
                basketScored(i, 2, QStringLiteral("灌籃"), ball);
                return;
            }
            b.charge = 0;
            m_chargeT[i] = 0;
        }
        if (b.charge >= 0) {
            if (players == 2) b.face = dirOf(i);
            m_chargeT[i] += Dt;
            b.charge = wave(m_chargeT[i]);
            if (!k[i].down) {
                ball = b.pos + QPointF((h ? 1 : -1) * 20, -26);
                ballV = shotV(i, b.charge);
                m_from = std::abs(b.pos.x() - ringX(h));
                m_shooter = i;
                m_touch = 0.45;
                owner = -1;
                b.charge = -1;
                b.swing = 0.2;
            }
        }
    }
    if (owner >= 0) {
        const Body &b = body[owner];
        const bool dribble = !b.air && b.charge < 0;
        ball = b.pos + QPointF(b.face * 30, b.charge >= 0 ? -26 : dribble ? 12 - 26 * std::abs(std::sin(time * 9)) + 4 : -8);
        if (players == 1) return;
        const int o = 1 - owner;
        const QPointF d = b.pos - body[o].pos;
        if (b.safe <= 0 && body[o].stun <= 0 && std::abs(d.x()) < 54 && std::abs(d.y()) < 58) {      // 被碰到：換對方的球
            const int was = owner;
            give(o, false);
            body[was].stun = 0.5;
            say(QStringLiteral("抄到球"), body[o].pos + QPointF(0, -40), true);
            return;
        }
        if ((clock += Dt) > ShotClock) {
            say(QStringLiteral("拿太久，換對方"), b.pos + QPointF(0, -40), false);
            give(o, false);
        }
        return;
    }

    const QPointF old = ball;
    ballV.ry() += kG * Dt;
    ball += ballV * Dt;
    m_touch -= Dt;
    for (int h = 0; h < 2; ++h) {
        if (m_shooter < 0 || ballV.y() <= 0 || old.y() >= ringY || ball.y() < ringY || std::abs(ball.x() - ringX(h)) > RingHalf) continue;
        const int who = players == 1 ? 0 : 1 - h;
        const bool three = m_from >= 560 && m_shooter == who;
        basketScored(who, three ? 3 : 2, three ? QStringLiteral("三分球") : QStringLiteral("進球"), { ringX(h), ringY });
        return;
    }
    if (ball.y() > Floor - BallR) {
        ball.setY(Floor - BallR);
        ballV.setY(ballV.y() > 130 ? -ballV.y() * 0.62 : 0);
        ballV.rx() *= 0.93;
        if (m_shooter >= 0) {
            if (players == 1) { combo[0] = 0; say(QStringLiteral("沒進"), ball + QPointF(0, -30), false); }
            m_shooter = -1;
            m_touch = 0;
        }
    }
    if (ball.x() < BallR || ball.x() > W - BallR) { ball.setX(std::clamp(ball.x(), BallR, W - BallR)); ballV.rx() *= -0.5; }
    // 兩個人同時碰到球：離得近的拿到
    int who = -1;
    double best = 1e9;
    for (int i = 0; i < players; ++i) {
        const QPointF d = ball - body[i].pos;
        if (body[i].stun > 0 || (i == m_shooter && m_touch > 0) || std::abs(d.x()) > 50 || d.y() < -66 || d.y() > 46) continue;
        const double l = std::hypot(d.x(), d.y());
        if (l < best) { best = l; who = i; }
    }
    if (who < 0) return;
    if (players == 2 && m_shooter == 1 - who) say(QStringLiteral("攔截"), ball, true);
    if (players == 1 && m_shooter == 0) combo[0] = 0;
    give(who, false);
    body[who].safe = 0.5;
}

// ───────────── 足球：一對一，自己攻也自己守 ─────────────
void Arena::kickoff(int to) {
    for (int i = 0; i < 2; ++i) { body[i] = Body(); body[i].pos = { i ? W - 330 : 330, Floor - PetH }; body[i].face = dirOf(i); }
    ball = { W / 2 - (to < 0 ? 0 : dirOf(to) * 70), Floor - 330 };      // 失分的人離球近一點
    ballV = {};
    m_stuckT = 0;
    m_lag[0] = m_lag[1] = 0;
    hold = to < 0 ? 0 : 0.8;
}

void Arena::stepSoccer(const Keys k[2]) {
    if (hold > 0) { hold -= Dt; return; }
    for (int i = 0; i < 2; ++i) {
        walk(i, k[i], kRun, kJump, 44, W - 44);
        m_lag[i] -= Dt;
        if (pressed(k, i, &Keys::down) && m_lag[i] <= 0) { body[i].swing = 0.2; m_lag[i] = 0.4; m_low[i] = true; }
    }
    ballV.ry() += 1150 * Dt;
    const QPointF old = ball;
    ball += ballV * Dt;
    const int first = turn();                                     // 同時碰到球時輪流優先，兩邊才公平
    for (int n = 0; n < 2; ++n) {
        const int i = n ^ first;
        Body &b = body[i];
        const int d = dirOf(i);
        QPointF v = ball - b.pos;
        if (b.swing > 0 && m_low[i] && v.x() * d > -34 && v.x() * d < 95 && std::abs(v.y()) < 66) {      // 踢球：按著前進是平射，不按是高吊
            const bool drive = d > 0 ? k[i].right : k[i].left;
            ballV = drive ? QPointF(d * 1000, -240) : QPointF(d * 620, -800);
            m_low[i] = false;
            continue;
        }
        const double l = std::hypot(v.x(), v.y()), reach = 34 + BallR;
        if (l < reach && l > 0.01) {                              // 用身體頂球
            v /= l;
            ball = b.pos + v * reach;
            const QPointF rel = ballV - b.vel;
            const double n = rel.x() * v.x() + rel.y() * v.y();
            if (n < 0) ballV -= v * n * 1.6;
        }
    }
    if (ball.y() > Floor - BallR) {
        ball.setY(Floor - BallR);
        if (ballV.y() > 0) ballV.setY(ballV.y() > 130 ? -ballV.y() * 0.66 : 0);
        ballV.rx() *= 0.988;
    }
    if (ball.y() < BallR) { ball.setY(BallR); ballV.setY(std::abs(ballV.y()) * 0.6); }
    const double sp = std::hypot(ballV.x(), ballV.y());
    if (sp > 1300) ballV *= 1300 / sp;
    for (int g = 0; g < 2; ++g) {                                 // g＝哪一側的球門
        const int in = g ? 1 : -1;
        const double line = g ? W - GoalW : GoalW;
        if ((ball.x() - line) * in < 0) continue;
        const double up = Floor - ball.y();
        if (up > GoalH - 4 && ballV.y() >= 0 && Floor - old.y() >= GoalH - 4 && up < GoalH + BallR) {      // 落在球門頂上：彈回場內
            ball.setY(Floor - GoalH - BallR);
            ballV = { -in * 280.0, -260 };
        } else if (up < GoalH - 4 && (ball.x() - line) * in > BallR) {
            const int who = 1 - g;
            ++score[who];
            say(QStringLiteral("進球 +1"), { line, ball.y() - 20 }, true, true);
            kickoff(g);
            return;
        }
    }
    if (ball.x() < BallR || ball.x() > W - BallR) { ball.setX(std::clamp(ball.x(), BallR, W - BallR)); ballV.rx() *= -0.6; }
    if (std::abs(ball.x() - m_stuckX) > 45) { m_stuckX = ball.x(); m_stuckT = 0; }
    else if ((m_stuckT += Dt) > 4) { say(QStringLiteral("重新開球"), ball, false); kickoff(-1); }      // 球卡住了
}

// ───────────── 羽球：隔網對打 ─────────────
double Arena::landing() const { return CourtSim::lands(ball, ballV, nullptr); }

void Arena::shuttlePoint(int who, const QString &what) {
    ball.setY(std::min(ball.y(), Floor - 8));
    ++score[who];
    say(what + QStringLiteral(" +1"), ball + QPointF(0, -20), true, true);
    side = who;                                                   // 贏的人發球
    live = false;
    hold = 3;
    ballV = {};
    m_buffer[0] = m_buffer[1] = 0;
}

void Arena::stepBadminton(const Keys k[2]) {
    auto flip = [](int i, double x) { return i ? W - x : x; };    // 規則都用左邊那個人的角度寫
    for (int i = 0; i < 2; ++i) {
        Body &b = body[i];
        const double y = b.pos.y(), vy = b.vel.y();
        const bool air = b.air;
        b.air = false;
        walk(i, k[i], !live && side == i ? 220 : kRun, 0, i ? kNet + 45 : 40, i ? W - 40 : kNet - 45);
        b.face = dirOf(i);
        b.pos.setY(y); b.vel.setY(vy); b.air = air;
        if (b.air) {
            b.vel.ry() += kG * Dt;
            b.pos.ry() += b.vel.y() * Dt;
            if (b.pos.y() >= Floor - PetH) { b.pos.setY(Floor - PetH); b.vel.setY(0); b.air = false; }
        }
        m_lag[i] -= Dt;
        const bool up = pressed(k, i, &Keys::up), down = pressed(k, i, &Keys::down);
        if ((up || down) && m_lag[i] <= 0 && m_buffer[i] <= 0) { m_buffer[i] = 0.16; m_low[i] = down; b.swing = 0.22; }
        else if (m_buffer[i] > 0 && (m_buffer[i] -= Dt) <= 0) m_lag[i] = 0.22;      // 揮空要收拍，亂按沒有用
    }
    auto fwd = [&](int i) { return (i ? int(k[i].left) - int(k[i].right) : int(k[i].right) - int(k[i].left)); };
    if (!live) {
        Body &b = body[side];
        const int d = dirOf(side);
        ball = b.pos + QPointF(d * 34, -22);
        hold -= Dt;
        if ((m_buffer[side] > 0 && hold < 2.4) || hold <= 0) {
            const double tx = m_buffer[side] > 0 && m_low[side] ? 790 : fwd(side) > 0 ? 1180 : 1010;
            ballV = CourtSim::loft(ball, flip(side, tx), 56);
            live = true;
            m_smashed = false;
            m_buffer[side] = 0;
            b.swing = 0.22;
            side = 1 - side;
        }
        return;
    }
    const QPointF old = ball;
    CourtSim::fly(ball, ballV);
    if ((old.x() - kNet) * (ball.x() - kNet) <= 0 && ball.y() > kNetTop) {
        ball.setX(kNet + dirOf(side) * 14);
        shuttlePoint(side, QStringLiteral("對手掛網"));
        return;
    }
    ball.setY(std::min(ball.y(), Floor - 8));
    const int i = side, d = dirOf(i);
    Body &b = body[i];
    if (m_buffer[i] > 0 && (kNet - ball.x()) * d > 5) {
        const double dx = std::abs(ball.x() - b.pos.x()), dy = ball.y() - b.pos.y();
        const bool low = dx < 80 && dy > -100 && dy < 34, high = dx < 95 && dy > -240 && dy <= -60;
        if (low || (m_low[i] && high)) {
            const int f = fwd(i);
            const QPointF from(flip(i, ball.x()), ball.y());
            QPointF v;
            m_smashed = m_low[i] && high && CourtSim::smashTo(from, f > 0 ? 1180 : f < 0 ? 800 : 1000, &v);
            if (m_smashed) {
                b.pos.setY(std::min(b.pos.y(), ball.y() + 55));
                b.vel = { 0, -120 };
                b.air = true;
                say(QStringLiteral("殺球"), ball);
            } else if (m_low[i]) v = CourtSim::loft(from, f > 0 ? 1170 : f < 0 ? 830 : 1010, 32);
            else v = CourtSim::loft(from, f > 0 ? 1200 : f < 0 ? 730 : 980, 60);
            ballV = { d * v.x(), v.y() };
            b.swing = 0.22;
            m_buffer[i] = 0;
            side = 1 - i;
            return;
        }
    }
    if (ball.y() >= Floor - 8) shuttlePoint(ball.x() > kNet ? 0 : 1, m_smashed ? QStringLiteral("殺球得分") : QStringLiteral("得分"));
}

// ───────────── 貪食蛇 ─────────────
void Arena::spawnSnake(int i) {
    Snake &s = snake[i];
    s.cells.clear();
    s.dead = 0;
    m_grow[i] = 0;
    m_turns[i].clear();
    s.dir = { dirOf(i), 0 };
    int y = players == 1 ? Rows / 2 : i ? Rows - 4 : 3;
    for (int tries = 0; tries < Rows; ++tries, y = (y + 1) % Rows) {      // 找一列沒有被擋住的
        bool ok = true;
        for (int n = 0; n < 9; ++n) ok = ok && !blocked({ i ? Cols - 1 - n : n, y });
        if (ok) break;
    }
    for (int n = 3; n >= 0; --n) s.cells.push_back({ i ? Cols - 1 - n : n, y });
}

bool Arena::blocked(const QPoint &c) const {
    if (c.x() < 0 || c.x() >= Cols || c.y() < 0 || c.y() >= Rows) return true;
    for (int i = 0; i < players; ++i) if (snake[i].dead <= 0 && snake[i].cells.contains(c)) return true;
    return false;
}

void Arena::addFood() {
    for (int tries = 0; tries < 60; ++tries) {
        const QPoint c(int(rnd(1, Cols - 1.01)), int(rnd(1, Rows - 1.01)));
        if (blocked(c) || food.contains(c)) continue;
        food.push_back(c);
        return;
    }
}

void Arena::stepSnake(const Keys k[2]) {
    for (int i = 0; i < players; ++i) {
        const std::pair<bool Keys::*, QPoint> map[] = { { &Keys::left, { -1, 0 } }, { &Keys::right, { 1, 0 } }, { &Keys::up, { 0, -1 } }, { &Keys::down, { 0, 1 } } };
        for (const auto &[m, d] : map) if (pressed(k, i, m) && m_turns[i].size() < 2) m_turns[i].push_back(d);
        if (snake[i].dead > 0 && (snake[i].dead -= Dt) <= 0) spawnSnake(i);
    }
    if ((m_tick += Dt) < std::max(0.08, kSnakeTick - time * 0.0003)) return;
    m_tick = 0;
    QPoint head[2];
    bool on[2] = {}, crash[2] = {};
    for (int i = 0; i < players; ++i) {
        Snake &s = snake[i];
        if (s.dead > 0) continue;
        on[i] = true;
        while (!m_turns[i].isEmpty()) {
            const QPoint d = m_turns[i].takeFirst();
            if (d != s.dir && d != -s.dir) { s.dir = d; break; }      // 不能直接回頭
        }
        head[i] = s.cells.first() + s.dir;
        if (food.contains(head[i])) m_grow[i] += 1;
        if (m_grow[i] > 0) --m_grow[i]; else s.cells.removeLast();     // 尾巴先離開，跟著尾巴走不會撞到
    }
    for (int i = 0; i < players; ++i) if (on[i]) crash[i] = blocked(head[i]);
    if (on[0] && on[1] && head[0] == head[1]) crash[0] = crash[1] = true;
    for (int i = 0; i < players; ++i) {
        if (!on[i]) continue;
        const QPointF at((snake[i].cells.isEmpty() ? head[i] : snake[i].cells.first()) * Cell + QPoint(Cell / 2, Top + Cell / 2));
        if (crash[i]) {
            snake[i].dead = 1.2;
            combo[i] = 0;
            say(QStringLiteral("撞到了"), at, false);
            if (players == 2 && !crash[1 - i]) { score[1 - i] += 3; say(QStringLiteral("對手撞到 +3"), QPointF(at.x(), at.y() - 44), true, true); }
            continue;
        }
        snake[i].cells.push_front(head[i]);
        if (food.removeOne(head[i])) {
            ++score[i];
            ++combo[i];
            if (players == 1 && combo[0] % 10 == 0) { score[0] += 3; say(QStringLiteral("連吃 %1 顆 +4").arg(combo[0]), at, true, true); }
            else say(QStringLiteral("+1"), at);
            addFood();
        }
    }
}

// ───────────── 搶金幣 ─────────────
const QVector<Arena::Plat> &Arena::plats() {
    static const QVector<Plat> p{ { 0, W, Floor }, { 150, 430, 470 }, { 850, 1130, 470 }, { 470, 810, 340 }, { 110, 350, 215 }, { 930, 1170, 215 } };
    return p;
}

void Arena::addCoin() {
    const Plat &p = plats().at(int(rnd(0, 5.99)));
    for (int tries = 0; tries < 12; ++tries) {
        const QPointF at(rnd(p.x0 + 30, p.x1 - 30), p.y - 22);
        bool ok = true;
        for (const Item &i : items) ok = ok && std::hypot(i.pos.x() - at.x(), i.pos.y() - at.y()) > 60;
        for (int i = 0; i < players; ++i) ok = ok && std::hypot(body[i].pos.x() - at.x(), body[i].pos.y() - at.y()) > 110;      // 不要直接長在人身上
        if (!ok) continue;
        items.push_back({ at, p.y < 300 && rnd(0, 1) < 0.35 ? 1 : 0, 0, 0 });      // 寶石只在最高的平台
        return;
    }
}

void Arena::stepCoins(const Keys k[2]) {
    for (int i = 0; i < players; ++i) {
        Body &b = body[i];
        const int dir = b.stun > 0 ? 0 : int(k[i].right) - int(k[i].left);
        if (dir) b.face = dir;
        b.vel.setX(dir * kRun);
        b.pos.setX(std::clamp(b.pos.x() + b.vel.x() * Dt, 30.0, W - 30));
        auto under = [&](double foot) {                           // 腳下是哪個平台
            for (int n = 0; n < plats().size(); ++n) { const Plat &p = plats()[n]; if (std::abs(p.y - foot) < 1 && b.pos.x() > p.x0 - 14 && b.pos.x() < p.x1 + 14) return n; }
            return -1;
        };
        if (!b.air) {
            const int on = under(b.pos.y() + PetH);
            if (on < 0) { b.air = true; b.vel.setY(0); m_through[i] = -1; }
            else if (b.stun <= 0 && pressed(k, i, &Keys::up)) { b.vel.setY(-kJump); b.air = true; m_through[i] = -1; }
            else if (b.stun <= 0 && pressed(k, i, &Keys::down) && on > 0) { b.vel.setY(120); b.air = true; m_through[i] = on; }      // 往下穿過平台
        } else if (b.stun <= 0 && pressed(k, i, &Keys::down)) b.vel.setY(std::max(b.vel.y(), 820.0));      // 空中下踩
        if (b.air) {
            const double foot = b.pos.y() + PetH;
            b.vel.ry() += kG * Dt;
            b.pos.ry() += b.vel.y() * Dt;
            if (b.vel.y() > 0) for (int n = 0; n < plats().size(); ++n) {
                const Plat &p = plats()[n];
                if (n == m_through[i] || foot > p.y + 0.5 || b.pos.y() + PetH < p.y || b.pos.x() <= p.x0 - 14 || b.pos.x() >= p.x1 + 14) continue;
                b.pos.setY(p.y - PetH);
                b.vel.setY(0);
                b.air = false;
                break;
            }
        }
    }
    auto drop = [&](int i, int n) {                               // 掉金幣：散在旁邊，誰都可以撿
        n = std::min(n, score[i]);
        score[i] -= n;
        for (int c = 0; c < n && items.size() < 24; ++c)
            items.push_back({ { std::clamp(body[i].pos.x() + (c - (n - 1) / 2.0) * 64, 30.0, W - 30), body[i].pos.y() - 60 }, 0, -300 - 60.0 * c, 0.5 });
        return n;
    };
    const int first = turn();
    if (players == 2) for (int q = 0; q < 2; ++q) {
        const int i = q ^ first;
        const Body &a = body[i];
        Body &o = body[1 - i];
        if (!a.air || a.vel.y() < 150 || o.safe > 0 || std::abs(a.pos.x() - o.pos.x()) > 44) continue;
        const double gap = o.pos.y() - a.pos.y();
        if (gap < 22 || gap > 62) continue;
        o.stun = 0.6;
        o.safe = 1.6;
        body[i].vel.setY(-560);
        const int n = drop(1 - i, 3);
        say(n ? QStringLiteral("踩到，掉了 %1 枚").arg(n) : QStringLiteral("踩到"), o.pos + QPointF(0, -40), true, true);
    }
    for (int n = items.size() - 1; n >= 0; --n) {
        Item &c = items[n];
        c.wait -= Dt;
        if (c.vy != 0 || c.kind == 2) {
            const double foot = c.pos.y() + 22;
            c.vy += (c.kind == 2 ? 500 : kG) * Dt;
            c.pos.ry() += c.vy * Dt;
            if (c.vy > 0) for (const Plat &p : plats()) if (foot <= p.y + 0.5 && c.pos.y() + 22 >= p.y && c.pos.x() > p.x0 && c.pos.x() < p.x1) { c.pos.setY(p.y - 22); c.vy = 0; break; }
            if (c.kind == 2 && c.vy == 0) { say(QStringLiteral("砰"), c.pos, false); items.remove(n); continue; }
        }
        for (int q = 0; q < players; ++q) {
            const int i = players == 2 ? q ^ first : 0;
            Body &b = body[i];
            if (c.wait > 0 || std::abs(c.pos.x() - b.pos.x()) > 44 || std::abs(c.pos.y() - b.pos.y()) > 48) continue;
            if (c.kind == 2) {
                if (b.safe <= 0) { b.stun = 0.8; b.safe = 1.8; const int lost = std::min(2, score[i]); score[i] -= lost; combo[i] = 0; say(lost ? QStringLiteral("被炸到 -%1").arg(lost) : QStringLiteral("被炸到"), b.pos + QPointF(0, -30), false); }
            } else {
                const int v = c.kind ? 5 : 1;
                score[i] += v;
                ++combo[i];
                say(QStringLiteral("+%1").arg(v), c.pos, true, v > 1);
            }
            items.remove(n);
            break;
        }
    }
    int coins = 0;
    for (const Item &c : items) coins += c.kind != 2;
    if ((m_spawn += Dt) > 0.7) { m_spawn = 0; if (coins < 8) addCoin(); }
    if ((m_bomb -= Dt) <= 0) {
        m_bomb = rnd(1.8, 3.2);
        const Body &b = body[players == 2 && rnd(0, 1) > 0.5 ? 1 : 0];
        items.push_back({ { std::clamp(b.pos.x() + rnd(-160, 160), 40.0, W - 40), 30 }, 2, 60, 0 });
    }
}

// ───────────── 跟節拍 ─────────────
void Arena::stepRhythm(const Keys k[2]) {
    while (m_nextNote < time + 3) {                               // 越後面越密
        const double beat = 60.0 / 112, p = rnd(0, 1), hard = std::min(1.0, time / 45);
        const int lane = int(rnd(0, 3.99));
        notes.push_back({ m_nextNote, lane });
        if (p < 0.06 + 0.12 * hard) notes.push_back({ m_nextNote, (lane + 1 + int(rnd(0, 2.99))) % 4 });      // 兩個一起按
        m_nextNote += rnd(0, 1) < 0.12 + 0.38 * hard ? beat / 2 : beat;
    }
    bool Keys::*const lanes[] = { &Keys::left, &Keys::down, &Keys::up, &Keys::right };
    for (int i = 0; i < players; ++i) {
        fog[i] = std::max(0.0, fog[i] - Dt);
        const double cx = players == 1 ? W / 2 : i ? W - 320 : 320;
        for (int l = 0; l < 4; ++l) {
            if (!pressed(k, i, lanes[l])) continue;
            int best = -1;
            for (int n = 0; n < notes.size(); ++n)
                if (notes[n].lane == l && !notes[n].hit[i] && std::abs(notes[n].t - time) <= kWindow && (best < 0 || notes[n].t < notes[best].t)) best = n;
            const QPointF at(cx + (l - 1.5) * 70, HitY - 40);
            if (best < 0) { combo[i] = 0; continue; }             // 沒有音符還按：連擊中斷
            const bool perfect = std::abs(notes[best].t - time) <= kPerfect;
            notes[best].hit[i] = perfect ? 1 : 2;
            ++combo[i];
            const int pts = (perfect ? 3 : 2) + (combo[i] >= 10 ? 1 : 0);
            score[i] += pts;
            say(perfect ? QStringLiteral("完美 +%1").arg(pts) : QStringLiteral("不錯 +%1").arg(pts), at);
            if (players == 2 && combo[i] % 12 == 0) {             // 連擊夠多：讓對手看不清楚
                fog[1 - i] = 3;
                say(QStringLiteral("連擊 %1，干擾對手").arg(combo[i]), { cx, 250 }, true, true);
            }
        }
        for (Note &n : notes) if (!n.hit[i] && time - n.t > kWindow) { n.hit[i] = 3; combo[i] = 0; say(QStringLiteral("漏掉"), { cx + (n.lane - 1.5) * 70, HitY + 24 }, false); }
    }
    while (!notes.isEmpty() && time - notes.first().t > 0.5) notes.removeFirst();
}

// ───────────── 障礙賽跑 ─────────────
void Arena::stepRun(const Keys k[2]) {
    while (m_nextHurdle < std::max(dist[0], dist[1]) + 2600) {
        const double p = rnd(0, 1);
        const int kind = p < 0.14 ? 2 : p < 0.6 ? 0 : 1;
        for (int i = 0; i < players; ++i) track[i].push_back({ m_nextHurdle, kind });
        m_nextHurdle += rnd(430, 760) + time * 2;
    }
    for (int i = 0; i < players; ++i) {
        Body &b = body[i];
        const bool sprint = k[i].right && stamina[i] > 0 && b.stun <= 0 && !m_low[i], brake = k[i].left && b.stun <= 0;
        stamina[i] = std::clamp(stamina[i] + (sprint ? -Dt / 2.2 : Dt / 5), 0.0, 1.0);
        if (stamina[i] <= 0) m_low[i] = true;                     // 體力用完要放開再按
        if (!k[i].right) m_low[i] = false;
        const double v = (430 + time * 2) * (b.stun > 0 ? 0.35 : sprint ? 1.35 : brake ? 0.65 : 1);
        b.vel.setX(v);
        dist[i] += v * Dt;
        if (!b.air && pressed(k, i, &Keys::up)) { b.vel.setY(-kRunJump); b.air = true; }
        if (b.air) {
            if (k[i].down) b.vel.setY(std::max(b.vel.y(), 700.0));
            b.vel.ry() += kRunG * Dt;
            b.pos.ry() += b.vel.y() * Dt;
            if (b.pos.y() >= Floor - PetH) { b.pos.setY(Floor - PetH); b.vel.setY(0); b.air = false; }
        }
        b.duck = !b.air && k[i].down;
        const double up = Floor - PetH - b.pos.y();
        const QPointF at(300, b.pos.y() - 30 - (players == 2 && i == 0 ? 270 : 0));
        for (Hurdle &h : track[i]) {
            if (h.done || std::abs(h.x - dist[i]) > 34) continue;
            if (h.kind == 2) {
                if (up < 40) continue;
                h.done = true;
                stamina[i] = 1;
                if (players == 1) { say(QStringLiteral("體力全滿"), at); continue; }
                double x = dist[1 - i] + 800;                     // 在對手前面多放一個欄架，但要留得出起跳的距離
                for (int tries = 0; tries < 20; ++tries, x += 60) {
                    bool ok = true;
                    for (const Hurdle &o : track[1 - i]) ok = ok && std::abs(o.x - x) > 300;
                    if (!ok) continue;
                    track[1 - i].push_back({ x, 0 });
                    break;
                }
                say(QStringLiteral("對手前面多一個欄架"), at, true, true);
            } else if (b.safe <= 0 && (h.kind ? !b.duck : up < 46)) {
                h.done = true;
                b.stun = 0.9;
                b.safe = 1.0;
                combo[i] = 0;
                say(QStringLiteral("絆到了"), at, false);
            } else if (b.safe <= 0 && h.x < dist[i] - 24) {
                h.done = true;
                ++combo[i];
                if (combo[i] % 10 == 0) say(QStringLiteral("連過 %1 個").arg(combo[i]), at);
            }
        }
        track[i].erase(std::remove_if(track[i].begin(), track[i].end(), [&](const Hurdle &h) { return h.x < dist[i] - 420; }), track[i].end());
        score[i] = int(dist[i] / Meter);
    }
}

// ───────────── 疊方塊 ─────────────
QVector<QPoint> Arena::blockCells(int kind, int rot) {
    static const QVector<QPoint> base[7] = {
        { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } }, { { 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 1 } }, { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } },
        { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 } }, { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 } }, { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }, { { 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } } };
    kind = std::clamp(kind, 0, 6);
    QVector<QPoint> c = base[kind];
    if (kind == 1) return c;                                      // 正方形轉了也一樣
    const int n = kind == 0 ? 4 : 3;
    for (int r = 0; r < (rot & 3); ++r) for (QPoint &p : c) p = { n - 1 - p.y(), p.x() };
    return c;
}

int Arena::bag(int index) {                                       // 兩個人拿到一樣的順序；每七個一輪，不會一直缺某一種
    while (m_bag.size() <= index) {
        QVector<int> b{ 0, 1, 2, 3, 4, 5, 6 };
        for (int i = 6; i > 0; --i) std::swap(b[i], b[int(rnd(0, i + 0.99))]);
        m_bag += b;
    }
    return m_bag[index];
}

bool Arena::fits(const Board &b, int kind, int rot, int x, int y) const {
    for (const QPoint &p : blockCells(kind, rot)) {
        const int cx = x + p.x(), cy = y + p.y();
        if (cx < 0 || cx >= BW || cy >= BH || (cy >= 0 && b.cell[cy * BW + cx])) return false;
    }
    return true;
}

void Arena::spawnBlock(int i) {
    Board &b = board[i];
    b.kind = b.next;
    b.next = bag(++m_index[i]);
    b.rot = 0;
    b.x = 3;
    b.y = 0;
    m_fall[i] = m_ground[i] = 0;
    m_dropReady[i] = false;                                       // 要放開 ↓ 再按，下一塊才會快速落下
    if (fits(b, b.kind, 0, 3, 0)) return;
    b.cell.fill(0);
    b.garbage = 0;
    combo[i] = 0;
    const QPointF at(players == 1 ? W / 2 : i ? W - 330 : 330, 240);
    say(QStringLiteral("疊到頂了，清空重來"), at, false);
    if (players == 2) { score[1 - i] += 5; say(QStringLiteral("對手疊到頂 +5"), { i ? 330 : W - 330, 240 }, true, true); }
    else score[0] = std::max(0, score[0] - 5);
}

void Arena::lockBlock(int i) {
    Board &b = board[i];
    for (const QPoint &p : blockCells(b.kind, b.rot)) {
        const int cx = b.x + p.x(), cy = b.y + p.y();
        if (cy >= 0) b.cell[cy * BW + cx] = quint8(b.kind + 1);
    }
    int rows = 0;
    for (int y = BH - 1; y >= 0; --y) {
        bool full = true;
        for (int x = 0; x < BW; ++x) full = full && b.cell[y * BW + x];
        if (!full) continue;
        b.cell.remove(y * BW, BW);
        b.cell.insert(0, BW, 0);
        ++rows;
        ++y;
    }
    if (rows) {
        static const int pts[] = { 0, 1, 3, 5, 8 }, send[] = { 0, 0, 1, 2, 4 };
        score[i] += pts[rows];
        ++combo[i];
        int out = send[rows];
        const int cancel = std::min(out, b.garbage);              // 先抵銷要送來給自己的
        b.garbage -= cancel;
        out -= cancel;
        if (players == 2) board[1 - i].garbage = std::min(8, board[1 - i].garbage + out);
        const QPointF at(players == 1 ? W / 2 : i ? W - 330 : 330, Top + b.y * BCell);
        say(QStringLiteral("消 %1 行 +%2").arg(rows).arg(pts[rows]), at, true, rows > 1);
    } else {
        combo[i] = 0;
        const int hole = int(rnd(0, BW - 0.01));
        for (; b.garbage > 0; --b.garbage) {                      // 對手送來的，從底下長出來，都有同一個洞
            b.cell.remove(0, BW);
            for (int x = 0; x < BW; ++x) b.cell.push_back(x == hole ? 0 : 8);
        }
    }
    spawnBlock(i);
}

void Arena::stepBlocks(const Keys k[2]) {
    for (int i = 0; i < players; ++i) {
        Board &b = board[i];
        const int dir = int(k[i].right) - int(k[i].left);
        auto shift = [&](int d) { if (fits(b, b.kind, b.rot, b.x + d, b.y)) { b.x += d; m_ground[i] = 0; } };
        if (pressed(k, i, &Keys::left) || pressed(k, i, &Keys::right)) { m_das[i] = 0; shift(pressed(k, i, &Keys::right) ? 1 : -1); }
        else if (dir && (m_das[i] += Dt) > 0.18) { m_das[i] -= 0.045; shift(dir); }
        if (pressed(k, i, &Keys::up)) {
            const int r = (b.rot + 1) & 3;
            for (const QPoint &o : { QPoint(0, 0), QPoint(-1, 0), QPoint(1, 0), QPoint(0, -1), QPoint(-2, 0), QPoint(2, 0), QPoint(0, -2) })
                if (fits(b, b.kind, r, b.x + o.x(), b.y + o.y())) { b.rot = r; b.x += o.x(); b.y += o.y(); break; }      // 靠牆時往旁邊讓一格
        }
        if (!k[i].down) m_dropReady[i] = true;
        const bool fast = k[i].down && m_dropReady[i];
        if (fits(b, b.kind, b.rot, b.x, b.y + 1)) {
            m_ground[i] = 0;
            const double every = fast ? 0.018 : std::max(0.3, 0.7 - time * 0.005);
            if ((m_fall[i] += Dt) >= every) { ++b.y; m_fall[i] = fast ? m_fall[i] - every : 0; }
        } else if ((m_ground[i] += Dt) > (fast ? 0.05 : 0.45)) lockBlock(i);
    }
}
