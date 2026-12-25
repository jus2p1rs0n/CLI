#include "petdash.h"
#include "backend.h"
#include "deskpet.h"
#include "petgame.h"
#include "petmenu.h"
#include "petshow.h"
#include "appupdater.h"

#define NOMINMAX
#include <windows.h>
#include <QApplication>
#include <QKeyEvent>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QCoreApplication>
#include <cmath>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScreen>
#include <QWheelEvent>
#include <algorithm>

namespace {
// 配色跟著寵物走：popup() 時依牠身體的主色重算
QColor kPaper("#fffcf5"), kInk("#2f2a22"), kMuted("#857762"), kAccent("#9a6b3f"), kSoft("#f3e9d6"),
    kTrack("#eadfcb"), kOk("#5d7a46"), kBad("#b3472f"), kLine("#e2d4b8"), kBg("#f7f0e2"), kCard("#f8f1e2"), kCardSel("#ecdcc0");
int kW = 340, kPad = 14, kInner = kW - 2 * kPad;          // 依樣式（寵物身體／簡約卡片）在 applyStyle() 重算
int kMT = 0, kMB = 0;                                     // 上下留白（含外框）
int kM = 0;                                               // 浮動樣式四周留給陰影的寬度
constexpr int kMaxH = 620;

// 跟右鍵選單同一套配色
void applyTheme(const DeskPet::MenuLook &k, bool belly = false) {
    auto mix = [](const QColor &a, const QColor &b, double t) {
        return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t);
    };
    kPaper = QColor("#fffdf8");
    kInk = k.ink; kMuted = k.muted; kAccent = k.accent; kSoft = k.hover; kLine = k.line; kBg = k.bg;
    kTrack = mix(k.hover, k.border, 0.35);
    kCard = mix(kPaper, k.hover, 0.45);
    kCardSel = k.hover;
    if (!belly) return;
    // 直接寫在肚子上：底是毛色，按鈕和格子用比較亮的顏色才看得出來
    kSoft = mix(k.hover, kPaper, 0.70);
    kCard = mix(k.hover, kPaper, 0.42);
    kCardSel = mix(k.hover, kPaper, 0.85);
    kTrack = mix(k.hover, k.border, 0.55);
    kLine = mix(k.hover, k.border, 0.6);
    kMuted = mix(k.muted, k.ink, 0.5);
}

QString hm(int minutes) { return QStringLiteral("%1 小時 %2 分").arg(minutes / 60).arg(minutes % 60); }

QString stripAnsi(QString s) {
    static const QRegularExpression re(QStringLiteral("\x1b\\[[0-9;?]*[A-Za-z]|\x1b\\][^\x07\x1b]*(\x07|\x1b\\\\)"));
    s.remove(re);
    s.remove(QLatin1Char('\r'));
    return s;
}

// 與 cool -t 同格式：00小時 00分 00秒（精度到秒，不能縮水）
QString hmsText(double minutes) {
    const int sec = int(qRound(minutes * 60));
    return QStringLiteral("%1小時 %2分 %3秒").arg(sec / 3600, 2, 10, QChar('0')).arg(sec / 60 % 60, 2, 10, QChar('0')).arg(sec % 60, 2, 10, QChar('0'));
}

QString statusText(const QString &s) {
    return s == "completed" ? QStringLiteral("完成") : s == "failed" ? QStringLiteral("失敗")
         : s == "stopped" ? QStringLiteral("已停止") : s == "active" ? QStringLiteral("進行中") : s;
}
}


// ───────────────────────── 寵物身體外殼 ─────────────────────────
// 頭（含臉）照原本的像素比例放大，下面照同樣大小的格子長出身體、手腳和肚子；內容直接寫在肚子上。
int headRowsOf(const DeskPet::PetBody &b) { return qMin(b.eyeRow + 4, b.img.height() - 2); }
int headPxOf(const DeskPet::PetBody &b, double cell) { return qRound(headRowsOf(b) * cell); }

void drawShell(QPainter &p, const DeskPet::PetBody &b, const QRectF &r, double cell) {
    if (b.img.isNull()) return;
    const int head = headRowsOf(b), W = qMax(b.img.width(), qRound(r.width() / cell)), H = qMax(b.img.height(), qRound(r.height() / cell));
    static QImage last;                                              // 面板開著時一直畫同一張，記住就好
    static QImage face;
    static QRgb fur = 0;
    if (last.width() != W || last.height() != H || fur != b.fur.rgb() || face != b.img) {
        face = b.img;
        fur = b.fur.rgb();
        QImage im(W, H, QImage::Format_ARGB32);
        im.fill(Qt::transparent);
        const int x0 = 1, x1 = W - 2, y0 = head - 2, y1 = H - 2;     // 身體的範圍
        const double big = qMin(4.0, qMin((x1 - x0) / 2.0, (y1 - y0) / 2.0)), low = qMin(4.0, big);
        auto round = [](int x, int y, int l, int t, int rr, int bb, double up, double dn) {
            if (x < l || x > rr || y < t || y > bb) return false;
            const double k = y - t < up ? up : bb - y < dn ? dn : 0;
            if (k <= 0) return true;
            const double dy = y - t < up ? up - (y - t) - 0.5 : dn - (bb - y) - 0.5;
            const double dx = x - l < k ? k - (x - l) - 0.5 : rr - x < k ? k - (rr - x) - 0.5 : 0;
            return dx <= 0 || dx * dx + dy * dy <= k * k;
        };
        auto in = [&](int x, int y) { return round(x, y, x0, y0, x1, y1, big, low); };
        // 腳先畫，身體蓋在上面
        const int fw = qMax(3, W / 5), gap = qMax(1, W / 12);
        for (int side = 0; side < 2; ++side) {
            const int l = side ? W / 2 + gap : W / 2 - gap - fw;
            for (int y = H - 4; y < H; ++y) for (int x = l; x < l + fw; ++x) {
                if (y < 0 || x < 0 || x >= W || (y == H - 1 && (x == l || x == l + fw - 1))) continue;
                im.setPixelColor(x, y, y == H - 1 || x == l || x == l + fw - 1 ? b.line : b.foot);
            }
        }
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            if (!in(x, y)) continue;
            const bool rim = !in(x - 1, y) || !in(x + 1, y) || !in(x, y - 1) || !in(x, y + 1);
            const bool belly = y >= head && round(x, y, x0 + 2, head, x1 - 2, y1 - 1, qMin(3.0, big), qMin(3.0, low)) && in(x - 2, y) && in(x + 2, y) && in(x, y + 1);
            im.setPixelColor(x, y, rim ? b.line : belly ? b.belly : !in(x - 2, y) ? b.light : !in(x + 2, y) || !in(x, y + 2) ? b.shade : b.fur);
        }
        if (H - head > 14) for (int side = 0; side < 2; ++side)      // 小手搭在肚子兩邊
            for (int k = -1; k < 5; ++k) for (int j = 0; j < 3; ++j) {
                if ((k == -1 || k == 4) && j == 0) continue;
                const int x = side ? W - 1 - j : j, y = head + 5 + k;
                im.setPixelColor(x, y, k == -1 || k == 4 || j == 0 ? b.line : b.fur);
            }
        const int hx = (W - b.img.width()) / 2;
        for (int y = 0; y < head; ++y) for (int x = 0; x < b.img.width(); ++x) {
            const QColor k = b.img.pixelColor(x, y);
            if (k.alpha()) im.setPixelColor(hx + x, y, k);
        }
        last = im;
    }
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.drawImage(r, last);
    p.restore();
}

// ───────────────────────── 展開／收起動畫 ─────────────────────────
// 動畫層只負責計時與畫在螢幕座標上，畫什麼由 Draw 決定：
//   寵物身體：精靈從原本的大小與位置放大成面板（收起時倒過來）
//   簡約卡片：魔術精靈（macOS 縮小視窗那種吐出來／吸回去）
class GenieOverlay : public QWidget {
public:
    using Draw = std::function<void(QPainter &, double)>;
    GenieOverlay() {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::NoDropShadowWindowHint
                       | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        m_timer.setInterval(15);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] {
            if (m_clock.elapsed() >= m_ms) finish(); else update();
        });
    }
    void run(const QRect &bounds, bool opening, int ms, Draw draw, std::function<void()> done) {
        finish(false);
        m_draw = std::move(draw); m_opening = opening; m_ms = qMax(60, ms); m_done = std::move(done);
        setGeometry(bounds);
        m_clock.start();
        m_timer.start();
        show();
        raise();
        update();
    }
    void stop() { finish(false); }

protected:
    void paintEvent(QPaintEvent *) override {
        if (!m_draw) return;
        QPainter p(this);
        p.translate(-pos());                                        // 之後都用螢幕座標畫
        const double prog = qMin(1.0, m_ms ? m_clock.elapsed() / double(m_ms) : 1.0);
        const double te = prog < 0.5 ? 2 * prog * prog : 1 - std::pow(-2 * prog + 2, 2) / 2;
        m_draw(p, m_opening ? te : 1 - te);
    }

private:
    void finish(bool callDone = true) {
        const bool was = m_timer.isActive();
        m_timer.stop();
        auto done = std::move(m_done);
        m_done = nullptr;
        ++m_turn;
        if (callDone && was && done) {
            // 先交棒，最後一格多留一下再收：剛顯示的視窗要等下一輪才畫好，太早收會看到空的一格
            m_clock.start();
            m_ms = 0;
            update();
            done();
            QTimer::singleShot(70, this, [this, turn = m_turn] { if (turn == m_turn) { hide(); m_draw = nullptr; } });
            return;
        }
        hide();
        m_draw = nullptr;
    }
    QTimer m_timer;
    QElapsedTimer m_clock;
    Draw m_draw;
    bool m_opening = true;
    int m_ms = 420, m_turn = 0;
    std::function<void()> m_done;
};

GenieOverlay::Draw genieDraw(const QPixmap &pm, const QRect &card, const QPointF &origin) {
    return [pm, card, origin](QPainter &p, double t) {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const double dpr = pm.devicePixelRatio();
        const int rows = pm.height(), strip = qMax(1, int(2 * dpr));
        const double cyP = origin.y(), cxP = origin.x();
        const double cxF = card.center().x(), topF = card.top(), w = card.width();
        const double maxD = qMax(1.0, qMax(std::abs(topF - cyP), std::abs(topF + card.height() - cyP)));
        const double ev = t * t * (3 - 2 * t);
        p.setOpacity(qBound(0.0, 0.25 + t * 1.3, 1.0));
        for (int r = 0; r < rows; r += strip) {
            const int sh = qMin(strip, rows - r);
            const double yF = topF + r / dpr;
            const double u = qMin(1.0, std::abs(yF - cyP) / maxD);
            double q = qBound(0.0, (t - 0.45 * u) / 0.55, 1.0);
            q = q * q * (3 - 2 * q);                               // 離寵物越遠的帶子越晚展開，形成漏斗
            const double wf = 0.10 + 0.90 * q, xc = cxP + (cxF - cxP) * q;
            const double dy = cyP + (yF - cyP) * ev, dh = qMax(1.0, sh / dpr * ev + 0.6);
            p.drawPixmap(QRectF(xc - w * wf / 2, dy, w * wf, dh), pm, QRectF(0, r, pm.width(), sh));
        }
    };
}

GenieOverlay::Draw growDraw(const DeskPet::PetBody &body, const QPixmap &content, const QRectF &r0, const QRectF &r1, double hs0, double hs1) {
    return [body, content, r0, r1, hs0, hs1](QPainter &p, double t) {
        auto mix = [t](double a, double b) { return a + (b - a) * t; };
        const QRectF r(QPointF(mix(r0.left(), r1.left()), mix(r0.top(), r1.top())),
                       QPointF(mix(r0.right(), r1.right()), mix(r0.bottom(), r1.bottom())));
        drawShell(p, body, r, mix(hs0, hs1));
        const double a = qBound(0.0, (t - 0.3) / 0.6, 1.0);        // 肚子上的內容晚一點才浮現
        if (a <= 0) return;
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setOpacity(a);
        p.drawPixmap(r, content, QRectF(0, 0, content.width(), content.height()));
    };
}

// ───────────────────────── 基本 ─────────────────────────
PetDash::PetDash(DeskPet *pet) : m_pet(pet), b(pet->m_backend) {
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    m_wave.setInterval(66);
    connect(&m_wave, &QTimer::timeout, this, [this] {
        if (m_page != Page::Home || m_tank.isNull() || !m_tankPaint || m_back.isNull()) return;
        m_waveFrame = true;
        repaint(m_tank);
        m_waveFrame = false;
    });
    m_genie = new GenieOverlay;
    m_stage = new PetShow::Stage;
    for (int i = 0; i < 3; ++i) {
        m_in[i] = new QLineEdit(this);
        m_in[i]->hide();
        connect(m_in[i], &QLineEdit::returnPressed, this, [this, i] { if (m_enter[i]) { m_enter[i](); relayout(); update(); } });
    }
    m_toastTimer.setSingleShot(true);
    connect(&m_toastTimer, &QTimer::timeout, this, [this] { m_toast.clear(); update(); });
    connect(b, &Backend::toast, this, &PetDash::flash);
    connect(&m_tick, &QTimer::timeout, this, [this] { relayout(); update(); });
    connect(&m_outside, &QTimer::timeout, this, [this] {
        if (!isVisible() || m_opening) return;
        const int keys = GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON);
        const bool down = keys & 0x8001;                         // 0x0001：上次檢查之後按過，很短的輕點也不會漏掉
        if (down && !m_wasDown && !m_drag && m_pet->m_mode != DeskPet::Mode::Grab && !geometry().adjusted(kM, kMT, -kM, -kMB).contains(QCursor::pos())
            && !(m_pet->isVisible() && m_pet->geometry().contains(QCursor::pos()))) hide();       // 點寵物自己由寵物處理，才拖得動
        m_wasDown = keys & 0x8000;
    });
    applyStyle();
}

// 面板開著時：點到面板外面（桌面、別的程式、應用程式視窗）就收起。不用 Qt::Popup，因為那樣拖不動、也點不到應用程式。
void PetDash::armOutside() {
    m_wasDown = (GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000;
    m_outside.start(30);                                        // 上面那兩次查詢也順便清掉打開面板的那一下
    raise();
    activateWindow();
}

PetDash::~PetDash() { delete m_genie; delete m_stage; }

void PetDash::restyleEdits() {
    const QString css = QStringLiteral(
        "QLineEdit{background:%1;color:#2f2a22;border:1px solid %2;border-radius:14px;padding:2px 10px;"
        "selection-background-color:%3;font-size:13px;}QLineEdit:focus{border:1px solid %3;}")
        .arg(kPaper.name(), kLine.name(), kAccent.name());
    static const bool round = QFontDatabase::families().contains(QStringLiteral("Cool Round TC"));
    QFont f(round ? QStringLiteral("Cool Round TC") : QStringLiteral("Microsoft JhengHei UI"));      // 面板字小又密，一律用好讀的圓體
    f.setPixelSize(13);
    setFont(f);
    for (QLineEdit *e : m_in) e->setStyleSheet(css);
}

int PetDash::topH() const {
    if (m_bodyStyle) return m_headPx + (m_page == Page::Home ? 60 : 52);
    if (m_style == "mini" && !m_full && m_page == Page::Home) return kMT + 6;
    return kMT + (m_page == Page::Home ? 68 : 54);
}
int PetDash::botH() const { return m_bodyStyle ? m_footPx + 10 : kMB + 12; }

QList<QPair<QString, QString>> PetDash::styles() {
    return { { "wide", QStringLiteral("橫式") }, { "card", QStringLiteral("直式") }, { "mini", QStringLiteral("迷你") } };
}

QList<QPair<QString, QString>> PetDash::shows() {
    return { { "body", QStringLiteral("放大身體") }, { "project", QStringLiteral("投影機") }, { "tv", QStringLiteral("遙控電視") }, { "sign", QStringLiteral("舉牌子") },
             { "think", QStringLiteral("想法泡泡") }, { "scroll", QStringLiteral("拉捲軸") },
             { "float", QStringLiteral("直接浮出") }, { "side", QStringLiteral("螢幕右側") } };
}

// 目前的道具場景：寵物的手、面板的紙張、配色
PetShow::Scene PetDash::scene() const {
    PetShow::Scene c;
    c.show = m_show;
    c.s = m_pet->spriteScale();
    c.dir = m_pet->m_dir;
    c.pet = QRectF(m_pet->geometry());
    const double front = c.dir > 0 ? m_crop.x() + m_crop.width() : m_pet->width() / c.s - m_crop.x() - m_crop.width();
    c.hand = c.pet.topLeft() + QPointF(front, m_crop.y() + m_crop.height() * 0.62) * c.s;
    c.paper = paper().translated(pos());
    c.accent = kAccent; c.ink = kInk; c.light = kPaper; c.line = kLine; c.fur = m_fur;
    c.dark = kInk;
    return c;
}

void PetDash::syncProps() {
    const bool on = isVisible() && !m_opening && PetShow::hasProps(m_show) && m_pet->isVisible();
    if (!on) { if (m_stage->isVisible()) m_stage->hide(); return; }
    m_stage->set(scene(), useAnim());
    if (!m_stage->isVisible()) { m_stage->show(); m_stage->raise(); }
}

void PetDash::raiseProps() { if (m_stage->isVisible()) m_stage->raise(); }

QRectF PetDash::paper() const { return !m_bodyStyle ? QRectF(kM, kMT, width() - 2 * kM, height() - kMT - kMB) : QRectF(m_ix, m_headPx, width() - 2 * m_ix, height() - m_headPx - m_footPx); }
bool PetDash::useAnim() const { return m_pet->setting("petDashAnim", true).toBool(); }

void PetDash::applyStyle() {
    m_show = m_asBody ? QStringLiteral("body") : m_pet->setting("petDashShow", "project").toString();
    m_style = m_pet->setting("petDashStyle", "wide").toString();
    if (m_show == "side" || m_show == "body") m_style = QStringLiteral("card");
    else if (m_style != "card" && m_style != "mini") m_style = QStringLiteral("wide");
    const DeskPet::PetBody bd = m_pet->body(QStringLiteral("idle"), 0);
    const bool here = m_pet->m_held ? m_pet->m_heldWasVisible : m_pet->isVisible();
    if (bd.img.isNull() || (PetShow::hasProps(m_show) && !here)) m_show = QStringLiteral("float");      // 寵物沒出來，就沒有手可以拿
    m_bodyStyle = m_show == "body";
    m_crop = bd.crop;
    m_fur = m_pet->bodyColor();
    if (m_bodyStyle) {
        m_hs = 10;
        kW = 39 * 10;
        m_headPx = headPxOf(bd, m_hs);
        m_footPx = 2 * 10;
        m_ix = 3 * 10;
        kPad = m_ix + 9;
        kM = kMT = kMB = 0;
    } else {
        // 子頁都用一般寬度，只有首頁會變寬（看板）或變小（迷你）
        const bool home = m_page == Page::Home && !m_pet->locked();
        const PetShow::Room m = PetShow::room(m_show);
        kM = m.side; kMT = m.top; kMB = m.bottom; kPad = kM + 16; m_headPx = m_footPx = m_ix = 0;
        kW = (home && m_style == "wide" ? 640 : home && m_style == "mini" && !m_full ? 280 : 312) + 2 * kPad;
    }
    kInner = kW - 2 * kPad;
    applyTheme(m_pet->menuLook(), m_bodyStyle);
}

void PetDash::updateMood() {
    const QDateTime now = QDateTime::currentDateTime();
    const int hour = now.time().hour();
    m_act = QStringLiteral("idle");
    if (m_pet->locked()) { m_act = QStringLiteral("sit"); m_mood = QStringLiteral("已鎖定"); }
    else if (hour >= 23 || hour < 5) { m_act = QStringLiteral("sleep"); m_mood = QStringLiteral("好睏… 早點睡"); }
    else if (m_pet->m_focusUntil.isValid()) { m_act = QStringLiteral("sit"); m_mood = QStringLiteral("專心中，我陪你"); }
    else if (m_hasNote) m_mood = QStringLiteral("有事要處理");
    else { m_act = QStringLiteral("happy"); m_mood = QStringLiteral("一切正常"); }
    if (m_act == "idle" && (QDateTime::currentMSecsSinceEpoch() / 250) % 16 == 0) m_act = QStringLiteral("blink");
}

QPixmap PetDash::snapshot() {
    const qreal dpr = devicePixelRatioF();
    QPixmap pm(size() * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    m_snap = m_bodyStyle;                             // 寵物身體樣式：外殼由動畫層畫，這裡只拍肚子上的內容
    render(&pm);
    m_snap = false;
    return pm;
}

PetDash::Page PetDash::fromAppPage(int p) {
    switch (p) {
    case 1: return Page::Accounts;
    case 2: return Page::Courses;
    case 3: return Page::Reports;
    case 4: case 5: return Page::Work;
    case 6: return Page::Settings;
    default: return Page::Home;
    }
}

static int animMs() {
    const int v = qEnvironmentVariableIntValue("COOL_PET_ANIM_MS");     // 測試用：把動畫拉慢看
    return v > 0 ? v : 420;
}

void PetDash::popup(Page page) {
    if (m_pet->locked()) page = Page::Home;
    if (m_opening) return;
    const bool takeOver = m_takeOver;
    m_takeOver = false;
    if (isVisible()) { go(page); return; }
    m_asBody = takeOver;
    enter(page);
    m_genie->stop();                                  // 還在收起的話，直接接手
    m_pet->m_bubble.hide();
    if (m_pet->isVisible()) {                         // 還在半空中就被點：先站好，手和道具才對得起來
        m_pet->m_velocity = QPointF();
        m_pet->m_pos.setY(m_pet->area().bottom() + 1 - m_pet->height());
        m_pet->move(m_pet->m_pos.toPoint());
    }
    m_full = m_focusOpen = false;
    m_where = Above;
    m_glide = false;
    applyTheme(m_pet->menuLook());
    restyleEdits();
    applyStyle();
    m_scroll = 0;
    m_confirmKey.clear();
    m_footerH = 0;
    for (auto &e : m_enter) e = nullptr;
    resize(kW, 300);
    for (int i = 0; i < 3; ++i) { follow(); relayout(); }
    follow();
    updateMood();
    m_tick.start(250);
    if (useAnim()) m_wave.start();
    if (!useAnim() || takeOver) {                     // 選單已經是放大的寵物：同一隻直接換內容
        m_pet->setHeld(m_bodyStyle);
        show();
        armOutside();
        syncProps();
        raiseProps();
        update();
        return;
    }
    const QPixmap pm = snapshot();
    const QRect card = geometry();
    const QRect petRect = m_pet->geometry();
    const int ms = animMs();
    m_opening = true;
    m_pet->setHeld(m_bodyStyle);                      // 寵物身體：牠「變成」這個面板；其他樣式牠留在旁邊陪看
    auto done = [this] { m_opening = false; show(); syncProps(); armOutside(); raiseProps(); update(); };
    if (m_bodyStyle) {
        const DeskPet::PetBody bd = m_pet->body(m_act, 0);
        const double s = m_pet->spriteScale();
        const QRectF r0(petRect.x() + bd.crop.x() * s, petRect.y() + bd.crop.y() * s, bd.crop.width() * s, bd.crop.height() * s);
        m_genie->run(QRectF(r0).united(card).adjusted(-12, -12, 12, 12).toAlignedRect(), true, ms,
                     growDraw(bd, pm, r0, card, s, m_hs), done);
    } else {
        const QRect pet(petRect.center() - QPoint(48, 40), QSize(96, 80));
        if (PetShow::hasProps(m_show)) {
            m_pet->setMode(DeskPet::Mode::Sit, 0);
            m_genie->run(card.united(PetShow::bounds(scene())).adjusted(-60, -40, 60, 8), true, ms * 7 / 4, PetShow::opening(pm, card, scene()), done);
        } else m_genie->run(card.adjusted(-8, -8, 8, 8).united(pet), true, ms, genieDraw(pm, card, petRect.center()), done);
    }
}

// 名字欄和其他頁共用同一個輸入框：進來帶入目前的名字，離開就清掉
void PetDash::enter(Page page) {
    if (page == Page::Pet) m_in[0]->setText(m_pet->m_name);
    else if (m_page == Page::Pet) m_in[0]->clear();
    m_page = page;
    applyStyle();
}

void PetDash::go(Page page) {
    enter(page);
    m_scroll = 0;
    m_confirmKey.clear();
    for (auto &e : m_enter) e = nullptr;
    if (m_show == "tv" && useAnim() && isVisible()) {           // 按遙控器轉台：先雜訊，再出現新的一頁
        m_stage->press();
        m_static.start();
        for (int i = 1; i <= 6; ++i) QTimer::singleShot(i * 45, this, [this] { update(); });
    }
    relayout();
    update();
    if (page == Page::Quick || page == Page::Terminal || page == Page::AddAccount || page == Page::Courses)
        QTimer::singleShot(0, this, [this] { if (m_in[0]->isVisible()) m_in[0]->setFocus(); });
}

void PetDash::openApp() {
    m_skipAnim = true;
    hide();
    m_pet->showMainWindow();
}

void PetDash::flash(const QString &text) {
    if (!busy()) return;
    m_toast = text;
    m_toastTimer.start(4500);
    update();
}

void PetDash::hideEvent(QHideEvent *) {
    m_tick.stop();
    m_wave.stop();
    m_outside.stop();
    m_drag = m_press = false;
    m_mouse = QPoint(-1, -1);
    m_confirmKey.clear();
    m_stage->hide();
    if (m_opening) return;
    if (m_skipAnim || QCoreApplication::closingDown()) { m_skipAnim = false; m_pet->setHeld(false); return; }
    if (!useAnim()) { m_pet->setHeld(false); return; }
    // 縮回寵物站的位置，動畫結束寵物才重新出現
    const QPixmap pm = snapshot();
    const QRect card = geometry(), petRect = m_pet->geometry();
    auto done = [this] { m_pet->setHeld(false); };
    if (m_bodyStyle) {
        const DeskPet::PetBody bd = m_pet->body(m_act, 0);
        const double s = m_pet->spriteScale();
        const QRectF r0(petRect.x() + bd.crop.x() * s, petRect.y() + bd.crop.y() * s, bd.crop.width() * s, bd.crop.height() * s);
        m_genie->run(QRectF(r0).united(card).adjusted(-12, -12, 12, 12).toAlignedRect(), false, animMs(),
                     growDraw(bd, pm, r0, card, s, m_hs), done);
    } else {
        const QRect pet(petRect.center() - QPoint(48, 40), QSize(96, 80));
        if (PetShow::hasProps(m_show) && m_pet->isVisible())
            m_genie->run(card.united(PetShow::bounds(scene())).adjusted(-60, -40, 60, 8), false, animMs() * 5 / 4, PetShow::opening(pm, card, scene()), done);
        else m_genie->run(card.adjusted(-8, -8, 8, 8).united(pet), false, animMs(), genieDraw(pm, card, petRect.center()), done);
    }
}

bool PetDash::confirm(const QString &key) {
    if (m_confirmKey == key) { m_confirmKey.clear(); return true; }
    m_confirmKey = key;
    return false;
}

// 卡片站在寵物原本的位置：底邊對齊寵物的腳，水平置中
void PetDash::follow() { place(width(), height(), true); }

void PetDash::swapTo(const QRect &g) {
    if (g.size() != geometry().size() && isVisible()) {
        // 透明視窗改大小時，Windows 會先拿舊畫面裁一塊來墊，看起來像閃一下。先畫好新的，再連同位置一起交給它。
        const qreal dpr = devicePixelRatioF();
        m_next = g.size();
        QImage img(g.size() * dpr, QImage::Format_ARGB32_Premultiplied);
        img.setDevicePixelRatio(dpr);
        img.fill(Qt::transparent);
        { QPainter p(&img); p.setFont(font()); paintAll(p); }
        m_next = QSize();
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        RECT now;
        GetWindowRect(hwnd, &now);
        const HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
        const HBITMAP bmp = img.toHBITMAP();
        const HGDIOBJ old = SelectObject(mem, bmp);
        POINT at{ now.left + LONG(qRound((g.x() - x()) * dpr)), now.top + LONG(qRound((g.y() - y()) * dpr)) }, from{ 0, 0 };
        SIZE size{ img.width(), img.height() };
        BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(hwnd, screen, &at, &size, mem, &from, 0, &blend, ULW_ALPHA);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
        setGeometry(g);
        SendMessageW(hwnd, WM_MOVE, 0, MAKELPARAM(at.x, at.y));      // 上面那樣換 Windows 不會通知 Qt，自己補
        SendMessageW(hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(size.cx, size.cy));
        return;
    }
    setGeometry(g);
}

// 大小和位置一次換好：分兩次的話，換頁時會看到半張面板跳一下
void PetDash::place(int w, int h, bool glide) {
    auto to = [this, w, h](int x, int y) { const QRect g(x, y, w, h); if (geometry() != g) swapTo(g); };      // 每 40 毫秒會叫一次：沒動就別碰視窗
    if (m_drag) return;                                         // 拖的時候由滑鼠決定位置
    const QRect pr = m_pet->geometry();
    QScreen *s = QApplication::screenAt(pr.center());
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    if (m_show == "side") {                                    // 貼在螢幕右邊
        to(a.right() - w + kM - 8, a.top() + qMax(8 - kM, (a.height() - h) / 2));
        return;
    }
    if (!m_bodyStyle) {                                         // 浮在寵物頭上
        // 寵物在地上：畫面在牠上方。被抓起來或丟到空中：上面放不下就換到下面或旁邊，繼續播
        const PetShow::Room m = PetShow::room(m_show);
        const bool air = m_pet->m_mode == DeskPet::Mode::Grab || m_pet->m_mode == DeskPet::Mode::Fall;
        const int fs = m_show == "scroll" ? 26 : m.frameBottom;
        const int vw = w - 2 * kM + 2 * fs, vh = h - kMT - kMB + m.frameTop + m.frameBottom;              // 看得見的大小
        const int beside = qMax(m.gapMin, 13 * int(m_pet->spriteScale()));                               // 旁邊要留給道具的寬度
        const int slack[] = { pr.top() - a.top() - 4 - vh - m.gapMin, a.bottom() - pr.bottom() - 4 - vh - m.gapMin,
                              pr.left() - a.left() - 4 - vw - beside, a.right() - pr.right() - 4 - vw - beside };
        if (!air) m_where = Above;
        else if (slack[m_where] < 0) {
            m_where = Above;
            for (int i = Below; i <= Right; ++i) if (slack[m_where] < 0 && slack[i] > slack[m_where]) m_where = Where(i);
        }
        QPoint to2;
        if (m_where == Above || m_where == Below) {
            const int fx = qBound(a.left() + 6 - kM, pr.center().x() - w / 2, a.right() - w + kM - 6);
            m_gap = qBound(m.gapMin, m.gapMin + slack[m_where], m.gapMax);
            to2 = m_where == Above ? QPoint(fx, qMax(a.top() + 4 + m.frameTop - kMT, pr.top() - m_gap - m.frameBottom + kMB - h))
                                   : QPoint(fx, qMin(a.bottom() - 4 - m.frameBottom + kMB - h, pr.bottom() + m_gap + m.frameTop - kMT));
        } else {
            const int gap = qBound(beside, beside + slack[m_where], qMax(beside, m.gapMax));
            const int y = qBound(a.top() + 4 + m.frameTop - kMT, pr.center().y() - h / 2, a.bottom() - 4 - m.frameBottom + kMB - h);
            to2 = m_where == Left ? QPoint(pr.left() - gap - fs + kM - w, y) : QPoint(pr.right() + gap + fs - kM, y);
        }
        if (PetShow::hasProps(m_show)) m_pet->m_dir = m_where == Left ? -1 : m_where == Right ? 1 : pr.center().x() > a.center().x() ? -1 : 1;      // 面向畫面或螢幕中間
        if (air && !m_glide) { m_glide = true; m_pet->raise(); raiseProps(); }
        const QPoint d = to2 - pos();
        if (glide && m_glide && useAnim() && isVisible() && d.manhattanLength() > 4) to2 = pos() + QPoint(qRound(d.x() * 0.36), qRound(d.y() * 0.36));   // 滑過去，不用跳的
        else if (!air) m_glide = false;
        to(to2.x(), to2.y());
        syncProps();
        return;
    }
    const int x = qBound(a.left() + 4, pr.center().x() - w / 2, a.right() - w - 4);
    const int y = qBound(a.top() + 2, pr.bottom() - h + 1, a.bottom() - h - 2);
    to(x, y);
}

void PetDash::relayout() {
    QScreen *s = QApplication::screenAt(m_pet->geometry().center());
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    const PetShow::Room rm = PetShow::room(m_show);
    const int maxH = m_bodyStyle ? qMin(kMaxH, a.height() - 8)
                   : m_show == "side" ? a.height() - 24 + 2 * kM
                   : a.height() - m_pet->height() - 8 - rm.gapMin - rm.frameTop - rm.frameBottom + kMT + kMB;
    m_content = run(nullptr);
    const int fixedH = topH() + botH() + m_footerH;
    const int bodyH = qMin(m_content + 6, qMax(160, maxH - fixedH));
    m_scroll = qBound(0, m_scroll, qMax(0, m_content + 6 - bodyH));
    int h = fixedH + bodyH;
    if (m_bodyStyle) h = qMin((h + 9) / 10, (a.height() - 4) / 10) * 10;      // 高度剛好是整數格，像素才不會大小不一
    if (h == height() && kW == width()) return;
    const QPoint keep = pos() + QPoint(width() / 2, height());
    if (m_drag) swapTo(QRect(keep - QPoint(kW / 2, h), QSize(kW, h))); else place(kW, h);
    if (isVisible()) repaint();                                 // 馬上補上新內容，不留舊畫面
}

void PetDash::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) return;
    m_press = true;
    m_pressAt = e->globalPosition().toPoint();
    m_dragOff = m_pressAt - frameGeometry().topLeft();
}

// 按住哪裡都能拖（按鈕上也行，沒移動才算點）：面板跟著走，寵物的位置也一起更新，收起時就縮回現在這個位置
void PetDash::mouseMoveEvent(QMouseEvent *e) {
    if (m_press && !m_drag && m_show != "side" && (e->globalPosition().toPoint() - m_pressAt).manhattanLength() > 7) {
        m_drag = true;
        if (!m_bodyStyle) m_pet->setMode(DeskPet::Mode::Grab, 0);      // 連寵物一起拎起來
        setCursor(Qt::SizeAllCursor);
    }
    if (!m_drag) {
        m_mouse = e->position().toPoint();
        int at = -1;
        for (int i = m_hits.size() - 1; i >= 0 && at < 0; --i)
            if (m_hits.at(i).r.contains(m_mouse) && (m_hits.at(i).clip.isNull() || m_hits.at(i).clip.contains(m_mouse))) at = i;
        if (at != m_hotHit) { m_hotHit = at; setCursor(at >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor); update(); }
        return;
    }
    const QPoint g = e->globalPosition().toPoint();
    QScreen *s = QApplication::screenAt(g);
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    const int under = m_pet->height() + m_gap + PetShow::room(m_show).frameBottom - kMB;      // 面板底下還要留給寵物的高度
    const QPoint tl(qBound(a.left(), g.x() - m_dragOff.x(), a.right() + 1 - width()),
                    qBound(a.top() - (m_bodyStyle ? 0 : kMT), g.y() - m_dragOff.y(), a.bottom() + 1 - height() - (m_bodyStyle ? 0 : under)));
    move(tl);
    m_pet->m_pos = QPointF(tl.x() + width() / 2 - m_pet->width() / 2,
                           m_bodyStyle ? tl.y() + height() - m_pet->height() : tl.y() + height() + under - m_pet->height());
    m_pet->move(m_pet->m_pos.toPoint());
    syncProps();
}

void PetDash::mouseReleaseEvent(QMouseEvent *e) {
    const bool press = m_press && e->button() == Qt::LeftButton;
    m_press = false;
    if (!m_drag) {
        const QPoint pt = e->position().toPoint();
        for (int i = m_hits.size() - 1; press && i >= 0; --i) {
            const Hit h = m_hits.at(i);
            if (!h.r.contains(pt) || !(h.clip.isNull() || h.clip.contains(pt))) continue;
            h.fn();
            if (isVisible()) { relayout(); update(); }
            return;
        }
        return;
    }
    m_drag = false;
    unsetCursor();
    if (m_bodyStyle) return;
    m_pet->m_velocity = QPointF();
    m_pet->m_dragged = false;
    m_pet->setMode(DeskPet::Mode::Fall, 0);                     // 放手：寵物落地，面板跟著牠
}

void PetDash::leaveEvent(QEvent *) { m_mouse = QPoint(-1, -1); m_hotHit = -1; update(); }

void PetDash::keyPressEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Escape) hide(); else QWidget::keyPressEvent(e);
}

void PetDash::wheelEvent(QWheelEvent *e) {
    const int bodyH = m_bodyBottom - m_bodyTop;
    m_scroll = qBound(0, m_scroll - e->angleDelta().y() / 2, qMax(0, m_content + 6 - bodyH));
    update();
}

void PetDash::paintEvent(QPaintEvent *e) {
    // 滑動和水面的重畫請求會被併成一次；範圍比水大就要整個畫，不然其他地方會被擦成空白、閃一下
    const bool waterOnly = m_waveFrame && m_tank.contains(e->region().boundingRect());
    m_waveFrame = waterOnly;
    if (waterOnly) {                                            // 只有水在動：底圖貼回去，再畫一次水
        QPainter p(this);
        p.setClipRect(m_tank.intersected(QRect(0, m_bodyTop, kW, m_bodyBottom - m_bodyTop)));
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawPixmap(0, 0, m_back);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setRenderHint(QPainter::Antialiasing);
        const auto hits = m_hits;
        const int y = m_y, off = m_off;
        m_p = &p;
        m_inBody = true;
        m_tankPaint();
        m_hits = hits; m_y = y; m_off = off;
        m_p = nullptr;
        return;
    }
    if (m_snap) { QPainter p(this); paintAll(p); return; }      // 拍給開關動畫用
    const qreal dpr = devicePixelRatioF();
    if (m_back.size() != size() * dpr) m_back = QPixmap(size() * dpr);
    m_back.setDevicePixelRatio(dpr);
    m_back.fill(Qt::transparent);
    { QPainter p(&m_back); paintAll(p); }
    QPainter(this).drawPixmap(0, 0, m_back);
}

void PetDash::paintAll(QPainter &p) {
    p.setRenderHint(QPainter::Antialiasing);
    if (m_bodyStyle) {
        if (!m_snap) drawShell(p, m_pet->body(m_act, 0), QRectF(0, 0, width(), height()), m_hs);
    } else {
        if (PetShow::hasProps(m_show)) PetShow::frame(p, m_show, paper(), scene());
        else {
            PetPaint::shadow(p, paper(), 30, kInk, 18, 0.6);
            PetPaint::pearl(p, paper(), 30, kPaper, kBg);
        }
    }

    for (bool &u : m_inUsed) u = false;
    run(&p);
    for (int i = 0; i < 3; ++i) if (!m_inUsed[i] && m_in[i]->isVisible()) m_in[i]->hide();

    // 捲軸
    const int viewH = m_bodyBottom - m_bodyTop;
    if (m_content + 6 > viewH + 1) {
        const double r = double(viewH) / (m_content + 6);
        const int th = qMax(24, int(viewH * r)), ty = m_bodyTop + int((viewH - th) * (double(m_scroll) / qMax(1, m_content + 6 - viewH)));
        p.setPen(Qt::NoPen);
        { QColor k = kAccent; k.setAlpha(110); p.setBrush(k); }
        p.drawRoundedRect(QRect(width() - (m_bodyStyle ? m_ix + 5 : kM + 7), ty, 3, th), 1.5, 1.5);
    }
    if (m_static.isValid()) {                                   // 電視轉台的雜訊
        const double q = m_static.elapsed() / 230.0;
        if (q >= 1) m_static.invalidate();
        else {
            static const QPixmap noise = [] {
                QImage n(128, 128, QImage::Format_RGB32);
                for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) { const int v = QRandomGenerator::global()->bounded(40, 235); n.setPixel(x, y, qRgb(v, v, v)); }
                return QPixmap::fromImage(n);
            }();
            QPainterPath scr;
            scr.addRoundedRect(paper(), 22, 22);
            p.save();
            p.setClipPath(scr);
            p.setOpacity(1 - q * q);
            p.drawTiledPixmap(paper().toAlignedRect(), noise, QPoint(QRandomGenerator::global()->bounded(128), QRandomGenerator::global()->bounded(128)));
            p.restore();
        }
    }
    if (!m_toast.isEmpty()) {                                   // 取代程式下方的訊息列
        const QFont f = fnt(12);
        p.setFont(f);
        const QString t = QFontMetrics(f).elidedText(m_toast, Qt::ElideRight, kW - 70);
        const int w = QFontMetrics(f).horizontalAdvance(t) + 28;
        const QRect r((kW - w) / 2, m_bodyBottom - 36, w, 28);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(47, 42, 34, 235));
        p.drawRoundedRect(r, 14, 14);
        p.setPen(QColor("#fffcf5"));
        p.drawText(r, Qt::AlignCenter, t);
    }
}

// ───────────────────────── 原語 ─────────────────────────
QFont PetDash::fnt(int px, bool bold) const {
    QFont f = font();
    f.setPixelSize(px);
    f.setBold(bold);
    return f;
}

int PetDash::text(const QString &t, int x, int w, int px, const QColor &c, bool bold, int flags) {
    const QFont f = fnt(px, bold);
    const int h = t.isEmpty() ? 0 : QFontMetrics(f).boundingRect(QRect(0, 0, w, 6000), Qt::TextWordWrap | flags, t).height();
    if (m_p && h) {
        m_p->setFont(f);
        m_p->setPen(c);
        m_p->drawText(QRect(x, m_y + m_off, w, h), Qt::TextWordWrap | flags, t);
    }
    return h;
}

int PetDash::line(const QString &t, int x, int w, int px, const QColor &c, bool bold, int flags) {
    const QFont f = fnt(px, bold);
    const QFontMetrics fm(f);
    if (m_p) {
        m_p->setFont(f);
        m_p->setPen(c);
        m_p->drawText(QRect(x, m_y + m_off, w, fm.height() + 2), flags, fm.elidedText(t, Qt::ElideRight, w));
    }
    return fm.height() + 2;
}

void PetDash::tap(const QRect &r, std::function<void()> fn) {
    if (!m_p) return;
    const QRect clip = m_inBody ? QRect(0, m_bodyTop, kW, m_bodyBottom - m_bodyTop) : QRect();
    m_hits.append({ r.translated(0, m_off), clip, std::move(fn) });
}

bool PetDash::hot(const QRect &r) const { return !m_snap && r.contains(m_mouse) && (!m_inBody || (m_mouse.y() >= m_bodyTop && m_mouse.y() <= m_bodyBottom)); }

void PetDash::button(const QRect &r, const QString &t, std::function<void()> fn, bool primary, const QColor &ink) {
    if (!m_p) return;
    const QRect rr = r.translated(0, m_off);
    const bool on = hot(rr);
    if (primary) PetPaint::pearl(*m_p, rr, rr.height() / 2.0, kAccent.lighter(on ? 135 : 120), kAccent.lighter(on ? 112 : 100));
    else { m_p->setPen(Qt::NoPen); m_p->setBrush(on ? kTrack : kSoft); m_p->drawRoundedRect(rr, rr.height() / 2.0, rr.height() / 2.0); }
    const QFont f = fnt(12, true);
    m_p->setFont(f);
    m_p->setPen(primary ? QColor("#fffcf5") : (ink.isValid() ? ink : kInk));
    m_p->drawText(rr, Qt::AlignCenter, QFontMetrics(f).elidedText(t, Qt::ElideRight, rr.width() - 8));
    tap(r, std::move(fn));
}

void PetDash::glyph(const QRect &r, const QString &name, int px, const QColor &c, bool fill) {
    if (m_p) PetPaint::icon(*m_p, r.translated(0, m_off), name, px, c, fill);
}

void PetDash::iconButton(const QRect &r, const QString &name, std::function<void()> fn, bool primary) {
    button(r, QString(), std::move(fn), primary);
    glyph(r, name, int(r.height() * 0.62), primary ? QColor("#fffcf5") : kAccent);
}

// 裝水的容器：level 是水位（0～1）。字會畫兩次，水面上深色、水裡淺色，才都看得清楚
void PetDash::water(const QRectF &at, double radius, double level, const std::function<void(const QColor &)> &words) {
    if (!m_p) return;
    const QRectF r = at.translated(0, m_off);
    m_tank = r.toAlignedRect();
    if (!m_waveFrame) m_tankPaint = [this, y = m_y, off = m_off, args = m_tankArgs] {
        m_y = y; m_off = off;
        if (args.isNull()) homeMini(); else blockHours(args.x(), args.width(), args.height());
    };
    QPainterPath tank;
    tank.addRoundedRect(r, radius, radius);
    const double t = useAnim() ? (QDateTime::currentMSecsSinceEpoch() % 1000000) / 1000.0 : 0;
    const double amp = qMin(4.0, r.height() * 0.04), top = r.bottom() - r.height() * qBound(0.0, level, 1.0);
    auto wave = [&](double shift, double speed, double lift) {
        QPainterPath w;
        w.moveTo(r.left(), r.bottom());
        for (double x = r.left(); x <= r.right() + 3; x += 3) w.lineTo(x, top - lift + amp * std::sin(x / 34.0 + shift + t * speed));
        w.lineTo(r.right() + 3, r.bottom());
        w.closeSubpath();
        return w.intersected(tank);
    };
    m_p->setPen(Qt::NoPen);
    m_p->setBrush(kSoft);
    m_p->drawPath(tank);
    QPainterPath front;
    if (level > 0) {
        QColor back = kAccent;
        back.setAlpha(90);
        m_p->setBrush(back);
        m_p->drawPath(wave(2.1, -0.9, 4));
        front = wave(0, 1.3, 0);
        QLinearGradient g(0, top, 0, r.bottom());
        g.setColorAt(0, kAccent.lighter(128));
        g.setColorAt(1, kAccent);
        m_p->setBrush(g);
        m_p->drawPath(front);
    }
    m_p->save();
    m_p->setClipPath(tank.subtracted(front), Qt::IntersectClip);
    words(kInk);
    m_p->restore();
    if (level > 0) {
        m_p->save();
        m_p->setClipPath(front, Qt::IntersectClip);
        words(QColor("#fffcf5"));
        m_p->restore();
    }
    QLinearGradient rim(r.topLeft(), r.bottomLeft());
    rim.setColorAt(0, QColor(255, 255, 255, 190));
    rim.setColorAt(0.4, QColor(255, 255, 255, 20));
    rim.setColorAt(1, QColor(255, 255, 255, 80));
    m_p->setPen(QPen(QBrush(rim), 1.5));
    m_p->setBrush(Qt::NoBrush);
    m_p->drawRoundedRect(r.adjusted(1, 1, -1, -1), radius - 1, radius - 1);
}

void PetDash::rule() {
    m_y += 7;
    if (m_p) { m_p->setPen(QPen(kLine, 1)); m_p->drawLine(kPad, m_y + m_off, kPad + kInner, m_y + m_off); }
    m_y += 9;
}

void PetDash::label(const QString &left, const QString &right, const QColor &rightInk) {
    text(left, kPad, kInner, 12, kMuted, true);
    if (!right.isEmpty()) text(right, kPad, kInner, 11, rightInk.isValid() ? rightInk : kMuted, false, Qt::AlignRight);
    m_y += 20;
}

void PetDash::bar(const QRect &r, double ratio, const QColor &fill, double mark, double second) {
    if (!m_p) return;
    const QRect rr = r.translated(0, m_off);
    m_p->setPen(Qt::NoPen);
    m_p->setBrush(kTrack);
    m_p->drawRoundedRect(rr, rr.height() / 2.0, rr.height() / 2.0);
    m_p->setBrush(fill);
    m_p->drawRoundedRect(QRect(rr.left(), rr.top(), qMax(rr.height(), int(rr.width() * qBound(0.0, ratio, 1.0))), rr.height()), rr.height() / 2.0, rr.height() / 2.0);
    if (second > 0) {
        m_p->setBrush(fill.darker(140));
        m_p->drawRoundedRect(QRect(rr.left(), rr.top(), qMax(rr.height(), int(rr.width() * qBound(0.0, second, 1.0))), rr.height()), rr.height() / 2.0, rr.height() / 2.0);
    }
    if (mark >= 0) {
        m_p->setPen(QPen(kBad, 2));
        const int mx = rr.left() + int(rr.width() * qBound(0.0, mark, 1.0));
        m_p->drawLine(mx, rr.top() - 2, mx, rr.bottom() + 2);
    }
}

void PetDash::chip(int x, int y, const QString &t, const QColor &c, int *width) {
    const QFont f = fnt(11, true);
    const int w = QFontMetrics(f).horizontalAdvance(t) + 14;
    if (width) *width = w;
    if (!m_p) return;
    const QRect cr(x, y + m_off, w, 17);
    m_p->setPen(Qt::NoPen);
    m_p->setBrush(QColor(c.red(), c.green(), c.blue(), 36));
    m_p->drawRoundedRect(cr, 8.5, 8.5);
    m_p->setFont(f);
    m_p->setPen(c);
    m_p->drawText(cr, Qt::AlignCenter, t);
}

void PetDash::toggleRow(const QString &name, bool on, std::function<void()> fn) {
    const int h = 32;
    if (m_p) {
        m_y += 0;
        const int yy = m_y + m_off;
        m_p->setFont(fnt(13));
        m_p->setPen(kInk);
        m_p->drawText(QRect(kPad, yy, kInner - 50, h), Qt::AlignVCenter, name);
        const QRect tr(kPad + kInner - 38, yy + 6, 38, 20);
        m_p->setPen(Qt::NoPen);
        m_p->setBrush(on ? kAccent : kTrack);
        m_p->drawRoundedRect(tr, 10, 10);
        m_p->setBrush(QColor("#fffcf5"));
        m_p->drawEllipse(QRect(tr.left() + (on ? 20 : 2), tr.top() + 2, 16, 16));
    }
    tap(QRect(kPad, m_y, kInner, h), std::move(fn));
    m_y += h + 2;
}

void PetDash::card(const char *icon, const QString &name, const QString &sub, const char *tail, std::function<void()> fn, bool chosen, int keep) {
    constexpr int h = 46;
    const QRect box(kPad, m_y, kInner, h);
    const int left = *icon ? 46 : 14, room = kInner - left - keep;
    const bool sw = !qstrcmp(tail, "on") || !qstrcmp(tail, "off");
    if (m_p) {
        const QRect r = box.translated(0, m_off);
        m_p->setPen(chosen ? QPen(kAccent, 2) : QPen(Qt::NoPen));
        m_p->setBrush(chosen || (fn && hot(r)) ? kSoft : kCard);
        m_p->drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), 17, 17);
        m_p->setFont(fnt(13, true));
        m_p->setPen(kInk);
        m_p->drawText(QRect(r.left() + left, r.top() + 6, room, 18), Qt::AlignVCenter, QFontMetrics(m_p->font()).elidedText(name, Qt::ElideRight, room));
        m_p->setFont(fnt(11));
        m_p->setPen(kMuted);
        m_p->drawText(QRect(r.left() + left, r.top() + 24, room, 16), Qt::AlignVCenter, QFontMetrics(m_p->font()).elidedText(sub, Qt::ElideRight, room));
        if (sw) {
            const bool on = !qstrcmp(tail, "on");
            const QRect tr(r.right() - 50, r.top() + 13, 38, 20);
            m_p->setPen(Qt::NoPen);
            m_p->setBrush(on ? kAccent : kTrack);
            m_p->drawRoundedRect(tr, 10, 10);
            m_p->setBrush(QColor("#fffcf5"));
            m_p->drawEllipse(QRect(tr.left() + (on ? 20 : 2), tr.top() + 2, 16, 16));
        }
    }
    if (*icon) glyph(QRect(kPad + 11, m_y + 12, 24, 22), QString::fromLatin1(icon), 21, kAccent);
    if (*tail && !sw) glyph(QRect(kPad + kInner - 34, m_y + 12, 22, 22), QString::fromLatin1(tail), 20, kAccent);
    if (fn) tap(box, std::move(fn));
    m_y += h + 6;
}
void PetDash::pickCard(const char *icon, const QString &name, const QString &id, const QList<QPair<QString, QString>> &all, const QStringList &hints, int at, std::function<void(const QString &)> choose) {
    const QString key = QStringLiteral("pick:") + id;
    const bool open = m_open.contains(key);
    card(icon, name, QStringLiteral("現在是「%1」").arg(all.at(at).second), open ? "expand_less" : "expand_more", [this, key, open] {
        m_open.removeIf([](const QString &k) { return k.startsWith(QLatin1String("pick:")); });
        if (!open) m_open.insert(key);
    });
    for (int i = 0; open && i < all.size(); ++i)
        card("", all.at(i).second, hints.value(i), i == at ? "check" : "", [this, key, choose, v = all.at(i).first] { m_open.remove(key); choose(v); }, i == at);
    if (open) m_y += 8;
}
void PetDash::segRow(const QString &name, const QStringList &labels, int current, std::function<void(int)> fn) {
    const int h = 28, bw = 50, total = labels.size() * (bw + 4) - 4;
    if (m_p) {
        m_p->setFont(fnt(13));
        m_p->setPen(kInk);
        m_p->drawText(QRect(kPad, m_y + m_off, kInner - total - 8, h), Qt::AlignVCenter, name);
    }
    for (int i = 0; i < labels.size(); ++i)
        button(QRect(kPad + kInner - total + i * (bw + 4), m_y, bw, h), labels.at(i), [fn, i] { fn(i); }, i == current);
    m_y += h + 6;
}

void PetDash::stepRow(const QString &name, const QString &value, std::function<void()> dec, std::function<void()> inc) {
    const int h = 28;
    if (m_p) {
        m_p->setFont(fnt(13));
        m_p->setPen(kInk);
        m_p->drawText(QRect(kPad, m_y + m_off, 110, h), Qt::AlignVCenter, name);
    }
    const int vx = kPad + 112;
    iconButton(QRect(vx, m_y, 28, h), QStringLiteral("chevron_left"), std::move(dec));
    iconButton(QRect(kPad + kInner - 28, m_y, 28, h), QStringLiteral("chevron_right"), std::move(inc));
    if (m_p) {
        m_p->setFont(fnt(13, true));
        m_p->setPen(kInk);
        m_p->drawText(QRect(vx + 30, m_y + m_off, kInner - 112 - 60, h), Qt::AlignCenter,
                      QFontMetrics(m_p->font()).elidedText(value, Qt::ElideRight, kInner - 112 - 64));
    }
    m_y += h + 6;
}

QLineEdit *PetDash::edit(int i, const QRect &r, const QString &placeholder, bool password) {
    if (!m_p) return m_in[i];
    const QRect g = r.translated(0, m_off);
    const bool ok = m_footerSeen || (g.top() >= m_bodyTop && g.bottom() <= m_bodyBottom);
    if (ok) {
        m_inUsed[i] = true;
        if (m_in[i]->geometry() != g) m_in[i]->setGeometry(g);
        if (m_in[i]->placeholderText() != placeholder) m_in[i]->setPlaceholderText(placeholder);
        const auto mode = password ? QLineEdit::Password : QLineEdit::Normal;
        if (m_in[i]->echoMode() != mode) m_in[i]->setEchoMode(mode);
        if (!m_in[i]->isVisible()) m_in[i]->show();
    }
    return m_in[i];
}

void PetDash::footerBegin(int h) {
    m_footerH = h;
    m_bodyEnd = m_y;
    m_footerSeen = true;
    m_inBody = false;
    if (m_p) {
        m_p->setClipping(false);
        m_off = 0;
        m_y = height() - botH() - h + 2;
        m_p->setPen(QPen(kLine, 1));
        m_p->drawLine(kPad, m_y - 4, kPad + kInner, m_y - 4);
    }
}

// ───────────────────────── 版面主流程 ─────────────────────────
int PetDash::run(QPainter *p) {
    m_p = p;
    m_footerSeen = false;
    const int prevFooter = m_footerH;
    m_footerH = 0;
    m_bodyTop = topH();
    m_bodyBottom = height() - botH() - prevFooter;
    if (p) m_hits.clear();

    const bool locked = m_pet->locked();
    m_hasNote = !locked && m_pet->nextReminder(&m_note, &m_notePage, &m_noteId, true)
                && m_noteId != "progress" && !m_noteId.startsWith("done-");

    // 標題列（固定不捲動）
    m_inBody = false;
    m_off = 0;
    updateMood();
    const QDateTime now = QDateTime::currentDateTime();
    QStringList sub{ m_mood };
    if (m_pet->m_muteUntil > now) sub << QStringLiteral("勿擾中");
    if (m_pet->m_activeMinutes >= 5) sub << QStringLiteral("連續用電腦 %1 分").arg(m_pet->m_activeMinutes);
    static const QHash<int, QString> titles = {
        { int(Page::Reports), QStringLiteral("學習時數") }, { int(Page::Accounts), QStringLiteral("帳號") },
        { int(Page::AddAccount), QStringLiteral("新增帳號") }, { int(Page::Courses), QStringLiteral("課程") },
        { int(Page::Work), QStringLiteral("工作紀錄") }, { int(Page::Quick), QStringLiteral("指令搜尋") },
        { int(Page::Terminal), QStringLiteral("迷你終端機") }, { int(Page::Settings), QStringLiteral("設定") },
        { int(Page::Help), QStringLiteral("說明") }, { int(Page::Games), QStringLiteral("小遊戲") }, { int(Page::Pet), QStringLiteral("編輯寵物") } };
    const Page back = m_page == Page::AddAccount ? Page::Accounts : m_page == Page::Pet ? Page::Settings : Page::Home;
    const QString date = QLocale(QLocale::Chinese).toString(now.date(), QStringLiteral("M月d日 dddd"));

    if (m_bodyStyle) {                                          // 眼睛在外殼上，標題放在肚子最上面
        m_y = m_headPx + 14;
        const int hx = kPad + 9, hw = kInner - 18;               // 肚子上面是圓角，標題往內縮
        if (m_page == Page::Home) {
            text(m_pet->m_name, hx, hw - 60, 18, kInk, true);
            text(now.toString(QStringLiteral("HH:mm")), hx, hw, 14, kMuted, false, Qt::AlignRight);
            m_y += 24;
            line(sub.join(QStringLiteral("，")) + QStringLiteral("　") + date, hx, hw, 12, kMuted);
        } else {
            iconButton(QRect(hx, m_y, 30, 30), QStringLiteral("arrow_back"), [this, back] { go(back); });
            if (m_p) { m_p->setFont(fnt(16, true)); m_p->setPen(kInk); m_p->drawText(QRect(hx + 42, m_y, hw - 42, 30), Qt::AlignVCenter, titles.value(int(m_page))); }
        }
    } else if (topH() > kMT + 10) {                              // 浮動樣式：標題放寵物肖像（迷你沒有標題）
        const QImage face = m_pet->portrait(m_act, int(QDateTime::currentMSecsSinceEpoch() / 400));
        auto drawFace = [&](const QRect &r) { if (m_p && !face.isNull()) m_p->drawImage(r, face); };
        if (m_page == Page::Home) {
            drawFace(QRect(kPad, kMT + 11, 60, 48));
            m_y = kMT + 15;
            text(m_pet->m_name, kPad + 70, kInner - 130, 18, kInk, true);
            text(now.toString(QStringLiteral("HH:mm")), kPad, kInner, 14, kMuted, false, Qt::AlignRight);
            m_y += 24;
            line(sub.join(QStringLiteral("，")) + QStringLiteral("　") + date, kPad + 70, kInner - 70, 12, kMuted);
        } else {
            m_y = kMT + 14;
            iconButton(QRect(kPad, m_y, 30, 30), QStringLiteral("arrow_back"), [this, back] { go(back); });
            if (m_p) { m_p->setFont(fnt(16, true)); m_p->setPen(kInk); m_p->drawText(QRect(kPad + 42, m_y, kInner - 92, 30), Qt::AlignVCenter, titles.value(int(m_page))); }
            drawFace(QRect(kW - kPad - 44, kMT + 11, 44, 35));
        }
    }

    // 內容（可捲動）
    m_off = m_bodyTop - m_scroll;
    m_tank = QRect();
    m_y = 6;
    m_bodyEnd = -1;
    m_inBody = true;
    if (p) p->setClipRect(QRect(0, m_bodyTop, kW, m_bodyBottom - m_bodyTop));

    if (m_pet->locked()) {
        m_y += 8;
        m_y += text(QStringLiteral("程式已鎖定，解鎖後才會顯示學習資料。"), kPad, kInner, 13, kInk);
        m_y += 10;
        button(QRect(kPad, m_y, kInner, 30), QStringLiteral("開啟應用程式解鎖"), [this] { openApp(); }, true);
        m_y += 34;
    } else {
        switch (m_page) {
        case Page::Home: pageHome(); break;
        case Page::Reports: pageReports(); break;
        case Page::Accounts: pageAccounts(); break;
        case Page::AddAccount: pageAddAccount(); break;
        case Page::Courses: pageCourses(); break;
        case Page::Work: pageWork(); break;
        case Page::Quick: pageQuick(); break;
        case Page::Terminal: pageTerminal(); break;
        case Page::Settings: pageSettings(); break;
        case Page::Help: pageHelp(); break;
        case Page::Games: pageGames(); break;
        case Page::Pet: pagePet(); break;
        }
    }
    if (!m_footerSeen) m_bodyEnd = m_y;
    if (p) p->setClipping(false);
    return m_bodyEnd;
}

// ───────────────────────── 首頁 ─────────────────────────
void PetDash::pageHome() {
    if (m_style == "mini" && !m_full) { homeMini(); return; }
    updateBlock(false);
    if (m_style == "wide") {                                    // 兩欄：左邊時數，右邊帳號與專注鐘
        const int gap = 14, lw = (kInner - gap) / 2, rx = kPad + lw + gap, y0 = m_y;
        blockHours(kPad, lw, 150);
        blockNote(kPad, lw);
        const int left = m_y;
        m_y = y0;
        blockAccount(rx, lw);
        blockFocus(rx, lw);
        blockWork(rx, lw);
        m_y = qMax(left, m_y);
        blockNav(kPad, kInner, 11);
        return;
    }
    blockHours(kPad, kInner, m_bodyStyle ? 116 : 132);
    blockNote(kPad, kInner);
    blockAccount(kPad, kInner);
    blockWork(kPad, kInner);
    if (m_bodyStyle) {                                          // 寵物不能太高：專注鐘要用才展開，開啟程式排進圖示裡
        if (m_focusOpen || m_pet->m_focusUntil.isValid()) blockFocus(kPad, kInner);
        blockNav(kPad, kInner, 6);
        return;
    }
    blockFocus(kPad, kInner);
    blockNav(kPad, kInner, 5);
    button(QRect(kPad, m_y, kInner, 36), QStringLiteral("開啟應用程式"), [this] { openApp(); }, true);
    m_y += 42;
}

namespace {
struct Hours { bool has = false; int sec = 0, threshold = 0; double level = 0; QString tip, percent; };
Hours hoursOf(Backend *b, int threshold) {
    static QElapsedTimer age;                                   // 水面每秒畫十幾次，資料不用每次都重算
    static Hours h;
    static int who = -1;
    if (age.isValid() && age.elapsed() < 200 && h.threshold == threshold && who == b->selected()) return h;
    age.start();
    who = b->selected();
    h = Hours();
    h.threshold = threshold;
    const QDate today = QDate::currentDate();
    for (const QVariant &v : b->reports())
        if (v.toMap().value("month").toString() == today.toString(QStringLiteral("yyyy-MM"))) { h.has = true; h.sec = qRound(v.toMap().value("platform").toDouble() * 60); }
    if (!h.has) { h.tip = QStringLiteral("還沒有本月資料，按右上角更新"); return h; }
    if (threshold <= 0) { h.tip = QStringLiteral("沒有設定時數門檻"); return h; }
    const double ratio = h.sec / (threshold * 60.0);
    h.level = qMin(1.0, ratio) * 0.9;                           // 滿了也留一點水面，看得到波浪
    h.percent = QStringLiteral("%1%").arg(int(ratio * 100));
    const int need = threshold * 60 - h.sec, days = today.daysInMonth() - today.day() + 1;
    h.tip = need <= 0 ? QStringLiteral("門檻 %1 達成了，辛苦了").arg(hm(threshold))
                      : QStringLiteral("還差 %1，剩 %2 天，每天約 %3 分").arg(hm((need + 59) / 60)).arg(days).arg((need + days * 60 - 1) / (days * 60));
    return h;
}
}

void PetDash::blockHours(int x, int w, int h) {
    m_tankArgs = QRect(x, 0, w, h);
    const Hours t = hoursOf(b, m_pet->setting("reportThreshold", 720).toInt());
    const QRect box(x, m_y, w, h);
    if (m_p) {
        const QDateTime updated = QDateTime::fromString(b->reportUpdated(), Qt::ISODate);
        const QRect r = box.translated(0, m_off);
        water(box, 24, t.level, [&](const QColor &c) {
            m_p->setPen(c);
            m_p->setFont(fnt(13, true));
            m_p->drawText(QRect(r.left() + 16, r.top() + 12, w - 90, 20), Qt::AlignVCenter, QStringLiteral("本月學習時數") + (t.percent.isEmpty() ? QString() : QStringLiteral("　") + t.percent));
            int px = r.left() + 16;
            const int base = r.top() + h / 2 + 20;
            const QPair<QString, QString> parts[] = { { QString::number(t.sec / 3600), QStringLiteral("時") },
                { QStringLiteral("%1").arg(t.sec / 60 % 60, 2, 10, QChar('0')), QStringLiteral("分") }, { QStringLiteral("%1").arg(t.sec % 60, 2, 10, QChar('0')), QStringLiteral("秒") } };
            for (const auto &p : parts) {
                m_p->setFont(fnt(44, true));
                m_p->drawText(px, base, p.first);
                px += QFontMetrics(m_p->font()).horizontalAdvance(p.first) + 3;
                m_p->setFont(fnt(14, true));
                m_p->drawText(px, base, p.second);
                px += QFontMetrics(m_p->font()).horizontalAdvance(p.second) + 9;
            }
            m_p->setFont(fnt(12));
            m_p->drawText(QRect(r.left() + 16, r.bottom() - 28, w - 32, 18), Qt::AlignVCenter, QFontMetrics(m_p->font()).elidedText(t.tip, Qt::ElideRight, w - 32));
            if (updated.isValid())
                m_p->drawText(QRect(r.left() + 16, r.top() + 13, w - 32 - 36, 18), Qt::AlignVCenter | Qt::AlignRight, updated.toString("M/d HH:mm"));
        });
        tap(box, [this] { go(Page::Reports); });
        const bool busy = b->reportBusy();
        iconButton(QRect(x + w - 42, m_y + 8, 30, 30), busy ? QStringLiteral("hourglass_top") : QStringLiteral("refresh"), [this, busy] { if (!busy) b->refreshReports(); });
    }
    m_y += h + 8;
}

void PetDash::blockNote(int x, int w) {                         // 現在該處理的事
    const bool has = m_hasNote;
    const int page = m_notePage;
    QString t = has ? m_note : QStringLiteral("目前沒有要處理的事，繼續保持");
    if (t.endsWith(QChar(0x3002))) t.chop(1);
    const int px = QFontMetrics(fnt(13)).horizontalAdvance(t) <= w - 64 ? 13 : 12;
    const int th = QFontMetrics(fnt(px)).boundingRect(QRect(0, 0, w - 64, 4000), Qt::TextWordWrap, t).height();
    const QRect box(x, m_y, w, qMax(44, th + 20));
    if (m_p) {
        const QRect r = box.translated(0, m_off);
        const bool on = has && page >= 0 && hot(r);
        m_p->setPen(Qt::NoPen);
        m_p->setBrush(on ? kSoft : kCard);
        m_p->drawRoundedRect(r, 20, 20);
        m_p->setBrush(has ? kAccent : kSoft);
        m_p->drawEllipse(QRect(r.left() + 8, r.center().y() - 14, 29, 29));
        glyph(QRect(x + 8, m_y + box.height() / 2 - 15, 29, 29), has ? QStringLiteral("notifications") : QStringLiteral("check"), 18, has ? QColor("#fffcf5") : kAccent, has);
        if (has && page >= 0) glyph(QRect(x + w - 24, m_y + box.height() / 2 - 11, 22, 22), QStringLiteral("chevron_right"), 20, kMuted);
        m_p->setFont(fnt(px));
        m_p->setPen(kInk);
        m_p->drawText(QRect(r.left() + 42, r.top(), w - 64, r.height()), Qt::AlignVCenter | Qt::TextWordWrap, t);
    }
    if (has && page >= 0) tap(box, [this, page] { go(fromAppPage(page)); });
    m_y += box.height() + 8;
}

void PetDash::blockAccount(int x, int w) {
    const QVariantList accounts = b->accounts();
    if (accounts.isEmpty()) {
        button(QRect(x, m_y, w, 40), QStringLiteral("還沒有帳號，新增一個"), [this] { go(Page::AddAccount); }, true);
        m_y += 48;
        return;
    }
    int sel = b->selected(), expired = 0;
    for (const QVariant &a : accounts) if (a.toMap().value("cookie").toString() == "expired") ++expired;
    if (sel < 0 || sel >= accounts.size()) sel = 0;
    const int n = accounts.size();
    const QVariantMap a = accounts.at(sel).toMap();
    const QString st = a.value("cookie").toString(), name = a.value("name").toString();
    const QColor sc = st == "valid" ? kOk : st == "expired" ? kBad : kMuted;
    const QString cp = st == "valid" ? QStringLiteral("登入有效") : st == "expired" ? QStringLiteral("已過期") : QStringLiteral("未檢查");
    const bool login = st != "valid", tight = login && m_bodyStyle;      // tight：登入鈕放在同一行
    const QRect box(x, m_y, w, login && !tight ? 96 : 58);
    if (m_p) {
        const QRect r = box.translated(0, m_off);
        m_p->setPen(Qt::NoPen);
        m_p->setBrush(kCard);
        m_p->drawRoundedRect(r, 22, 22);
        const QRect face(r.left() + 10, r.top() + 10, 38, 38);
        PetPaint::pearl(*m_p, face, 19, kAccent.lighter(125), kAccent);
        m_p->setFont(fnt(17, true));
        m_p->setPen(QColor("#fffcf5"));
        m_p->drawText(face, Qt::AlignCenter, name.left(1).toUpper());
        const QString nm = QFontMetrics(fnt(15, true)).elidedText(name, Qt::ElideRight, w - (tight ? 198 : 204));
        m_p->setFont(fnt(15, true));
        m_p->setPen(kInk);
        m_p->drawText(QRect(r.left() + 58, r.top() + 9, w - 140, 21), Qt::AlignVCenter, nm);
        if (!tight) chip(x + 58 + QFontMetrics(fnt(15, true)).horizontalAdvance(nm) + 8, m_y + 11, cp, sc);
        m_p->setFont(fnt(tight ? 11 : 12));
        m_p->setPen(expired ? kBad : kMuted);
        m_p->drawText(QRect(r.left() + 58, r.top() + 30, w - (tight ? 194 : 140), 18), Qt::AlignVCenter,
                      (tight ? QStringLiteral("%1 個帳號").arg(n) : QStringLiteral("共 %1 個帳號").arg(n)) + (expired ? QStringLiteral("，%1 個過期").arg(expired) : tight ? QStringLiteral("，") + cp : QString()));
    }
    tap(box, [this] { go(Page::Accounts); });
    if (n > 1) {
        iconButton(QRect(x + w - 74, m_y + 14, 30, 30), QStringLiteral("chevron_left"), [this, sel, n] { b->select((sel + n - 1) % n); });
        iconButton(QRect(x + w - 40, m_y + 14, 30, 30), QStringLiteral("chevron_right"), [this, sel, n] { b->select((sel + 1) % n); });
    }
    if (tight) button(QRect(x + w - (n > 1 ? 136 : 66), m_y + 14, 56, 30), b->loginBusy() ? QStringLiteral("登入中") : QStringLiteral("登入"),
                      [this] { if (!b->loginBusy()) b->loginSelected(QStringLiteral("headless")); }, true);
    else if (login) button(QRect(x + 10, m_y + 58, w - 20, 30), b->loginBusy() ? QStringLiteral("登入中…") : QStringLiteral("在背景重新登入"),
                      [this] { if (!b->loginBusy()) b->loginSelected(QStringLiteral("headless")); }, true);
    m_y += box.height() + 8;
}

void PetDash::blockWork(int x, int w) {                         // 有工作在跑才出現
    const QDateTime now = QDateTime::currentDateTime();
    int shown = 0, all = 0;
    for (const QVariant &v : b->sessions()) {
        const QVariantMap s = v.toMap();
        if (s.value("status").toString() != "active" || ++all > 3) continue;
        ++shown;
        const QRect box(x, m_y, w, 42);
        if (m_p) { m_p->setPen(Qt::NoPen); m_p->setBrush(kCard); m_p->drawRoundedRect(box.translated(0, m_off), 20, 20); }
        tap(box, [this] { go(Page::Work); });
        glyph(QRect(x + 10, m_y + 9, 24, 24), QStringLiteral("terminal"), 20, kAccent);
        const QDateTime st = QDateTime::fromString(s.value("startedAt").toString(), Qt::ISODate);
        m_y += 5;
        line(s.value("label").toString(), x + 44, w - 116, 13, kInk, true);
        m_y += 16;
        line(st.isValid() ? QStringLiteral("已經跑了 %1 分").arg(st.secsTo(now) / 60) : QStringLiteral("進行中"), x + 44, w - 116, 11, kMuted);
        m_y -= 21;
        button(QRect(x + w - 64, m_y + 7, 54, 28), QStringLiteral("停止"), [this, id = s.value("id")] { b->stopSession(id); }, false, kBad);
        m_y += 48;
    }
    if (all > shown) { m_y += text(QStringLiteral("還有 %1 個工作，到「紀錄」看").arg(all - shown), x + 10, w - 20, 12, kMuted) + 6; }
}

void PetDash::blockFocus(int x, int w) {
    const QRect box(x, m_y, w, 48);
    if (m_p) { m_p->setPen(Qt::NoPen); m_p->setBrush(kCard); m_p->drawRoundedRect(box.translated(0, m_off), 22, 22); }
    glyph(QRect(x + 11, m_y + 12, 24, 24), QStringLiteral("timer"), 21, kAccent);
    const int yy = m_y;
    if (m_pet->m_focusUntil.isValid()) {
        const int sec = int(qMax<qint64>(0, QDateTime::currentDateTime().secsTo(m_pet->m_focusUntil)));
        m_y += 10;
        text(QStringLiteral("%1:%2").arg(sec / 60, 2, 10, QChar('0')).arg(sec % 60, 2, 10, QChar('0')), x + 44, 120, 22, kAccent, true);
        m_y = yy;
        button(QRect(x + w - 74, m_y + 9, 64, 30), QStringLiteral("停止"), [this] { m_pet->startFocus(0); });
    } else {
        m_y += 14;
        text(QStringLiteral("專注鐘"), x + 42, 70, 13, kInk, true);
        m_y = yy;
        const int bw = (w - 116) / 3;
        int i = 0;
        for (int m : { 15, 25, 50 })
            button(QRect(x + 104 + i++ * (bw + 2), m_y + 9, bw - 2, 30), QStringLiteral("%1 分").arg(m), [this, m] { m_pet->startFocus(m); });
    }
    m_y += 56;
}

void PetDash::blockNav(int x, int w, int cols) {
    const bool muted = m_pet->m_muteUntil > QDateTime::currentDateTime();
    struct Nav { QString name, icon; std::function<void()> fn; bool on; };
    auto page = [this](const char *n, const char *ic, Page pg) { return Nav{ QString::fromUtf8(n), QString::fromLatin1(ic), [this, pg] { go(pg); }, false }; };
    QVector<Nav> items = { page("報表", "monitoring", Page::Reports), page("帳號", "group", Page::Accounts), page("課程", "school", Page::Courses),
        page("紀錄", "history", Page::Work), page("指令", "search", Page::Quick), page("終端機", "terminal", Page::Terminal),
        page("遊戲", "sports_basketball", Page::Games), page("設定", "settings", Page::Settings), page("說明", "help", Page::Help),
        { QStringLiteral("勿擾"), QStringLiteral("do_not_disturb_on"), [this, muted] { m_pet->m_muteUntil = muted ? QDateTime() : QDateTime::currentDateTime().addSecs(3600); }, muted } };
    if (m_bodyStyle) items.insert(7, { QStringLiteral("專注"), QStringLiteral("timer"), [this] { m_focusOpen = !m_focusOpen; }, m_focusOpen || m_pet->m_focusUntil.isValid() });
    if (cols > 10 || m_bodyStyle) items.append({ QStringLiteral("開啟程式"), QStringLiteral("open_in_new"), [this] { openApp(); }, false });
    const int gap = 6, tw = (w - gap * (cols - 1)) / cols, th = 56;
    for (int i = 0; i < items.size(); ++i) {
        const Nav &it = items.at(i);
        const QRect r(x + (i % cols) * (tw + gap), m_y + (i / cols) * (th + gap), tw, th);
        if (m_p) {
            const QRect rr = r.translated(0, m_off);
            const bool on = hot(rr);
            if (it.on) PetPaint::pearl(*m_p, rr, 19, kAccent.lighter(122), kAccent);
            else PetPaint::pearl(*m_p, rr, 19, on ? kSoft : kCard, on ? kTrack : kSoft);
            glyph(QRect(r.left(), r.top() + 7, tw, 26), it.icon, 23, it.on ? QColor("#fffcf5") : kAccent, on || it.on);
            m_p->setFont(fnt(11, true));
            m_p->setPen(it.on ? QColor("#fffcf5") : kInk);
            m_p->drawText(QRect(rr.left(), rr.top() + 34, tw, 16), Qt::AlignCenter, it.name);
        }
        tap(r, it.fn);
    }
    m_y += (items.size() + cols - 1) / cols * (th + gap) + 4;
}

// 迷你：一顆裝了水的水滴、時數，和五個圖示
void PetDash::homeMini() {
    m_tankArgs = QRect();
    const Hours t = hoursOf(b, m_pet->setting("reportThreshold", 720).toInt());
    const QRect drop(kPad, m_y + 2, 68, 68);
    water(drop, 34, t.level, [&](const QColor &c) {
        m_p->setPen(c);
        m_p->setFont(fnt(17, true));
        m_p->drawText(drop.translated(0, m_off), Qt::AlignCenter, t.percent.isEmpty() ? QStringLiteral("–") : t.percent);
    });
    const int x = kPad + 80, w = kInner - 80;
    const int y0 = m_y;
    m_y += 4;
    text(QStringLiteral("%1 時 %2 分 %3 秒").arg(t.sec / 3600).arg(t.sec / 60 % 60, 2, 10, QChar('0')).arg(t.sec % 60, 2, 10, QChar('0')), x, w, 19, kInk, true);
    m_y += 27;
    const QString say = m_hasNote ? m_note : t.tip;
    if (m_p) {
        m_p->setFont(fnt(12));
        m_p->setPen(m_hasNote ? kAccent : kMuted);
        m_p->drawText(QRect(x, m_y + m_off, w, 36), Qt::AlignTop | Qt::TextWordWrap, say);
    }
    m_y = y0;
    tap(QRect(kPad, m_y, kInner, 72), [this, note = m_hasNote && m_notePage >= 0, page = m_notePage] { go(note ? fromAppPage(page) : Page::Reports); });
    m_y += 82;
    const int bw = (kInner - 4 * 6) / 5;
    const struct { const char *icon; Page page; } nav[] = { { "monitoring", Page::Reports }, { "group", Page::Accounts }, { "school", Page::Courses }, { "terminal", Page::Terminal } };
    for (int i = 0; i < 4; ++i) iconButton(QRect(kPad + i * (bw + 6), m_y, bw, 36), QString::fromLatin1(nav[i].icon), [this, pg = nav[i].page] { go(pg); });
    iconButton(QRect(kPad + 4 * (bw + 6), m_y, bw, 36), QStringLiteral("open_in_full"), [this] { m_full = true; go(Page::Home); }, true);
    m_y += 40;
}

// ───────────────────────── 報表 ─────────────────────────
void PetDash::pageReports() {
    const QVariantList accounts = b->accounts();
    int sel = b->selected();
    if (!accounts.isEmpty()) {
        if (sel < 0 || sel >= accounts.size()) sel = 0;
        const int n = accounts.size();
        iconButton(QRect(kPad, m_y, 28, 28), QStringLiteral("chevron_left"), [this, sel, n] { b->select((sel + n - 1) % n); });
        iconButton(QRect(kPad + kInner - 28, m_y, 28, 28), QStringLiteral("chevron_right"), [this, sel, n] { b->select((sel + 1) % n); });
        if (m_p) {
            m_p->setFont(fnt(14, true)); m_p->setPen(kInk);
            m_p->drawText(QRect(kPad + 32, m_y + m_off, kInner - 64, 26), Qt::AlignCenter,
                          QFontMetrics(m_p->font()).elidedText(accounts.at(sel).toMap().value("name").toString() + "  " + accounts.at(sel).toMap().value("email").toString(), Qt::ElideRight, kInner - 70));
        }
        m_y += 34;
    }
    const bool busy = b->reportBusy();
    button(QRect(kPad, m_y, 104, 28), busy ? QStringLiteral("更新中…") : QStringLiteral("更新報表"), [this, busy] { if (!busy) b->refreshReports(); }, true);
    const QDateTime updated = QDateTime::fromString(b->reportUpdated(), Qt::ISODate);
    if (updated.isValid()) { m_y += 6; text(QStringLiteral("資料 %1").arg(updated.toString("M/d HH:mm")), kPad, kInner, 11, kMuted, false, Qt::AlignRight); m_y -= 6; }
    m_y += 34;
    if (!b->reportError().isEmpty()) m_y += text(b->reportError(), kPad, kInner, 12, kBad) + 4;

    QVariantList rows = b->reports();
    std::sort(rows.begin(), rows.end(), [](const QVariant &a, const QVariant &c) { return a.toMap().value("month").toString() > c.toMap().value("month").toString(); });
    const int threshold = m_pet->setting("reportThreshold", 720).toInt();
    double maxv = threshold;
    for (const QVariant &v : rows) maxv = qMax(maxv, v.toMap().value("platform").toDouble());
    rule();
    if (rows.isEmpty()) m_y += text(QStringLiteral("這個帳號還沒有抓過報表，按「更新報表」。"), kPad, kInner, 13, kMuted);
    const QString thisMonth = QDate::currentDate().toString(QStringLiteral("yyyy-MM"));
    for (const QVariant &v : rows) {
        const QVariantMap r = v.toMap();
        const double plat = r.value("platform").toDouble(), vid = r.value("video").toDouble();
        const bool ok = threshold > 0 && plat >= threshold;
        const QString month = r.value("month").toString();
        text(month, kPad, kInner, 13, kInk, true);
        if (threshold > 0) chip(kPad + QFontMetrics(fnt(13, true)).horizontalAdvance(month) + 8, m_y, ok ? QStringLiteral("達標") : month == thisMonth ? QStringLiteral("進行中") : QStringLiteral("未達標"),
                                ok ? kOk : month == thisMonth ? kMuted : kBad);
        text(r.value("platformText").toString().isEmpty() ? hmsText(plat) : r.value("platformText").toString(), kPad, kInner, 13, kInk, true, Qt::AlignRight);
        m_y += 21;
        bar(QRect(kPad, m_y, kInner, 8), plat / maxv, ok ? kOk : kAccent, threshold > 0 ? threshold / maxv : -1, vid / maxv);
        m_y += 15;
        const auto part = [&](const char *key, const char *raw) { const QString t = r.value(QString::fromLatin1(key)).toString(); return t.isEmpty() ? hmsText(r.value(QString::fromLatin1(raw)).toDouble()) : t; };
        line(QStringLiteral("影片 ") + part("videoText", "video"), kPad, kInner / 2, 11, kMuted);
        line(QStringLiteral("練習 ") + part("practiceText", "practice"), kPad + kInner / 2, kInner / 2, 11, kMuted, false, Qt::AlignRight);
        m_y += 24;
    }
    if (!rows.isEmpty()) {
        text(QStringLiteral("紅線是門檻 %1；深色是影片時數。").arg(hm(threshold)), kPad, kInner, 11, kMuted);
        m_y += 18;
    }
    rule();
    label(QStringLiteral("匯出"));
    const int bw = (kInner - 18) / 4;
    int i = 0;
    for (const char *f : { "txt", "csv", "json" })
        button(QRect(kPad + i++ * (bw + 6), m_y, bw, 26), QString::fromLatin1(f).toUpper(), [this, fmt = QString::fromLatin1(f)] { b->exportReport(fmt); });
    button(QRect(kPad + 3 * (bw + 6), m_y, bw, 26), QStringLiteral("資料夾"), [this] { b->openFolder(b->exportDir()); });
    m_y += 34;
}

// ───────────────────────── 帳號 ─────────────────────────
void PetDash::pageAccounts() {
    const QVariantList accounts = b->accounts();
    const int sel = b->selected();
    if (b->loginBusy() || !b->loginStatus().isEmpty()) {
        m_y += text(b->loginStatus(), kPad, kInner, 12, b->loginBusy() ? kAccent : kMuted) + 6;
        if (!b->loginBusy()) { button(QRect(kPad + kInner - 60, m_y - 4, 60, 22), QStringLiteral("清除"), [this] { b->clearLoginStatus(); }); m_y += 24; }
    }
    if (accounts.isEmpty()) m_y += text(QStringLiteral("還沒有連結任何帳號。"), kPad, kInner, 13, kMuted) + 8;
    for (int i = 0; i < accounts.size(); ++i) {
        const QVariantMap a = accounts.at(i).toMap();
        const QString st = a.value("cookie").toString();
        const QColor sc = st == "valid" ? kOk : st == "expired" ? kBad : kMuted;
        const QString cp = st == "valid" ? QStringLiteral("登入有效") : st == "expired" ? QStringLiteral("已過期") : QStringLiteral("未檢查");
        if (m_p) {
            m_p->setPen(Qt::NoPen);
            m_p->setBrush(i == sel ? kCardSel : kCard);
            m_p->drawRoundedRect(QRect(kPad - 4, m_y + m_off, kInner + 8, 78), 20, 20);
            m_p->setBrush(kAccent);
            m_p->drawEllipse(QRect(kPad + 2, m_y + m_off + 8, 28, 28));
            m_p->setFont(fnt(14, true));
            m_p->setPen(QColor("#fffcf5"));
            m_p->drawText(QRect(kPad + 2, m_y + m_off + 8, 28, 28), Qt::AlignCenter, a.value("name").toString().left(1).toUpper());
        }
        const int saveY = m_y;
        m_y += 7;
        const QString nm = QFontMetrics(fnt(14, true)).elidedText(a.value("name").toString(), Qt::ElideRight, kInner - 140);
        text(nm, kPad + 38, kInner - 40, 14, kInk, true);
        chip(kPad + 38 + QFontMetrics(fnt(14, true)).horizontalAdvance(nm) + 8, m_y + 2, cp, sc);
        m_y += 19;
        line(a.value("email").toString() + (st == "expired" ? QString() : QString()), kPad + 38, kInner - 40, 11, kMuted);
        m_y = saveY + 44;
        const int bw = 64, gap = 6, x0 = kPad + 4;
        button(QRect(x0, m_y, bw, 26), i == sel ? QStringLiteral("使用中") : QStringLiteral("選用"), [this, i] { b->select(i); }, i == sel);
        button(QRect(x0 + (bw + gap), m_y, bw, 26), QStringLiteral("檢查"), [this, i] { b->checkCookie(i); });
        button(QRect(x0 + 2 * (bw + gap), m_y, bw, 26), QStringLiteral("登入"), [this, i] { b->loginAccount(i, QStringLiteral("headless")); });
        const QString key = QStringLiteral("rm-acc-%1").arg(i);
        const bool armed = m_confirmKey == key;
        button(QRect(x0 + 3 * (bw + gap), m_y, bw + 4, 26), armed ? QStringLiteral("確定刪除？") : QStringLiteral("刪除"),
               [this, i, key] { if (confirm(key)) b->removeAccount(i); }, false, kBad);
        m_y = saveY + 86;
    }
    button(QRect(kPad, m_y, kInner, 30), QStringLiteral("新增帳號"), [this] { go(Page::AddAccount); }, true);
    m_y += 36;
    m_y += text(QStringLiteral("「檢查」會到網站確認登入是否還有效；「登入」用已保存的密碼在背景重新登入。"), kPad, kInner, 11, kMuted);
    m_y += 6;
}

void PetDash::pageAddAccount() {
    m_y += text(QStringLiteral("輸入 Cool English 帳號（Google Email）。密碼只在本機用 Windows 系統加密保存。"), kPad, kInner, 12, kMuted) + 8;
    edit(0, QRect(kPad, m_y, kInner, 32), QStringLiteral("Email"));
    m_y += 38;
    edit(1, QRect(kPad, m_y, kInner, 32), QStringLiteral("密碼"), true);
    m_y += 38;
    edit(2, QRect(kPad, m_y, kInner, 32), QStringLiteral("顯示名稱（選填）"));
    m_y += 42;
    segRow(QStringLiteral("登入方式"), { QStringLiteral("背景"), QStringLiteral("有頭") }, m_loginMode == "headed" ? 1 : 0,
           [this](int i) { m_loginMode = i ? QStringLiteral("headed") : QStringLiteral("headless"); });
    if (m_loginMode == "headed") m_y += text(QStringLiteral("「有頭」會開出瀏覽器讓你完成 Google 驗證，那個視窗只能在應用程式裡顯示。"), kPad, kInner, 11, kMuted) + 6;
    auto submit = [this] {
        b->addAccount(m_in[0]->text(), m_in[1]->text(), m_in[2]->text(), m_loginMode);
        m_in[1]->clear();
    };
    m_enter[0] = m_enter[1] = m_enter[2] = submit;
    button(QRect(kPad, m_y, kInner, 32), b->loginBusy() ? QStringLiteral("登入中…") : QStringLiteral("連結帳號"), [submit, this] { if (!b->loginBusy()) submit(); }, true);
    m_y += 40;
    if (!b->loginStatus().isEmpty()) m_y += text(b->loginStatus(), kPad, kInner, 12, b->loginBusy() ? kAccent : kMuted);
}

// ───────────────────────── 課程 ─────────────────────────
void PetDash::pageCourses() {
    const QVariantList courses = b->courses();
    QStringList cats;
    QHash<QString, QList<int>> byCat;
    for (int i = 0; i < courses.size(); ++i) {
        const QString c = courses.at(i).toMap().value("category").toString();
        if (!byCat.contains(c)) cats << c;
        byCat[c].append(i);
    }
    if (courses.isEmpty()) m_y += text(QStringLiteral("還沒有課程網址。在下面貼上網址加入。"), kPad, kInner, 13, kMuted);
    for (const QString &cat : std::as_const(cats)) {
        const QList<int> idx = byCat.value(cat);
        const bool open = m_open.contains(cat);
        QVariantList urls;
        for (int i : idx) urls << courses.at(i).toMap().value("url");
        if (m_p) { m_p->setPen(Qt::NoPen); m_p->setBrush(kCard); m_p->drawRoundedRect(QRect(kPad - 4, m_y + m_off, kInner + 8, 52), 20, 20); }
        const int sy = m_y;
        m_y += 6;
        glyph(QRect(kPad, m_y - 1, 20, 20), open ? QStringLiteral("expand_more") : QStringLiteral("chevron_right"), 18, kAccent);
        line(cat + QStringLiteral("　%1 個").arg(idx.size()), kPad + 22, kInner - 26, 13, kInk, true);
        tap(QRect(kPad - 4, sy, kInner + 8, 26), [this, cat, open] { if (open) m_open.remove(cat); else m_open.insert(cat); });
        m_y = sy + 25;
        button(QRect(kPad + 2, m_y, 110, 22), QStringLiteral("背景開啟全部"), [this, urls, cat] { b->openCourses(urls, QStringLiteral("headless"), QStringLiteral("分類「%1」").arg(cat)); });
        button(QRect(kPad + 118, m_y, 190, 22), QStringLiteral("看畫面（會開應用程式視窗）"), [this, urls, cat] { b->openCourses(urls, QStringLiteral("headed"), QStringLiteral("分類「%1」").arg(cat)); });
        m_y = sy + 58;
        if (!open) continue;
        for (int i : idx) {
            const QVariantMap c = courses.at(i).toMap();
            const QString url = c.value("url").toString();
            if (m_p) { m_p->setPen(QPen(kLine, 1)); m_p->drawLine(kPad + 8, m_y + m_off + 40, kPad + kInner - 8, m_y + m_off + 40); }
            line(c.value("alias").toString() == cat ? url : c.value("alias").toString() + "　" + url, kPad + 8, kInner - 96, 12, kInk);
            const int opens = c.value("opens").toInt();
            m_y += 17;
            line(opens ? QStringLiteral("開過 %1 次　%2").arg(opens).arg(c.value("opened").toString()) : QStringLiteral("尚未開啟"), kPad + 8, kInner - 96, 11, kMuted);
            m_y -= 17;
            const QString key = QStringLiteral("rm-c-%1").arg(i);
            button(QRect(kPad + kInner - 84, m_y + 2, 38, 24), QStringLiteral("開"), [this, url] { b->openCourses(QVariantList{ url }, QStringLiteral("headless"), QString()); });
            button(QRect(kPad + kInner - 42, m_y + 2, 38, 24), m_confirmKey == key ? QStringLiteral("？") : QStringLiteral("✕"),
                   [this, i, key] { if (confirm(key)) b->removeCourse(i); }, false, kBad);
            m_y += 44;
        }
        m_y += 4;
    }
    m_y += 6;
    m_y += text(QStringLiteral("「開」在背景開啟；要看到瀏覽器畫面只能在應用程式裡。"), kPad, kInner, 11, kMuted);

    footerBegin(46);
    edit(0, QRect(kPad, m_y, 154, 32), QStringLiteral("貼上課程網址"));
    edit(1, QRect(kPad + 160, m_y, 70, 32), QStringLiteral("分類"));
    auto add = [this] { b->addCourse(m_in[0]->text(), m_in[1]->text(), QString()); m_in[0]->clear(); };
    m_enter[0] = m_enter[1] = add;
    button(QRect(kPad + 236, m_y, 76, 32), QStringLiteral("加入"), add, true);
}

// ───────────────────────── 工作紀錄 ─────────────────────────
void PetDash::pageWork() {
    const QVariantList all = b->sessions();
    QVariantList active, past;
    for (const QVariant &v : all) (v.toMap().value("status").toString() == "active" ? active : past) << v;
    const QDateTime now = QDateTime::currentDateTime();
    label(QStringLiteral("進行中"), active.isEmpty() ? QString() : QStringLiteral("%1 個").arg(active.size()));
    if (active.isEmpty()) m_y += text(QStringLiteral("目前沒有。"), kPad, kInner, 13, kMuted) + 4;
    for (const QVariant &v : std::as_const(active)) {
        const QVariantMap s = v.toMap();
        const QDateTime st = QDateTime::fromString(s.value("startedAt").toString(), Qt::ISODate);
        line(QStringLiteral("● ") + s.value("label").toString(), kPad, kInner - 58, 13, kInk, true);
        button(QRect(kPad + kInner - 50, m_y - 2, 50, 24), QStringLiteral("停止"), [this, id = s.value("id")] { b->stopSession(id); });
        m_y += 18;
        line(QStringLiteral("%1　已 %2 分　%3 筆事件").arg(s.value("mode").toString() == "headed" ? "有頭" : "背景").arg(st.isValid() ? st.secsTo(now) / 60 : 0).arg(s.value("events_n").toInt()), kPad + 12, kInner - 20, 11, kMuted);
        m_y += 18;
    }
    rule();
    label(QStringLiteral("歷史紀錄"), QStringLiteral("共 %1 筆　%2").arg(past.size()).arg(b->networkSize()));
    if (past.isEmpty()) m_y += text(b->settings().value("networkMode", "keep").toString() != "disabled" ? QStringLiteral("還沒有紀錄。") : QStringLiteral("網路紀錄已關閉（到設定打開）。"), kPad, kInner, 13, kMuted);
    for (int i = 0; i < past.size() && i < 40; ++i) {
        const QVariantMap s = past.at(i).toMap();
        const QString st = s.value("status").toString();
        const QColor sc = st == "completed" ? kOk : st == "failed" ? kBad : kMuted;
        line(s.value("label").toString(), kPad, kInner - 70, 13, kInk, true);
        chip(kPad + kInner - 56, m_y + 1, statusText(st), sc);
        m_y += 18;
        line(QStringLiteral("%1　%2 筆　%3").arg(s.value("time").toString()).arg(s.value("events_n").toInt()).arg(s.value("size").toString()), kPad, kInner - 120, 11, kMuted);
        const QString key = QStringLiteral("rm-s-%1").arg(s.value("id").toString());
        button(QRect(kPad + kInner - 112, m_y + 2, 54, 22), QStringLiteral("匯出"), [this, id = s.value("id")] { b->exportSession(id); });
        button(QRect(kPad + kInner - 54, m_y + 2, 54, 22), m_confirmKey == key ? QStringLiteral("確定？") : QStringLiteral("刪除"),
               [this, id = s.value("id"), key] { if (confirm(key)) b->deleteSession(id); }, false, kBad);
        m_y += 32;
    }
    if (past.size() > 40) m_y += text(QStringLiteral("只顯示最近 40 筆。"), kPad, kInner, 11, kMuted);
    if (!past.isEmpty()) {
        rule();
        const int hw = (kInner - 8) / 2;
        button(QRect(kPad, m_y, hw, 28), QStringLiteral("匯出全部"), [this] { b->exportSessions(); });
        button(QRect(kPad + hw + 8, m_y, hw, 28), m_confirmKey == "clear-s" ? QStringLiteral("確定清除？") : QStringLiteral("清除全部"),
               [this] { if (confirm(QStringLiteral("clear-s"))) b->clearSessions(); }, false, kBad);
        m_y += 36;
    }
}

// ───────────────────────── 指令搜尋 ─────────────────────────
void PetDash::pageQuick() {
    struct Item { QString title, sub; std::function<void()> fn; };
    QVector<Item> items;
    const QString q = m_in[0]->text().trimmed().toLower();
    auto add = [&](const QString &title, const QString &sub, std::function<void()> fn) {
        if (!q.isEmpty() && !(title + " " + sub).toLower().contains(q)) return;
        items.append({ title, sub, std::move(fn) });
    };
    const struct { const char *n; Page p; } pages[] = { { "報表", Page::Reports }, { "帳號", Page::Accounts }, { "課程", Page::Courses },
        { "工作紀錄", Page::Work }, { "迷你終端機", Page::Terminal }, { "設定", Page::Settings }, { "說明", Page::Help }, { "新增帳號", Page::AddAccount }, { "小遊戲", Page::Games }, { "編輯寵物", Page::Pet } };
    for (const auto &pg : pages) { const Page page = pg.p; add(QString::fromUtf8(pg.n), QStringLiteral("袖珍頁面"), [this, page] { go(page); }); }
    add(QStringLiteral("更新報表"), QStringLiteral("動作"), [this] { b->refreshReports(); });
    for (const char *f : { "txt", "csv", "json" }) add(QStringLiteral("匯出報表 %1").arg(QString::fromLatin1(f).toUpper()), QStringLiteral("動作"), [this, fmt = QString::fromLatin1(f)] { b->exportReport(fmt); });
    for (int m : { 15, 25, 50 }) add(QStringLiteral("專注 %1 分鐘").arg(m), QStringLiteral("專注鐘"), [this, m] { m_pet->startFocus(m); });
    add(QStringLiteral("切換深淺色"), QStringLiteral("動作"), [this] {
        b->setScheme(b->property("seed"), b->property("variant"), !b->property("dark").toBool(), b->property("contrast"));
    });
    add(QStringLiteral("開啟應用程式"), QStringLiteral("動作"), [this] { openApp(); });
    const QVariantList accounts = b->accounts();
    for (int i = 0; i < accounts.size(); ++i) {
        const QVariantMap a = accounts.at(i).toMap();
        add(QStringLiteral("切換到 ") + a.value("name").toString(), a.value("email").toString(), [this, i] { b->select(i); });
    }
    const QVariantList courses = b->courses();
    for (int i = 0; i < courses.size(); ++i) {
        const QVariantMap c = courses.at(i).toMap();
        const QString url = c.value("url").toString();
        add(QStringLiteral("開啟 ") + (c.value("alias").toString().isEmpty() ? url : c.value("alias").toString()), url,
            [this, url] { b->openCourses(QVariantList{ url }, QStringLiteral("headless"), QString()); });
    }
    if (items.isEmpty()) m_y += text(QStringLiteral("找不到符合的項目。"), kPad, kInner, 13, kMuted);
    const int shown = qMin(30, int(items.size()));
    for (int i = 0; i < shown; ++i) {
        const Item &it = items.at(i);
        if (m_p && i == 0 && !q.isEmpty()) { m_p->setPen(Qt::NoPen); m_p->setBrush(kSoft); m_p->drawRoundedRect(QRect(kPad - 4, m_y + m_off, kInner + 8, 38), 16, 16); }
        line(it.title, kPad + 4, kInner - 8, 13, kInk, true);
        m_y += 17;
        line(it.sub, kPad + 4, kInner - 8, 11, kMuted);
        m_y -= 17;
        tap(QRect(kPad - 4, m_y, kInner + 8, 38), it.fn);
        m_y += 40;
    }
    if (items.size() > shown) m_y += text(QStringLiteral("還有 %1 項，輸入更多字縮小範圍。").arg(items.size() - shown), kPad, kInner, 11, kMuted);

    footerBegin(46);
    edit(0, QRect(kPad, m_y, kInner, 32), QStringLiteral("輸入要找的帳號、課程、功能…"));
    if (!items.isEmpty()) m_enter[0] = items.first().fn; else m_enter[0] = nullptr;
}

// ───────────────────────── 迷你終端機 ─────────────────────────
void PetDash::termAppend(const QString &s) {
    m_termOut += stripAnsi(s);
    if (m_termOut.size() > 20000) m_termOut = m_termOut.right(16000);
    m_scroll = 1 << 20;                      // 新輸出時捲到最底
    if (isVisible()) { relayout(); update(); }
}

void PetDash::termRun(const QString &cmdIn) {
    const QString cmd = cmdIn.trimmed();
    const bool running = m_proc && m_proc->state() != QProcess::NotRunning;
    if (cmd.isEmpty() && !running) return;
    if (running) {                                                    // 已有指令在跑：這行當成它的輸入（空白＝Enter）
        termAppend(QStringLiteral("> %1\n").arg(cmd));
        m_proc->write((cmd + "\n").toUtf8());
        return;
    }
    const QString py = b->pythonForCli(), script = QDir(b->cliDir()).filePath("cool.py");
    if (py.isEmpty() || !QFile::exists(script)) { termAppend(QStringLiteral("找不到 Python 或 cool.py。\n")); return; }
    QStringList args = QProcess::splitCommand(cmd);
    if (!args.isEmpty() && args.first().compare("cool", Qt::CaseInsensitive) == 0) args.removeFirst();
    termAppend(QStringLiteral("cool %1\n").arg(args.join(' ')));
    auto *proc = new QProcess(this);
    m_proc = proc;
    proc->setWorkingDirectory(b->cliDir());
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONUTF8", "1");
    env.insert("PYTHONIOENCODING", "utf-8");
    env.insert("PYTHONUNBUFFERED", "1");
    proc->setProcessEnvironment(env);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::readyRead, this, [this, proc] { termAppend(QString::fromUtf8(proc->readAll())); });
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus) {
        termAppend(QString::fromUtf8(proc->readAll()) + QStringLiteral("[結束碼 %1]\n").arg(code));
        proc->deleteLater();
    });
    proc->start(py, QStringList{ script } + args);
}

void PetDash::pageTerminal() {
    const bool running = m_proc && m_proc->state() != QProcess::NotRunning;
    const struct { const char *name, *cmd; } presets[] = { { "取得時數", "-t" }, { "帳號狀態", "-a" }, { "版本", "-v" }, { "說明", "-h" } };
    const int bw = (kInner - 18) / 4;
    for (int i = 0; i < 4; ++i) {
        const QString cmd = QString::fromLatin1(presets[i].cmd);
        button(QRect(kPad + i * (bw + 6), m_y, bw, 26), QString::fromUtf8(presets[i].name), [this, cmd] { termRun(cmd); });
    }
    m_y += 32;
    if (running) {
        text(QStringLiteral("執行中…（下方輸入會送給它）"), kPad, kInner - 70, 12, kAccent);
        button(QRect(kPad + kInner - 60, m_y - 3, 60, 22), QStringLiteral("停止"), [this] { if (m_proc) m_proc->kill(); });
        m_y += 22;
    }
    QFont mono(QStringLiteral("Consolas"));
    mono.setPixelSize(12);
    mono.setStyleHint(QFont::Monospace);
    const QString out = m_termOut.isEmpty() ? QStringLiteral("按上面的按鈕，或在下方輸入 cool 的指令，例如  -t  或  -g -h") : m_termOut;
    const int h = QFontMetrics(mono).boundingRect(QRect(0, 0, kInner - 16, 20000), Qt::TextWrapAnywhere, out).height() + 16;
    if (m_p) {
        m_p->setPen(Qt::NoPen);
        m_p->setBrush(QColor("#2f2a22"));
        m_p->drawRoundedRect(QRect(kPad, m_y + m_off, kInner, h), 18, 18);
        m_p->setFont(mono);
        m_p->setPen(m_termOut.isEmpty() ? QColor("#b8a98c") : QColor("#f3e9d6"));
        m_p->drawText(QRect(kPad + 8, m_y + m_off + 8, kInner - 16, h - 16), Qt::TextWrapAnywhere, out);
    }
    m_y += h + 4;
    if (!m_termOut.isEmpty()) {
        button(QRect(kPad + kInner - 60, m_y, 60, 22), QStringLiteral("清除"), [this] { m_termOut.clear(); });
        m_y += 26;
    }

    footerBegin(46);
    edit(0, QRect(kPad, m_y, kInner - 70, 32), running ? QStringLiteral("輸入給執行中的程式…") : QStringLiteral("cool 指令，例如 -t"));
    auto send = [this] { termRun(m_in[0]->text()); m_in[0]->clear(); };
    m_enter[0] = send;
    button(QRect(kPad + kInner - 62, m_y, 62, 32), running ? QStringLiteral("送出") : QStringLiteral("執行"), send, true);
}

// ───────────────────────── 設定 ─────────────────────────
void PetDash::pageSettings() {
    const QVariantMap set = b->settings();
    updateBlock(false);                                         // 有新版本才會出現在最上面

    label(QStringLiteral("寵物"));
    card("pets", QStringLiteral("編輯寵物"), QStringLiteral("名字、品種、毛色，還有點牠會怎樣"), "chevron_right", [this] { go(Page::Pet); });

    m_y += 6;
    label(QStringLiteral("學習"));
    const int th = m_pet->setting("reportThreshold", 720).toInt(), y0 = m_y;
    card("flag", QStringLiteral("每月目標時數"), QStringLiteral("水位滿了就是達成"), "", nullptr, false, 146);
    const int y1 = m_y;
    m_y = y0;
    iconButton(QRect(kPad + kInner - 142, m_y + 8, 30, 30), QStringLiteral("remove"), [this, th] { b->updateSetting("reportThreshold", qMax(60, th - 60)); });
    iconButton(QRect(kPad + kInner - 38, m_y + 8, 30, 30), QStringLiteral("add"), [this, th] { b->updateSetting("reportThreshold", th + 60); });
    if (m_p) {
        m_p->setFont(fnt(13, true));
        m_p->setPen(kInk);
        m_p->drawText(QRect(kPad + kInner - 112, m_y + m_off, 74, 46), Qt::AlignCenter, th % 60 ? QStringLiteral("%1.%2 小時").arg(th / 60).arg(th % 60 * 10 / 60) : QStringLiteral("%1 小時").arg(th / 60));
    }
    m_y = y1;
    const bool watch = set.value("defaultLoginMode", "headless").toString() == "headed";
    card("login", QStringLiteral("登入時打開瀏覽器給我看"), watch ? QStringLiteral("會跳出視窗，看得到登入過程") : QStringLiteral("在背景自動登入，不會跳出視窗"), watch ? "on" : "off",
         [this, watch] { b->updateSetting("defaultLoginMode", watch ? "headless" : "headed"); }, false, 62);
    const QString nm = set.value("networkMode", "keep").toString();
    const int keep = qMax(1, set.value("retention", 1440).toInt());
    pickCard("history", QStringLiteral("用過的紀錄要留多久"), QStringLiteral("networkMode"),
             { { "keep", QStringLiteral("一直留著") }, { "expire", QStringLiteral("自動刪除") }, { "disabled", QStringLiteral("不要記錄") } },
             { QStringLiteral("在「紀錄」裡都找得到"), QStringLiteral("超過 %1就自己刪掉").arg(keep % 1440 == 0 ? QStringLiteral("%1 天").arg(keep / 1440) : keep % 60 == 0 ? QStringLiteral("%1 小時").arg(keep / 60) : QStringLiteral("%1 分鐘").arg(keep)), QStringLiteral("之後用過什麼都不會留下來") },
             nm == "disabled" ? 2 : nm == "expire" ? 1 : 0, [this](const QString &v) { b->updateSetting("networkMode", v); });

    m_y += 6;
    label(QStringLiteral("這個程式"));
    const bool dark = b->property("dark").toBool(), tray = set.value("closeToTray", true).toBool(), boot = m_pet->autostart();
    card("dark_mode", QStringLiteral("深色模式"), dark ? QStringLiteral("應用程式現在是深色") : QStringLiteral("應用程式現在是淺色"), dark ? "on" : "off",
         [this, dark] { b->setScheme(b->property("seed"), b->property("variant"), !dark, b->property("contrast")); }, false, 62);
    card("close", QStringLiteral("按 ✕ 之後繼續執行"), tray ? QStringLiteral("只關視窗，寵物還會在") : QStringLiteral("視窗和寵物會一起關掉"), tray ? "on" : "off",
         [this, tray] { b->updateSetting("closeToTray", !tray); }, false, 62);
    card("rocket_launch", QStringLiteral("開機時自動打開"), boot ? QStringLiteral("電腦一開，寵物就會出來") : QStringLiteral("要用的時候再自己打開"), boot ? "on" : "off",
         [this, boot] { m_pet->setAutostart(!boot); }, false, 62);
    if (AppUpdater *u = AppUpdater::instance()) {
        const QString st = u->state(), now = QStringLiteral("目前是 v") + u->current();
        if (st == "checking") card("refresh", QStringLiteral("檢查更新"), QStringLiteral("檢查中…"), "", nullptr);
        else if (!u->busy() && st != "available" && st != "ready" && st != "blocked")
            card("refresh", QStringLiteral("檢查更新"), st == "uptodate" ? now + QStringLiteral("，已經是最新版") : now, "", [u] { if (!u->busy()) u->check(true); });
    }

    m_y += 6;
    label(QStringLiteral("檔案"));
    card("download", QStringLiteral("匯出全部資料"), QStringLiteral("帳號、課程、紀錄和設定，存成一個檔"), "", [this] { b->exportData(); });
    card("save", QStringLiteral("備份設定"), QStringLiteral("只存設定，不含帳號和課程"), "", [this] { b->backupSettings(); });
    card("folder_open", QStringLiteral("打開資料夾"), QStringLiteral("看看資料都放在哪裡"), "", [this] { b->openFolder(QVariant()); });
    card("delete_sweep", QStringLiteral("清除暫存檔"), QStringLiteral("現在 %1，不會動到帳號和紀錄").arg(b->cacheSize()), "", [this] { b->clearCache(); });

    m_y += 6;
    card("open_in_new", QStringLiteral("更多設定"), QStringLiteral("主題、字型和終端機，要到應用程式裡改"), "chevron_right", [this] { openApp(); });
}

// ───────────────────────── 寵物：名字和造型 ─────────────────────────
void PetDash::setPet(const char *key, const QVariant &value) {
    if (!qstrcmp(key, "petDashShow")) m_asBody = false;
    m_pet->setSetting(key, value);
    applyTheme(m_pet->menuLook());
    restyleEdits();
    applyStyle();
    m_pet->setHeld(m_bodyStyle);
    if (!m_bodyStyle) m_pet->setMode(DeskPet::Mode::Sit, 0);
    for (int i = 0; i < 2; ++i) { relayout(); follow(); }
    updateMood();
    syncProps();
    update();
}

void PetDash::pagePet() {
    // 一格一隻，直接看著圖選
    auto tiles = [this](const QList<QPair<QString, QString>> &items, const QString &current, bool isFur, const char *key) {
        const int cols = 4, gap = 6, w = (kInner - gap * (cols - 1)) / cols, h = 66;
        for (int i = 0; i < items.size(); ++i) {
            const QRect r(kPad + (i % cols) * (w + gap), m_y + (i / cols) * (h + gap), w, h);
            const bool on = items.at(i).first == current;
            if (m_p) {
                const QRect rr = r.translated(0, m_off);
                m_p->setPen(on ? QPen(kAccent, 2) : QPen(Qt::NoPen));
                m_p->setBrush(kSoft);
                m_p->drawRoundedRect(QRectF(rr).adjusted(1, 1, -1, -1), 16, 16);
                const QImage img = isFur ? m_pet->portrait(QStringLiteral("idle"), 0, QString(), items.at(i).first)
                                         : m_pet->portrait(on ? m_act : QStringLiteral("idle"), 0, items.at(i).first);
                m_p->drawImage(QRect(rr.center().x() - 24, rr.top() + 6, 50, 40), img);
                m_p->setFont(fnt(11, on));
                m_p->setPen(on ? kInk : kMuted);
                m_p->drawText(QRect(rr.left(), rr.bottom() - 19, rr.width(), 16), Qt::AlignCenter, items.at(i).second);
            }
            tap(r, [this, key, id = items.at(i).first] { setPet(key, id); });
        }
        m_y += (int(items.size()) + cols - 1) / cols * (h + gap) + 4;
    };
    const QJsonObject all = m_pet->m_sprites.value("species").toObject();

    label(QStringLiteral("名字"));
    edit(0, QRect(kPad, m_y, kInner - 66, 32), QStringLiteral("最多 12 個字"));
    auto save = [this] {
        m_pet->setSetting("petName", m_in[0]->text().trimmed().left(12));
        m_in[0]->setText(m_pet->m_name);
        flash(QStringLiteral("名字已存成「%1」").arg(m_pet->m_name));
    };
    m_enter[0] = save;
    button(QRect(kPad + kInner - 58, m_y, 58, 32), QStringLiteral("儲存"), save, true);
    m_y += 36;
    m_y += text(QStringLiteral("清空再儲存，就會改回原本的名字。"), kPad, kInner, 11, kMuted) + 2;

    rule();
    label(QStringLiteral("品種"));
    QList<QPair<QString, QString>> kinds, furs;
    for (const auto &v : m_pet->m_sprites.value("order").toArray()) kinds.append({ v.toString(), all.value(v.toString()).toObject().value("label").toString() });
    tiles(kinds, m_pet->m_species, false, "petSpecies");

    label(QStringLiteral("毛色"));
    if (all.value(m_pet->m_species).toObject().value("tintable").toBool()) {
        for (const auto &v : m_pet->m_sprites.value("tints").toArray())
            furs.append({ v.toArray().at(0).toString(), v.toArray().at(0).toString() == "auto" ? QStringLiteral("原色") : v.toArray().at(1).toString() });
        tiles(furs, m_pet->m_color, true, "petColor");
    } else {
        m_y += text(QStringLiteral("%1只有原本的毛色。").arg(all.value(m_pet->m_species).toObject().value("label").toString()), kPad, kInner, 12, kMuted) + 6;
    }

    rule();
    const QString size = m_pet->setting("petSize", "medium").toString();
    segRow(QStringLiteral("大小"), { QStringLiteral("小"), QStringLiteral("中"), QStringLiteral("大") }, size == "small" ? 0 : size == "large" ? 2 : 1,
           [this](int i) { setPet("petSize", i == 0 ? "small" : i == 2 ? "large" : "medium"); });
    auto pick = [this](const QString &title, const char *key, const char *fallback, const QList<QPair<QString, QString>> &all, const QStringList &hints) {
        const QString now = m_pet->setting(key, QString::fromLatin1(fallback)).toString();
        int at = 0;
        for (int i = 0; i < all.size(); ++i) if (all.at(i).first == now) at = i;
        pickCard("", title, QLatin1String(key), all, hints, at, [this, key](const QString &v) { setPet(key, v); });
    };
    pick(QStringLiteral("左鍵點牠，打開儀表板"), "petDashShow", "project", shows(),
         { QStringLiteral("牠自己變大，內容在肚子上"), QStringLiteral("牠拿投影機，把畫面投出來"), QStringLiteral("牠拿遙控器打開一台電視"), QStringLiteral("牠把一塊木牌舉在頭上"),
           QStringLiteral("內容浮在牠頭上的雲裡"), QStringLiteral("牠拉開一卷紙給你看"), QStringLiteral("只有一張卡片，沒有道具"), QStringLiteral("貼在螢幕最右邊，不跟著牠") });
    const QString how = m_pet->setting("petDashShow", "project").toString();
    if (how != "body" && how != "side")
        pick(QStringLiteral("儀表板的形狀"), "petDashStyle", "wide", styles(), { QStringLiteral("寬寬的，分左右兩欄"), QStringLiteral("窄窄的，由上往下排"), QStringLiteral("只放時數和五個常用按鈕") });
    pick(QStringLiteral("右鍵點牠，打開選單"), "petMenuStyle", "bubbles", PetMenu::styles(),
         { QStringLiteral("牠自己變大，按鈕在肚子上"), QStringLiteral("圓形按鈕繞著牠排一圈"), QStringLiteral("一張卡片，按鈕排成格子"), QStringLiteral("一行一個，有圖示和文字"),
           QStringLiteral("一排小圖示，指到會變大"), QStringLiteral("一般的 Windows 選單") });
    toggleRow(QStringLiteral("打開和收起時播動畫"), useAnim(), [this] { setPet("petDashAnim", !useAnim()); });
    toggleRow(QStringLiteral("讓牠提醒你"), m_pet->setting("petReminders", true).toBool(), [this] { setPet("petReminders", !m_pet->setting("petReminders", true).toBool()); });
    toggleRow(QStringLiteral("顯示在桌面上"), m_pet->setting("petEnabled", true).toBool(), [this] { setPet("petEnabled", !m_pet->setting("petEnabled", true).toBool()); });
}

// ───────────────────────── 說明 ─────────────────────────
void PetDash::pageHelp() {
    const struct { const char *h, *t; } tips[] = {
        { "跟寵物互動", "按住可以抓起來，甩出去會飛；點一下彈出這個儀表板；按右鍵有完整選單。" },
        { "小遊戲", "八種遊戲都用上下左右玩，選單也可以用滑鼠點。可以對電腦、兩人同一台，或連線對打。按 Ctrl + Alt + G 開始，Esc 結束。" },
        { "首頁", "最上面是現在該處理的事；下面是本月時數、目前帳號、進行中的工作、專注鐘。點區塊會進入對應的袖珍頁。" },
        { "報表", "每個月的時數、門檻紅線與影片比例，數字與 cool -t 完全一致，可匯出 TXT／CSV／JSON。" },
        { "帳號", "切換、檢查登入是否有效、用已保存的密碼背景重新登入、新增與刪除（刪除要點兩次）。" },
        { "課程", "依分類展開，整組或單一網址在背景開啟；貼上網址加入，同一個網址不會重複。" },
        { "工作紀錄", "背景工作的進度與停止，以及過去的紀錄，可匯出或刪除。" },
        { "指令搜尋", "輸入關鍵字找帳號、課程或功能，按 Enter 執行第一項。" },
        { "迷你終端機", "直接跑 cool 指令（-t、-a、-v…）。指令在等輸入時，下方輸入會送給它。" },
        { "專注鐘", "15、25 或 50 分鐘；專注中寵物不會打擾，時間到會叫你休息。" },
        { "要完整畫面", "首頁的「開啟應用程式」，或右鍵選單。瀏覽器嵌入畫面、主題細節只有應用程式有。" } };
    for (const auto &t : tips) {
        m_y += text(QString::fromUtf8(t.h), kPad, kInner, 13, kAccent, true) + 2;
        m_y += text(QString::fromUtf8(t.t), kPad, kInner, 12, kInk) + 10;
    }
}

// ───────────────────────── 小遊戲 ─────────────────────────
// 更新區塊：有新版時放在首頁最上面，設定頁一律顯示。點一下就下載、驗證、關閉、換檔、重新開啟。
void PetDash::updateBlock(bool always) {
    AppUpdater *u = AppUpdater::instance();
    if (!u) return;
    const QString st = u->state();
    const bool news = st == "available" || st == "ready" || st == "downloading" || st == "applying" || st == "blocked";
    if (!news && !always && !(st == "error" && !u->error().isEmpty())) return;
    label(QStringLiteral("更新"), QStringLiteral("目前 v") + u->current());
    if (st == "available") {
        m_y += text(QStringLiteral("有新版本 v%1（約 %2 MB）").arg(u->latest()).arg(u->sizeMB(), 0, 'f', 1), kPad, kInner, 13, kInk, true);
        button(QRect(kPad, m_y, kInner, 32), QStringLiteral("下載並更新"), [u] { u->updateNow(); }, true);
        m_y += 40;
    } else if (st == "downloading") {
        m_y += text(QStringLiteral("下載並驗證中 %1%").arg(int(u->progress() * 100)), kPad, kInner, 13, kInk, true);
        bar(QRect(kPad, m_y, kInner, 8), u->progress(), kAccent);
        m_y += 16;
    } else if (st == "ready") {
        m_y += text(QStringLiteral("v%1 已下載並通過驗證。").arg(u->latest()), kPad, kInner, 13, kInk, true);
        button(QRect(kPad, m_y, kInner, 32), QStringLiteral("立即更新並重新開啟"), [u] { u->updateNow(); }, true);
        m_y += 40;
    } else if (st == "applying") {
        m_y += text(QStringLiteral("正在換檔，應用程式會自動重新開啟…"), kPad, kInner, 13, kInk, true);
    } else if (st == "blocked") {
        m_y += text(QStringLiteral("有新版本 v%1，但不能自動更新：%2").arg(u->latest(), u->error()), kPad, kInner, 12, kMuted);
        button(QRect(kPad, m_y, kInner, 28), QStringLiteral("開啟下載頁"), [u] { u->openPage(); });
        m_y += 36;
    } else {
        if (st == "error") m_y += text(u->error(), kPad, kInner, 12, kBad);
        else if (st == "uptodate") m_y += text(QStringLiteral("已經是最新版。"), kPad, kInner, 12, kMuted);
        else if (st == "checking") m_y += text(QStringLiteral("檢查中…"), kPad, kInner, 12, kMuted);
        if (always) {
            button(QRect(kPad, m_y, kInner, 28), QStringLiteral("檢查更新"), [u] { if (!u->busy()) u->check(true); });
            m_y += 36;
        }
    }
    rule();
}

void PetDash::pageGames() {
    PetGame *g = m_pet->m_game;
    label(QStringLiteral("累積積分"), QString::number(g->points()));
    m_y += 4;
    rule();
    auto games = [&](auto run) {                                  // 十種遊戲，一排四個
        const int bw = (kInner - 18) / 4;
        for (int i = 0; i < kSportCount; ++i)
            button(QRect(kPad + i % 4 * (bw + 6), m_y + i / 4 * 36, bw, 30), PetGame::sportName(PetGame::Sport(i)), [run, i] { run(PetGame::Sport(i)); });
        m_y += (kSportCount + 3) / 4 * 36 + 4;
    };
    if (g->active()) {
        m_y += text(QStringLiteral("%1 進行中　剩 %2 秒　分數 %3").arg(PetGame::sportName(g->sport())).arg(g->remaining()).arg(g->score()), kPad, kInner, 13, kInk, true);
        m_y += 4;
        button(QRect(kPad, m_y, kInner, 30), QStringLiteral("結束這一局"), [g] { g->stop(); });
        m_y += 38;
    } else {
        m_y += text(QStringLiteral("用上下左右玩，選單也可以用滑鼠點。"), kPad, kInner, 12, kMuted);
        if (g->hasHotkey()) m_y += text(QStringLiteral("在任何地方按 Ctrl + Alt + G 就能打開。"), kPad, kInner, 12, kInk);
        m_y += 6;
        if (!g->hosting() && !g->joined()) {
            const auto modes = g->modes();
            const int mw = (kInner - 6) / 2;
            int n = 0;
            for (const auto &m : modes) {
                if (m.first == PetGame::Mode::Net) continue;      // 連線在下面
                const auto now = modes[g->modeIndex()].first;
                const bool on = m.first == (now == PetGame::Mode::Net ? PetGame::Mode::Cpu : now);
                button(n < 2 ? QRect(kPad + n * (mw + 6), m_y, mw, 28) : QRect(kPad, m_y + 34, kInner, 28), m.second, [g, k = m.first] { g->setMode(k); }, on);
                ++n;
            }
            m_y += 72;
            games([g](PetGame::Sport s) { g->start(s); });
        }
    }
    rule();
    label(QStringLiteral("多人連線（同一個區域網路）"));
    auto boardLines = [&] {
        auto rows = g->board();
        std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        for (int i = 0; i < rows.size(); ++i) {
            line(QStringLiteral("%1. %2").arg(i + 1).arg(rows[i].first), kPad, kInner - 60, 13, kInk);
            line(QString::number(rows[i].second), kPad, kInner, 13, kAccent, true, Qt::AlignRight);
            m_y += 20;
        }
    };
    if (g->hosting()) {
        const QStringList ips = g->localAddresses();
        m_y += text(QStringLiteral("把這個位址告訴朋友：%1").arg(ips.isEmpty() ? QStringLiteral("（找不到區網位址）") : ips.join(QStringLiteral("、"))), kPad, kInner, 13, kInk, true);
        m_y += text(QStringLiteral("已加入 %1 人。第一次主持時 Windows 防火牆會詢問，請選「私人網路」。").arg(g->peers()), kPad, kInner, 12, kMuted);
        m_y += 4;
        boardLines();
        m_y += 4;
        if (!g->active()) {
            const auto modes = g->modes();
            const int mw = (kInner - 6) / 2;
            for (int n = 0; n < modes.size(); ++n) button(QRect(kPad + n * (mw + 6), m_y, mw, 28), modes[n].second, [g, k = modes[n].first] { g->setMode(k); }, n == g->modeIndex());
            m_y += 34;
            if (g->peers() == 0) m_y += text(QStringLiteral("有人加入之後，選一個遊戲就開始。"), kPad, kInner, 12, kMuted) + 4;
            else games([g](PetGame::Sport s) { g->play(s); });
        }
        button(QRect(kPad, m_y, kInner, 28), QStringLiteral("結束主持"), [g] { g->leave(); });
        m_y += 36;
    } else if (g->joined() || g->joining()) {
        m_y += text(g->netStatus(), kPad, kInner, 13, kInk);
        m_y += 4;
        boardLines();
        m_y += 4;
        button(QRect(kPad, m_y, kInner, 28), QStringLiteral("離開"), [g] { g->leave(); });
        m_y += 36;
    } else {
        m_y += text(QStringLiteral("一人主持，其他人輸入主持人的位址加入。可以一對一對打，也可以一起比分數。"), kPad, kInner, 12, kMuted);
        m_y += 6;
        button(QRect(kPad, m_y, kInner, 30), QStringLiteral("主持一場"), [g] { g->host(); }, true);
        m_y += 38;
        edit(0, QRect(kPad, m_y, kInner - 78, 32), QStringLiteral("主持人位址，例如 192.168.1.5"));
        auto join = [this, g] { g->joinHost(m_in[0]->text()); };
        button(QRect(kPad + kInner - 70, m_y, 70, 32), QStringLiteral("加入"), join);
        m_enter[0] = join;
        m_y += 40;
        if (!g->netStatus().isEmpty()) m_y += text(g->netStatus(), kPad, kInner, 12, kBad);
    }
}
