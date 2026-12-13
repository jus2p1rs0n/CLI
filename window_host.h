#pragma once
#include <QQuickItem>
#include <QVector>
#include <QTimer>

// WindowHost：把「由本程式啟動的子程序」所開的瀏覽器視窗（Edge / Chrome / Chromium）嵌進這個 QML 區塊，
// 由專案自己排版（仿 Hyprland dwindle：每個新視窗把最後一個視窗的區域沿較長邊對半切），而不是由 Windows 桌面管理。
// 視窗固定在格子裡：拖動後放開，落在另一個視窗上就跟它換位置，落在其他地方就回到原位。
// 只會接管「本程式的後代程序」開出的視窗，不會動到使用者自己開的瀏覽器。
class WindowHost : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)   // false = 暫時隱藏已接管的視窗
    Q_PROPERTY(QStringList titles READ titles NOTIFY titlesChanged)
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

signals:
    void countChanged();
    void activeChanged();
    void titlesChanged();

protected:
    void geometryChange(const QRectF &n, const QRectF &o) override;
    void itemChange(ItemChange c, const ItemChangeData &d) override;

private:
    struct Win;
    void scan();
    void relayout();
    void tickWatch();     // 偵測使用者拖動：放開後換位或歸位（Hyprland 式）
    void drop(int i, bool restore);
    QVector<Win *> m_wins;
    QStringList m_titles;
    QTimer m_timer, m_watch;
    int m_drag = -1;      // 正在被拖動的視窗索引，-1 = 沒有
    bool m_active = true;
};
