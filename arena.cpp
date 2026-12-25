#include "arena.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kG = 1500, kRad = 3.14159265358979 / 180;
constexpr double kRun = 440, kJump = 800;
constexpr double kNet = CourtSim::NetX, kNetTop = CourtSim::NetTop;
constexpr double kSnakeTick = 0.115;
constexpr double kWindow = 0.14, kGood = 0.095, kPerfect = 0.052;      // 跟節拍的判定
constexpr double kDash = 960, kDashT = 0.15;
constexpr double kDeckY = Arena::DeckY, kMid = CourtSim::W / 2;
constexpr double kRunG = 2200, kRunJump = 700;

double wave(double t) { t = std::fmod(t, 2.0); return t < 1 ? t : 2 - t; }      // 力道一秒到滿，再一秒降回來
}

int Arena::target(Sport s) {
    switch (s) {
    case Sport::Basket: return 15;
    case Sport::Soccer: return 7;
    case Sport::Badminton: return 7;
    case Sport::Snake: return 25;
    case Sport::Sumo: return 5;
    default: return 0;
    }
}

double Arena::duelSecs(Sport s) { return s == Sport::Rhythm || s == Sport::Paint ? 60 : 90; }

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
    case Sport::Rhythm: m_chart = chart(seed, secs); break;
    case Sport::Run: m_nextHurdle = 900; break;
    case Sport::Blocks: for (int i = 0; i < count; ++i) spawnBlock(i); break;
    case Sport::Sumo: sumoRound(); hold = 0; break;
    case Sport::Paint:
        tile = QVector<quint8>(Cols * Rows, 0);
        for (int i = 0; i < 2; ++i) {
            spot[i] = { i ? Cols - 4 : 3, Rows / 2 };
            body[i].pos = QPointF(spot[i]) * Cell + QPointF(Cell / 2.0, Top + Cell / 2.0);
        }
        m_spawn = 3;
        break;
    }
}

void Arena::step(const Keys given[2]) {
    events.clear();
    if (over) return;
    Keys k[2] = { given[0], given[1] };
    if (ghost()) k[1] = think(1, std::min(5, 1 + (sport == Sport::Sumo ? score[0] / 2 : 2)));      // 陪練的越打越強
    time += Dt;
    left -= Dt;
    for (Body &b : body) {
        b.stun = std::max(0.0, b.stun - Dt);
        b.safe = std::max(0.0, b.safe - Dt);
        b.swing = std::max(0.0, b.swing - Dt);
        b.dash = std::max(0.0, b.dash - Dt);
        b.cool = std::max(0.0, b.cool - Dt);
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
    case Sport::Sumo: stepSumo(k); break;
    case Sport::Paint: stepPaint(k); break;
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

// ───────────── 共用的手感 ─────────────
void Arena::steer(int i, const Keys k[2], double run, double lo, double hi, bool dash) {
    Body &b = body[i];
    const int dir = b.stun > 0 ? 0 : int(k[i].right) - int(k[i].left);
    const int tap = pressed(k, i, &Keys::right) ? 1 : pressed(k, i, &Keys::left) ? -1 : 0;
    if (tap) {
        if (dash && b.stun <= 0 && b.cool <= 0 && tap == m_tapDir[i] && time - m_tapT[i] < 0.25) {      // 同一個方向連點兩下
            b.dash = kDashT;
            b.cool = DashCool;
            m_dashDir[i] = tap;
            cue(Dash, b.pos);
        }
        m_tapDir[i] = tap;
        m_tapT[i] = time;
    }
    if (dir) b.face = dir;
    const double want = b.dash > 0 ? m_dashDir[i] * kDash : dir * run;
    const double most = (b.dash > 0 ? 24000 : std::abs(b.vel.x()) > run ? 5200 : b.air ? 3600 : 5200) * Dt;
    b.vel.rx() += std::clamp(want - b.vel.x(), -most, most);
    const double x = b.pos.x() + b.vel.x() * Dt;
    b.pos.setX(std::clamp(x, lo, hi));
    if (x < lo || x > hi) b.vel.setX(0);
}

bool Arena::wantsJump(int i, const Keys k[2]) {
    m_jumpT[i] = pressed(k, i, &Keys::up) ? 0.12 : m_jumpT[i] - Dt;
    if (m_jumpT[i] <= 0 || body[i].stun > 0) return false;
    m_jumpT[i] = 0;
    m_rise[i] = true;
    cue(Jump, body[i].pos);
    return true;
}

void Arena::leap(int i, const Keys &k) {
    Body &b = body[i];
    b.vel.ry() += kG * (b.vel.y() >= 0 ? 1.25 : m_rise[i] && !k.up ? 2.3 : 1) * Dt;
    b.pos.ry() += b.vel.y() * Dt;
}

void Arena::walk(int i, const Keys k[2], double run, double jump, double lo, double hi) {
    Body &b = body[i];
    steer(i, k, run, lo, hi);
    if (jump > 0) {
        if (b.air) m_jumpT[i] = pressed(k, i, &Keys::up) ? 0.12 : m_jumpT[i] - Dt;
        else if (wantsJump(i, k)) { b.vel.setY(-jump); b.air = true; }
    }
    if (b.air) {
        leap(i, k[i]);
        if (b.pos.y() >= Floor - PetH) { b.pos.setY(Floor - PetH); b.vel.setY(0); b.air = false; }
    }
}

// 圓球撞到一個點（籃框邊、球門柱）：推開並反彈
bool Arena::rebound(QPointF &p, QPointF &v, const QPointF &c, double r, double keep) {
    QPointF n = p - c;
    const double l = std::hypot(n.x(), n.y());
    if (l >= r || l < 0.01) return false;
    n /= l;
    p = c + n * r;
    const double in = v.x() * n.x() + v.y() * n.y();
    if (in < 0) v -= n * in * (1 + keep);
    return in < -60;
}

// ───────────── 籃球：撿球、運球、投籃；拿著球被碰到就換對方 ─────────────
void Arena::give(int who, bool restart) {
    owner = who;
    clock = press = 0;
    m_clean = false;
    m_shooter = -1;
    body[0].charge = body[1].charge = -1;
    ballV = {};
    body[who].safe = 1.2;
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

double Arena::sweet(int who) const {
    const int h = hoopOf(who), d = h ? 1 : -1;
    double best = -1, miss = 14;
    for (double c = 0.02; c <= 1; c += 0.01) {
        QPointF p = body[who].pos + QPointF(d * 20, -26), v = shotV(who, c);
        for (int i = 0; i < 160 && !(v.y() > 0 && p.y() > ringY); ++i) {
            v.ry() += kG * Dt;
            const QPointF old = p;
            p += v * Dt;
            if (v.y() <= 0 || p.y() < ringY || old.y() >= ringY) continue;
            const double e = std::abs(p.x() - ringX(h));
            if (e < miss) { miss = e; best = c; }
        }
    }
    return best;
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
    QString t = what;
    if (combo[who] >= 3) { ++score[who]; ++pts; t += QStringLiteral(" 手感火熱"); }      // 自己連進三球、中間沒投丟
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
        m_lag[i] -= Dt;
        walk(i, k, mine ? (b.charge >= 0 ? 200 : 415) : m_lag[i] > 0 ? 250 : kRun, kJump, 40, W - 40);
        if (!mine) {
            b.charge = -1;
            if (players == 2 && owner == 1 - i && pressed(k, i, &Keys::down) && m_lag[i] <= 0 && b.stun <= 0) {      // 伸手抄球：揮空會慢下來
                const QPointF d = body[owner].pos - b.pos;
                b.swing = 0.2;
                m_lag[i] = 0.55;
                if (std::abs(d.x()) < 88 && std::abs(d.y()) < 50 && body[owner].safe <= 0 && body[owner].dash <= 0) { press += 0.55; cue(Hit, ball); }
                else cue(Tick, b.pos);
            }
            continue;
        }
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
                const double best = sweet(i);
                m_clean = best > 0 && std::abs(b.charge - best) <= 0.035;      // 停在綠色區：一定準
                ball = b.pos + QPointF((h ? 1 : -1) * 20, -26);
                ballV = shotV(i, m_clean ? best : b.charge);
                if (m_clean) say(QStringLiteral("完美出手"), b.pos + QPointF(0, -44)); else cue(Hit, ball);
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
        const bool touch = b.safe <= 0 && b.dash <= 0 && body[o].stun <= 0 && std::abs(d.x()) < 54 && std::abs(d.y()) < 58;
        press = std::max(0.0, press + (touch ? Dt / 0.5 : -Dt / 0.8));
        if (press >= 1) {                                         // 被貼住太久：換對方的球
            const int was = owner;
            give(o, false);
            body[was].stun = 0.6;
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
    for (int h = 0; h < 2; ++h) {                                 // 籃框兩邊跟籃板會把球彈開；完美出手不會碰到
        const double in = h ? -1 : 1, board = ringX(h) - in * 64;
        for (int e : { -1, 1 }) if (!m_clean && rebound(ball, ballV, { ringX(h) + e * RingHalf, ringY }, BallR + 3, 0.5)) cue(Bounce, ball);
        if ((ball.x() - board) * in < BallR && (old.x() - board) * in >= BallR - 1 && ball.y() > ringY - 122 && ball.y() < ringY + 24) {
            ball.setX(board + in * BallR);
            if (ballV.x() * in < 0) { ballV.rx() *= -0.55; cue(Bounce, ball); }
        }
    }
    for (int h = 0; h < 2; ++h) {
        if (m_shooter < 0 || ballV.y() <= 0 || old.y() >= ringY || ball.y() < ringY || std::abs(ball.x() - ringX(h)) > RingHalf) continue;
        const int who = players == 1 ? 0 : 1 - h;
        const bool three = m_from >= Three && m_shooter == who;
        basketScored(who, three ? 3 : 2, three ? QStringLiteral("三分球") : QStringLiteral("進球"), { ringX(h), ringY });
        return;
    }
    if (ball.y() > Floor - BallR) {
        ball.setY(Floor - BallR);
        ballV.setY(ballV.y() > 130 ? -ballV.y() * 0.62 : 0);
        ballV.rx() *= 0.93;
        if (m_shooter >= 0) {
            combo[m_shooter] = 0;
            if (players == 1) say(QStringLiteral("沒進"), ball + QPointF(0, -30), false);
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
        if (players == 2 && m_shooter == 1 - i && m_touch > 0.1 && !body[i].air) continue;      // 剛出手的球要跳起來才攔得到
        if (body[i].stun > 0 || (i == m_shooter && m_touch > 0) || std::abs(d.x()) > 50 || d.y() < -66 || d.y() > 46) continue;
        const double l = std::hypot(d.x(), d.y());
        if (l < best) { best = l; who = i; }
    }
    if (who < 0) return;
    if (players == 2 && m_shooter == 1 - who) say(QStringLiteral("攔截"), ball, true);
    if (m_shooter >= 0) combo[m_shooter] = 0;
    give(who, false);
    body[who].safe = 0.5;
}

// ───────────── 足球：一對一，自己攻也自己守 ─────────────
void Arena::kickoff(int to) {
    for (int i = 0; i < 2; ++i) { const double keep = body[i].power; body[i] = Body(); body[i].power = keep; body[i].pos = { i ? W - 330 : 330, Floor - PetH }; body[i].face = dirOf(i); }
    fire = 0;
    ball = { W / 2 - (to < 0 ? 0 : dirOf(to) * 70), Floor - 330 };      // 失分的人離球近一點
    ballV = {};
    m_stuckT = 0;
    m_lag[0] = m_lag[1] = 0;
    hold = to < 0 ? 0 : 0.8;
}

void Arena::stepSoccer(const Keys k[2]) {
    if (hold > 0) { hold -= Dt; return; }
    for (int i = 0; i < 2; ++i) {
        walk(i, k, kRun, kJump, 44, W - 44);
        const double was = body[i].power;
        body[i].power = std::min(1.0, was + Dt / (score[1 - i] - score[i] >= 2 ? 9 : 14));      // 落後的人集得比較快
        if (was < 1 && body[i].power >= 1) say(QStringLiteral("必殺球好了"), body[i].pos + QPointF(0, -50), true);
        m_lag[i] -= Dt;
        if (pressed(k, i, &Keys::down) && m_lag[i] <= 0) { body[i].swing = 0.2; m_lag[i] = 0.4; m_low[i] = true; }
    }
    fire = std::max(0.0, fire - Dt);
    ballV.ry() += (fire > 0 ? 300 : 1150) * Dt;
    const QPointF old = ball;
    ball += ballV * Dt;
    const int first = turn();                                     // 同時碰到球時輪流優先，兩邊才公平
    for (int n = 0; n < 2; ++n) {
        const int i = n ^ first;
        Body &b = body[i];
        const int d = dirOf(i);
        QPointF v = ball - b.pos;
        if (b.swing > 0 && m_low[i] && v.x() * d > -34 && v.x() * d < 95 && std::abs(v.y()) < 66) {      // 踢球：往前平射、往後挑高、空中凌空抽射，不按是高吊
            const bool fwd = d > 0 ? k[i].right : k[i].left, back = d > 0 ? k[i].left : k[i].right;
            const double up = Floor - ball.y();
            if (b.air) ballV = { d * 980.0, up > 190 ? 60.0 : -170.0 };
            else if (fwd) ballV = { d * 880.0, -250 };
            else if (back) ballV = { d * 110.0, -860 };
            else ballV = { d * 560.0, -820 };
            m_low[i] = false;
            if (b.power >= 1 && (b.air || fwd)) {                 // 能量滿了：必殺球，擋的人會被撞開
                b.power = 0;
                fire = 0.9;
                m_shooter = i;
                ballV = { d * 1550.0, up > 190 ? 120.0 : -130.0 };
                say(QStringLiteral("必殺球"), ball, true, true);
            } else { b.power = std::min(1.0, b.power + 0.05); cue(b.air ? Smash : Hit, ball); }
            continue;
        }
        const double l = std::hypot(v.x(), v.y()), reach = 34 + BallR;
        if (l < reach && l > 0.01) {                              // 用身體頂球
            if (fire > 0 && m_shooter != i) {                     // 被必殺球打到：人飛出去，球慢下來
                b.stun = 0.6;
                b.vel = { ballV.x() * 0.4, -260 };
                b.air = true;
                m_rise[i] = false;
                ballV *= 0.62;
                fire = 0;
                say(QStringLiteral("擋下必殺球"), b.pos + QPointF(0, -40));
            }
            v /= l;
            ball = b.pos + v * reach;
            const QPointF rel = ballV - b.vel;
            const double n = rel.x() * v.x() + rel.y() * v.y();
            if (n < 0) { ballV -= v * n * 1.6; if (n < -160) cue(Bounce, ball); }
        }
    }
    if (ball.y() > Floor - BallR) {
        ball.setY(Floor - BallR);
        if (ballV.y() > 0) ballV.setY(ballV.y() > 130 ? -ballV.y() * 0.66 : 0);
        ballV.rx() *= 0.988;
    }
    if (ball.y() < BallR) { ball.setY(BallR); ballV.setY(std::abs(ballV.y()) * 0.6); }
    const double sp = std::hypot(ballV.x(), ballV.y());
    const double most = fire > 0 ? 1600 : 1300;
    if (sp > most) ballV *= most / sp;
    for (int g = 0; g < 2; ++g) {                                 // g＝哪一側的球門
        const int in = g ? 1 : -1;
        const double line = g ? W - GoalW : GoalW;
        if (rebound(ball, ballV, { line, Floor - GoalH }, BallR + 4, 0.6)) say(QStringLiteral("中柱"), ball + QPointF(0, -20), false);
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
    const int pts = rally >= LongRally ? 2 : 1;                   // 打得久，這一分比較值錢
    score[who] += pts;
    rally = 0;
    say(what + QStringLiteral(" +%1").arg(pts), ball + QPointF(0, -20), true, true);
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
        steer(i, k, !live && side == i ? 220 : kRun, i ? kNet + 45 : 40, i ? W - 40 : kNet - 45, live);
        b.face = dirOf(i);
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
            rally = 0;
            cue(Hit, ball);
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
            const bool sweet = dx < 30;                           // 球在正上方打到最扎實
            const QPointF from(flip(i, ball.x()), ball.y());
            QPointF v;
            m_smashed = m_low[i] && high && CourtSim::smashTo(from, f > 0 ? 1180 : f < 0 ? 800 : 1000, &v, sweet ? 1750 : 1420);
            if (m_smashed) {
                b.pos.setY(std::min(b.pos.y(), ball.y() + 55));
                b.vel = { 0, -120 };
                b.air = true;
                say(sweet ? QStringLiteral("重殺") : QStringLiteral("殺球"), ball);
                events.back().cue = Smash;
            } else if (m_low[i]) v = CourtSim::loft(from, f > 0 ? 1170 : f < 0 ? 830 : 1010, 32);
            else v = CourtSim::loft(from, f > 0 ? 1200 : f < 0 ? 730 : 980, 60);
            if (!m_smashed) cue(Hit, ball);
            if (++rally == LongRally) say(QStringLiteral("第 %1 拍，這分算 2 分").arg(rally), { W / 2, 250 }, true, true);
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
    s.boost = false;
    m_grow[i] = m_burn[i] = 0;
    m_held[i] = 0;
    m_grace[i] = false;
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
        if (blocked(c) || food.contains(c) || c == gold) continue;
        food.push_back(c);
        return;
    }
}

void Arena::stepSnake(const Keys k[2]) {
    for (int i = 0; i < players; ++i) {
        const std::pair<bool Keys::*, QPoint> map[] = { { &Keys::left, { -1, 0 } }, { &Keys::right, { 1, 0 } }, { &Keys::up, { 0, -1 } }, { &Keys::down, { 0, 1 } } };
        for (const auto &[m, d] : map) if (pressed(k, i, m) && m_turns[i].size() < 2) m_turns[i].push_back(d);
        Snake &s = snake[i];
        if (s.dead > 0) { if ((s.dead -= Dt) <= 0) spawnSnake(i); continue; }
        const bool ahead = s.dir.x() > 0 ? k[i].right : s.dir.x() < 0 ? k[i].left : s.dir.y() > 0 ? k[i].down : k[i].up;
        m_held[i] = ahead ? m_held[i] + Dt : 0;
        const bool was = s.boost;
        s.boost = m_held[i] > 0.2 && s.cells.size() > 5;          // 按住前進的方向：加速，但會慢慢變短
        if (s.boost && !was) cue(Dash, QPointF(s.cells.first() * Cell));
    }
    if (goldT > 0) { if ((goldT -= Dt) <= 0) gold = { -1, -1 }; }
    else if ((m_goldNext -= Dt) <= 0) {                           // 金蘋果：一次長三格、加三分，過一陣子就不見
        m_goldNext = rnd(9, 14);
        const int before = food.size();
        addFood();
        if (food.size() > before) { gold = food.takeLast(); goldT = 6; say(QStringLiteral("金蘋果"), gold * Cell + QPoint(Cell / 2, Top + Cell / 2)); }
    }
    if ((m_tick += Dt) < std::max(0.08, kSnakeTick - time * 0.0003) / 2) return;      // 一拍分兩半：加速的蛇每半拍走一格
    m_tick = 0;
    m_sub ^= 1;
    QPoint head[2];
    bool on[2] = {}, crash[2] = {};
    for (int i = 0; i < players; ++i) {
        Snake &s = snake[i];
        if (s.dead > 0 || (m_sub && !s.boost)) continue;
        on[i] = true;
        const int len = s.cells.size();
        while (!m_turns[i].isEmpty()) {
            const QPoint d = m_turns[i].takeFirst();
            if (d != s.dir && d != -s.dir) { s.dir = d; break; }      // 不能直接回頭
        }
        head[i] = s.cells.first() + s.dir;
        const bool tail = m_grow[i] <= 0 && s.cells.last() == head[i];
        if (!m_grace[i] && !tail && blocked(head[i])) { m_grace[i] = true; on[i] = false; continue; }      // 快撞到時多給一拍，還來得及轉彎
        m_grace[i] = false;
        if (food.contains(head[i])) m_grow[i] += 1;
        if (head[i] == gold) m_grow[i] += 3;
        if (s.boost && len > 5 && ++m_burn[i] >= 5) { m_burn[i] = 0; s.cells.removeLast(); }
        if (m_grow[i] > 0) --m_grow[i]; else s.cells.removeLast();     // 尾巴先離開，跟著尾巴走不會撞到
    }
    for (int i = 0; i < players; ++i) if (on[i]) crash[i] = blocked(head[i]);
    if (on[0] && on[1] && head[0] == head[1]) crash[0] = crash[1] = true;
    for (int i = 0; i < players; ++i) {
        if (!on[i]) continue;
        const QPointF at((snake[i].cells.isEmpty() ? head[i] : snake[i].cells.first()) * Cell + QPoint(Cell / 2, Top + Cell / 2));
        if (crash[i]) {
            snake[i].dead = 1.2;
            snake[i].boost = false;
            combo[i] = 0;
            if (players == 2) for (int n = 3; n < snake[i].cells.size() && food.size() < 9; n += 3)      // 身體變成蘋果，誰都可以吃
                if (const QPoint c = snake[i].cells[n]; !food.contains(c)) food.push_back(c);
            say(QStringLiteral("撞到了"), at, false);
            if (players == 2 && !crash[1 - i]) { score[1 - i] += 3; say(QStringLiteral("對手撞到 +3"), QPointF(at.x(), at.y() - 44), true, true); }
            continue;
        }
        snake[i].cells.push_front(head[i]);
        if (head[i] == gold) {
            score[i] += 3;
            gold = { -1, -1 };
            goldT = 0;
            say(QStringLiteral("金蘋果 +3"), at, true, true);
        }
        if (food.removeOne(head[i])) {
            ++score[i];
            ++combo[i];
            if (players == 1 && combo[0] % 10 == 0) { score[0] += 3; say(QStringLiteral("連吃 %1 顆 +4").arg(combo[0]), at, true, true); }
            else say(QStringLiteral("+1"), at);
            if (food.size() < 3) addFood();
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
        steer(i, k, kRun, 30, W - 30);
        b.power = std::max(0.0, b.power - Dt);
        auto under = [&](double foot) {                           // 腳下是哪個平台
            for (int n = 0; n < plats().size(); ++n) { const Plat &p = plats()[n]; if (std::abs(p.y - foot) < 1 && b.pos.x() > p.x0 - 14 && b.pos.x() < p.x1 + 14) return n; }
            return -1;
        };
        if (!b.air) {
            const int on = under(b.pos.y() + PetH);
            if (on < 0) { b.air = true; b.vel.setY(0); m_through[i] = -1; m_coyote[i] = 0.1; m_rise[i] = false; }
            else if (wantsJump(i, k)) { b.vel.setY(-kJump); b.air = true; m_through[i] = -1; m_coyote[i] = 0; }
            else if (b.stun <= 0 && pressed(k, i, &Keys::down) && on > 0) { b.vel.setY(120); b.air = true; m_through[i] = on; m_coyote[i] = 0; }      // 往下穿過平台
        } else if ((m_coyote[i] -= Dt) > 0 && b.stun <= 0 && pressed(k, i, &Keys::up)) {      // 剛走出邊緣還是跳得起來
            b.vel.setY(-kJump);
            m_rise[i] = true;
            m_coyote[i] = 0;
            cue(Jump, b.pos);
        } else if (b.stun <= 0 && pressed(k, i, &Keys::down)) b.vel.setY(std::max(b.vel.y(), 820.0));      // 空中下踩
        else m_jumpT[i] = pressed(k, i, &Keys::up) ? 0.12 : m_jumpT[i] - Dt;
        if (b.air) {
            const double foot = b.pos.y() + PetH;
            leap(i, k[i]);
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
        if (a.dash > 0 && a.stun <= 0 && o.safe <= 0 && std::abs(a.pos.x() - o.pos.x()) < 52 && std::abs(a.pos.y() - o.pos.y()) < 36) {      // 衝刺撞人
            o.stun = 0.35;
            o.safe = 1.2;
            o.vel.setX(m_dashDir[i] * 620);
            const int n = drop(1 - i, 1);
            say(n ? QStringLiteral("撞掉 1 枚") : QStringLiteral("撞開"), o.pos + QPointF(0, -40));
            continue;
        }
        if (!a.air || a.vel.y() < 150 || o.safe > 0 || std::abs(a.pos.x() - o.pos.x()) > 44) continue;
        const double gap = o.pos.y() - a.pos.y();
        if (gap < 22 || gap > 62) continue;
        o.stun = 0.6;
        o.safe = 1.6;
        body[i].vel.setY(-560);
        m_rise[i] = false;
        const int n = drop(1 - i, 3);
        say(n ? QStringLiteral("踩到，掉了 %1 枚").arg(n) : QStringLiteral("踩到"), o.pos + QPointF(0, -40), true, true);
    }
    for (int n = items.size() - 1; n >= 0; --n) {
        Item &c = items[n];
        c.wait -= Dt;
        if (c.kind < 2 && c.wait <= 0) for (int q = 0; q < players; ++q) {      // 磁鐵：附近的金幣自己飛過來
            const int i = players == 2 ? q ^ first : 0;
            const QPointF d = body[i].pos - c.pos;
            const double l = std::hypot(d.x(), d.y());
            if (body[i].power <= 0 || l > 230 || l < 1) continue;
            c.pos += d / l * 620 * Dt;
            c.vy = 1;
            break;
        }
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
            } else if (c.kind == 3) {
                b.power = 6;
                say(QStringLiteral("磁鐵，金幣自己飛過來"), b.pos + QPointF(0, -40), true, true);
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
    for (const Item &c : items) coins += c.kind < 2;
    if (!m_rain && left < 15 && !golden) { m_rain = true; say(QStringLiteral("最後 15 秒，金幣加倍"), { W / 2, 180 }, true, true); }
    if ((m_spawn += Dt) > (m_rain ? 0.28 : 0.7)) { m_spawn = 0; if (coins < (m_rain ? 15 : 8)) addCoin(); }
    if ((m_magnet -= Dt) <= 0) {
        m_magnet = rnd(14, 20);
        const int had = items.size();
        addCoin();
        if (items.size() > had) items.last().kind = 3;
    }
    if ((m_bomb -= Dt) <= 0) {
        m_bomb = rnd(1.8, 3.2);
        const Body &b = body[players == 2 && rnd(0, 1) > 0.5 ? 1 : 0];
        items.push_back({ { std::clamp(b.pos.x() + rnd(-160, 160), 40.0, W - 40), 30 }, 2, 60, 0 });
    }
}

// ───────────── 跟節拍 ─────────────
// 四小節一句，第三小節重複第一小節，聽得出旋律；越後面越密。x 單點、h 按住一拍半、2 兩個一起
QVector<Arena::Note> Arena::chart(quint32 seed, double secs) {
    static const char *const easy[] = { "x.x.x.x.", "x.x.x...", "x...x.x.", "x.x.h..." }, *const mid[] = { "x.xxx.x.", "x.x.xxx.", "xxx.h...", "x.x.x.2." }, *const hard[] = { "xxx.x.xx", "x.xxx.xx", "xxxxh...", "2.x.xxx." };
    quint32 x = seed ^ 0x2545f491u;
    auto pick = [&x](int n) { x = x * 1664525u + 1013904223u; return int((x >> 12) % quint32(n)); };
    struct Bar { const char *beat; int first, move; };
    QVector<Note> out;
    double t = Beat * 4;
    for (int phrase = 0; t < secs; ++phrase) {
        const int lv = std::min(2, phrase / 2);
        Bar bars[4];
        for (Bar &b : bars) b = { (lv == 0 || (lv == 1 && pick(3) == 0) ? easy : lv == 1 || pick(3) == 0 ? mid : hard)[pick(4)], pick(4), pick(4) };
        bars[2] = bars[0];
        for (const Bar &b : bars) {
            int n = 0;
            for (int i = 0; i < 8; ++i, t += Beat / 2) {
                if (b.beat[i] == '.') continue;
                static const int way[4][4] = { { 0, 1, 2, 3 }, { 3, 2, 1, 0 }, { 0, 3, 0, 3 }, { 0, 2, 1, 3 } };      // 上樓梯、下樓梯、左右、交錯
                const int lane = (b.first + way[b.move][n++ % 4]) % 4;
                if (t > secs - 1.2) return out;
                out.push_back({ t, lane, b.beat[i] == 'h' ? Beat * 1.5 : 0 });
                if (b.beat[i] == '2') out.push_back({ t, 3 - lane, 0 });
            }
        }
    }
    return out;
}

void Arena::stepRhythm(const Keys k[2]) {
    while (m_noteAt < m_chart.size() && m_chart[m_noteAt].t < time + 3) notes.push_back(m_chart[m_noteAt++]);
    bool Keys::*const lanes[] = { &Keys::left, &Keys::down, &Keys::up, &Keys::right };
    for (int i = 0; i < players; ++i) {
        fog[i] = std::max(0.0, fog[i] - Dt);
        const double cx = players == 1 ? W / 2 : i ? W - 320 : 320;
        const int bonus = combo[i] >= 30 ? 2 : combo[i] >= 10 ? 1 : 0;
        for (int l = 0; l < 4; ++l) {
            const QPointF at(cx + (l - 1.5) * 70, HitY - 40);
            if (grip[i][l] > 0) {                                 // 長音：按到底才算完成
                if (time >= grip[i][l] - 0.12) {
                    grip[i][l] = 0;
                    score[i] += 3 + bonus;
                    ++combo[i];
                    say(QStringLiteral("按好按滿 +%1").arg(3 + bonus), at);
                } else if (!(k[i].*lanes[l])) {
                    grip[i][l] = 0;
                    combo[i] = 0;
                    say(QStringLiteral("放太早"), at, false);
                }
                continue;
            }
            if (!pressed(k, i, lanes[l])) continue;
            int best = -1;
            for (int n = 0; n < notes.size(); ++n)
                if (notes[n].lane == l && !notes[n].hit[i] && std::abs(notes[n].t - time) <= kWindow && (best < 0 || notes[n].t < notes[best].t)) best = n;
            if (best < 0) { combo[i] = 0; cue(Tick, at); continue; }      // 沒有音符還按：連擊中斷
            const double off = notes[best].t - time;
            const int grade = std::abs(off) <= kPerfect ? 1 : std::abs(off) <= kGood ? 2 : 4;
            notes[best].hit[i] = grade;
            if (notes[best].dur > 0) grip[i][l] = notes[best].t + notes[best].dur;
            ++combo[i];
            const int pts = (grade == 1 ? 3 : grade == 2 ? 2 : 1) + bonus;
            score[i] += pts;
            say(grade == 1 ? QStringLiteral("完美 +%1").arg(pts) : grade == 2 ? QStringLiteral("很好 +%1").arg(pts) : off > 0 ? QStringLiteral("早了 +%1").arg(pts) : QStringLiteral("晚了 +%1").arg(pts), at, grade != 4);
            events.back().cue = Hit;
            if (players == 2 && combo[i] % 12 == 0) {             // 連擊夠多：讓對手看不清楚
                fog[1 - i] = 3;
                say(QStringLiteral("連擊 %1，干擾對手").arg(combo[i]), { cx, 250 }, true, true);
            }
        }
        for (Note &n : notes) if (!n.hit[i] && time - n.t > kWindow) { n.hit[i] = 3; combo[i] = 0; say(QStringLiteral("漏掉"), { cx + (n.lane - 1.5) * 70, HitY + 24 }, false); }
    }
    while (!notes.isEmpty() && time - notes.first().t - notes.first().dur > 0.5) notes.removeFirst();
}

// ───────────── 障礙賽跑 ─────────────
void Arena::stepRun(const Keys k[2]) {
    while (m_nextHurdle < std::max(dist[0], dist[1]) + 2600) {
        const double p = rnd(0, 1);
        const int kind = p < 0.13 ? 2 : p < 0.5 ? 0 : p < 0.86 ? 1 : 3;
        for (int i = 0; i < players; ++i) track[i].push_back({ m_nextHurdle, kind });
        if (kind == 0 && time > 12 && rnd(0, 1) < 0.35) {        // 後半會有連續兩個，中間剛好夠落地再跳
            m_nextHurdle += 400 + time * 2;
            for (int i = 0; i < players; ++i) track[i].push_back({ m_nextHurdle, 0 });
        }
        m_nextHurdle += rnd(430, 760) + time * 2;
    }
    for (int i = 0; i < players; ++i) {
        Body &b = body[i];
        const bool sprint = k[i].right && stamina[i] > 0 && b.stun <= 0 && !m_low[i], brake = k[i].left && b.stun <= 0;
        stamina[i] = std::clamp(stamina[i] + (sprint ? -Dt / 2.2 : Dt / 5), 0.0, 1.0);
        if (stamina[i] <= 0) m_low[i] = true;                     // 體力用完要放開再按
        if (!k[i].right) m_low[i] = false;
        const double v = (430 + time * 2) * (b.stun > 0 ? 0.35 : sprint ? 1.35 : brake ? 0.65 : 1) * (players == 2 && dist[1 - i] - dist[i] > 80 ? 1.03 : 1);      // 跟在後面風阻小一點
        b.vel.rx() += std::clamp(v - b.vel.x(), -2600 * Dt, 1500 * Dt);
        dist[i] += b.vel.x() * Dt;
        double ahead = 1e9;                                       // 前面最近的障礙還有多遠
        for (const Hurdle &h : track[i]) if (!h.done && h.kind != 2 && h.x - dist[i] > 0) ahead = std::min(ahead, h.x - dist[i]);
        if (b.air) m_jumpT[i] = pressed(k, i, &Keys::up) ? 0.12 : m_jumpT[i] - Dt;
        else if (wantsJump(i, k)) { b.vel.setY(-kRunJump); b.air = true; m_stepT[i] = ahead / b.vel.x(); }
        if (pressed(k, i, &Keys::down)) m_stepT[i] = ahead / b.vel.x();
        if (b.air) {
            if (k[i].down) b.vel.setY(std::max(b.vel.y(), 700.0));
            b.vel.ry() += kRunG * (b.vel.y() < 0 && !k[i].up && m_rise[i] ? 1.7 : 1) * Dt;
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
            } else if (b.safe <= 0 && (h.kind == 1 ? !b.duck : up < (h.kind == 3 ? 12 : 46))) {
                h.done = true;
                b.stun = h.kind == 3 ? 0.45 : 0.9;
                b.safe = b.stun + 0.1;
                combo[i] = 0;
                say(h.kind == 3 ? QStringLiteral("踩到水窪") : QStringLiteral("絆到了"), at, false);
            } else if (b.safe <= 0 && h.x < dist[i] - 24) {
                h.done = true;
                ++combo[i];
                if (m_stepT[i] < 0.25) {                          // 很靠近才跳或才蹲：動作漂亮，補體力
                    stamina[i] = std::min(1.0, stamina[i] + 0.22);
                    say(QStringLiteral("漂亮，體力回復"), at);
                } else if (combo[i] % 10 == 0) say(QStringLiteral("連過 %1 個").arg(combo[i]), at);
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

void Arena::spawnBlock(int i, int kind) {
    Board &b = board[i];
    b.swapped = kind >= 0;
    b.kind = kind >= 0 ? kind : bag(m_index[i]++);
    for (int n = 0; n < 3; ++n) b.next[n] = bag(m_index[i] + n);
    b.rot = 0;
    b.x = 3;
    b.y = 0;
    m_fall[i] = m_ground[i] = 0;
    m_resets[i] = 0;
    ++m_piece[i];
    m_dropReady[i] = false;                                       // 要放開 ↓ 再按，下一塊才會快速落下
    if (fits(b, b.kind, 0, 3, 0)) return;
    b.cell.fill(0);
    b.garbage = 0;
    b.chain = false;
    combo[i] = 0;
    const QPointF at(players == 1 ? W / 2 : i ? W - 330 : 330, 240);
    say(QStringLiteral("疊到頂了，清空重來"), at, false);
    if (players == 2) { score[1 - i] += 5; say(QStringLiteral("對手疊到頂 +5"), { i ? 330 : W - 330, 240 }, true, true); }
    else score[0] = std::max(0, score[0] - 5);
}

void Arena::swapBlock(int i) {                                    // 把現在這塊收起來，換出上次收的（或下一塊）
    Board &b = board[i];
    if (b.swapped) return;
    const int old = b.held;
    b.held = b.kind;
    if (old >= 0) spawnBlock(i, old); else { spawnBlock(i); b.swapped = true; }
    cue(Dash, { players == 1 ? W / 2 : i ? W - 330 : 330, 200 });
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
        const bool chain = rows == 4 && b.chain;                  // 連續兩次消四行
        b.chain = rows == 4;
        ++combo[i];
        const int extra = std::min(3, combo[i] / 2), got = pts[rows] + (combo[i] > 1 ? combo[i] - 1 : 0) + (chain ? 4 : 0);      // 一塊接一塊連著消，越來越多分
        score[i] += got;
        int out = send[rows] + extra + (chain ? 1 : 0);
        const int cancel = std::min(out, b.garbage);              // 先抵銷要送來給自己的
        b.garbage -= cancel;
        out -= cancel;
        if (players == 2) board[1 - i].garbage = std::min(8, board[1 - i].garbage + out);
        const QPointF at(players == 1 ? W / 2 : i ? W - 330 : 330, Top + b.y * BCell);
        say(chain ? QStringLiteral("連續四行 +%1").arg(got) : combo[i] > 1 ? QStringLiteral("連消 %1 次 +%2").arg(combo[i]).arg(got) : QStringLiteral("消 %1 行 +%2").arg(rows).arg(got), at, true, rows > 1);
    } else {
        cue(Tick, {});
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
        auto settle = [&] { if (m_resets[i] < 15) { ++m_resets[i]; m_ground[i] = 0; } };      // 落地後移動可以多撐一下，但不能一直拖
        auto shift = [&](int d) { if (fits(b, b.kind, b.rot, b.x + d, b.y)) { b.x += d; settle(); } };
        if (pressed(k, i, &Keys::left) || pressed(k, i, &Keys::right)) { m_das[i] = 0; shift(pressed(k, i, &Keys::right) ? 1 : -1); }
        else if (dir && (m_das[i] += Dt) > 0.18) { m_das[i] -= 0.045; shift(dir); }
        if (pressed(k, i, &Keys::up)) {
            const int r = (b.rot + 1) & 3;
            for (const QPoint &o : { QPoint(0, 0), QPoint(-1, 0), QPoint(1, 0), QPoint(0, -1), QPoint(-2, 0), QPoint(2, 0), QPoint(0, -2) })
                if (fits(b, b.kind, r, b.x + o.x(), b.y + o.y())) { b.rot = r; b.x += o.x(); b.y += o.y(); settle(); break; }      // 靠牆時往旁邊讓一格
        }
        if (pressed(k, i, &Keys::hold) && !b.swapped) { swapBlock(i); continue; }      // Shift：暫存
        if (pressed(k, i, &Keys::drop)) {                         // 空白鍵：直接落到底，馬上固定
            while (fits(b, b.kind, b.rot, b.x, b.y + 1)) ++b.y;
            cue(Bounce, {});
            lockBlock(i);
            continue;
        }
        if (!k[i].down) m_dropReady[i] = true;
        const bool fast = k[i].down && m_dropReady[i];
        if (fits(b, b.kind, b.rot, b.x, b.y + 1)) {
            const double every = fast ? 0.04 : std::max(0.3, 0.7 - time * 0.005);
            if ((m_fall[i] += Dt) >= every) { ++b.y; m_ground[i] = 0; m_fall[i] = fast ? m_fall[i] - every : 0; }
        } else if ((m_ground[i] += Dt) > 0.45) lockBlock(i);
    }
}

// ───────────── 推擠相撲：把對方推下擂台 ─────────────
void Arena::sumoRound() {
    for (int i = 0; i < 2; ++i) {
        body[i] = Body();
        body[i].pos = { kMid + (i ? 210 : -210), kDeckY - PetH };
        body[i].face = dirOf(i);
        m_chargeT[i] = 0;
    }
    deck = DeckHalf;
    m_round = 0;
    m_lastHit = -1;
    hold = 0.9;
}

void Arena::stepSumo(const Keys k[2]) {
    if (hold > 0) { hold -= Dt; return; }
    if ((m_round += Dt) > 5) deck = std::max(120.0, deck - 15 * Dt);      // 擂台會慢慢變小，不會一直僵持
    for (int i = 0; i < 2; ++i) {
        Body &b = body[i];
        const int dir = b.stun > 0 ? 0 : int(k[i].right) - int(k[i].left);
        const bool lunge = b.swing > 0;
        if (dir && !lunge) b.face = dir;
        if (pressed(k, i, &Keys::down) && !b.air && b.stun <= 0 && !lunge) { b.charge = 0; m_chargeT[i] = 0; }
        if (b.stun > 0 || b.air) b.charge = -1;
        if (b.charge >= 0) {
            m_chargeT[i] += Dt;
            b.charge = std::min(1.0, m_chargeT[i] / 0.65);
            if (!k[i].down) {                                     // 放開：衝撞
                b.vel.setX(b.face * (480 + 560 * b.charge));
                b.power = b.charge;
                b.swing = 0.26;
                b.charge = -1;
                cue(Dash, b.pos);
            }
        }
        if (b.swing <= 0) {                                       // 地板有點滑：被推了要自己煞住
            const double want = dir * (b.charge >= 0 ? 90.0 : 350.0), most = (b.stun > 0 ? 700 : b.air ? 1300 : dir ? 2600 : 2000) * Dt;
            b.vel.rx() += std::clamp(want - b.vel.x(), -most, most);
        }
        if (b.air) m_jumpT[i] = pressed(k, i, &Keys::up) ? 0.12 : m_jumpT[i] - Dt;
        else if (b.charge < 0 && wantsJump(i, k)) { b.vel.setY(-640); b.air = true; }
        b.pos.setX(std::clamp(b.pos.x() + b.vel.x() * Dt, 40.0, W - 40));
        const double foot = b.pos.y() + PetH;
        const bool over = std::abs(b.pos.x() - kMid) < deck + 12;
        if (!b.air && !over) { b.air = true; m_rise[i] = false; b.vel.setY(0); }
        if (b.air) {
            leap(i, k[i]);
            if (b.vel.y() > 0 && over && foot <= kDeckY + 1 && b.pos.y() + PetH >= kDeckY) { b.pos.setY(kDeckY - PetH); b.vel.setY(0); b.air = false; }
        }
    }
    const QPointF d = body[1].pos - body[0].pos;
    if (std::abs(d.x()) < 52 && std::abs(d.y()) < 54) {
        const int first = turn();
        bool done = false;
        for (int n = 0; n < 2 && !done; ++n) {
            const int i = n ^ first;
            Body &a = body[i], &o = body[1 - i];
            const int s = o.pos.x() > a.pos.x() ? 1 : -1;
            if (o.safe > 0) continue;
            if (a.air && a.vel.y() > 120 && o.pos.y() - a.pos.y() > 24) {      // 踩頭：對方暈一下
                a.vel.setY(-520);
                m_rise[i] = false;
                o.stun = 0.55;
                o.safe = 0.5;
                say(QStringLiteral("踩到"), o.pos + QPointF(0, -40));
                m_lastHit = i;
                done = true;
            } else if (a.swing > 0 && a.face == s) {
                const double hit = std::abs(a.vel.x());
                done = true;
                m_lastHit = i;
                if (o.charge >= 0 && m_chargeT[1 - i] < 0.24 && o.face == -s) {      // 剛好在被撞前按下：擋回去
                    a.vel = { -s * 860.0, -260 };
                    a.air = true;
                    m_rise[i] = false;
                    a.stun = 0.5;
                    a.swing = 0;
                    a.safe = 0.3;
                    o.charge = -1;
                    m_lastHit = 1 - i;
                    say(QStringLiteral("漂亮擋下"), o.pos + QPointF(0, -44), true, true);
                } else if (o.swing > 0 && o.face == -s) {          // 對撞：蓄力多的贏
                    const double mine = hit, his = std::abs(o.vel.x());
                    a.vel = { -s * his * 0.75, -160 };
                    o.vel = { s * mine * 0.75, -160 };
                    a.air = o.air = true;
                    m_rise[0] = m_rise[1] = false;
                    a.swing = o.swing = 0;
                    a.stun = o.stun = 0.2;
                    a.safe = o.safe = 0.25;
                    m_lastHit = mine > his ? i : 1 - i;
                    say(QStringLiteral("對撞"), (a.pos + o.pos) / 2 + QPointF(0, -40), true, true);
                } else {
                    const bool braced = o.charge >= 0;            // 蹲著蓄力比較穩
                    o.vel = { s * hit * (braced ? 0.7 : 1.05), braced ? 0.0 : -230.0 };
                    if (!braced) { o.air = true; m_rise[1 - i] = false; }
                    o.stun = braced ? 0.15 : 0.32;
                    o.safe = 0.3;
                    o.charge = -1;
                    a.vel.setX(s * 90);
                    a.swing = 0;
                    cue(Smash, o.pos);
                }
            }
        }
        const int s = d.x() >= 0 ? 1 : -1;
        if (!done) {                                              // 只是靠在一起：互相推
            const double push = (body[0].vel.x() + body[1].vel.x()) / 2;
            body[0].vel.setX(push - s * 40);
            body[1].vel.setX(push + s * 40);
        }
        const double gap = (52 - std::abs(d.x())) / 2;
        body[0].pos.rx() -= s * gap;
        body[1].pos.rx() += s * gap;
    }
    for (int n = 0; n < 2; ++n) {
        const int i = n ^ turn();
        if (body[i].pos.y() < Floor - 45) continue;
        const int who = 1 - i;
        if (players == 2 || i == 0 || m_lastHit == 0) {
            ++score[who];
            say(m_lastHit == who ? QStringLiteral("推下去了 +1") : QStringLiteral("自己掉下去，對方 +1"), { std::clamp(body[i].pos.x(), 200.0, W - 200), Floor - 90 }, players == 2 || who == 0, true);
        }
        sumoRound();
        return;
    }
}

// ───────────── 塗地盤：走過的地方變成自己的顏色 ─────────────
void Arena::recount() {
    int n[3] = {};
    for (quint8 t : tile) ++n[t];
    score[0] = n[1];
    score[1] = n[2];
}

void Arena::paintCell(int i, const QPoint &c) {
    const quint8 mine = quint8(i + 1);
    auto at = [](const QPoint &p) { return p.y() * Cols + p.x(); };
    auto inside = [](const QPoint &p) { return p.x() >= 0 && p.x() < Cols && p.y() >= 0 && p.y() < Rows; };
    if (tile[at(c)] == mine) return;
    tile[at(c)] = mine;
    static const QPoint way[] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (const QPoint &w : way) {                                 // 圍起來的小區域（最多 24 格）整塊變成自己的
        const QPoint from = c + w;
        if (!inside(from) || tile[at(from)] == mine) continue;
        QVector<QPoint> area{ from };
        bool closed = true;
        for (int n = 0; n < area.size() && closed; ++n) {
            if (area[n] == spot[1 - i]) closed = false;            // 對方站在裡面就圍不起來
            for (const QPoint &v : way) {
                const QPoint q = area[n] + v;
                if (inside(q) && tile[at(q)] != mine && !area.contains(q)) area.push_back(q);
            }
            if (area.size() > 24) closed = false;
        }
        if (!closed) continue;
        for (const QPoint &q : area) tile[at(q)] = mine;
        if (area.size() >= 3) say(QStringLiteral("圍地 +%1").arg(area.size()), QPointF(from * Cell + QPoint(Cell / 2, Top)), true, area.size() >= 8);
    }
}

void Arena::stepPaint(const Keys k[2]) {
    const int first = turn();
    for (int n = 0; n < 2; ++n) {
        const int i = n ^ first;
        Body &b = body[i];
        const std::pair<bool Keys::*, QPoint> map[] = { { &Keys::left, { -1, 0 } }, { &Keys::right, { 1, 0 } }, { &Keys::up, { 0, -1 } }, { &Keys::down, { 0, 1 } } };
        QPoint &want = snake[i].dir;                              // 最後按的方向優先；放開就停
        bool still = false;
        for (const auto &[m, d] : map) if (k[i].*m && d == want) still = true;
        if (!still) { want = {}; for (const auto &[m, d] : map) if (k[i].*m) want = d; }
        for (const auto &[m, d] : map) if (pressed(k, i, m)) want = d;
        const QPointF centre = QPointF(spot[i]) * Cell + QPointF(Cell / 2.0, Top + Cell / 2.0);
        const double pace = m_stepT[i] > 0 ? Cell / m_stepT[i] : 400;
        const QPointF d = centre - b.pos;
        const double l = std::hypot(d.x(), d.y()), go = pace * Dt;
        if (l > go) { b.vel = d / l * pace; b.pos += b.vel * Dt; if (l > go * 2) continue; }
        else { b.pos = centre; b.vel = {}; }
        if (want.isNull() || b.stun > 0) continue;
        const QPoint next = spot[i] + want;
        if (want.x()) b.face = want.x();
        if (next.x() < 0 || next.x() >= Cols || next.y() < 0 || next.y() >= Rows || next == spot[1 - i]) continue;
        const quint8 was = tile[next.y() * Cols + next.x()];
        m_stepT[i] = was == 2 - i ? 0.15 : was ? 0.085 : 0.1;     // 對方的顏色比較黏，自己的顏色滑得快
        b.vel = QPointF(want) * Cell / m_stepT[i];
        spot[i] = next;
        paintCell(i, next);
        if (food.removeOne(next)) {                               // 油漆桶：炸開一大片
            for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) {
                const QPoint c = next + QPoint(x, y);
                if (std::abs(x) + std::abs(y) < 4 && c.x() >= 0 && c.x() < Cols && c.y() >= 0 && c.y() < Rows && c != spot[1 - i]) paintCell(i, c);
            }
            say(QStringLiteral("潑漆"), centre, true, true);
        }
    }
    if ((m_spawn -= Dt) <= 0) {
        m_spawn = rnd(4, 6.5);
        for (int tries = 0; tries < 30 && food.size() < 3; ++tries) {
            const QPoint c(int(rnd(2, Cols - 2.01)), int(rnd(2, Rows - 2.01)));
            if (food.contains(c) || std::abs(c.x() - spot[0].x()) + std::abs(c.y() - spot[0].y()) < 5 || std::abs(c.x() - spot[1].x()) + std::abs(c.y() - spot[1].y()) < 5) continue;
            food.push_back(c);
            break;
        }
    }
    recount();
}
