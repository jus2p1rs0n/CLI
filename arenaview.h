#pragma once
// 小遊戲共用的繪圖，以及 Arena（雙人對打與新遊戲）的畫面。只畫圖，不管規則也不管按鍵。
#include "arena.h"
#include <QColor>
#include <QFont>
#include <QRectF>
#include <functional>

class QPainter;

namespace GameArt {
struct Court { QColor floor, line; };
Court courtOf(Sport s);
void ball(QPainter &p, Sport s, const QPointF &c, double r, const QPointF &dir = { 0, 1 }, double turn = 0);
void racket(QPainter &p, const QPointF &hand, double angle);
QString keyword(int key);                                         // 空白、Shift、Enter；方向鍵是空的
void keycap(QPainter &p, const QRectF &r, int key, bool down, const QColor &ink, const QColor &accent);
void icon(QPainter &p, Sport s, const QPointF &c, double r);           // 選單上的圖示
void arrow(QPainter &p, const QPointF &c, double r, int lane, const QColor &fill, const QColor &edge);      // 0 左 1 下 2 上 3 右
void coin(QPainter &p, const QPointF &c, double r, int kind);
void bucket(QPainter &p, const QPointF &c, double r);
void hoop(QPainter &p, double x, double y, bool right, bool front);
void goal(QPainter &p, bool right, double height = CourtSim::GoalH);
void net(QPainter &p);
}

class ArenaView {
public:
    // who、動作、是否朝左、腳底位置、橫向與縱向縮放、旋轉
    std::function<void(QPainter &, int, const QString &, bool, const QPointF &, double, double, double)> pet;
    std::function<QFont(int, bool)> font;
    QColor side[2] = { QColor("#ff9f43"), QColor("#4aa8ff") };         // 兩邊的代表色
    int me = 0;                                                        // 自己是哪一邊；-1＝都不是

    void back(QPainter &p, const Arena &a) const;                      // 不會動的場景
    void paint(QPainter &p, const Arena &a) const;
    QVector<QRectF> moving(const Arena &a) const;                      // 這一格有東西的範圍
    bool still(const Arena &a);                                        // 跟上次比完全沒變（貪食蛇、疊方塊多數時候都沒變）

private:
    void body(QPainter &p, const Arena &a, int i, double floor, const QString &act, double sx = 1, double sy = 1, double turn = 0) const;
    double centre(const Arena &a, int i) const { return a.players == 1 ? Arena::W / 2 : i ? Arena::W - 330 : 330; }
    double lane(const Arena &a, int i) const { return a.players == 1 ? Arena::W / 2 : i ? Arena::W - 320 : 320; }
    double ground(const Arena &a, int i) const { return a.players == 2 && i == 0 ? Arena::Floor - 270 : Arena::Floor; }
    QByteArray m_sig;
    mutable QVector<quint8> m_tiles;                                   // 塗地盤上一次畫的顏色
};
