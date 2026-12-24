// 小遊戲規則測試：不開視窗，只給上下左右。用 dev\gametest.cmd 執行。
#include "../courtsim.h"
#include <cstdio>
#include <cmath>
#include <functional>

static int fails = 0;
static void check(bool ok, const char *what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }

struct Run { int score; int good; int bad; bool sane; double longestQuiet; };
static Run play(Sport s, quint32 seed, const std::function<Keys(const CourtSim &, int)> &who) {
    CourtSim c;
    c.reset(s, seed);
    Run r{ 0, 0, 0, true, 0 };
    double quiet = 0;
    for (int i = 0; i < 3600; ++i) {
        c.step(who(c, i));
        quiet += CourtSim::Dt;
        for (const auto &e : c.events) { (e.good ? r.good : r.bad)++; quiet = 0; }
        r.longestQuiet = std::max(r.longestQuiet, quiet);
        for (double v : { c.pet.x(), c.pet.y(), c.ball.x(), c.ball.y() })
            if (!std::isfinite(v) || v < -900 || v > CourtSim::W + 50) r.sane = false;
        if (c.pet.y() > CourtSim::Floor || c.pet.x() < 0 || c.pet.x() > CourtSim::W) r.sane = false;
    }
    r.score = c.score;
    return r;
}

int main() {
    const char *names[] = { "basket", "soccer", "badminton" };
    for (int s = 0; s < 3; ++s) {
        // 會玩的人、亂按的人、什麼都不按的人，各 200 局
        double sum[3] = {}, good = 0, bad = 0, quiet = 0;
        int low = 1 << 30, high = 0;
        bool sane = true, idleZero = true;
        for (quint32 seed = 1; seed <= 200; ++seed) {
            const Run a = play(Sport(s), seed * 7919, [](const CourtSim &c, int) { return CourtSim::bot(c); });
            quint32 x = seed * 104729;
            Keys held;
            const Run b = play(Sport(s), seed * 7919, [&](const CourtSim &, int i) {
                if (i % 14 == 0) { x = x * 1664525u + 1013904223u; const quint32 v = x >> 12; held = { bool(v & 1), bool(v & 2), bool(v & 4), bool(v & 8) }; }
                return held;
            });
            const Run n = play(Sport(s), seed * 7919, [](const CourtSim &, int) { return Keys(); });
            sum[0] += a.score; sum[1] += b.score; sum[2] += n.score;
            good += a.good; bad += a.bad;
            quiet = std::max(quiet, a.longestQuiet);
            low = std::min(low, a.score); high = std::max(high, a.score);
            sane = sane && a.sane && b.sane && n.sane;
            if (n.score) idleZero = false;
        }
        std::printf("\n%s: skilled avg %.1f (min %d max %d, good %.1f bad %.1f, longest quiet %.1fs)  mashing avg %.1f  idle avg %.2f\n",
                    names[s], sum[0] / 200, low, high, good / 200, bad / 200, quiet, sum[1] / 200, sum[2] / 200);
        check(low > 0, "every seed can be scored on with the arrow keys");
        check(sum[0] > sum[1] * 1.5, "playing well beats mashing");
        check(sum[1] > 0, "a beginner mashing keys still scores sometimes");
        check(idleZero, "doing nothing scores nothing");
        check(sane, "nothing leaves the court or becomes NaN");
        check(quiet < 12, "a skilled round never gets stuck");
    }

    std::printf("\nrules\n");
    {   // 每個鍵都有作用
        CourtSim c; c.reset(Sport::Basket, 3);
        const double x = c.pet.x();
        for (int i = 0; i < 30; ++i) c.step({ true, false, false, false });
        check(c.pet.x() < x - 150 && c.face == -1, "left runs left");
        for (int i = 0; i < 60; ++i) c.step({ false, true, false, false });
        check(c.pet.x() > x + 150 && c.face == 1, "right runs right");
        for (int i = 0; i < 40; ++i) c.step({ false, false, true, false });
        check(c.charge > 0.5 && !c.air && !c.aim().isEmpty(), "holding up charges and shows the path");
        c.step({});
        check(c.air && c.charge < 0, "letting go of up shoots");
        CourtSim d = c;
        for (int i = 0; i < 20; ++i) { c.step({}); d.step({ true, false, false, false }); }
        check(d.pet.x() < c.pet.x() - 10, "left steers in the air");
        c.step({ false, false, false, true });
        check(c.slam && c.petV.y() > 700, "down slams");
    }
    int kick[2][2];
    for (int low = 0; low < 2; ++low) {   // 高低球要看守門員
        int stand = 0, jump = 0, n = 0;
        for (double dist = 260; dist < 700; dist += 40) for (int hold = 4; hold <= 44; hold += 4) {
            for (int up = 0; up < 2; ++up) {
                CourtSim c; c.reset(Sport::Soccer, 5);
                c.right = true;
                c.pet.setX(c.goalX() - dist); c.ball = c.pet; c.face = 1;
                Keys k; (low ? k.down : k.up) = true;
                c.step({});
                for (int i = 0; i < hold; ++i) { c.keeperWait = 9; c.keeperY = c.keeperV = 0; c.step(k); }
                for (int i = 0; i < 110 && !c.score; ++i) { c.keeperWait = 9; c.keeperV = 0; c.keeperY = up ? 80 : 0; c.step({}); if (!c.live && i > 1) break; }
                (up ? jump : stand) += c.score > 0;
            }
            ++n;
        }
        std::printf("      %s kick: scores %d/%d with the keeper standing, %d/%d with the keeper in the air\n", low ? "low " : "high", stand, n, jump, n);
        kick[low][0] = stand; kick[low][1] = jump;
    }
    check(kick[0][0] > 20 && kick[1][0] == 0, "a standing keeper is only beaten by a high kick");
    check(kick[1][1] > kick[0][1] * 3 / 2, "a jumping keeper is best beaten by a low kick");
    {   // 按著左右可以控制羽球落點
        double x[3];
        for (int d = -1; d <= 1; ++d) {
            CourtSim c; c.reset(Sport::Badminton, 11);
            while (c.side < 0 && c.time < 8) {
                Keys k = CourtSim::bot(c);
                const double dx = c.ball.x() - c.pet.x(), dy = c.ball.y() - c.pet.y();
                k.up = k.down = false;
                if (c.live && std::abs(dx) < 70 && dy > -240) k = { false, false, false, false };
                if (c.live && std::abs(dx) < 70 && dy > -90 && dy < 25) k = { d < 0, d > 0, true, false };      // 擊球的同時按著方向
                c.step(k);
            }
            x[d + 1] = c.landing();
        }
        std::printf("      shuttle lands at %.0f / %.0f / %.0f\n", x[0], x[1], x[2]);
        check(x[0] < x[1] - 60 && x[1] < x[2] - 60, "left drops short, right goes deep");
    }
    {   // 同一個種子、同樣的按鍵，結果要一模一樣（多人連線才公平）
        bool same = true;
        for (int s = 0; s < 3; ++s) same = same && play(Sport(s), 42, [](const CourtSim &c, int) { return CourtSim::bot(c); }).score
                                                    == play(Sport(s), 42, [](const CourtSim &c, int) { return CourtSim::bot(c); }).score;
        check(same, "same seed and keys give the same round");
    }
    std::printf("\n%s\n", fails ? "FAILED" : "ALL PASSED");
    return fails;
}
