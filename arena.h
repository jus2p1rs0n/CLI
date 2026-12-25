#pragma once
// 雙人對打與新遊戲的規則：一樣只吃上下左右，不碰視窗，可以單獨測試（dev/gametest.cpp）。
// 連線對打時只有主持人在算，用 save() 把畫面需要的狀態送給對方，對方 load() 之後照著畫。
#include "courtsim.h"
#include <QByteArray>
#include <QPoint>

class Arena {
public:
    static constexpr double W = CourtSim::W, Floor = CourtSim::Floor, Dt = CourtSim::Dt, PetH = CourtSim::PetH;
    static constexpr double RingIn = CourtSim::RingIn, RingHalf = CourtSim::RingHalf, GoalW = CourtSim::GoalW, GoalH = CourtSim::GoalH;
    static constexpr double BallR = 18, ShotClock = 8, Meter = 40, RaceMeters = 550;
    static constexpr int Cols = 32, Rows = 13, Cell = 40, Top = 80;               // 貪食蛇的格子
    static constexpr int BW = 10, BH = 20, BCell = 26;                            // 疊方塊
    static constexpr double HitY = 520, NoteFall = 1.5;                           // 跟節拍：判定線、音符落下的秒數

    struct Event { QString text; QPointF at; bool good = true; bool big = false; };
    struct Body {
        QPointF pos, vel;
        int face = 1;
        bool air = false, duck = false;
        double stun = 0, safe = 0, swing = 0, charge = -1;
    };
    struct Snake { QVector<QPoint> cells; QPoint dir; double dead = 0; };
    struct Item { QPointF pos; int kind = 0; double vy = 0, wait = 0; };          // 0 金幣、1 寶石、2 炸彈
    struct Plat { double x0, x1, y; };
    struct Note { double t = 0; int lane = 0; int hit[2] = { 0, 0 }; };           // 0 還沒、1 完美、2 不錯、3 漏掉
    struct Hurdle { double x = 0; int kind = 0; bool done = false; };             // 0 欄架（跳）、1 橫桿（蹲）、2 星星
    struct Board {
        QVector<quint8> cell = QVector<quint8>(BW * BH, 0);
        int kind = 0, rot = 0, x = 3, y = 0, next = 0, garbage = 0;
    };

    static bool hasSolo(Sport s) { return s != Sport::Soccer && s != Sport::Badminton; }     // 這兩種單人練習在 CourtSim
    static int target(Sport s);                                  // 先到幾分就贏；0＝時間到比分數
    static double duelSecs(Sport s);
    static const QVector<Plat> &plats();
    static QVector<QPoint> blockCells(int kind, int rot);

    void reset(Sport s, int players, quint32 seed, double secs);
    void step(const Keys k[2]);
    Keys think(int who, int level);                              // 電腦對手，level 1–5
    QByteArray save() const;
    bool load(const QByteArray &data);                           // 資料不合理就回傳 false，什麼都不改

    Sport sport = Sport::Basket;
    int players = 2;
    int score[2] = { 0, 0 }, combo[2] = { 0, 0 };
    double time = 0, left = 60;
    bool golden = false, over = false;                           // golden＝平手延長，先得分就贏
    int winner = -1;                                             // over 之後：0、1，-1＝平手
    QVector<Event> events;

    Body body[2];
    QPointF ball, ballV;
    int owner = -1;                                              // 籃球在誰手上
    double hold = 0;                                             // 進球後的停頓
    double clock = 0;                                            // 籃球：拿著多久了
    double ringY = 345;
    double ringX(int side) const { return side ? W - RingIn : RingIn; }
    QVector<QPointF> aim(int who) const;
    bool live = false;                                           // 羽球飛行中
    int side = 0;                                                // 羽球：輪到誰打（或誰發球）
    double landing() const;

    Snake snake[2];
    QVector<QPoint> food;
    QVector<Item> items;
    QVector<Note> notes;
    double fog[2] = { 0, 0 };                                    // 跟節拍：被對手干擾的剩餘秒數
    double dist[2] = { 0, 0 }, stamina[2] = { 1, 1 };
    QVector<Hurdle> track[2];
    Board board[2];

private:
    template <class S> void io(S &s);
    double rnd(double a, double b);
    double chance(int who);                                      // 電腦對手自己的亂數，不影響規則
    int turn() const { return int(time / Dt + 0.5) & 1; }
    int dirOf(int who) const { return who ? -1 : 1; }
    void say(const QString &t, const QPointF &at, bool good = true, bool big = false) { events.push_back({ t, at, good, big }); }
    bool pressed(const Keys k[2], int i, bool Keys::*m) const { return k[i].*m && !(m_old[i].*m); }
    void walk(int i, const Keys &k, double run, double jump, double lo, double hi);
    void stepBasket(const Keys k[2]);
    void stepSoccer(const Keys k[2]);
    void stepBadminton(const Keys k[2]);
    void stepSnake(const Keys k[2]);
    void stepCoins(const Keys k[2]);
    void stepRhythm(const Keys k[2]);
    void stepRun(const Keys k[2]);
    void stepBlocks(const Keys k[2]);
    void give(int who, bool restart);
    QPointF shotV(int who, double power) const;
    int hoopOf(int who) const { return players == 2 ? 1 - who : body[who].face > 0 ? 1 : 0; }
    void basketScored(int who, int pts, const QString &what, const QPointF &at);
    void kickoff(int to);
    void shuttlePoint(int who, const QString &what);
    void spawnSnake(int i);
    void addFood();
    bool blocked(const QPoint &c) const;
    void addCoin();
    int bag(int index);
    bool fits(const Board &b, int kind, int rot, int x, int y) const;
    void spawnBlock(int i);
    void lockBlock(int i);

    Keys aiBasket(int who, int level);
    Keys aiSoccer(int who, int level);
    Keys aiBadminton(int who, int level);
    Keys aiSnake(int who, int level);
    Keys aiCoins(int who, int level);
    Keys aiRhythm(int who, int level);
    Keys aiRun(int who, int level);
    Keys aiBlocks(int who, int level);

    quint32 m_rng = 1, m_airng[2] = { 1, 2 }, m_seed = 1;
    Keys m_old[2];
    double m_chargeT[2] = {}, m_from = 0, m_touch = 0;           // 出手位置、出手後自己多久不能碰球
    int m_shooter = -1, m_made = 0;
    double m_buffer[2] = {}, m_lag[2] = {}, m_stuckT = 0, m_stuckX = 0;
    bool m_low[2] = {}, m_smashed = false;
    double m_tick = 0, m_spawn = 0, m_bomb = 0, m_nextNote = 0, m_nextHurdle = 0;
    QVector<QPoint> m_turns[2];
    int m_grow[2] = {}, m_through[2] = { -1, -1 };
    double m_fall[2] = {}, m_das[2] = {}, m_ground[2] = {};
    bool m_dropReady[2] = { true, true };
    int m_index[2] = {};
    QVector<int> m_bag;
    double m_aiT[2] = {}, m_aiAim[2] = {};
    Keys m_aiKeys[2];
    int m_aiPiece[2] = { -1, -1 }, m_aiX[2] = {}, m_aiRot[2] = {};
};
