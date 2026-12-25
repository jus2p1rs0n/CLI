// 小遊戲規則測試：不開視窗，只給上下左右。用 dev\gametest.cmd 執行。
#include "../arena.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <functional>
#include <memory>

static int fails = 0;
static double W2() { return Arena::W / 2; }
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

static const char *names[] = { "basket", "soccer", "badminton", "snake", "coins", "rhythm", "run", "blocks", "sumo", "paint" };
using Who = std::function<Keys(Arena &, int, int)>;             // (場上, 第幾格, 第幾個人)
static Who cpu(int level) { return [level](Arena &a, int, int w) { return a.think(w, level); }; }
static Who masher(quint32 seed) {
    auto x = std::make_shared<quint32>(seed * 104729 + 5);
    auto held = std::make_shared<Keys>();
    return [x, held](Arena &, int i, int) {
        if (i % 11 == 0) { *x = *x * 1664525u + 1013904223u; const quint32 v = *x >> 12; *held = { bool(v & 1), bool(v & 2), bool(v & 4), bool(v & 8) }; }
        return *held;
    };
}
static const Who idle = [](Arena &, int, int) { return Keys(); };

struct Match { int s0, s1, winner; double secs; bool sane, ended, roundtrip; int events; };
static Match match(Sport s, int players, quint32 seed, const Who &a, const Who &b, double secs = 0) {
    Arena g;
    g.reset(s, players, seed, secs > 0 ? secs : Arena::duelSecs(s));
    Match m{ 0, 0, -1, 0, true, false, true, 0 };
    int i = 0;
    for (; i < 60 * 150 && !g.over; ++i) {
        const Keys k[2] = { a(g, i, 0), players == 2 ? b(g, i, 1) : Keys() };
        g.step(k);
        m.events += int(g.events.size());
        for (double v : { g.body[0].pos.x(), g.body[1].pos.x(), g.ball.x() }) if (!std::isfinite(v) || v < -20 || v > Arena::W + 20) m.sane = false;
        for (double v : { g.body[0].pos.y(), g.body[1].pos.y(), g.ball.y() }) if (!std::isfinite(v) || v < -900 || v > Arena::Floor + 1) m.sane = false;
        if (g.score[0] < 0 || g.score[1] < 0 || g.items.size() > 40 || g.notes.size() > 64 || g.track[0].size() > 64) m.sane = false;
        if (i % 97 == 0) { Arena c; if (!c.load(g.save()) || c.save() != g.save()) m.roundtrip = false; }
    }
    m.s0 = g.score[0]; m.s1 = g.score[1]; m.winner = g.winner; m.ended = g.over; m.secs = i / 60.0;
    return m;
}

static int only = -1;                                       // gametest.exe 數字：只看那一種的對戰
static void arenaTests() {
    const int kN = 60;
    std::printf("\n=== solo, 60 s ===\n");
    for (int s = 0; s < kSportCount; ++s) {
        if (!Arena::hasSolo(Sport(s)) || only >= 0) continue;
        double good = 0, mash = 0, none = 0; int low = 1 << 30; bool ok = true;
        for (quint32 seed = 1; seed <= kN; ++seed) {
            const Match a = match(Sport(s), 1, seed * 2654435761u, cpu(5), idle, 60), b = match(Sport(s), 1, seed * 2654435761u, masher(seed), idle, 60), c = match(Sport(s), 1, seed * 2654435761u, idle, idle, 60);
            good += a.s0; mash += b.s0; none += c.s0; low = std::min(low, a.s0);
            ok = ok && a.sane && b.sane && c.sane && a.ended && a.roundtrip && b.roundtrip;
        }
        std::printf("%-10s skilled %.1f (min %d)  mashing %.1f  idle %.1f\n", names[s], good / kN, low, mash / kN, none / kN);
        check(ok, "stays in bounds, ends, survives save/load");
        check(low > 0 && good > mash * (Sport(s) == Sport::Run ? 1.1 : 1.5), "playing well pays off");
        if (Sport(s) != Sport::Run) check(none / kN < 1, "doing nothing scores (almost) nothing");
    }
    std::printf("\n=== duels ===\n");
    for (int s = 0; s < kSportCount; ++s) {
        if (only >= 0 && s != only) continue;
        int left = 0, draws = 0, strong = 0, mid = 0, overMash = 0, easyMash = 0, overIdle = 0, seen = 0; double secs = 0, pts = 0; bool ok = true;
        for (quint32 seed = 1; seed <= kN; ++seed) {
            const Match even = match(Sport(s), 2, seed * 2654435761u, cpu(3), cpu(3));
            left += even.winner == 0; draws += even.winner < 0; secs += even.secs; pts += even.s0 + even.s1; seen += even.events;
            const bool flip = seed & 1;
            const Match st = flip ? match(Sport(s), 2, seed * 2654435761u + 1, cpu(1), cpu(5)) : match(Sport(s), 2, seed * 2654435761u + 1, cpu(5), cpu(1));
            strong += st.winner == (flip ? 1 : 0);
            const Match md = flip ? match(Sport(s), 2, seed * 2654435761u + 2, cpu(2), cpu(4)) : match(Sport(s), 2, seed * 2654435761u + 2, cpu(4), cpu(2));
            mid += md.winner == (flip ? 1 : 0);
            const Match ma = match(Sport(s), 2, seed * 2654435761u + 3, masher(seed), cpu(3)), m1 = match(Sport(s), 2, seed * 2654435761u + 3, masher(seed), cpu(1)), id = match(Sport(s), 2, seed * 2654435761u + 4, idle, cpu(1));
            overMash += ma.winner == 1; easyMash += m1.winner == 0; overIdle += id.winner == 1;
            for (const Match &m : { even, st, md, ma, m1, id }) ok = ok && m.sane && m.ended && m.roundtrip;
        }
        std::printf("%-10s even: left %d right %d draw %d, %.0fs, %.1f pts | L5>L1 %d  L4>L2 %d  L3>mash %d  mash>L1 %d  L1>idle %d  (of %d)\n", names[s], left, kN - left - draws, draws, secs / kN, pts / kN, strong, mid, overMash, easyMash, overIdle, kN);
        check(ok, "every match ends, stays in bounds, survives save/load");
        check(left > kN / 4 && kN - left - draws > kN / 4, "neither side has an advantage");
        check(strong > kN * 0.85 && mid > kN * 0.6, "a stronger opponent wins more");
        check(overMash > kN * 0.75, "mashing does not beat a normal opponent");
        check(overIdle > kN * 0.9, "the weakest opponent still beats nobody");
        check(pts / kN > 3, "both sides get to score");
    }

    if (only >= 0) return;
    std::printf("\n=== basketball rules ===\n");
    const Keys none[2] = {};
    auto fresh = [&] { Arena a; a.reset(Sport::Basket, 2, 9, 90); return a; };
    {
        Arena a = fresh();
        check(a.owner == -1, "the ball starts loose on the court");
        for (int i = 0; i < 400 && a.owner < 0; ++i) { const Keys k[2] = { { false, a.body[0].pos.x() < a.ball.x() - 8, false, false }, {} }; a.step(k); }
        check(a.owner == 0, "walking to the ball picks it up");
        a.body[0].safe = 0;
        a.body[1].pos = a.body[0].pos + QPointF(40, 0);
        a.step(none);
        check(a.owner == 0, "a brief touch is not a steal");
        for (int i = 0; i < 40 && a.owner == 0; ++i) a.step(none);
        check(a.owner == 1 && a.body[0].stun > 0, "staying on the carrier takes the ball");
        a.step(none);
        check(a.owner == 1, "the ball does not bounce straight back");
        a.body[1].safe = 0; a.body[0].stun = 0; a.body[0].pos = a.body[1].pos + QPointF(0, -150); a.body[0].air = true;
        a.step(none);
        check(a.owner == 1, "jumping over the other player is not a touch");
    }
    for (int who = 0; who < 2; ++who) {                          // 兩邊都有框，各投各的
        int made = 0, own = 0; bool restart = true;
        for (int hold = 5; hold < 60; ++hold) {
            Arena a = fresh();
            a.owner = who; a.body[who].pos.setX(a.ringX(1 - who) + (who ? 1 : -1) * 420); a.body[1 - who].pos.setX(who ? W2() + 500 : W2() - 500);
            a.body[who].safe = 5;
            for (int i = 0; i < hold; ++i) { Keys k[2]; k[who].down = true; a.step(k); }
            const QPointF before = a.body[who].pos;
            a.step(none);
            if (a.owner == who || std::abs(before.x() - a.body[who].pos.x()) > 1) restart = false;
            for (int i = 0; i < 120 && !a.score[0] && !a.score[1]; ++i) a.step(none);
            made += a.score[who] > 0; own += a.score[1 - who] > 0;
            if (a.score[who] && a.owner != 1 - who) restart = false;
        }
        std::printf("      player %d: %d of 55 hold lengths go in\n", who + 1, made);
        check(made >= 4 && !own, "each player scores in the far hoop with the right power");
        check(restart, "the pet throws the ball, stays put, and the other side restarts");
    }
    {
        Arena a = fresh();
        a.owner = 0; a.body[1].pos.setX(1200);
        for (int i = 0; i < 60 * 9 && a.owner == 0; ++i) a.step(none);
        check(a.owner == 1, "holding the ball too long gives it away");
    }
    std::printf("\n=== other rules ===\n");
    {
        Arena a; a.reset(Sport::Soccer, 2, 3, 90);
        a.ball = { 1100, 560 }; a.ballV = { 900, 0 }; a.body[1].pos.setX(700);
        for (int i = 0; i < 30 && !a.score[0]; ++i) a.step(none);
        check(a.score[0] == 1 && a.score[1] == 0, "a ball in the right goal scores for the left player");
        a.ball = { 180, 560 }; a.ballV = { -900, 0 }; a.body[0].pos.setX(500); a.hold = 0;
        for (int i = 0; i < 30 && !a.score[1]; ++i) a.step(none);
        check(a.score[1] == 1, "a ball in the left goal scores for the right player");
        a.reset(Sport::Soccer, 2, 3, 90);
        a.ball = a.body[0].pos + QPointF(60, 10); a.ballV = {};
        Keys k[2]; k[0].down = true; a.step(k); a.step(k);
        const double lob = a.ballV.y();
        a.reset(Sport::Soccer, 2, 3, 90);
        a.ball = a.body[0].pos + QPointF(60, 10); a.ballV = {};
        k[0].right = true; a.step(k); a.step(k);
        check(lob < -600 && a.ballV.y() > -300 && a.ballV.x() > 800, "down lobs, down with forward drives");
    }
    {
        Arena a; a.reset(Sport::Badminton, 2, 3, 90);
        const int s = a.side;
        for (int i = 0; i < 50; ++i) a.step(none);
        Keys k[2]; k[s].up = true; a.step(k);
        check(a.live && a.side == 1 - s && (a.landing() - W2()) * (s ? -1 : 1) > 0, "the server puts it over the net");
        for (int i = 0; i < 300 && !a.score[0] && !a.score[1]; ++i) a.step(none);
        check(a.score[s] == 1 && a.side == s, "missing gives a point and the winner serves");
    }
    {
        Arena a; a.reset(Sport::Coins, 2, 3, 90);
        a.score[1] = 5; a.items.clear();
        a.body[1].pos = { 640, 568 }; a.body[0].pos = { 640, 480 }; a.body[0].air = true; a.body[0].vel = { 0, 500 };
        for (int i = 0; i < 10 && a.score[1] == 5; ++i) a.step(none);
        check(a.score[1] == 2 && a.body[1].stun > 0, "stomping makes the other player drop coins");
    }
    {   // 疊方塊的六個鍵
        Arena a;
        auto tap = [&](bool Keys::*m, int frames = 1) { Keys k[2]; k[0].*m = true; for (int i = 0; i < frames; ++i) a.step(k); a.step(none); };
        auto filled = [&] { int n = 0; for (quint8 c : a.board[0].cell) n += c > 0; return n; };
        a.reset(Sport::Blocks, 1, 5, 90);
        const int x0 = a.board[0].x;
        tap(&Keys::left); const int left = a.board[0].x; tap(&Keys::right); tap(&Keys::right);
        check(left == x0 - 1 && a.board[0].x == x0 + 1, "blocks: left and right move one cell");
        a.reset(Sport::Blocks, 1, 5, 90);
        while (a.board[0].kind == 1) tap(&Keys::drop);
        const int kind = a.board[0].kind;
        tap(&Keys::up, 40);
        check(a.board[0].rot == 1 && a.board[0].held < 0 && a.board[0].kind == kind, "blocks: up turns once and never stores, even when held");
        a.reset(Sport::Blocks, 1, 5, 90);
        a.step(none); tap(&Keys::down, 30);
        const int fell = a.board[0].y;
        check(fell >= 8 && filled() == 0, "blocks: down falls faster without locking in the air");
        const int next = a.board[0].next[0];
        tap(&Keys::drop, 60);
        check(filled() == 4 && a.board[0].kind == next && a.board[0].y < 4, "blocks: space drops one piece to the floor, holding it does not drop the next");
        const int first = a.board[0].kind, second = a.board[0].next[0];
        tap(&Keys::hold);
        const bool stored = a.board[0].held == first && a.board[0].kind == second;
        tap(&Keys::hold);
        check(stored && a.board[0].held == first && a.board[0].kind == second, "blocks: shift stores the piece, once per piece");
        tap(&Keys::drop); tap(&Keys::hold);
        check(a.board[0].kind == first, "blocks: shift later brings the stored piece back");
    }
    {   // 亂七八糟的連線資料不能讓程式壞掉
        bool safe = true; quint32 x = 77; int accepted = 0;
        for (int s = 0; s < kSportCount; ++s) {
            Arena a; a.reset(Sport(s), 2, 5, 90);
            for (int i = 0; i < 300; ++i) { const Keys k[2] = { a.think(0, 3), a.think(1, 3) }; a.step(k); }
            const QByteArray good = a.save();
            for (int n = 0; n < 4000; ++n) {
                QByteArray d = good;
                for (int j = 0; j < 1 + n % 4; ++j) { x = x * 1664525u + 1013904223u; d[int((x >> 8) % quint32(d.size()))] = char(x >> 20); }
                if (n % 5 == 0) d.truncate(int((x >> 9) % quint32(d.size())));
                Arena c;
                if (!c.load(d)) continue;
                ++accepted;
                for (const Arena::Board &b : c.board) safe = safe && b.cell.size() == 200;
                safe = safe && c.owner >= -1 && c.owner <= 1 && c.notes.size() <= 64 && std::isfinite(c.ball.x());
                for (const auto &q : c.notes) safe = safe && q.lane >= 0 && q.lane < 4;
            }
        }
        std::printf("      %d of 32000 damaged packets were still in range\n", accepted);
        check(safe, "damaged network data is refused or harmless");
    }
    {
        bool same = true;
        for (int s = 0; s < kSportCount; ++s) { const Match a = match(Sport(s), 2, 42, cpu(4), cpu(2)), b = match(Sport(s), 2, 42, cpu(4), cpu(2)); same = same && a.s0 == b.s0 && a.s1 == b.s1 && a.secs == b.secs; }
        check(same, "same seed and keys give the same match");
    }
}

int main(int argc, char **argv) {
    if (argc > 1) only = std::atoi(argv[1]);
    arenaTests();
    if (only >= 0) return fails;
    for (int s = 1; s < 3; ++s) {
        // 會玩的人、亂按的人、什麼都不按的人，各 200 局
        double sum[3] = {}, good = 0, bad = 0, quiet = 0;
        int low = 1 << 30, high = 0;
        bool sane = true, idleZero = true;
        for (quint32 seed = 1; seed <= 200; ++seed) {
            const Run a = play(Sport(s), seed * 2654435761u, [](const CourtSim &c, int) { return CourtSim::bot(c); });
            quint32 x = seed * 104729;
            Keys held;
            const Run b = play(Sport(s), seed * 2654435761u, [&](const CourtSim &, int i) {
                if (i % 14 == 0) { x = x * 1664525u + 1013904223u; const quint32 v = x >> 12; held = { bool(v & 1), bool(v & 2), bool(v & 4), bool(v & 8) }; }
                return held;
            });
            const Run n = play(Sport(s), seed * 2654435761u, [](const CourtSim &, int) { return Keys(); });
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
        for (int s = 1; s < 3; ++s) same = same && play(Sport(s), 42, [](const CourtSim &c, int) { return CourtSim::bot(c); }).score
                                                    == play(Sport(s), 42, [](const CourtSim &c, int) { return CourtSim::bot(c); }).score;
        check(same, "same seed and keys give the same round");
    }
    std::printf("\n%s\n", fails ? "FAILED" : "ALL PASSED");
    return fails;
}
