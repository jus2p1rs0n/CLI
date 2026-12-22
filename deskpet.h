#pragma once
// 桌面寵物、提醒泡泡與系統匣圖示。
#include <QColor>
#include <QDateTime>
#include <QImage>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QTimer>
#include <QVariant>
#include <QWidget>
#include <functional>

class Backend;
class QMenu;
class QSystemTrayIcon;

class PetBubble : public QWidget {
    Q_OBJECT
public:
    PetBubble();
    void say(const QString &text, const QPoint &petTop, int page);
    void follow(const QPoint &petTop);
    int page() const { return m_page; }
signals:
    void clicked(int page);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
private:
    QString m_text;
    int m_page = -1;
    QTimer m_hide;
};

class PetDash;
class PetGame;

class DeskPet : public QWidget {
    Q_OBJECT
public:
    struct PetBody { QImage img; QRect crop; int eyeRow = 0; };   // 去掉尾巴、補好輪廓、裁到身體範圍的精靈；crop 是它在 20x16 格子裡的位置
    DeskPet(Backend *backend, QObject *window, const QString &rootDir);
    ~DeskPet() override;
    void showMainWindow(int page = -1);     // 完整視窗

public slots:
    void onHiddenToTray();
    void onWantsAttention();

protected:
    void paintEvent(QPaintEvent *) override;
    void closeEvent(QCloseEvent *e) override;      // 寵物不能被「關閉視窗」關掉，只能從選單收起來
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;

    friend class PetDash;
    friend class PetGame;
private:
    enum class Mode { Idle, Walk, Sit, Sleep, Happy, Grab, Fall, Dizzy };
    QVariant setting(const char *key, const QVariant &fallback) const;
    void setSetting(const char *key, const QVariant &value);
    void applySettings();
    void tick();
    void setMode(Mode m, int ms);
    void chooseNext();
    QString frameKey() const;
    QRect area() const;              // 寵物目前所在螢幕的可用範圍（不含工作列）
    void buildMenu();
    void styleMenu();
    void remind();                   // 每分鐘檢查一次要不要提醒
    bool nextReminder(QString *text, int *page, QString *id, bool forced);
    void say(const QString &text, int page);
    void greet();
    bool mainHidden() const;
    bool locked() const;
    bool autostart() const;
    PetBody body(const QString &action, int tick) const;
    double spriteScale() const { return m_scale; }
    QImage portrait(const QString &action, int tick) const;   // 儀表板標題用的寵物肖像
    QColor bodyColor() const;                                  // 這隻寵物的主色（卡片配色用）
    void setHeld(bool held);                                   // 儀表板「接手」時寵物先藏起來，收起時再回來
    void setAutostart(bool on);
    void startFocus(int minutes);

    Backend *m_backend;
    QObject *m_window;
    QString m_root;
    QJsonObject m_sprites, m_cliSettings;
    QString m_species, m_color, m_name;
    int m_scale = 4;

    Mode m_mode = Mode::Idle;
    int m_dir = 1, m_frame = 0;
    qint64 m_modeUntil = 0;
    QPointF m_pos, m_velocity;
    QPoint m_grabOffset, m_lastMouse;
    bool m_dragged = false, m_fullscreen = false;
    QElapsedTimer m_clock, m_mouseClock;

    QTimer m_tick, m_minute;
    PetBubble m_bubble;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_menu = nullptr;

    QHash<QString, QDateTime> m_said;
    QDateTime m_lastSaid, m_muteUntil, m_focusUntil;
    QTimer m_focus;
    PetDash *m_dash = nullptr;
    PetGame *m_game = nullptr;
    int m_activeMinutes = 0;
    bool m_toldTray = false, m_held = false, m_heldWasVisible = false;
};
