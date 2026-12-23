#include "shell.h"
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QScreen>
#include <QTimer>
#include <qpa/qplatformwindow_p.h>
#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

const QList<Shell::Version> &Shell::all() {
    static const QList<Version> list = {
        { "liquid", "qml/Main.qml", u"水滴", u"珍珠底、蜂蜜色液體與玻璃，全部圓角" },
        { "editorial", "qml/legacy/editorial/Main.qml", u"刊物", u"大標題、細線與方角，像一份報紙" },
        { "classic", "qml/legacy/classic/Main.qml", u"經典", u"左側導覽列與卡片，最早的樣子" },
    };
    return list;
}

QString Shell::fileOf(const QString &id) {
    for (const Version &v : all()) if (id == QLatin1String(v.id)) return QString::fromLatin1(v.file);
    return QString();
}

QString Shell::chosen(Backend *backend, const QStringList &args) {
    const int at = args.indexOf(QStringLiteral("--ui"));
    const QString asked = at >= 0 ? args.value(at + 1) : QString();
    if (!fileOf(asked).isEmpty()) {
        backend->updateSetting(QStringLiteral("uiVersion"), asked);
        return asked;
    }
    const QString saved = backend->settings().value(QStringLiteral("uiVersion")).toString();
    return fileOf(saved).isEmpty() ? QString::fromLatin1(all().first().id) : saved;
}

Shell::Shell(Backend *backend, const QString &rootDir, QObject *parent)
    : QObject(parent), m_backend(backend), m_root(rootDir) {}

Shell::~Shell() {
    if (m_hwnd && QCoreApplication::instance()) QCoreApplication::instance()->removeNativeEventFilter(this);
}

QVariantList Shell::versions() const {
    QVariantList out;
    for (const Version &v : all())
        if (QFileInfo::exists(QDir(m_root).filePath(QString::fromLatin1(v.file))))
            out << QVariantMap{ { "id", QString::fromLatin1(v.id) }, { "label", QString::fromUtf16(v.label) }, { "desc", QString::fromUtf16(v.desc) } };
    return out;
}

void Shell::switchUi(const QString &id) {
    if (fileOf(id).isEmpty() || id == m_ui) return;
    m_backend->updateSetting(QStringLiteral("uiVersion"), id);
    // 新的程式會等這一份完全結束才開始，否則會被當成「已經開著」而直接離開
    QProcess::startDetached(QCoreApplication::applicationFilePath(),
                            { QStringLiteral("--after"), QString::number(QCoreApplication::applicationPid()) });
    QTimer::singleShot(200, [] { QCoreApplication::exit(0); });
}

void Shell::addChrome(QQuickItem *item) { if (item) m_chrome << item; }

void Shell::setCaptionButtons(QQuickItem *min, QQuickItem *max, QQuickItem *close) {
    m_caps[0] = min; m_caps[1] = max; m_caps[2] = close;
}

QRectF Shell::workArea(QObject *window) const {
    const auto *w = qobject_cast<QQuickWindow *>(window);
    const QScreen *s = w && w->screen() ? w->screen() : QGuiApplication::primaryScreen();
    return s ? QRectF(s->availableGeometry()) : QRectF();
}

void Shell::setCap(int hover, int pressed) {
    if (hover == m_hover && pressed == m_pressed) return;
    m_hover = hover; m_pressed = pressed;
    emit capChanged();
}

static bool hit(const QQuickItem *item, const QPointF &scene) {
    return item && item->isVisible() && item->isEnabled() && item->contains(item->mapFromScene(scene));
}

int Shell::capAt(const QPointF &scene) const {
    for (int i = 0; i < 3; ++i) if (hit(m_caps[i], scene)) return i + 1;
    return 0;
}

bool Shell::onChrome(const QPointF &scene) const {
    for (const auto &item : m_chrome) if (hit(item, scene)) return true;
    return false;
}

#ifdef Q_OS_WIN
namespace {
int topFrame(HWND h, bool caption) {
    const UINT dpi = GetDpiForWindow(h);
    return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi)
         + (caption ? GetSystemMetricsForDpi(SM_CYCAPTION, dpi) : 0);
}

// 工作列設成自動隱藏時，最大化要留一條縫，滑鼠才碰得到螢幕邊緣把它叫出來
void leaveRoomForHiddenTaskbar(HWND h, RECT &r) {
    APPBARDATA bar{};
    bar.cbSize = sizeof(bar);
    if (!(SHAppBarMessage(ABM_GETSTATE, &bar) & ABS_AUTOHIDE)) return;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    auto barAt = [&mi](UINT edge) {
        APPBARDATA d{};
        d.cbSize = sizeof(d); d.uEdge = edge; d.rc = mi.rcMonitor;
        return SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &d) != 0;
    };
    if (barAt(ABE_BOTTOM)) r.bottom -= 2;
    else if (barAt(ABE_TOP)) r.top += 2;
    else if (barAt(ABE_LEFT)) r.left += 2;
    else if (barAt(ABE_RIGHT)) r.right -= 2;
}
}
#endif

void Shell::adopt(QObject *window, qreal strip) {
#ifdef Q_OS_WIN
    auto *w = qobject_cast<QQuickWindow *>(window);
    if (!w || m_hwnd) return;
    const HWND h = reinterpret_cast<HWND>(w->winId());
    auto *native = w->nativeInterface<QNativeInterface::Private::QWindowsWindow>();
    if (!h || !native) return;
    m_window = w;
    m_strip = strip;
    m_hwnd = h;
    QCoreApplication::instance()->installNativeEventFilter(this);
    native->setCustomMargins(QMargins(0, -topFrame(h, true), 0, 0));      // 讓 Qt 換算視窗大小時知道上面沒有標題列
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    emit framedChanged();
#else
    Q_UNUSED(window) Q_UNUSED(strip)
#endif
}

void Shell::tint(const QColor &border, bool dark) {
#ifdef Q_OS_WIN
    if (!m_hwnd) return;
    const HWND h = static_cast<HWND>(m_hwnd);
    const BOOL on = dark;
    const COLORREF c = RGB(border.red(), border.green(), border.blue());
    DwmSetWindowAttribute(h, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &on, sizeof(on));
    DwmSetWindowAttribute(h, 34 /* DWMWA_BORDER_COLOR，Windows 11 才有 */, &c, sizeof(c));
#else
    Q_UNUSED(border) Q_UNUSED(dark)
#endif
}

bool Shell::nativeEventFilter(const QByteArray &, void *message, qintptr *result) {
#ifdef Q_OS_WIN
    const MSG *m = static_cast<MSG *>(message);
    if (!m_hwnd || m->hwnd != m_hwnd || !m_window) return false;
    const HWND h = m->hwnd;
    // 從訊息佇列來的（滑鼠按下、放開）沒有附回傳欄位，直接寫會當掉
    auto answer = [result](LRESULT v) { if (result) *result = v; return true; };
    auto capOf = [](WPARAM code) { return code == HTMINBUTTON ? 1 : code == HTMAXBUTTON ? 2 : code == HTCLOSE ? 3 : 0; };

    switch (m->message) {
    case WM_NCCALCSIZE: {
        if (!m->wParam) return false;
        RECT &r = reinterpret_cast<NCCALCSIZE_PARAMS *>(m->lParam)->rgrc[0];
        const LONG top = r.top;
        const LRESULT def = DefWindowProcW(h, m->message, m->wParam, m->lParam);
        r.top = top;                                                      // 左、右、下維持系統邊框，只有上方整條交給 QML
        if (IsZoomed(h)) { r.top += topFrame(h, false); leaveRoomForHiddenTaskbar(h, r); }
        return answer(def);
    }
    case WM_NCHITTEST: {
        const LRESULT def = DefWindowProcW(h, m->message, m->wParam, m->lParam);
        if (def != HTCLIENT) return answer(def);
        POINT p{ GET_X_LPARAM(m->lParam), GET_Y_LPARAM(m->lParam) };
        RECT c;
        ScreenToClient(h, &p);
        GetClientRect(h, &c);
        const QPointF scene = QPointF(p.x, p.y) / m_window->devicePixelRatio();
        const int edge = IsZoomed(h) ? 0 : topFrame(h, false);
        if (p.y < edge * 3 / 4) return answer(p.x < edge * 2 ? HTTOPLEFT : p.x >= c.right - edge * 2 ? HTTOPRIGHT : HTTOP);
        if (const int cap = capAt(scene)) return answer(cap == 1 ? HTMINBUTTON : cap == 2 ? HTMAXBUTTON : HTCLOSE);    // HTMAXBUTTON 才會出現 Windows 11 的版面選單
        if (scene.y() < m_strip && !onChrome(scene)) return answer(HTCAPTION);
        return false;
    }
    case WM_NCMOUSEMOVE: {
        const int cap = capOf(m->wParam);
        const bool down = GetKeyState(VK_LBUTTON) & 0x8000;              // 這則訊息當時的按鍵狀態，不是現在的：程式忙的時候快速點一下才不會漏掉
        setCap(cap, down ? m_pressed : 0);
        if (cap) {
            TRACKMOUSEEVENT t{ sizeof(t), TME_LEAVE | TME_NONCLIENT, h, 0 };
            TrackMouseEvent(&t);
        }
        return false;
    }
    case WM_NCMOUSELEAVE:
    case WM_MOUSEMOVE:
        setCap(0, 0);
        return false;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (const int cap = capOf(m->wParam)) { setCap(cap, cap); return answer(0); }
        return false;
    case WM_NCLBUTTONUP:
        if (const int cap = capOf(m->wParam)) {
            const bool click = cap == m_pressed;
            setCap(0, 0);
            if (click && cap == 1) ShowWindow(h, SW_MINIMIZE);
            else if (click && cap == 2) ShowWindow(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE);
            else if (click) PostMessageW(h, WM_CLOSE, 0, 0);
            return answer(0);
        }
        return false;
    }
#else
    Q_UNUSED(message) Q_UNUSED(result)
#endif
    return false;
}
