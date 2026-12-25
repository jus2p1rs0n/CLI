#pragma once
// 足球與羽球單人練習的規則與物理：只吃上下左右四個鍵，不碰視窗，所以可以單獨測試（dev/gametest.cpp）。
// 場地是固定大小的虛擬座標，畫的時候才縮放，螢幕大小不影響難度。
#include <QPointF>
#include <QString>
#include <QVector>

// 前三種是球類；足球與羽球的單人練習在這裡，其他全部在 arena
enum class Sport { Basket, Soccer, Badminton, Snake, Coins, Rhythm, Run, Blocks, Sumo, Paint };
constexpr int kSportCount = 10;

struct Keys { bool left = false, right = false, up = false, down = false, drop = false, hold = false; };      // drop＝空白鍵、hold＝Shift，只有疊方塊用

class CourtSim {
public:
    static constexpr double W = 1280, H = 680, Floor = 600;      // 地面以下是球場與按鍵提示
    static constexpr double Dt = 1.0 / 60;
    static constexpr double PetH = 32;                           // 寵物中心到腳底
    static constexpr double RingHalf = 48, RingIn = 92;          // 籃框半寬、離牆距離
    static constexpr double GoalW = 105, GoalH = 190, Box = 240; // 球門；Box 以內不能帶球進去
    static constexpr double NetX = W / 2, NetTop = Floor - 125;

    struct Event { QString text; QPointF at; int pts = 0; bool good = true; };

    void reset(Sport s, quint32 seed);
    void step(const Keys &k);
    static Keys bot(const CourtSim &s);                          // 測試用的玩家：只會按上下左右

    Sport sport = Sport::Soccer;
    int score = 0, streak = 0;
    QVector<Event> events;                                       // 這一步發生的事
    double time = 0;

    QPointF pet, petV;                                           // 玩家（中心）
    int face = 1;
    bool air = false;
    double charge = -1;                                          // -1＝沒在集氣，0–1＝力道
    bool chargeLow = false;

    bool right = true;                                           // 球門在哪一側
    double goalX() const { return right ? W - GoalW : GoalW; }   // 球門線
    QVector<QPointF> aim() const;                                // 集氣時的預測路線（只給前半段）

    QPointF ball, ballV;                                         // 足球／羽球
    bool carried = false, live = false;
    double keeperY = 0, keeperV = 0, keeperWait = 1;             // 守門員離地高度；keeperWait 小於 0.3 是準備起跳
    QPointF rival;                                               // 羽球對手
    double swing = 0, rivalSwing = 0;                            // 揮拍動畫剩餘時間
    int side = 0;                                                // 羽球正飛向：-1 玩家、1 對手
    double landing() const;                                      // 羽球會落在哪裡
    // 羽球的飛行，對打也用同一套
    static void fly(QPointF &p, QPointF &v);
    static double lands(QPointF p, QPointF v, bool *clears);
    static QPointF loft(const QPointF &from, double tx, double degrees);
    static bool smashTo(const QPointF &from, double tx, QPointF *v, double speed = 1500);      // 往右殺；往左的話先左右翻轉

private:
    double rnd(double a, double b);
    void stepSoccer(const Keys &k);
    void stepBadminton(const Keys &k);
    void award(int pts, const QString &text, const QPointF &at);
    void miss(const QString &text, const QPointF &at);
    void newBall();
    void serve();
    void ballStep();
    void rallyOver(bool won, const QString &text, int pts);

    quint32 m_rng = 1;
    Keys m_old;
    double m_launchX = 0;
    bool m_smashed = false;
    int m_rally = 0;
    double m_ballT = 0, m_noTouch = 0, m_buffer = 0, m_think = 0, m_wait = 0, m_rivalErr = 0;
    bool m_bufferLow = false, m_fault = false;
};
