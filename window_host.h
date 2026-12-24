#pragma once
#include <QQuickItem>
#include <QVector>
#include <QTimer>
#include <QImage>
#include <QRectF>

// WindowHost：把「由本程式啟動的子程序」所開的瀏覽器視窗（Edge / Chrome / Chromium）嵌進這個 QML 區塊，
// 由專案自己排版（仿 Hyprland dwindle：每個新視窗把最後一個視窗的區域沿較長邊對半切），而不是由 Windows 桌面管理。
// 視窗固定在格子裡：拖動後放開，落在另一個視窗上就跟它換位置，落在其他地方就回到原位。
// 只會接管「本程式的後代程序」開出的視窗，不會動到使用者自己開的瀏覽器。
//
// managed = true（水滴介面）：排版與動畫交給 QML（pages/BrowserStage.qml）。移動別的程式的視窗一定會卡，所以動畫期間
// 真正的視窗先停到螢幕外，由快照（WindowShot）代替它移動，停下來才把真正的視窗放回去，並裁成圓角。
class WindowHost : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)   // false = 暫時隱藏已接管的視窗
    Q_PROPERTY(QStringList titles READ titles NOTIFY titlesChanged)
    Q_PROPERTY(bool managed MEMBER m_managed NOTIFY managedChanged)
public:
    explicit WindowHost(QQuickItem *parent = nullptr);
    ~WindowHost() override;
    int count() const { return m_wins.size(); }
    bool active() const { return m_active; }
    void setActive(bool a);
    QStringList titles() const { return m_titles; }

    Q_INVOKABLE void releaseAll();   // 還給 Windows：恢復成一般獨立視窗
    Q_INVOKABLE void closeAll();     // 要求關閉（WM_CLOSE）
    Q_INVOKABLE void rescan();       // 立刻掃描一次（測試用）

    // 以下給 managed 用；座標都是這個元件裡的邏輯座標
    Q_INVOKABLE QVariantList ids() const;
    Q_INVOKABLE QString titleOf(int id) const;
    Q_INVOKABLE void place(int id, qreal x, qreal y, qreal w, qreal h, qreal rTop, qreal rBottom);   // 放到定位並裁圓角
    Q_INVOKABLE void park(int id, qreal w, qreal h);        // 收到螢幕外，先換成新的大小
    Q_INVOKABLE void conceal(int id);                       // 隱藏（離開瀏覽器頁、被對話框蓋住）
    Q_INVOKABLE void grab(int id);                          // 在背景擷取快照，好了發 shot；沒辦法擷取也會發
    Q_INVOKABLE void popOut(int id, qreal x = -1, qreal y = -1);   // 變回獨立視窗；有給座標就放在滑鼠那裡
    Q_INVOKABLE void closeOne(int id);
    QImage image(int id) const;

signals:
    void countChanged();
    void activeChanged();
    void titlesChanged();
    void managedChanged();
    void opened(int id);
    void closed(int id);
    void shot(int id);
    void strayed(int id, const QRectF &rect);   // 使用者抓著瀏覽器自己的分頁列拖動後放開，rect 是放開的位置

protected:
    void geometryChange(const QRectF &n, const QRectF &o) override;
    void itemChange(ItemChange c, const ItemChangeData &d) override;

private:
    struct Win;
    void scan();
    void relayout();
    void tickWatch();     // 偵測使用者拖動：放開後換位或歸位（Hyprland 式）
    void drop(int i, bool restore);
    Win *find(int id) const;
    bool m_managed = false;
    int m_nextId = 1;
    QVector<void *> m_released;   // 使用者彈出去的視窗，不要再收回來
    void *m_hook = nullptr;   // 視窗一出現就接管，不等下一次掃描，才不會在桌面上閃一下
    QVector<Win *> m_wins;
    QStringList m_titles;
    QTimer m_timer, m_watch;
    int m_drag = -1;      // 正在被拖動的視窗索引，-1 = 沒有
    bool m_active = true;
};

// 視窗快照：等比例鋪滿、靠左上對齊、四角圓角
class WindowShot : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal radiusTop MEMBER m_rt NOTIFY changed)
    Q_PROPERTY(qreal radiusBottom MEMBER m_rb NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
public:
    explicit WindowShot(QQuickItem *parent = nullptr);
    bool ready() const { return !m_img.isNull(); }
    Q_INVOKABLE void load(QQuickItem *host, int id);
signals:
    void changed();
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &n, const QRectF &o) override;
private:
    QImage m_img;
    bool m_dirty = false;
    qreal m_rt = 14, m_rb = 20;
};
