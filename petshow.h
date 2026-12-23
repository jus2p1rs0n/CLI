#pragma once
// 點寵物時「牠怎麼把東西拿給你看」：投影機、遙控電視、舉牌子、想法泡泡、捲軸。
// 這裡只管道具、外框和開關動畫；內容由 PetDash 畫。
#include <QColor>
#include <QElapsedTimer>
#include <QPixmap>
#include <QRectF>
#include <QTimer>
#include <QWidget>
#include <functional>

namespace PetShow {
struct Room { int side, top, bottom, frameTop, frameBottom, gapMin, gapMax; };   // 紙張四周留白、外框凸出多少、離寵物多遠
Room room(const QString &show);
bool hasProps(const QString &show);

struct Scene {
    QString show;
    QRectF pet;                       // 寵物視窗（螢幕座標）
    QPointF hand;                     // 手的位置
    double s = 4;                     // 一個像素格有多大
    int dir = 1;                      // 面向右 1、左 -1
    QRectF paper;                     // 紙張（螢幕座標）
    QColor accent, ink, light, dark, fur, line;
};
QRect bounds(const Scene &c);                                                    // 道具會用到的範圍
void frame(QPainter &p, const QString &show, const QRectF &r, const Scene &c);    // 紙張和外框
void props(QPainter &p, const Scene &c, double open, double seconds, double press);
std::function<void(QPainter &, double)> opening(const QPixmap &pm, const QRect &card, const Scene &c);

// 開著的時候留在寵物手上的道具；點得穿
class Stage : public QWidget {
public:
    Stage();
    void set(const Scene &c, bool lively);
    void press();                     // 按一下遙控器
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Scene m_c;
    QTimer m_timer;
    QElapsedTimer m_clock, m_press;
};
}
