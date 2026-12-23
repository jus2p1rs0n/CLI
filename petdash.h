#pragma once
// 寵物頭上的袖珍儀表板：每個功能都是原生畫出來的小版本，不依賴應用程式視窗。
// 只有「開啟應用程式」按鈕才會叫出主視窗。
#include "petshow.h"
#include <QElapsedTimer>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <functional>
#include <QPixmap>

class Backend;
class DeskPet;
class QLineEdit;
class QProcess;

class PetDash : public QWidget {
    Q_OBJECT
public:
    enum class Page { Home, Reports, Accounts, AddAccount, Courses, Work, Quick, Terminal, Settings, Help, Games, Pet };
    explicit PetDash(DeskPet *pet);
    ~PetDash() override;
    void popup(Page page = Page::Home);
    void follow();
    void place(int w, int h, bool glide = false);
    void petMoved() { if (isVisible()) syncProps(); }  // 寵物被滑鼠拖著走：道具馬上跟上
    void swapTo(const QRect &g);                      // 換大小：位置、大小、內容同一瞬間換掉
    int width() const { return m_next.isValid() ? m_next.width() : QWidget::width(); }      // 先照新大小畫好再換
    int height() const { return m_next.isValid() ? m_next.height() : QWidget::height(); }
    void flash(const QString &text);                  // 取代程式下方的訊息列
    static QList<QPair<QString, QString>> styles();   // 畫面形狀 { id, 名稱 }
    static QList<QPair<QString, QString>> shows();    // 寵物怎麼拿給你看 { id, 名稱 }
    void raiseProps();
    void takeOver() { m_takeOver = true; }            // 下一次打開：直接接手已經放大的寵物，不另外開畫面
    bool busy() const { return isVisible() || m_opening; }      // 開著，或正在打開
    static Page fromAppPage(int appPage);             // 應用程式頁碼 → 對應的袖珍頁

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void hideEvent(QHideEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    struct Hit { QRect r, clip; std::function<void()> fn; };

    // 版面引擎：p 有值就畫並登記點擊區，沒有就只量高度
    int run(QPainter *p);
    void paintAll(QPainter &p);
    void relayout();
    void enter(Page page);
    void go(Page page);
    void openApp();
    int topH() const;
    int botH() const;
    QRectF paper() const;
    void applyStyle();
    void updateMood();
    bool useAnim() const;
    QPixmap snapshot();
    PetShow::Scene scene() const;
    void syncProps();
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
    // 一項設定一張卡：圖示、名稱、一句現在的狀態，右邊是箭頭、勾勾（tail＝圖示名稱）或開關（"on"／"off"）。整張都能點
    void card(const char *icon, const QString &name, const QString &sub, const char *tail, std::function<void()> fn, bool chosen = false, int keep = 44);
    // 點一下展開全部選項，每個都有一句說明；選了就收起來。一次只展開一個
    void pickCard(const char *icon, const QString &name, const QString &id, const QList<QPair<QString, QString>> &all, const QStringList &hints, int at, std::function<void(const QString &)> choose);
    void segRow(const QString &name, const QStringList &labels, int current, std::function<void(int)> fn);
    void stepRow(const QString &name, const QString &value, std::function<void()> dec, std::function<void()> inc);
    QLineEdit *edit(int i, const QRect &r, const QString &placeholder, bool password = false);
    void footerBegin(int h);
    // 各頁
    void pageHome();
    // 首頁的積木：給位置和寬度，畫完把 m_y 往下推
    void blockNote(int x, int w);
    void blockHours(int x, int w, int h);
    void blockAccount(int x, int w);
    void blockWork(int x, int w);
    void blockFocus(int x, int w);
    void blockNav(int x, int w, int cols);
    void homeMini();
    void water(const QRectF &r, double radius, double level, const std::function<void(const QColor &)> &words);
    void glyph(const QRect &r, const QString &name, int px, const QColor &c, bool fill = false);
    void iconButton(const QRect &r, const QString &name, std::function<void()> fn, bool primary = false);
    bool hot(const QRect &onScreen) const;            // 滑鼠是不是指著這一塊（已含捲動）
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
    void pagePet();
    void setPet(const char *key, const QVariant &value);      // 改寵物的樣子，面板跟著換色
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
    QString m_style = QStringLiteral("wide"), m_show = QStringLiteral("project");
    PetShow::Stage *m_stage = nullptr;                // 寵物手上的道具
    QRect m_crop;                                     // 身體在精靈格子裡的範圍
    QColor m_fur;
    QSize m_next;
    enum Where { Above, Below, Left, Right } m_where = Above;     // 畫面在寵物的哪一邊
    bool m_glide = false;                             // 正在滑到新位置
    int m_gap = 0;                                    // 面板離寵物多遠
    QElapsedTimer m_static;                           // 電視轉台的雜訊
    bool m_full = false;                              // 迷你水滴按了「展開」
    QTimer m_wave;                                    // 首頁水面
    QRect m_tank;
    QPixmap m_back;                                   // 上一次完整畫好的面板；水面動的時候只重畫水的部分
    std::function<void()> m_tankPaint;
    QRect m_tankArgs;
    bool m_waveFrame = false;
    QPoint m_mouse{ -1, -1 };
    int m_hotHit = -1;
    bool m_bodyStyle = true, m_snap = false, m_drag = false, m_wasDown = false;
    QPoint m_dragOff;
    QTimer m_outside;                                 // 點到面板外面（含其他程式）就收起
    double m_hs = 10;                                 // 放大後一個像素格的大小
    bool m_press = false, m_takeOver = false, m_asBody = false, m_focusOpen = false;
    QPoint m_pressAt;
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
