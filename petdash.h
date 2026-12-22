#pragma once
// 寵物頭上的袖珍儀表板：每個功能都是原生畫出來的小版本，不依賴應用程式視窗。
// 只有「開啟應用程式」按鈕才會叫出主視窗。
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <functional>

class Backend;
class DeskPet;
class QLineEdit;
class QProcess;

class PetDash : public QWidget {
    Q_OBJECT
public:
    enum class Page { Home, Reports, Accounts, AddAccount, Courses, Work, Quick, Terminal, Settings, Help, Games };
    explicit PetDash(DeskPet *pet);
    ~PetDash() override;
    void popup(Page page = Page::Home);
    void follow();
    void flash(const QString &text);                  // 取代程式下方的訊息列
    static Page fromAppPage(int appPage);             // 應用程式頁碼 → 對應的袖珍頁

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void hideEvent(QHideEvent *) override;

private:
    struct Hit { QRect r, clip; std::function<void()> fn; };

    // 版面引擎：p 有值就畫並登記點擊區，沒有就只量高度
    int run(QPainter *p);
    void relayout();
    void go(Page page);
    void openApp();
    int topH() const;
    int botH() const;
    QRectF paper() const;
    void applyStyle();
    void updateMood();
    bool useAnim() const;
    QPixmap snapshot();
    void restyleEdits();
    void armOutside();
    // 原語
    QFont fnt(int px, bool bold = false) const;
    int text(const QString &t, int x, int w, int px, const QColor &c, bool bold = false, int flags = Qt::AlignLeft);
    int line(const QString &t, int x, int w, int px, const QColor &c, bool bold = false, int flags = Qt::AlignLeft);   // 單行，過長加省略號
    void button(const QRect &r, const QString &t, std::function<void()> fn, bool primary = false, const QColor &ink = QColor());
    void tap(const QRect &r, std::function<void()> fn);
    void rule();
    void label(const QString &left, const QString &right = QString(), const QColor &rightInk = QColor());
    void bar(const QRect &r, double ratio, const QColor &fill, double mark = -1, double second = 0);
    void chip(int x, int y, const QString &t, const QColor &c, int *width = nullptr);
    void toggleRow(const QString &name, bool on, std::function<void()> fn);
    void segRow(const QString &name, const QStringList &labels, int current, std::function<void(int)> fn);
    void stepRow(const QString &name, const QString &value, std::function<void()> dec, std::function<void()> inc);
    QLineEdit *edit(int i, const QRect &r, const QString &placeholder, bool password = false);
    void footerBegin(int h);
    // 各頁
    void pageHome();
    void pageReports();
    void pageAccounts();
    void pageAddAccount();
    void pageCourses();
    void pageWork();
    void pageQuick();
    void pageTerminal();
    void pageSettings();
    void pageHelp();
    void pageGames();
    void updateBlock(bool always);
    bool confirm(const QString &key);                // 兩段式確認：第一次點變成「確定？」
    void termRun(const QString &cmd);
    void termAppend(const QString &s);

    DeskPet *m_pet;
    Backend *b;
    Page m_page = Page::Home;
    QVector<Hit> m_hits;
    QTimer m_tick, m_toastTimer;
    QString m_toast;
    class GenieOverlay *m_genie = nullptr;
    bool m_opening = false, m_skipAnim = false;
    // 「寵物身體」樣式：精靈放大成面板，眼睛留在上面，肚子是內容
    bool m_bodyStyle = true, m_snap = false, m_drag = false, m_wasDown = false;
    QPoint m_dragOff;
    QTimer m_outside;                                 // 點到面板外面（含其他程式）就收起
    double m_hs = 9, m_em = 1.7;
    int m_headPx = 0, m_footPx = 0, m_ix = 0;
    QString m_act = QStringLiteral("idle"), m_mood;
    // 標題列要用的「現況」：先算好，標題與首頁共用
    bool m_hasNote = false;
    QString m_note, m_noteId;
    int m_notePage = -1;
    int m_scroll = 0, m_content = 0, m_footerH = 0;
    // 繪製中的狀態
    QPainter *m_p = nullptr;
    int m_y = 0, m_off = 0, m_bodyTop = 0, m_bodyBottom = 0, m_bodyEnd = 0;
    bool m_footerSeen = false, m_inBody = false;
    // 輸入欄
    QLineEdit *m_in[3] = { nullptr, nullptr, nullptr };
    bool m_inUsed[3] = { false, false, false };
    std::function<void()> m_enter[3];
    // 各頁狀態
    QSet<QString> m_open;                // 展開的課程分類
    QString m_confirmKey;
    QString m_loginMode = QStringLiteral("headless");
    QPointer<QProcess> m_proc;
    QString m_termOut;
    int m_pickedCategory = 0;
};
