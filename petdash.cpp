#include "petdash.h"
#include "backend.h"
#include "deskpet.h"
#include "petgame.h"
#include "appupdater.h"

#define NOMINMAX
#include <windows.h>
#include <QApplication>
#include <QKeyEvent>
#include <QElapsedTimer>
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
#include <QRegularExpression>
#include <QScreen>
#include <QWheelEvent>
#include <algorithm>

namespace {
// 配色跟著寵物走：popup() 時依牠身體的主色重算
QColor kPaper("#fffcf5"), kInk("#2f2a22"), kMuted("#857762"), kAccent("#9a6b3f"), kSoft("#f3e9d6"),
    kTrack("#eadfcb"), kOk("#5d7a46"), kBad("#b3472f"), kLine("#e2d4b8"), kCard("#f8f1e2"), kCardSel("#ecdcc0");
int kW = 340, kPad = 14, kInner = kW - 2 * kPad;          // 依樣式（寵物身體／簡約卡片）在 applyStyle() 重算
constexpr int kMaxH = 560;

void applyTheme(const QColor &body) {
    const QColor hsl = body.toHsl();
    const bool gray = hsl.hslSaturationF() < 0.12 || hsl.hslHueF() < 0;     // 白、灰、黑的寵物：用暖棕色
    const double hue = gray ? 0.085 : hsl.hslHueF();
    const double sat = gray ? 0.45 : qBound(0.30, hsl.hslSaturationF(), 0.70);
    const double l = gray ? 0.38 : qBound(0.30, hsl.lightnessF(), 0.42);
    const double ss = qMin(sat, 0.50);
    kAccent = QColor::fromHslF(hue, sat, l);
    kSoft = QColor::fromHslF(hue, ss, 0.91);
    kTrack = QColor::fromHslF(hue, ss * 0.9, 0.86);
    kLine = QColor::fromHslF(hue, ss * 0.8, 0.84);
    kCard = QColor::fromHslF(hue, ss * 0.8, 0.955);
    kCardSel = QColor::fromHslF(hue, ss, 0.88);
    kPaper = QColor::fromHslF(hue, ss * 0.5, 0.986);
    kMuted = QColor::fromHslF(hue, qMin(0.18, sat), 0.45);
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
// 精靈切成三段：頭（含眼睛）、一條可以拉長的身體列、腳。頭和腳照像素放大，身體列往下拉，肚子就長出來了。
struct ShellGeo { int head, foot; };
ShellGeo shellGeo(const DeskPet::PetBody &b) {
    const int R = b.img.height(), foot = 3;
    return { qBound(2, b.eyeRow + 3, R - foot - 1), foot };
}

// 眼睛那兩列拉得比較高，圓圓的眼睛才看得出來（em 是倍率，寵物原本的大小時是 1）
int headPxOf(const DeskPet::PetBody &b, double hs, double em) { return qRound(shellGeo(b).head * hs + 2 * hs * (em - 1)); }

void drawShell(QPainter &p, const DeskPet::PetBody &b, const QRectF &r, double hs, double em) {
    if (b.img.isNull()) return;
    const ShellGeo g = shellGeo(b);
    const int R = b.img.height(), W = b.img.width();
    const int x0 = qRound(r.left()), x1 = qRound(r.right());
    const int y0 = qRound(r.top()), y3 = qRound(r.bottom());
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.setRenderHint(QPainter::Antialiasing, false);
    double y = r.top();
    int py = y0;
    for (int row = 0; row < g.head; ++row) {
        y += hs * ((row == b.eyeRow || row == b.eyeRow + 1) ? em : 1.0);
        const int ny = qMin(y3, qRound(y));
        if (ny > py) p.drawImage(QRect(x0, py, x1 - x0, ny - py), b.img, QRect(0, row, W, 1));
        py = ny;
    }
    const int y2 = qMax(py, qRound(r.bottom() - g.foot * hs));
    if (y2 > py) p.drawImage(QRect(x0, py, x1 - x0, y2 - py), b.img, QRect(0, g.head, W, 1));
    p.drawImage(QRect(x0, y2, x1 - x0, y3 - y2), b.img, QRect(0, R - g.foot, W, g.foot));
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
        const double prog = qMin(1.0, m_clock.elapsed() / double(m_ms));
        const double te = prog < 0.5 ? 2 * prog * prog : 1 - std::pow(-2 * prog + 2, 2) / 2;
        m_draw(p, m_opening ? te : 1 - te);
    }

private:
    void finish(bool callDone = true) {
        const bool was = m_timer.isActive();
        m_timer.stop();
        auto done = std::move(m_done);
        m_done = nullptr;
        if (callDone && was && done) done();                       // 先交棒（顯示真正的面板），再收掉動畫層，避免閃一格空白
        hide();
        m_draw = nullptr;
    }
    QTimer m_timer;
    QElapsedTimer m_clock;
    Draw m_draw;
    bool m_opening = true;
    int m_ms = 420;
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

GenieOverlay::Draw growDraw(const DeskPet::PetBody &body, const QPixmap &content, const QRectF &r0, const QRectF &r1, double hs0, double hs1, double em1) {
    return [body, content, r0, r1, hs0, hs1, em1](QPainter &p, double t) {
        auto mix = [t](double a, double b) { return a + (b - a) * t; };
        const QRectF r(QPointF(mix(r0.left(), r1.left()), mix(r0.top(), r1.top())),
                       QPointF(mix(r0.right(), r1.right()), mix(r0.bottom(), r1.bottom())));
        drawShell(p, body, r, mix(hs0, hs1), mix(1.0, em1));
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
    QFont f(QStringLiteral("Microsoft JhengHei UI"));
    f.setPixelSize(13);
    setFont(f);
    m_genie = new GenieOverlay;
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
        const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) || (GetAsyncKeyState(VK_RBUTTON) & 0x8000);
        if (down && !m_wasDown && !m_drag && !geometry().contains(QCursor::pos())) hide();
        m_wasDown = down;
    });
    applyStyle();
}

// 面板開著時：點到面板外面（桌面、別的程式、應用程式視窗）就收起。不用 Qt::Popup，因為那樣拖不動、也點不到應用程式。
void PetDash::armOutside() {
    m_wasDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) || (GetAsyncKeyState(VK_RBUTTON) & 0x8000);
    m_outside.start(30);
    raise();
    activateWindow();
}

PetDash::~PetDash() { delete m_genie; }

void PetDash::restyleEdits() {
    const QString css = QStringLiteral(
        "QLineEdit{background:%1;color:#2f2a22;border:1px solid %2;border-radius:14px;padding:2px 10px;"
        "selection-background-color:%3;font-size:13px;}QLineEdit:focus{border:1px solid %3;}")
        .arg(kPaper.name(), kLine.name(), kAccent.name());
    for (QLineEdit *e : m_in) e->setStyleSheet(css);
}

int PetDash::topH() const {
    if (m_bodyStyle) return m_headPx + (m_page == Page::Home ? 50 : 40);
    return m_page == Page::Home ? 66 : 52;
}
int PetDash::botH() const { return m_bodyStyle ? m_footPx + 10 : 8; }
QRectF PetDash::paper() const { return QRectF(m_ix, m_headPx, width() - 2 * m_ix, height() - m_headPx - m_footPx + 4); }
bool PetDash::useAnim() const { return m_pet->setting("petDashAnim", true).toBool(); }

void PetDash::applyStyle() {
    m_bodyStyle = m_pet->setting("petDashStyle", "body").toString() != "card";
    const DeskPet::PetBody bd = m_pet->body(QStringLiteral("idle"), 0);
    if (bd.img.isNull()) m_bodyStyle = false;
    if (m_bodyStyle) {
        const ShellGeo g = shellGeo(bd);
        kW = 400;
        m_hs = 9;
        m_em = 1.7;
        m_headPx = headPxOf(bd, m_hs, m_em);
        m_footPx = int(g.foot * m_hs);
        m_ix = qRound(1.7 * kW / double(bd.img.width()));
        kPad = m_ix + 12;
    } else {
        kW = 340; kPad = 14; m_headPx = m_footPx = m_ix = 0;
    }
    kInner = kW - 2 * kPad;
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
    if (isVisible()) { go(page); return; }
    m_genie->stop();                                  // 還在收起的話，直接接手
    applyTheme(m_pet->bodyColor());
    restyleEdits();
    applyStyle();
    m_page = page;
    m_scroll = 0;
    m_confirmKey.clear();
    m_footerH = 0;
    for (auto &e : m_enter) e = nullptr;
    resize(kW, 300);
    for (int i = 0; i < 3; ++i) { follow(); relayout(); }
    follow();
    updateMood();
    m_tick.start(250);
    if (!useAnim()) {
        m_pet->setHeld(true);
        show();
        armOutside();
        update();
        return;
    }
    const QPixmap pm = snapshot();
    const QRect card = geometry();
    const QRect petRect = m_pet->geometry();
    const int ms = animMs();
    m_opening = true;
    m_pet->setHeld(true);                             // 寵物「變成」這個面板
    auto done = [this] { m_opening = false; show(); armOutside(); update(); };
    if (m_bodyStyle) {
        const DeskPet::PetBody bd = m_pet->body(m_act, 0);
        const double s = m_pet->spriteScale();
        const QRectF r0(petRect.x() + bd.crop.x() * s, petRect.y() + bd.crop.y() * s, bd.crop.width() * s, bd.crop.height() * s);
        m_genie->run(QRectF(r0).united(card).adjusted(-12, -12, 12, 12).toAlignedRect(), true, ms,
                     growDraw(bd, pm, r0, card, s, m_hs, m_em), done);
    } else {
        const QRect pet(petRect.center() - QPoint(48, 40), QSize(96, 80));
        m_genie->run(card.adjusted(-8, -8, 8, 8).united(pet), true, ms, genieDraw(pm, card, petRect.center()), done);
    }
}

void PetDash::go(Page page) {
    m_page = page;
    m_scroll = 0;
    m_confirmKey.clear();
    for (auto &e : m_enter) e = nullptr;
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
    if (!isVisible()) return;
    m_toast = text;
    m_toastTimer.start(4500);
    update();
}

void PetDash::hideEvent(QHideEvent *) {
    m_tick.stop();
    m_outside.stop();
    m_drag = false;
    m_confirmKey.clear();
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
                     growDraw(bd, pm, r0, card, s, m_hs, m_em), done);
    } else {
        const QRect pet(petRect.center() - QPoint(48, 40), QSize(96, 80));
        m_genie->run(card.adjusted(-8, -8, 8, 8).united(pet), false, animMs(), genieDraw(pm, card, petRect.center()), done);
    }
}

bool PetDash::confirm(const QString &key) {
    if (m_confirmKey == key) { m_confirmKey.clear(); return true; }
    m_confirmKey = key;
    return false;
}

// 卡片站在寵物原本的位置：底邊對齊寵物的腳，水平置中
void PetDash::follow() {
    const QRect pr = m_pet->geometry();
    QScreen *s = QApplication::screenAt(pr.center());
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    const int x = qBound(a.left() + 4, pr.center().x() - width() / 2, a.right() - width() - 4);
    const int y = qBound(a.top() + 2, pr.bottom() - height() + 1, a.bottom() - height() - 2);
    move(x, y);
}

void PetDash::relayout() {
    QScreen *s = QApplication::screenAt(m_pet->geometry().center());
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    const int maxH = qMin(kMaxH, a.height() - 24);
    m_content = run(nullptr);
    const int fixedH = topH() + botH() + m_footerH;
    const int bodyH = qMin(m_content + 6, qMax(160, maxH - fixedH));
    m_scroll = qBound(0, m_scroll, qMax(0, m_content + 6 - bodyH));
    const int h = fixedH + bodyH;
    if (h != height()) { resize(kW, h); follow(); }
}

void PetDash::mousePressEvent(QMouseEvent *e) {
    const QPoint pt = e->position().toPoint();
    for (int i = m_hits.size() - 1; i >= 0; --i) {
        const Hit h = m_hits.at(i);
        if (h.r.contains(pt) && (h.clip.isNull() || h.clip.contains(pt))) {
            h.fn();
            if (isVisible()) { relayout(); update(); }
            return;
        }
    }
    if (e->button() == Qt::LeftButton) {
        m_drag = true;
        m_dragOff = e->globalPosition().toPoint() - frameGeometry().topLeft();
        setCursor(Qt::SizeAllCursor);
    }
}

// 沒點到按鈕的地方都能拖：面板跟著走，寵物的位置也一起更新，收起時就縮回現在這個位置
void PetDash::mouseMoveEvent(QMouseEvent *e) {
    if (!m_drag) return;
    const QPoint g = e->globalPosition().toPoint();
    QScreen *s = QApplication::screenAt(g);
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    const QPoint tl(qBound(a.left(), g.x() - m_dragOff.x(), a.right() + 1 - width()),
                    qBound(a.top(), g.y() - m_dragOff.y(), a.bottom() + 1 - height()));
    move(tl);
    m_pet->m_pos = QPointF(tl.x() + width() / 2 - m_pet->width() / 2, tl.y() + height() - m_pet->height() - 1);
    m_pet->move(m_pet->m_pos.toPoint());
}

void PetDash::mouseReleaseEvent(QMouseEvent *) {
    if (m_drag) { m_drag = false; unsetCursor(); }
}

void PetDash::keyPressEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Escape) hide(); else QWidget::keyPressEvent(e);
}

void PetDash::wheelEvent(QWheelEvent *e) {
    const int bodyH = m_bodyBottom - m_bodyTop;
    m_scroll = qBound(0, m_scroll - e->angleDelta().y() / 2, qMax(0, m_content + 6 - bodyH));
    update();
}

void PetDash::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_bodyStyle) {
        if (!m_snap) drawShell(p, m_pet->body(m_act, 0), QRectF(0, 0, width(), height()), m_hs, m_em);
        p.setPen(Qt::NoPen);
        p.setBrush(kPaper);
        p.drawRoundedRect(paper(), 16, 16);
    } else {
        QPainterPath path;
        path.addRoundedRect(QRectF(1, 1, width() - 2, height() - 2), 20, 20);
        p.setPen(Qt::NoPen);
        p.setBrush(kPaper);
        p.drawPath(path);
        QPainterPath band;                                      // 標題帶：寵物主色的淡色
        band.addRect(QRectF(0, 0, width(), topH()));
        p.setBrush(kSoft);
        p.drawPath(path.intersected(band));
        p.setPen(QPen(kAccent, 2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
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
        p.setBrush(QColor(154, 107, 63, 90));
        p.drawRoundedRect(QRect(width() - (m_bodyStyle ? m_ix + 3 : 7), ty, 3, th), 1.5, 1.5);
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

void PetDash::button(const QRect &r, const QString &t, std::function<void()> fn, bool primary, const QColor &ink) {
    if (!m_p) return;
    m_p->setPen(Qt::NoPen);
    m_p->setBrush(primary ? kAccent : kSoft);
    const QRect rr = r.translated(0, m_off);
    m_p->drawRoundedRect(rr, rr.height() / 2.0, rr.height() / 2.0);
    const QFont f = fnt(12, primary);
    m_p->setFont(f);
    m_p->setPen(primary ? QColor("#fffcf5") : (ink.isValid() ? ink : kInk));
    m_p->drawText(rr, Qt::AlignCenter, QFontMetrics(f).elidedText(t, Qt::ElideRight, rr.width() - 8));
    tap(r, std::move(fn));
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
    button(QRect(vx, m_y, 26, h), QStringLiteral("‹"), std::move(dec));
    button(QRect(kPad + kInner - 26, m_y, 26, h), QStringLiteral("›"), std::move(inc));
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
        { int(Page::Help), QStringLiteral("說明") }, { int(Page::Games), QStringLiteral("小遊戲") } };
    const Page back = m_page == Page::AddAccount ? Page::Accounts : Page::Home;
    const QString date = QLocale(QLocale::Chinese).toString(now.date(), QStringLiteral("M月d日 dddd"));

    if (m_bodyStyle) {                                          // 眼睛在外殼上，標題放在肚子最上面
        m_y = m_headPx + 8;
        if (m_page == Page::Home) {
            text(m_pet->m_name, kPad, kInner - 60, 16, kInk, true);
            text(now.toString(QStringLiteral("HH:mm")), kPad, kInner, 14, kMuted, false, Qt::AlignRight);
            m_y += 22;
            line(sub.join(QStringLiteral(" · ")) + QStringLiteral(" · ") + date, kPad, kInner, 11, kMuted);
        } else {
            button(QRect(kPad, m_y, 30, 28), QStringLiteral("‹"), [this, back] { go(back); });
            if (m_p) { m_p->setFont(fnt(16, true)); m_p->setPen(kInk); m_p->drawText(QRect(kPad + 40, m_y, kInner - 40, 28), Qt::AlignVCenter, titles.value(int(m_page))); }
        }
    } else {                                                    // 簡約卡片：標題帶放寵物肖像
        const QImage face = m_pet->portrait(m_act, int(QDateTime::currentMSecsSinceEpoch() / 400));
        auto drawFace = [&](const QRect &r) { if (m_p && !face.isNull()) m_p->drawImage(r, face); };
        if (m_page == Page::Home) {
            drawFace(QRect(kPad, 9, 60, 48));
            m_y = 12;
            text(m_pet->m_name, kPad + 70, kInner - 130, 16, kInk, true);
            text(now.toString(QStringLiteral("HH:mm")), kPad, kInner, 14, kMuted, false, Qt::AlignRight);
            m_y += 22;
            line(sub.join(QStringLiteral(" · ")), kPad + 70, kInner - 70, 11, kMuted);
            m_y += 15;
            line(date, kPad + 70, kInner - 70, 11, kMuted);
        } else {
            m_y = 12;
            button(QRect(kPad, m_y, 30, 28), QStringLiteral("‹"), [this, back] { go(back); });
            if (m_p) { m_p->setFont(fnt(16, true)); m_p->setPen(kInk); m_p->drawText(QRect(kPad + 40, m_y, kInner - 90, 28), Qt::AlignVCenter, titles.value(int(m_page))); }
            drawFace(QRect(kW - kPad - 44, 10, 44, 35));
        }
    }

    // 內容（可捲動）
    m_off = m_bodyTop - m_scroll;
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
        }
    }
    if (!m_footerSeen) m_bodyEnd = m_y;
    if (p) p->setClipping(false);
    return m_bodyEnd;
}

// ───────────────────────── 首頁 ─────────────────────────
void PetDash::pageHome() {
    const QDateTime now = QDateTime::currentDateTime();
    updateBlock(false);
    // 現在該處理的事（時數進度另有區塊，不重複放）
    const bool has = m_hasNote;
    const QString note = m_note;
    const int notePage = m_notePage;
    {
        const QString t = has ? note : QStringLiteral("目前沒有要處理的事，繼續保持。");
        const int th = QFontMetrics(fnt(13)).boundingRect(QRect(0, 0, kInner - 20, 4000), Qt::TextWordWrap, t).height();
        const QRect box(kPad, m_y, kInner, th + 18);
        if (m_p) { m_p->setPen(Qt::NoPen); m_p->setBrush(has ? kSoft : QColor("#eef2e6")); m_p->drawRoundedRect(box.translated(0, m_off), 10, 10); }
        const int sy = m_y;
        m_y += 9;
        text(t, kPad + 10, kInner - 20, 13, kInk);
        m_y = sy + box.height();
        if (has && notePage >= 0) tap(box, [this, notePage] { go(fromAppPage(notePage)); });
    }

    // 本月時數
    rule();
    const QDate today = now.date();
    const QString month = today.toString(QStringLiteral("yyyy-MM"));
    const int threshold = m_pet->setting("reportThreshold", 720).toInt();
    bool haveMonth = false;
    int minutes = 0;
    for (const QVariant &v : b->reports())
        if (v.toMap().value("month").toString() == month) { haveMonth = true; minutes = int(v.toMap().value("platform").toDouble()); }
    const QDateTime updated = QDateTime::fromString(b->reportUpdated(), Qt::ISODate);
    label(QStringLiteral("本月學習時數"), updated.isValid() ? QStringLiteral("資料 %1").arg(updated.toString("M/d HH:mm")) : QString());
    const int secTop = m_y - 20;
    if (haveMonth && threshold > 0) {
        const bool done = minutes >= threshold;
        m_y += text(QStringLiteral("%1 / %2").arg(hm(minutes), hm(threshold)), kPad, kInner, 14, kInk, true) + 4;
        bar(QRect(kPad, m_y, kInner, 8), double(minutes) / threshold, done ? kOk : kAccent);
        m_y += 14;
        const int days = today.daysInMonth() - today.day() + 1, need = threshold - minutes;
        m_y += text(done ? QStringLiteral("門檻達成了，辛苦了。")
                         : QStringLiteral("還差 %1 · 剩 %2 天 · 每天約 %3 分").arg(hm(need)).arg(days).arg((need + days - 1) / days),
                    kPad, kInner, 12, done ? kOk : kMuted);
    } else {
        m_y += text(haveMonth ? QStringLiteral("沒有設定時數門檻。") : QStringLiteral("還沒有本月資料。"), kPad, kInner, 13, kInk) + 6;
        button(QRect(kPad, m_y, 96, 26), QStringLiteral("更新報表"), [this] { b->refreshReports(); }, true);
        m_y += 26;
    }
    tap(QRect(kPad, secTop, kInner, m_y - secTop), [this] { go(Page::Reports); });

    // 帳號
    rule();
    const QVariantList accounts = b->accounts();
    int sel = b->selected(), expired = 0;
    for (const QVariant &a : accounts) if (a.toMap().value("cookie").toString() == "expired") ++expired;
    label(QStringLiteral("帳號"), accounts.isEmpty() ? QString()
              : QStringLiteral("共 %1 個%2").arg(accounts.size()).arg(expired ? QStringLiteral("，%1 個過期").arg(expired) : QString()),
          expired ? kBad : kMuted);
    if (accounts.isEmpty()) {
        m_y += text(QStringLiteral("還沒有帳號。"), kPad, kInner, 13, kInk) + 6;
        button(QRect(kPad, m_y, 96, 26), QStringLiteral("新增帳號"), [this] { go(Page::AddAccount); }, true);
        m_y += 26;
    } else {
        if (sel < 0 || sel >= accounts.size()) sel = 0;
        const QVariantMap a = accounts.at(sel).toMap();
        const QString st = a.value("cookie").toString();
        const QColor sc = st == "valid" ? kOk : st == "expired" ? kBad : kMuted;
        const QString cp = st == "valid" ? QStringLiteral("登入有效") : st == "expired" ? QStringLiteral("已過期") : QStringLiteral("未檢查");
        const int n = accounts.size();
        button(QRect(kPad, m_y, 26, 26), QStringLiteral("‹"), [this, sel, n] { b->select((sel + n - 1) % n); });
        button(QRect(kPad + kInner - 26, m_y, 26, 26), QStringLiteral("›"), [this, sel, n] { b->select((sel + 1) % n); });
        const int nameW = kInner - 64;
        const QString nm = QFontMetrics(fnt(14, true)).elidedText(a.value("name").toString(), Qt::ElideRight, nameW - 76);
        if (m_p) { m_p->setFont(fnt(14, true)); m_p->setPen(kInk); m_p->drawText(QRect(kPad + 32, m_y + m_off, nameW, 26), Qt::AlignVCenter, nm); }
        chip(kPad + 32 + QFontMetrics(fnt(14, true)).horizontalAdvance(nm) + 8, m_y + 5, cp, sc);
        tap(QRect(kPad + 32, m_y, nameW, 26), [this] { go(Page::Accounts); });
        m_y += 32;
        if (st != "valid") {
            button(QRect(kPad, m_y, kInner, 26), QStringLiteral("重新登入這個帳號（背景）"), [this] { b->loginSelected(QStringLiteral("headless")); });
            m_y += 28;
        }
    }

    // 進行中的工作
    QVariantList active;
    for (const QVariant &v : b->sessions()) if (v.toMap().value("status").toString() == "active") active << v;
    rule();
    label(QStringLiteral("進行中的工作"));
    if (active.isEmpty()) m_y += text(QStringLiteral("目前沒有。"), kPad, kInner, 13, kMuted);
    for (int i = 0; i < active.size() && i < 3; ++i) {
        const QVariantMap s = active.at(i).toMap();
        const QDateTime st = QDateTime::fromString(s.value("startedAt").toString(), Qt::ISODate);
        const QString since = st.isValid() ? QStringLiteral(" · %1 分").arg(st.secsTo(now) / 60) : QString();
        line(QStringLiteral("● ") + s.value("label").toString() + since, kPad, kInner - 58, 13, kInk);
        button(QRect(kPad + kInner - 50, m_y - 2, 50, 24), QStringLiteral("停止"), [this, id = s.value("id")] { b->stopSession(id); });
        m_y += 28;
    }
    if (active.size() > 3) { m_y += 2; m_y += text(QStringLiteral("還有 %1 個，到「工作紀錄」看。").arg(active.size() - 3), kPad, kInner, 12, kMuted); }

    // 專注鐘
    rule();
    label(QStringLiteral("專注鐘"));
    if (m_pet->m_focusUntil.isValid()) {
        const int sec = int(qMax<qint64>(0, now.secsTo(m_pet->m_focusUntil)));
        text(QStringLiteral("%1:%2").arg(sec / 60, 2, 10, QChar('0')).arg(sec % 60, 2, 10, QChar('0')), kPad, 120, 20, kAccent, true);
        button(QRect(kPad + kInner - 70, m_y, 70, 28), QStringLiteral("停止"), [this] { m_pet->startFocus(0); });
        m_y += 32;
    } else {
        const int bw = (kInner - 16) / 3;
        int i = 0;
        for (int m : { 15, 25, 50 })
            button(QRect(kPad + i++ * (bw + 8), m_y, bw, 28), QStringLiteral("%1 分鐘").arg(m), [this, m] { m_pet->startFocus(m); });
        m_y += 30;
    }

    // 功能入口
    rule();
    const struct { const char *name; Page page; } grid[] = {
        { "報表", Page::Reports }, { "帳號", Page::Accounts }, { "課程", Page::Courses }, { "紀錄", Page::Work },
        { "指令", Page::Quick }, { "終端機", Page::Terminal }, { "設定", Page::Settings }, { "說明", Page::Help } };
    const int bw = (kInner - 18) / 4;
    for (int i = 0; i < 8; ++i) {
        const Page pg = grid[i].page;
        button(QRect(kPad + (i % 4) * (bw + 6), m_y + (i / 4) * 34, bw, 28), QString::fromUtf8(grid[i].name), [this, pg] { go(pg); });
    }
    m_y += 70;
    button(QRect(kPad, m_y, kInner, 28), QStringLiteral("小遊戲　投籃・足球・羽球・多人連線"), [this] { go(Page::Games); });
    m_y += 36;
    const bool muted = m_pet->m_muteUntil > now;
    const int hw = (kInner - 8) / 2;
    button(QRect(kPad, m_y, hw, 30), muted ? QStringLiteral("解除勿擾") : QStringLiteral("勿擾 1 小時"), [this, muted] {
        m_pet->m_muteUntil = muted ? QDateTime() : QDateTime::currentDateTime().addSecs(3600);
    });
    button(QRect(kPad + hw + 8, m_y, hw, 30), QStringLiteral("開啟應用程式"), [this] { openApp(); }, true);
    m_y += 38;
}

// ───────────────────────── 報表 ─────────────────────────
void PetDash::pageReports() {
    const QVariantList accounts = b->accounts();
    int sel = b->selected();
    if (!accounts.isEmpty()) {
        if (sel < 0 || sel >= accounts.size()) sel = 0;
        const int n = accounts.size();
        button(QRect(kPad, m_y, 26, 26), QStringLiteral("‹"), [this, sel, n] { b->select((sel + n - 1) % n); });
        button(QRect(kPad + kInner - 26, m_y, 26, 26), QStringLiteral("›"), [this, sel, n] { b->select((sel + 1) % n); });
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
        text(month + (month == thisMonth ? QStringLiteral("（本月）") : QString()), kPad, kInner, 13, kInk, true);
        text(r.value("platformText").toString().isEmpty() ? hmsText(plat) : r.value("platformText").toString(), kPad, kInner, 13, kInk, true, Qt::AlignRight);
        m_y += 21;
        bar(QRect(kPad, m_y, kInner, 8), plat / maxv, ok ? kOk : kAccent, threshold > 0 ? threshold / maxv : -1, vid / maxv);
        m_y += 15;
        text(QStringLiteral("影片 %1 · 練習 %2").arg(r.value("videoText").toString().isEmpty() ? hmsText(vid) : r.value("videoText").toString(), r.value("practiceText").toString().isEmpty() ? hmsText(r.value("practice").toDouble()) : r.value("practiceText").toString()), kPad, kInner - 60, 11, kMuted);
        text(threshold <= 0 ? QString() : ok ? QStringLiteral("達標") : (month == thisMonth ? QStringLiteral("進行中") : QStringLiteral("未達標")), kPad, kInner, 11,
             ok ? kOk : (month == thisMonth ? kMuted : kBad), true, Qt::AlignRight);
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
            m_p->drawRoundedRect(QRect(kPad - 4, m_y + m_off, kInner + 8, 78), 12, 12);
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
        if (m_p) { m_p->setPen(Qt::NoPen); m_p->setBrush(kCard); m_p->drawRoundedRect(QRect(kPad - 4, m_y + m_off, kInner + 8, 52), 12, 12); }
        const int sy = m_y;
        m_y += 6;
        line((open ? QStringLiteral("▾ ") : QStringLiteral("▸ ")) + cat + QStringLiteral("　%1 個").arg(idx.size()), kPad + 2, kInner, 13, kInk, true);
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
            line(opens ? QStringLiteral("開過 %1 次 · %2").arg(opens).arg(c.value("opened").toString()) : QStringLiteral("尚未開啟"), kPad + 8, kInner - 96, 11, kMuted);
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
        line(QStringLiteral("%1 · 已 %2 分 · %3 筆事件").arg(s.value("mode").toString() == "headed" ? "有頭" : "背景").arg(st.isValid() ? st.secsTo(now) / 60 : 0).arg(s.value("events_n").toInt()), kPad + 12, kInner - 20, 11, kMuted);
        m_y += 18;
    }
    rule();
    label(QStringLiteral("歷史紀錄"), QStringLiteral("共 %1 筆 · %2").arg(past.size()).arg(b->networkSize()));
    if (past.isEmpty()) m_y += text(b->settings().value("networkMode", "keep").toString() != "disabled" ? QStringLiteral("還沒有紀錄。") : QStringLiteral("網路紀錄已關閉（到設定打開）。"), kPad, kInner, 13, kMuted);
    for (int i = 0; i < past.size() && i < 40; ++i) {
        const QVariantMap s = past.at(i).toMap();
        const QString st = s.value("status").toString();
        const QColor sc = st == "completed" ? kOk : st == "failed" ? kBad : kMuted;
        line(s.value("label").toString(), kPad, kInner - 70, 13, kInk, true);
        chip(kPad + kInner - 56, m_y + 1, statusText(st), sc);
        m_y += 18;
        line(QStringLiteral("%1 · %2 筆 · %3").arg(s.value("time").toString()).arg(s.value("events_n").toInt()).arg(s.value("size").toString()), kPad, kInner - 120, 11, kMuted);
        const QString key = QStringLiteral("rm-s-%1").arg(s.value("id").toString());
        button(QRect(kPad + kInner - 112, m_y - 3, 54, 22), QStringLiteral("匯出"), [this, id = s.value("id")] { b->exportSession(id); });
        button(QRect(kPad + kInner - 54, m_y - 3, 54, 22), m_confirmKey == key ? QStringLiteral("確定？") : QStringLiteral("刪除"),
               [this, id = s.value("id"), key] { if (confirm(key)) b->deleteSession(id); }, false, kBad);
        m_y += 26;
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
        { "工作紀錄", Page::Work }, { "迷你終端機", Page::Terminal }, { "設定", Page::Settings }, { "說明", Page::Help }, { "新增帳號", Page::AddAccount }, { "小遊戲", Page::Games } };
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
        if (m_p && i == 0 && !q.isEmpty()) { m_p->setPen(Qt::NoPen); m_p->setBrush(kSoft); m_p->drawRoundedRect(QRect(kPad - 4, m_y + m_off, kInner + 8, 38), 10, 10); }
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
        m_p->drawRoundedRect(QRect(kPad, m_y + m_off, kInner, h), 10, 10);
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
    updateBlock(true);
    label(QStringLiteral("一般"));
    toggleRow(QStringLiteral("深色模式"), b->property("dark").toBool(), [this] {
        b->setScheme(b->property("seed"), b->property("variant"), !b->property("dark").toBool(), b->property("contrast"));
    });
    const int th = m_pet->setting("reportThreshold", 720).toInt();
    stepRow(QStringLiteral("每月時數門檻"), hm(th), [this, th] { b->updateSetting("reportThreshold", qMax(60, th - 60)); },
            [this, th] { b->updateSetting("reportThreshold", th + 60); });
    segRow(QStringLiteral("預設登入方式"), { QStringLiteral("背景"), QStringLiteral("有頭") }, set.value("defaultLoginMode", "headless").toString() == "headed" ? 1 : 0,
           [this](int i) { b->updateSetting("defaultLoginMode", i ? "headed" : "headless"); });
    const QString nm = set.value("networkMode", "keep").toString();
    segRow(QStringLiteral("網路紀錄"), { QStringLiteral("保留"), QStringLiteral("到期"), QStringLiteral("不記") }, nm == "disabled" ? 2 : nm == "expire" ? 1 : 0,
           [this](int i) { b->updateSetting("networkMode", i == 2 ? "disabled" : i == 1 ? "expire" : "keep"); });
    toggleRow(QStringLiteral("關閉視窗時收到系統匣"), set.value("closeToTray", true).toBool(), [this, set] { b->updateSetting("closeToTray", !set.value("closeToTray", true).toBool()); });
    toggleRow(QStringLiteral("開機時自動啟動"), m_pet->autostart(), [this] { m_pet->setAutostart(!m_pet->autostart()); });

    rule();
    label(QStringLiteral("寵物"));
    toggleRow(QStringLiteral("顯示寵物"), m_pet->setting("petEnabled", true).toBool(), [this] { m_pet->setSetting("petEnabled", !m_pet->setting("petEnabled", true).toBool()); });
    toggleRow(QStringLiteral("寵物提醒"), m_pet->setting("petReminders", true).toBool(), [this] { m_pet->setSetting("petReminders", !m_pet->setting("petReminders", true).toBool()); });
    segRow(QStringLiteral("面板樣式"), { QStringLiteral("身體"), QStringLiteral("卡片") },
           m_pet->setting("petDashStyle", "body").toString() == "card" ? 1 : 0,
           [this](int i) { m_pet->setSetting("petDashStyle", i == 1 ? "card" : "body"); applyStyle(); relayout(); follow(); update(); });
    toggleRow(QStringLiteral("展開與收起動畫"), useAnim(), [this] { m_pet->setSetting("petDashAnim", !useAnim()); });
    const QString size = m_pet->setting("petSize", "medium").toString();
    segRow(QStringLiteral("大小"), { QStringLiteral("小"), QStringLiteral("中"), QStringLiteral("大") }, size == "small" ? 0 : size == "large" ? 2 : 1,
           [this](int i) { m_pet->setSetting("petSize", i == 0 ? "small" : i == 2 ? "large" : "medium"); });
    const QJsonObject species = m_pet->m_sprites.value("species").toObject();
    QStringList keys;
    for (const auto &v : m_pet->m_sprites.value("order").toArray()) keys << v.toString();
    if (!keys.isEmpty()) {
        const int si = qMax(0, int(keys.indexOf(m_pet->m_species)));
        stepRow(QStringLiteral("品種"), species.value(keys.at(si)).toObject().value("label").toString(),
                [this, keys, si] { m_pet->setSetting("petSpecies", keys.at((si + keys.size() - 1) % keys.size())); },
                [this, keys, si] { m_pet->setSetting("petSpecies", keys.at((si + 1) % keys.size())); });
    }
    if (species.value(m_pet->m_species).toObject().value("tintable").toBool()) {
        QStringList ids, names;
        for (const auto &v : m_pet->m_sprites.value("tints").toArray()) { ids << v.toArray().at(0).toString(); names << v.toArray().at(1).toString(); }
        if (!ids.isEmpty()) {
            const int ci = qMax(0, int(ids.indexOf(m_pet->m_color)));
            stepRow(QStringLiteral("毛色"), names.at(ci),
                    [this, ids, ci] { m_pet->setSetting("petColor", ids.at((ci + ids.size() - 1) % ids.size())); },
                    [this, ids, ci] { m_pet->setSetting("petColor", ids.at((ci + 1) % ids.size())); });
        }
    }

    rule();
    label(QStringLiteral("資料"), QStringLiteral("快取 %1").arg(b->cacheSize()));
    const int bw = (kInner - 6) / 2;
    button(QRect(kPad, m_y, bw, 28), QStringLiteral("清除快取"), [this] { b->clearCache(); });
    button(QRect(kPad + bw + 6, m_y, bw, 28), QStringLiteral("開啟資料夾"), [this] { b->openFolder(QVariant()); });
    m_y += 34;
    button(QRect(kPad, m_y, bw, 28), QStringLiteral("匯出全部資料"), [this] { b->exportData(); });
    button(QRect(kPad + bw + 6, m_y, bw, 28), QStringLiteral("備份設定"), [this] { b->backupSettings(); });
    m_y += 36;
    m_y += text(QStringLiteral("外觀主題、字型等進階設定在應用程式裡。"), kPad, kInner, 11, kMuted);
}

// ───────────────────────── 說明 ─────────────────────────
void PetDash::pageHelp() {
    const struct { const char *h, *t; } tips[] = {
        { "跟寵物互動", "按住可以抓起來，甩出去會飛；點一下彈出這個儀表板；按右鍵有完整選單。" },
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
    m_y += text(QStringLiteral("最佳　投籃 %1 · 足球 %2 · 羽球 %3").arg(g->best(PetGame::Sport::Basket)).arg(g->best(PetGame::Sport::Soccer)).arg(g->best(PetGame::Sport::Badminton)), kPad, kInner, 12, kMuted);
    m_y += 4;
    rule();
    if (g->active()) {
        m_y += text(QStringLiteral("%1 進行中　剩 %2 秒　分數 %3").arg(PetGame::sportName(g->sport())).arg(g->remaining()).arg(g->score()), kPad, kInner, 13, kInk, true);
        m_y += 4;
        button(QRect(kPad, m_y, kInner, 30), QStringLiteral("結束這一局"), [g] { g->stop(); });
        m_y += 38;
    } else {
        m_y += text(QStringLiteral("單人 60 秒。把寵物抓起來，快速拖一下再放開，把牠甩出去：投籃進框 +2（遠投 +3）、足球進球門 +1、羽球過網 +1（來回連擊加分）。"), kPad, kInner, 12, kMuted);
        m_y += 6;
        const int bw = (kInner - 12) / 3;
        int i = 0;
        for (auto s : { PetGame::Sport::Basket, PetGame::Sport::Soccer, PetGame::Sport::Badminton })
            button(QRect(kPad + i++ * (bw + 6), m_y, bw, 32), PetGame::sportName(s), [g, s] { g->start(s); }, true);
        m_y += 40;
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
        const int bw = (kInner - 12) / 3;
        int i = 0;
        for (auto s : { PetGame::Sport::Basket, PetGame::Sport::Soccer, PetGame::Sport::Badminton })
            button(QRect(kPad + i++ * (bw + 6), m_y, bw, 30), QStringLiteral("開賽 ") + PetGame::sportName(s), [g, s] { if (!g->active()) g->startMatch(s); }, true);
        m_y += 36;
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
        m_y += text(QStringLiteral("一人主持、其他人輸入主持人的位址加入，同一局比誰分數高。"), kPad, kInner, 12, kMuted);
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
