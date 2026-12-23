#pragma once
// 寵物的右鍵選單。內容來自 DeskPet::buildMenu() 建好的 QMenu，這裡只負責用不同的樣子畫出來。
#include <QColor>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFont>
#include <QTimer>
#include <QVector>
#include <QWidget>

class DeskPet;
class QPainter;

// 選單和面板共用的畫法
namespace PetPaint {
void shadow(QPainter &p, const QRectF &r, double radius, const QColor &c, int size, double strength);
void pearl(QPainter &p, const QRectF &r, double radius, const QColor &top, const QColor &bottom);
void icon(QPainter &p, const QRectF &r, const QString &name, int px, const QColor &c, bool fill = false);
}

class QAction;
class QMenu;

class PetMenu : public QWidget {
    Q_OBJECT
public:
    explicit PetMenu(DeskPet *pet);
    void open(const QRect &anchor, bool onPet);        // anchor：寵物（或滑鼠）在螢幕上的範圍
    void dismiss();                                    // 播完收起動畫才藏起來
    static QList<QPair<QString, QString>> styles();    // 可以選的樣子 { id, 名稱 }

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void hideEvent(QHideEvent *) override;

private:
    enum class Kind { Bubble, Dock, Tile, Toggle, Row, Pill, Back, SubRow, Pic };
    struct Item { Kind kind; QRectF r; QAction *a = nullptr; int index = -1; double hover = 0; bool scrolls = false; };

    QMenu *menu() const;                               // 目前這一層
    void relayout();
    void layoutFan();
    void layoutDock();
    double layoutRoot(double x, double y, double w, bool face);
    double layoutSub(double x, double y, double w, double maxH);
    void magnify();                                    // 懸浮列：滑鼠附近的圖示變大
    void place(const QSizeF &card, bool overPet);
    void activate(int i);
    void back();
    int itemAt(const QPointF &p) const;
    bool solid(const QPointF &p) const;                // 這一點是不是選單的實體部分（不是透明的地方）
    void setHover(int i);
    void step();
    void wake();
    bool anim() const;
    void drawItem(QPainter &p, const Item &it, double alpha);
    void drawHeader(QPainter &p);
    void icon(QPainter &p, const QRectF &r, const QString &name, int px, const QColor &c, bool fill = false) const;
    void label(QPainter &p, const QRectF &r, const QString &t, int px, const QColor &c, bool bold, int flags) const;
    QFont fnt(int px, bool bold) const;

    DeskPet *m_pet;
    QString m_style;
    QVector<int> m_path;                               // 走進了哪幾層
    QVector<Item> m_items;
    QRect m_anchor;
    bool m_onPet = false, m_body = false, m_closing = false, m_wasDown = false, m_face = true;
    QRectF m_card, m_header, m_view;                   // 卡片（或整隻寵物）、標題、可捲動的範圍
    QPointF m_origin;                                  // 動畫從哪裡長出來
    QString m_title;
    double m_scroll = 0, m_scrollMax = 0, m_mag = 0;
    int m_hot = -1, m_down = -1, m_hs = 10;
    QPointF m_mouse;
    bool m_press = false, m_drag = false, m_handOver = false;      // 拖著放大的寵物走；把身體交給面板
    QPoint m_pressAt, m_grab;
    QTimer m_anim, m_watch;
    QElapsedTimer m_open, m_page, m_closed;
    QColor m_bg, m_soft, m_line, m_ink, m_muted, m_accent, m_border;
    QString m_family;
};
