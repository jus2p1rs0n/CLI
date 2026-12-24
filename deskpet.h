#pragma once
// 桌面寵物、提醒泡泡與系統匣圖示。
#include <QColor>
#include <QDateTime>
#include <QImage>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QQuickPaintedItem>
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

// 應用程式畫面裡的小寵物：跟桌面上那隻同一個物種、同一種毛色
class PetView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString action READ action WRITE setAction NOTIFY changed)     // idle blink walk sit sleep happy grab dizzy
    Q_PROPERTY(int frame READ frame WRITE setFrame NOTIFY changed)
    Q_PROPERTY(bool flip READ flip WRITE setFlip NOTIFY changed)
    Q_PROPERTY(QString species READ species WRITE setSpecies NOTIFY changed)  // 空的＝目前這一隻
    Q_PROPERTY(QString fur READ fur WRITE setFur NOTIFY changed)              // 空的＝目前的毛色
    Q_PROPERTY(QVariantMap look READ look NOTIFY lookChanged)                 // 目前的 species fur name label tintable
    Q_PROPERTY(QVariantList kinds READ kinds CONSTANT)                        // 可以選的品種 { id, label }
    Q_PROPERTY(QVariantList furs READ furs CONSTANT)                          // 可以選的毛色 { id, label }
public:
    explicit PetView(QQuickItem *parent = nullptr);
    static void init(Backend *backend, const QString &rootDir);
    void paint(QPainter *p) override;
    QString action() const { return m_action; }
    int frame() const { return m_frame; }
    bool flip() const { return m_flip; }
    void setAction(const QString &v) { if (v != m_action) { m_action = v; emit changed(); update(); } }
    void setFrame(int v) { if (v != m_frame) { m_frame = v; emit changed(); update(); } }
    void setFlip(bool v) { if (v != m_flip) { m_flip = v; emit changed(); update(); } }
    QString species() const { return m_species; }
    QString fur() const { return m_fur; }
    void setSpecies(const QString &v) { if (v != m_species) { m_species = v; emit changed(); update(); } }
    void setFur(const QString &v) { if (v != m_fur) { m_fur = v; emit changed(); update(); } }
    QVariantMap look() const;
    QVariantList kinds() const;
    QVariantList furs() const;
signals:
    void changed();
    void lookChanged();
private:
    QString m_species, m_fur;
    QString m_action = QStringLiteral("idle");
    int m_frame = 0;
    bool m_flip = false;
};

class PetDash;
class PetGame;
class PetMenu;

class DeskPet : public QWidget {
    Q_OBJECT
public:
    struct MenuLook { QColor bg, hover, line, ink, muted, accent, border; QString family; };
    struct PetBody { QImage img; QRect crop; int eyeRow = 0; QColor fur, light, shade, line, foot, belly; };   // 去掉尾巴、補好輪廓、裁到身體範圍的精靈；crop 是它在 20x16 格子裡的位置
    DeskPet(Backend *backend, QObject *window, const QString &rootDir);
    ~DeskPet() override;
    void showMenu();                        // 在寵物身上打開選單（寵物沒出來就開在滑鼠旁邊）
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
    friend class GameField;
    friend class PetMenu;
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
    struct MonthState { bool has = false; double ratio = -1; QString text; };      // 本月時數；ratio < 0 表示沒設門檻
    MenuLook menuLook() const;       // 選單的配色與字體，跟著目前的寵物
    MonthState monthState() const;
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
    QImage portrait(const QString &action, int tick, const QString &species = QString(), const QString &color = QString()) const;   // 儀表板標題用的寵物肖像
    QColor bodyColor() const;                                  // 這隻寵物的主色（卡片配色用）
    void comeHere();                                           // 叫牠到滑鼠所在的螢幕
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
    PetMenu *m_pop = nullptr;
    PetGame *m_game = nullptr;
    int m_activeMinutes = 0;
    bool m_toldTray = false, m_held = false, m_heldWasVisible = false;
};
