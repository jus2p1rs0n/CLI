#include "courtsim.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kG = 1500;                     // 寵物與足球的重力
constexpr double kShuttleG = 900, kShuttleDrag = 0.9;
constexpr double kRun = 440, kFar = 600;
constexpr double kLoftDeg = 60;                 // 投籃角度
constexpr double kRad = 3.14159265358979 / 180;
}

double CourtSim::rnd(double a, double b) {
    m_rng = m_rng * 1664525u + 1013904223u;
    return a + (b - a) * double(m_rng >> 8) / double(0xffffff);
}

void CourtSim::reset(Sport s, quint32 seed) {
    *this = CourtSim();
    sport = s;
    m_rng = seed;
    pet = { s == Sport::Badminton ? 320 : W / 2, Floor - PetH };
    if (s == Sport::Basket) moveHoop();
    if (s == Sport::Soccer) { right = rnd(0, 1) > 0.5; newBall(); ball.setY(Floor - 15); }
    if (s == Sport::Badminton) { rival = { 940, Floor - PetH }; serve(); m_wait = 0.4; }
}

void CourtSim::award(int pts, const QString &text, const QPointF &at) {
    score += pts;
    events.push_back({ QStringLiteral("%1 +%2").arg(text).arg(pts), at, pts, true });
}

void CourtSim::miss(const QString &text, const QPointF &at) {
    streak = 0;
    events.push_back({ text, at, 0, false });
}

void CourtSim::step(const Keys &k) {
    events.clear();
    time += Dt;
    swing = std::max(0.0, swing - Dt);
    rivalSwing = std::max(0.0, rivalSwing - Dt);
    switch (sport) {
    case Sport::Basket: stepBasket(k); break;
    case Sport::Soccer: stepSoccer(k); break;
    case Sport::Badminton: stepBadminton(k); break;
    }
    m_old = k;
}

// ───────────── 投籃：寵物自己就是球 ─────────────
void CourtSim::moveHoop() {
    right = rnd(0, 1) > 0.5;
    ringY = m_ringBase = rnd(270, 420);
}

void CourtSim::stepBasket(const Keys &k) {
    const int dir = int(k.right) - int(k.left);
    if (m_made >= 5) ringY = m_ringBase + 45 * std::sin(time * 1.6);         // 進了五球之後籃框會上下移動
    if (!air) {
        if (dir) face = dir;
        if (k.up && !m_old.up) { charge = 0; m_chargeT = 0; }
        if (charge >= 0) {
            m_chargeT += Dt;
            const double t = std::fmod(m_chargeT, 2.0);                      // 力道一秒到滿，再一秒降回來
            charge = t < 1 ? t : 2 - t;
            if (!k.up) {
                const double v = 480 + 860 * charge;
                petV = { face * v * std::cos(kLoftDeg * kRad), -v * std::sin(kLoftDeg * kRad) };
                air = true;
                slam = m_scored = false;
                m_launchX = pet.x();
                charge = -1;
            }
        } else {
            pet.rx() = std::clamp(pet.x() + dir * kRun * Dt, 28.0, W - 28);
        }
        return;
    }
    const QPointF old = pet;
    petV.rx() += dir * 520 * Dt;
    if (k.down && !m_old.down && !slam) { slam = true; petV = { petV.x() * 0.2, std::max(petV.y(), 780.0) }; }
    petV.ry() += kG * Dt;
    pet += petV * Dt;
    if (pet.x() < 28 || pet.x() > W - 28) { pet.setX(std::clamp(pet.x(), 28.0, W - 28)); petV.setX(-petV.x() * 0.5); }
    if (!m_scored && petV.y() > 0 && old.y() < ringY && pet.y() >= ringY && std::abs(pet.x() - ringX()) <= RingHalf) {
        m_scored = true;
        ++m_made;
        ++streak;
        const bool far = std::abs(m_launchX - ringX()) >= kFar;
        const int pts = (far ? 3 : 2) + (slam ? 1 : 0) + (streak >= 3 ? 1 : 0);
        QString t = slam ? QStringLiteral("灌籃") : far ? QStringLiteral("三分球") : QStringLiteral("進球");
        if (streak >= 3) t += QStringLiteral(" 連進 %1 球").arg(streak);
        petV.setX(petV.x() * 0.15);
        award(pts, t, { ringX(), ringY });
    }
    if (pet.y() >= Floor - PetH) {
        pet.setY(Floor - PetH);
        petV = {};
        air = false;
        if (m_scored) moveHoop();
        else miss(QStringLiteral("沒進"), pet);
        m_scored = false;
    }
}

QVector<QPointF> CourtSim::aim() const {
    QVector<QPointF> out;
    if (charge < 0) return out;
    QPointF p = sport == Sport::Basket ? pet : ball, v;
    if (sport == Sport::Basket) {
        const double s = 480 + 860 * charge;
        v = { face * s * std::cos(kLoftDeg * kRad), -s * std::sin(kLoftDeg * kRad) };
    } else {
        const double deg = (chargeLow ? 7 : 42) * kRad, s = chargeLow ? 800 + 700 * charge : 520 + 720 * charge;
        v = { face * s * std::cos(deg), -s * std::sin(deg) };
    }
    const int n = sport == Sport::Basket ? int(1.25 * -v.y() / kG / Dt) : 24;      // 投籃畫到剛過最高點
    for (int i = 1; i <= n; ++i) {
        v.ry() += kG * Dt;
        p += v * Dt;
        if (p.y() > Floor - 15) break;
        if (i % 4 == 0) out.push_back(p);
    }
    return out;
}

// ───────────── 足球：帶球、選高球或低球，騙過守門員 ─────────────
void CourtSim::newBall() {
    ball = { rnd(W * 0.35, W * 0.65), Floor - 260 };
    ballV = {};
    carried = live = false;
    m_ballT = m_noTouch = 0;
}

void CourtSim::ballStep() {
    ballV.ry() += kG * Dt;
    ball += ballV * Dt;
    if (ball.y() > Floor - 15) {
        ball.setY(Floor - 15);
        ballV.setY(ballV.y() > 120 ? -ballV.y() * 0.5 : 0);
        ballV.rx() *= 0.985;
    }
    if (ball.x() < 15 || ball.x() > W - 15) { ball.setX(std::clamp(ball.x(), 15.0, W - 15)); ballV.rx() *= -0.5; }
}

void CourtSim::stepSoccer(const Keys &k) {
    const int dir = int(k.right) - int(k.left);
    const double gx = goalX();
    const int out = right ? -1 : 1;                              // 從球門往場內的方向
    // 守門員：站一會兒、蹲下預備、跳起來
    if (keeperY > 0 || keeperV > 0) {
        keeperV -= kG * Dt;
        keeperY += keeperV * Dt;
        if (keeperY <= 0) { keeperY = keeperV = 0; keeperWait = rnd(0.8, 1.9); }
    } else if ((keeperWait -= Dt) <= 0) {
        keeperV = 560;
        keeperY = 0.01;
    }

    if (dir) face = dir;
    if (charge < 0) {
        pet.rx() += dir * kRun * Dt;
        const double lim = gx + out * Box;
        pet.setX(right ? std::clamp(pet.x(), 40.0, lim) : std::clamp(pet.x(), lim, W - 40));
    }
    m_noTouch -= Dt;
    if (!carried && m_noTouch <= 0 && std::abs(ball.x() - pet.x()) < 52 && ball.y() > Floor - 90) {
        carried = true;
        live = false;
    }
    if (carried) {
        ball = { pet.x() + face * 40, Floor - 15 };
        ballV = {};
        const bool up = k.up && !m_old.up, down = k.down && !m_old.down;
        if (charge < 0 && (up || down)) { charge = 0; chargeLow = !up; }
        else if (charge >= 0) {
            if (chargeLow ? k.down : k.up) charge = std::min(1.0, charge + Dt / 0.7);
            else {
                const double deg = (chargeLow ? 7 : 42) * kRad, s = chargeLow ? 800 + 700 * charge : 520 + 720 * charge;
                ballV = { face * s * std::cos(deg), -s * std::sin(deg) };
                m_launchX = ball.x();
                m_noTouch = 0.3;
                m_ballT = 0;
                live = true;
                carried = false;
                charge = -1;
                swing = 0.18;
            }
        }
        return;
    }

    const QPointF old = ball;
    ballStep();
    if (!live) return;                                           // 還沒踢的球只會落地等人來撿
    m_ballT += Dt;
    const bool inside = right ? ball.x() >= gx : ball.x() <= gx;
    const bool crossed = inside && (right ? old.x() < gx : old.x() > gx);
    const double up = Floor - ball.y();                          // 離地高度
    if (crossed) {
        if (up > GoalH) {
        } else if (up > keeperY - 12 && up < keeperY + (keeperY > 0 ? 105 : 78)) {      // 撞到守門員
            ball.setX(gx + out * 2);
            ballV = { out * std::abs(ballV.x()) * 0.45, -260 };
            miss(QStringLiteral("被撲出去了"), ball);
            live = false;
            m_noTouch = 0.25;
            m_ballT = 0;
            return;
        } else {
            ++streak;
            const bool far = std::abs(m_launchX - gx) >= kFar;
            const int pts = (far ? 3 : 2) + (streak >= 3 ? 1 : 0);
            QString t = far ? QStringLiteral("遠射破門") : QStringLiteral("進球");
            if (streak >= 3) t += QStringLiteral(" 連進 %1 球").arg(streak);
            award(pts, t, ball);
            right = rnd(0, 1) > 0.5;
            keeperY = keeperV = 0;
            keeperWait = rnd(0.8, 1.6);
            newBall();
            return;
        }
    } else if (inside && up <= GoalH + 15 && ballV.y() > 0 && Floor - old.y() > GoalH) {      // 掉在球網頂上：彈開
        ball.setY(Floor - GoalH - 15);
        ballV = { out * 260.0, -220 };
    }
    if (m_ballT > 1.9) { miss(QStringLiteral("沒進"), { ball.x(), ball.y() - 20 }); newBall(); }
}

// ───────────── 羽球：跟對手來回打 ─────────────
double CourtSim::lands(QPointF p, QPointF v, bool *clears) const {
    if (clears) *clears = true;
    for (int i = 0; i < 400; ++i) {
        const QPointF old = p;
        v += QPointF(-kShuttleDrag * v.x(), kShuttleG - kShuttleDrag * v.y()) * Dt;
        p += v * Dt;
        if (clears && (old.x() - NetX) * (p.x() - NetX) <= 0 && old.x() != p.x()) {
            const double y = old.y() + (p.y() - old.y()) * (NetX - old.x()) / (p.x() - old.x());
            if (y > NetTop - 14) *clears = false;
        }
        if (p.y() >= Floor - 8) break;
    }
    return p.x();
}

double CourtSim::landing() const { return lands(ball, ballV, nullptr); }

QPointF CourtSim::loft(const QPointF &from, double tx, double degrees) const {
    const int d = tx > from.x() ? 1 : -1;
    QPointF v;
    for (double deg = degrees; deg <= 84; deg += 4) {             // 會掛網就打高一點
        double lo = 50, hi = 4000;
        for (int i = 0; i < 22; ++i) {
            const double s = (lo + hi) / 2;
            v = { d * s * std::cos(deg * kRad), -s * std::sin(deg * kRad) };
            ((lands(from, v, nullptr) - tx) * d < 0 ? lo : hi) = s;
        }
        bool ok;
        lands(from, v, &ok);
        if (ok) break;
    }
    return v;
}

bool CourtSim::smashTo(const QPointF &from, double tx, QPointF *v) const {
    for (; tx < W - 20; tx += 30) {                               // 太陡會掛網：往後場移，直到過得去
        const QPointF d(tx - from.x(), Floor - from.y());
        *v = d / std::hypot(d.x(), d.y()) * 1500;
        bool ok;
        const double x = lands(from, *v, &ok);
        if (ok && x < W - 10) return true;
    }
    return false;
}

void CourtSim::serve() {
    m_rally = 0;
    m_wait = 0.8;
    m_smashed = m_fault = live = false;
    side = -1;
    ballV = {};
}

void CourtSim::rallyOver(bool won, const QString &text, int pts) {
    if (won) { ++streak; award(pts, text, ball); }
    else miss(text, ball);
    serve();
}

void CourtSim::stepBadminton(const Keys &k) {
    const int dir = int(k.right) - int(k.left);
    face = 1;
    pet.rx() = std::clamp(pet.x() + dir * kRun * Dt, 40.0, NetX - 45);
    if (air) {
        petV.ry() += kG * Dt;
        pet.ry() += petV.y() * Dt;
        if (pet.y() >= Floor - PetH) { pet.setY(Floor - PetH); petV = {}; air = false; }
    }
    if ((k.up && !m_old.up) || (k.down && !m_old.down)) {
        m_buffer = 0.15;                                          // 早一點點按也算
        m_bufferLow = k.down && !m_old.down;
        swing = 0.22;
    }
    m_buffer -= Dt;

    if (!live) {                                                  // 對手拿著球走回發球位置
        rival.rx() += std::clamp(940 - rival.x(), -300 * Dt, 300 * Dt);
        ball = rival + QPointF(-38, -20);
        if ((m_wait -= Dt) <= 0) {
            live = true;
            rivalSwing = 0.22;
            ballV = loft(ball, rnd(200, 480), 60);
        }
        return;
    }

    const QPointF old = ball;
    ballV += QPointF(-kShuttleDrag * ballV.x(), kShuttleG - kShuttleDrag * ballV.y()) * Dt;
    ball += ballV * Dt;
    if ((old.x() - NetX) * (ball.x() - NetX) <= 0 && ball.y() > NetTop) {
        const bool mine = side < 0;                               // 對手打掛網：我得分
        ball.setX(NetX - side * 14);
        rallyOver(mine, mine ? QStringLiteral("對手掛網") : QStringLiteral("掛網"), 3);
        return;
    }

    // 我的回合
    if (side < 0 && m_buffer > 0) {
        const double dx = ball.x() - pet.x(), dy = ball.y() - pet.y();
        const bool low = std::abs(dx) < 80 && dy > -100 && dy < 34;
        const bool high = std::abs(dx) < 95 && dy > -240 && dy <= -60;
        if (ball.x() < NetX - 5 && (low || (m_bufferLow && high))) {
            m_smashed = m_bufferLow && high && smashTo(ball, dir > 0 ? 1180 : dir < 0 ? 800 : 1000, &ballV);
            if (m_smashed) {
                pet.setY(std::min(pet.y(), ball.y() + 55));       // 跳起來殺球
                petV = { 0, -120 };
                air = true;
            } else if (m_bufferLow) ballV = loft(ball, dir > 0 ? 1170 : dir < 0 ? 830 : 1010, 32);
            else ballV = loft(ball, dir > 0 ? 1200 : dir < 0 ? 730 : 980, 60);
            side = 1;
            swing = 0.22;
            m_buffer = 0;
            m_think = 0.2;
            m_rivalErr = rnd(-28, 28);
            m_fault = rnd(0, 1) < 0.05 + 0.012 * m_rally;
            ++m_rally;
            award(1, m_smashed ? QStringLiteral("殺球") : m_rally > 1 ? QStringLiteral("第 %1 拍").arg(m_rally) : QStringLiteral("回擊"), ball);
        }
    }

    // 對手：先反應一下，再跑去落點；跑得到才打得到
    double goal = 940;
    if (side > 0) { m_think -= Dt; goal = m_think > 0 ? rival.x() : std::clamp(landing() + m_rivalErr, NetX + 50, W - 40); }
    const double pace = std::min(430.0, 290.0 + 14 * m_rally) * Dt;
    rival.rx() += std::clamp(goal - rival.x(), -pace, pace);
    if (side > 0 && ball.x() > NetX + 5 && m_think <= 0) {
        const double dx = ball.x() - rival.x(), dy = ball.y() - rival.y();
        if (std::abs(dx) < 62 && dy > -70 && dy < 34) {
            rivalSwing = 0.22;
            side = -1;
            if (m_fault) ballV = { -420, -60 };                  // 失誤：打到網子
            else {
                const double tx = m_rally % 4 == 3 ? (pet.x() > 320 ? rnd(80, 200) : rnd(440, 560)) : rnd(120, 540);
                ballV = loft(ball, tx, rnd(54, 68));
            }
            return;
        }
    }
    if (ball.y() >= Floor - 8) {
        if (ball.x() > NetX) rallyOver(true, m_smashed ? QStringLiteral("殺球得分") : QStringLiteral("得分"), m_smashed ? 4 : 3);
        else rallyOver(false, QStringLiteral("沒接到"), 0);
    }
}

// ───────────── 測試用的玩家 ─────────────
Keys CourtSim::bot(const CourtSim &s) {
    Keys k;
    auto toward = [&](double x, double slack) { k.left = s.pet.x() > x + slack; k.right = s.pet.x() < x - slack; };
    // 現在放開會不會得分：複製一份往下跑
    auto scoresNow = [&](Keys release) {
        CourtSim c = s;
        const int before = c.score;
        for (int i = 0; i < 150; ++i) { c.step(i ? Keys() : release); if (c.score > before) return true; if (!c.air && !c.live && i > 2) break; }
        return false;
    };
    switch (s.sport) {
    case Sport::Basket: {
        if (s.air) break;
        const int want = s.right ? 1 : -1;
        const double dist = std::abs(s.ringX() - s.pet.x());
        if (s.charge < 0 && (dist < 200 || dist > 760)) { toward(s.ringX() - want * 480, 5); break; }
        if (s.face != want && s.charge >= 0) { k.left = want < 0; k.right = want > 0; }       // 集氣時原地轉身
        k.up = !(s.charge >= 0 && s.face == want && scoresNow(Keys()));
        break;
    }
    case Sport::Soccer: {
        const int want = s.right ? 1 : -1;
        if (!s.carried) { if (!s.live) toward(s.ball.x(), 6); break; }
        if (s.charge < 0 && std::abs(s.goalX() - s.pet.x()) > 620) { toward(s.goalX() - want * 500, 5); break; }
        if (s.face != want) { k.left = want < 0; k.right = want > 0; break; }
        const bool low = s.charge >= 0 ? s.chargeLow : int(s.time * 10) % 2;
        if (s.charge > 0.2 && (scoresNow(Keys()) || (!low && s.charge >= 1))) break;
        (low ? k.down : k.up) = true;
        break;
    }
    case Sport::Badminton: {
        if (!s.live || s.side > 0) { toward(320, 8); break; }
        toward(std::clamp(s.landing() - 10, 45.0, NetX - 50), 8);
        const double dx = s.ball.x() - s.pet.x(), dy = s.ball.y() - s.pet.y();
        if (s.ballV.y() > 0 && std::abs(dx) < 85 && dy > -215 && dy < 25 && s.ball.x() < NetX - 10) {
            (dy < -110 ? k.down : k.up) = !s.m_old.up && !s.m_old.down;
            k.left = false;
            k.right = true;
        }
        break;
    }
    }
    return k;
}
