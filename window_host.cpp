#include "window_host.h"
#include <QQuickWindow>
#include <QHash>
#include <QPointer>
#include <QThreadPool>
#include <QSGGeometryNode>
#include <QSGTexture>
#include <QSGTextureMaterial>
#include <QtMath>
#include <atomic>
#include <memory>
#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

struct WindowHost::Win {
#ifdef Q_OS_WIN
    HWND h = nullptr;
    LONG_PTR style = 0, ex = 0;
    RECT rect = {};
    HWND parent = nullptr;
    int id = 0;
    bool live = false;       // managed：真正的視窗正放在定位
    bool grabbing = false;
    // managed：對別的程式的視窗動手要等它回應（一次幾十毫秒），所以每個視窗有自己的背景佇列，照順序做，介面不用等
    QThreadPool *queue = nullptr;
    std::shared_ptr<std::atomic_int> pending = std::make_shared<std::atomic_int>(0);
    template <class F> void later(F f) {
        ++*pending;
        queue->start([f, n = pending] { f(); --*n; });
    }
    qreal rt = 0, rb = 0;
    QImage shot;
    RECT slot = {};          // 目前配到的格子（父視窗用戶區的裝置像素座標）
#endif
};

#ifdef Q_OS_WIN
namespace {
struct ProcInfo { DWORD ppid; QString exe; };

QHash<DWORD, ProcInfo> snapshotProcesses() {
    QHash<DWORD, ProcInfo> m;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return m;
    PROCESSENTRY32W e; e.dwSize = sizeof(e);
    if (Process32FirstW(s, &e)) do {
        m.insert(e.th32ProcessID, { e.th32ParentProcessID, QString::fromWCharArray(e.szExeFile).toLower() });
    } while (Process32NextW(s, &e));
    CloseHandle(s);
    return m;
}

// 是否為本程式的後代程序（只接管自己啟動的瀏覽器，不碰使用者自己開的）
bool isDescendant(DWORD pid, DWORD self, const QHash<DWORD, ProcInfo> &procs) {
    for (int depth = 0; depth < 24; ++depth) {
        auto it = procs.constFind(pid);
        if (it == procs.constEnd()) return false;
        pid = it->ppid;
        if (pid == self) return true;
    }
    return false;
}

QString titleOf(HWND h) {
    wchar_t buf[256] = {};
    GetWindowTextW(h, buf, 255);
    return QString::fromWCharArray(buf);
}

// Chromium 在內容的左、右、下畫 4 px 深色邊，要裁掉
int edge(HWND h) { return MulDiv(4, int(GetDpiForWindow(h)), 96); }
// 變成子視窗之後，外面還會再多一圈黑色的縮放邊框
int frameInset(HWND h) {
    const UINT dpi = GetDpiForWindow(h);
    return GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi) - 1 + edge(h);
}

QImage capture(HWND h) {
    RECT r;
    if (!IsWindow(h) || IsHungAppWindow(h) || !GetClientRect(h, &r)) return {};
    const int w = r.right, ht = r.bottom, in = edge(h);
    if (w <= 2 * in + 8 || ht <= in + 8) return {};
    QImage img(w, ht, QImage::Format_RGB32);
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi = {};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -ht, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
    void *bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(dc, bmp);
        ok = PrintWindow(h, dc, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */);
        GdiFlush();
        if (ok) memcpy(img.bits(), bits, size_t(w) * ht * 4);
        SelectObject(dc, old);
    }
    if (bmp) DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return ok ? img.copy(in, 0, w - 2 * in, ht - in) : QImage();
}

constexpr int kAway = -20000;

// 收起來：變成螢幕外的獨立視窗。留在本程式裡當子視窗的話，擷取到的是合成後的螢幕（會拍到疊在一起的別的東西）
// 但仍然「屬於」主視窗：不會跑到工作列或 Alt+Tab；主程式不在了也分得出來（見 rescue）
void own(HWND h, HWND owner) { SetWindowLongPtrW(h, GWLP_HWNDPARENT, LONG_PTR(owner)); }
void detach(HWND h, HWND owner) {
    const LONG_PTR st = GetWindowLongPtrW(h, GWL_STYLE);
    if (!(st & WS_CHILD)) return;
    SetWindowPos(h, nullptr, kAway, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetParent(h, nullptr);
    SetWindowLongPtrW(h, GWL_STYLE, (st & ~WS_CHILD) | WS_POPUP);
    own(h, owner);
}

WindowHost *g_host = nullptr;
void CALLBACK onShow(HWINEVENTHOOK, DWORD, HWND h, LONG obj, LONG, DWORD, DWORD) {
    if (!g_host || obj != OBJID_WINDOW || !h) return;
    wchar_t cls[32] = {};
    GetClassNameW(h, cls, 31);
    if (wcscmp(cls, L"Chrome_WidgetWin_1") == 0) QTimer::singleShot(0, g_host, &WindowHost::rescan);
}

// 放回桌面時的大小：Edge 會把嵌在裡面時的位置記成自己的，所以太小或跑到螢幕外的就改成置中的一般大小
RECT onDesktop(RECT r, HWND near_) {
    MONITORINFO mi = {}; mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(near_, MONITOR_DEFAULTTOPRIMARY), &mi)) return r;
    const RECT a = mi.rcWork;
    const int aw = a.right - a.left, ah = a.bottom - a.top;
    if (r.right - r.left < 700 || r.bottom - r.top < 480 || r.left < a.left - 8 || r.top < a.top || r.right > a.right + 8 || r.bottom > a.bottom + 8) {
        static int step = 0;                               // 一次彈出好幾個時錯開，才不會完全疊住
        const int w = qMin(aw - 80, qMax(900, aw * 4 / 5)), h = qMin(ah - 60, qMax(600, ah * 5 / 6)), k = 26 * (step++ % 4);
        r.left = a.left + (aw - w) / 2 - 39 + k; r.top = a.top + (ah - h) / 4 + k / 2;
        r.right = r.left + w; r.bottom = r.top + h;
    }
    return r;
}

// 上次當機時留在螢幕外的瀏覽器：放回桌面，不要變成看不見卻一直佔記憶體的孤兒
BOOL CALLBACK rescue(HWND h, LPARAM) {
    wchar_t cls[32] = {};
    RECT r;
    if (!GetClassNameW(h, cls, 31) || wcscmp(cls, L"Chrome_WidgetWin_1") != 0 || !GetWindowRect(h, &r)) return TRUE;
    const LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (r.left != kAway || !(ex & WS_EX_TOOLWINDOW) || GetWindow(h, GW_OWNER)) return TRUE;
    r = onDesktop(r, nullptr);
    SetWindowLongPtrW(h, GWL_STYLE, (GetWindowLongPtrW(h, GWL_STYLE) & ~WS_POPUP) | WS_OVERLAPPEDWINDOW);
    SetWindowLongPtrW(h, GWL_EXSTYLE, ex & ~WS_EX_TOOLWINDOW);
    SetWindowPos(h, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_ASYNCWINDOWPOS);
    return TRUE;
}

struct EnumCtx { QVector<HWND> found; };
BOOL CALLBACK enumProc(HWND h, LPARAM lp) {
    auto *c = reinterpret_cast<EnumCtx *>(lp);
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    if (GetWindow(h, GW_OWNER) || GetParent(h)) return TRUE;
    wchar_t cls[64] = {};
    GetClassNameW(h, cls, 63);
    if (wcscmp(cls, L"Chrome_WidgetWin_1") != 0) return TRUE;
    if (!(GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION)) return TRUE;
    RECT r; GetWindowRect(h, &r);
    if (r.right - r.left < 200 || r.bottom - r.top < 150) return TRUE;
    c->found.append(h);
    return TRUE;
}
}  // namespace
#endif

WindowHost::WindowHost(QQuickItem *parent) : QQuickItem(parent) {
    m_timer.setInterval(400);
    connect(&m_timer, &QTimer::timeout, this, [this] { scan(); });
    m_timer.start();
    m_watch.setInterval(30);
    connect(&m_watch, &QTimer::timeout, this, [this] { tickWatch(); });
    m_watch.start();
#ifdef Q_OS_WIN
    g_host = this;
    EnumWindows(rescue, 0);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {       // 主視窗還在的時候就先關，留在裡面的視窗會跟著程式一起結束
        m_timer.stop(); m_watch.stop();
        if (m_managed) closeAll();
    });
    m_hook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, onShow, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
#endif
}

WindowHost::~WindowHost() {
#ifdef Q_OS_WIN
    if (m_hook) UnhookWinEvent(HWINEVENTHOOK(m_hook));
    if (g_host == this) g_host = nullptr;
    if (m_managed) { qDeleteAll(m_wins); m_wins.clear(); return; }     // 已經在 aboutToQuit 請它們關閉
#endif
    releaseAll();
}

void WindowHost::setActive(bool a) {
    if (m_active == a) return;
    m_active = a;
    relayout();
    emit activeChanged();
}

void WindowHost::rescan() { scan(); }

void WindowHost::geometryChange(const QRectF &n, const QRectF &o) {
    QQuickItem::geometryChange(n, o);
    relayout();
}

void WindowHost::itemChange(ItemChange c, const ItemChangeData &d) {
    QQuickItem::itemChange(c, d);
    if (c == ItemVisibleHasChanged || c == ItemSceneChange) relayout();
}

void WindowHost::scan() {
#ifdef Q_OS_WIN
    QQuickWindow *qw = window();
    if (!qw) return;
    const HWND parentHwnd = reinterpret_cast<HWND>(qw->winId());
    bool changed = false;
    QList<int> added;

    // 1) 已接管但視窗已不存在 → 移除
    for (int i = m_wins.size() - 1; i >= 0; --i)
        if (!IsWindow(m_wins[i]->h)) { drop(i, false); changed = true; }

    m_released.removeIf([](void *h) { return !IsWindow(HWND(h)); });
    // 2) 找本程式後代程序開出的新瀏覽器視窗
    EnumCtx ctx;
    EnumWindows(enumProc, reinterpret_cast<LPARAM>(&ctx));
    if (!ctx.found.isEmpty()) {
        const DWORD self = GetCurrentProcessId();
        const auto procs = snapshotProcesses();
        for (HWND h : ctx.found) {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (pid == self) continue;
            auto it = procs.constFind(pid);
            if (it == procs.constEnd()) continue;
            const QString &exe = it->exe;
            if (exe != QLatin1String("chrome.exe") && exe != QLatin1String("msedge.exe") && exe != QLatin1String("chromium.exe")) continue;
            if (!isDescendant(pid, self, procs)) continue;
            bool known = false;
            for (auto *w : m_wins) if (w->h == h) known = true;
            if (known || m_released.contains(h)) continue;

            auto *w = new Win;
            w->h = h;
            w->id = m_nextId++;
            w->style = GetWindowLongPtrW(h, GWL_STYLE);
            w->ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
            w->parent = GetParent(h);
            const LONG_PTR bare = (w->style & ~(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_POPUP)) | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
            const LONG_PTR ex = w->ex & ~(WS_EX_APPWINDOW | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_DLGMODALFRAME);
            if (m_managed) {
                WINDOWPLACEMENT wp = {}; wp.length = sizeof(wp);
                if (GetWindowPlacement(h, &wp)) w->rect = wp.rcNormalPosition; else GetWindowRect(h, &w->rect);
                w->queue = new QThreadPool(this);          // 跟著本元件一起結束，會等手上的事做完
                w->queue->setMaxThreadCount(1);
                w->later([h, bare, ex, parentHwnd] {
                    ShowWindow(h, SW_HIDE);
                    if (IsZoomed(h)) ShowWindow(h, SW_RESTORE), ShowWindow(h, SW_HIDE);
                    SetWindowLongPtrW(h, GWL_STYLE, (bare & ~WS_VISIBLE) | WS_POPUP);
                    SetWindowLongPtrW(h, GWL_EXSTYLE, ex | WS_EX_TOOLWINDOW);                      // 不要出現在工作列
                    own(h, parentHwnd);
                    SetWindowPos(h, nullptr, kAway, 0, 1200, 700, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
                });
            } else {
                if (IsZoomed(h)) ShowWindow(h, SW_RESTORE);
                GetWindowRect(h, &w->rect);
                SetWindowLongPtrW(h, GWL_STYLE, bare | WS_CHILD);
                SetWindowLongPtrW(h, GWL_EXSTYLE, ex);
                SetParent(h, parentHwnd);
            }
            m_wins.append(w);
            added << w->id;
            changed = true;
        }
    }
    if (changed) {
        m_titles.clear();
        for (auto *w : m_wins) m_titles << ::titleOf(w->h);
        emit countChanged();
        emit titlesChanged();
        for (int id : added) emit opened(id);
        relayout();
    } else {
        // 標題會隨頁面變動
        QStringList t;
        for (auto *w : m_wins) t << ::titleOf(w->h);
        if (t != m_titles) { m_titles = t; emit titlesChanged(); }
    }
#endif
}

// 版型（仿 Hyprland dwindle）：第 1 個視窗佔整塊；之後每個新視窗，都把「最後一個視窗的區域」沿較長的邊對半切
// （寬 >= 高就左右切，否則上下切）。例：2 個 = 左右各半；3 個 = 左半 + 右上 + 右下；4 個 = 再把右下切成左右。
void WindowHost::relayout() {
#ifdef Q_OS_WIN
    QQuickWindow *qw = window();
    if (!qw || m_wins.isEmpty() || m_managed) return;
    const HWND parentHwnd = reinterpret_cast<HWND>(qw->winId());
    const bool show = isVisible() && m_active;
    const qreal dpr = qw->devicePixelRatio();
    const QPointF o = mapToScene(QPointF(0, 0));
    int rx = qRound(o.x() * dpr), ry = qRound(o.y() * dpr);
    int rw = qRound(width() * dpr), rh = qRound(height() * dpr);
    const int gap = qRound(6 * dpr);
    const int n = m_wins.size();
    for (int i = 0; i < n; ++i) {
        int x = rx, y = ry, w = rw, h = rh;               // 這一格
        if (i < n - 1) {
            if (rw >= rh) { w = (rw - gap) / 2; rx += w + gap; rw -= w + gap; }
            else          { h = (rh - gap) / 2; ry += h + gap; rh -= h + gap; }
        }
        Win *win = m_wins[i];
        win->slot = { x, y, x + qMax(1, w), y + qMax(1, h) };
        if (i == m_drag) continue;                         // 拖動中的視窗不要動，放開後才處理
        HWND hw = win->h;
        if (GetParent(hw) != parentHwnd) SetParent(hw, parentHwnd);
        if (show) {
            if (IsIconic(hw) || IsZoomed(hw)) ShowWindow(hw, SW_RESTORE);
            SetWindowPos(hw, HWND_TOP, x, y, qMax(1, w), qMax(1, h), SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        } else {
            ShowWindow(hw, SW_HIDE);
        }
    }
#endif
}

// 監看迴圈（每 30 ms）：視窗被使用者移動／縮放／最大化而離開自己的格子時——
//  按住滑鼠 = 拖動中，讓它跟著游標；放開滑鼠 = 判定落點：落在另一個視窗的格子 → 兩者換位置，否則回到原位。
void WindowHost::tickWatch() {
#ifdef Q_OS_WIN
    QQuickWindow *qw = window();
    if (!qw || m_wins.isEmpty() || !(isVisible() && m_active)) { m_drag = -1; return; }
    auto put = [&] {
        if (!m_managed) { relayout(); return; }
        for (auto *w : m_wins) if (w->live && *w->pending == 0)
            w->later([h = w->h, s = w->slot] {
                if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
                SetWindowPos(h, HWND_TOP, s.left, s.top, s.right - s.left, s.bottom - s.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            });
    };
    const HWND parentHwnd = reinterpret_cast<HWND>(qw->winId());
    const bool down = GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000;
    auto offSlot = [&](Win *w) {
        if (!IsWindow(w->h) || (m_managed && (!w->live || *w->pending > 0))) return false;
        RECT r; GetWindowRect(w->h, &r);
        POINT tl{r.left, r.top};
        ScreenToClient(parentHwnd, &tl);
        const int dw = (r.right - r.left) - (w->slot.right - w->slot.left), dh = (r.bottom - r.top) - (w->slot.bottom - w->slot.top);
        return qAbs(tl.x - w->slot.left) > 3 || qAbs(tl.y - w->slot.top) > 3 || qAbs(dw) > 3 || qAbs(dh) > 3;
    };
    if (m_drag >= m_wins.size()) m_drag = -1;
    if (m_drag < 0) {
        if (!down) {                                       // 沒有人在拖：任何偏離格子的視窗（最大化、被程式移動…）都拉回去
            bool fix = false;
            for (auto *w : m_wins) if (offSlot(w)) { fix = true; break; }
            if (fix) put();
            return;
        }
        for (int i = 0; i < m_wins.size(); ++i)            // 按著滑鼠，且有視窗離開了格子 = 開始拖動
            if (offSlot(m_wins[i])) {
                m_drag = i;
                if (m_managed) SetWindowPos(m_wins[i]->h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
                break;
            }
        return;
    }
    if (down) return;                                      // 還在拖
    if (m_managed) {                                       // 放開了：從放開的地方開始，讓 QML 用動畫送回定位
        Win *w = m_wins[m_drag];
        m_drag = -1;
        if (!w->live || IsZoomed(w->h) || IsIconic(w->h)) { put(); return; }
        RECT r; GetWindowRect(w->h, &r);
        POINT tl{r.left, r.top};
        ScreenToClient(parentHwnd, &tl);
        const qreal dpr = qw->devicePixelRatio();
        const int in = frameInset(w->h);
        const QPointF o = mapToScene(QPointF(0, 0));
        emit strayed(w->id, QRectF((tl.x + in) / dpr - o.x(), tl.y / dpr - o.y(), (r.right - r.left - 2 * in) / dpr, (r.bottom - r.top - in) / dpr));
        return;
    }
    // 放開了：判定落點
    POINT cp; GetCursorPos(&cp);
    ScreenToClient(parentHwnd, &cp);
    int target = -1;
    for (int i = 0; i < m_wins.size(); ++i)
        if (i != m_drag && cp.x >= m_wins[i]->slot.left && cp.x < m_wins[i]->slot.right && cp.y >= m_wins[i]->slot.top && cp.y < m_wins[i]->slot.bottom)
            { target = i; break; }
    const int from = m_drag;
    m_drag = -1;
    if (target >= 0) {
        qSwap(m_wins[from], m_wins[target]);
        m_titles.clear();
        for (auto *w : m_wins) m_titles << ::titleOf(w->h);
        emit titlesChanged();
    }
    relayout();                                            // 換位後，或沒有落在其他視窗上 → 全部放回格子
#endif
}

void WindowHost::drop(int i, bool restore) {
#ifdef Q_OS_WIN
    m_drag = -1;
    Win *w = m_wins.takeAt(i);
    if (restore && IsWindow(w->h)) {
        if (m_managed && window()) w->rect = onDesktop(w->rect, HWND(window()->winId()));
        auto back = [h = w->h, parent = w->parent, style = w->style, ex = w->ex, r = w->rect] {
            const bool child = GetWindowLongPtrW(h, GWL_STYLE) & WS_CHILD;
            if (child) SetParent(h, parent); else own(h, nullptr);
            SetWindowRgn(h, nullptr, FALSE);
            ShowWindow(h, SW_HIDE);                        // 工作列按鈕要重新顯示才會出現
            SetWindowLongPtrW(h, GWL_STYLE, style & ~WS_VISIBLE);
            SetWindowLongPtrW(h, GWL_EXSTYLE, ex);
            SetWindowPos(h, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        };
        if (w->queue) w->later(back); else back();
    }
    const int id = w->id;
    delete w;
    emit closed(id);
#else
    Q_UNUSED(i) Q_UNUSED(restore)
#endif
}

void WindowHost::releaseAll() {
    if (m_wins.isEmpty()) return;
    for (auto *w : m_wins) m_released << w->h;
    while (!m_wins.isEmpty()) drop(m_wins.size() - 1, true);
    m_titles.clear();
    emit countChanged();
    emit titlesChanged();
}

void WindowHost::closeAll() {
#ifdef Q_OS_WIN
    for (auto *w : m_wins) PostMessageW(w->h, WM_CLOSE, 0, 0);
#endif
}

// ───────────────────────── managed ─────────────────────────
WindowHost::Win *WindowHost::find(int id) const {
#ifdef Q_OS_WIN
    for (auto *w : m_wins) if (w->id == id) return w;
#endif
    return nullptr;
}

QVariantList WindowHost::ids() const {
    QVariantList l;
#ifdef Q_OS_WIN
    for (auto *w : m_wins) l << w->id;
#endif
    return l;
}

QString WindowHost::titleOf(int id) const {
#ifdef Q_OS_WIN
    if (Win *w = find(id)) return ::titleOf(w->h);
#endif
    return {};
}

QImage WindowHost::image(int id) const {
#ifdef Q_OS_WIN
    if (Win *w = find(id)) return w->shot;
#endif
    return {};
}

void WindowHost::place(int id, qreal x, qreal y, qreal w, qreal h, qreal rTop, qreal rBottom) {
#ifdef Q_OS_WIN
    Win *win = find(id);
    QQuickWindow *qw = window();
    if (!win || !qw || !IsWindow(win->h)) return;
    const qreal dpr = qw->devicePixelRatio();
    const QPointF o = mapToScene(QPointF(x, y));
    const int in = frameInset(win->h);
    const int px = qRound(o.x() * dpr), py = qRound(o.y() * dpr), pw = qMax(80, qRound(w * dpr)), ph = qMax(80, qRound(h * dpr));
    const RECT slot = { px - in, py, px + pw + in, py + ph + in };
    const bool same = win->live && EqualRect(&slot, &win->slot) && win->rt == rTop && win->rb == rBottom;
    win->slot = slot;
    win->rt = rTop; win->rb = rBottom;
    if (same) return;
    win->live = true;
    win->later([h = win->h, host = HWND(qw->winId()), slot, in, pw, ph, dt = qMax(2, qRound(rTop * 2 * dpr)), db = qMax(2, qRound(rBottom * 2 * dpr))] {
        // 上下圓角不同：兩個圓角矩形各取一半再合起來
        HRGN a = CreateRoundRectRgn(in, 0, in + pw + 1, ph + 1, dt, dt), b = CreateRoundRectRgn(in, 0, in + pw + 1, ph + 1, db, db);
        HRGN top = CreateRectRgn(0, 0, pw + 2 * in, ph / 2), low = CreateRectRgn(0, ph / 2, pw + 2 * in, ph + in);
        CombineRgn(a, a, top, RGN_AND);
        CombineRgn(b, b, low, RGN_AND);
        CombineRgn(a, a, b, RGN_OR);
        DeleteObject(b); DeleteObject(top); DeleteObject(low);
        if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
        const int w = slot.right - slot.left, ht = slot.bottom - slot.top;
        if (!(GetWindowLongPtrW(h, GWL_STYLE) & WS_CHILD)) {
            const int e = edge(h);
            SetWindowPos(h, nullptr, kAway, 0, pw + 2 * e, ph + e, SWP_NOZORDER | SWP_NOACTIVATE);     // 先在外面換好大小，一出現就是完整的畫面
            SetWindowLongPtrW(h, GWL_STYLE, (GetWindowLongPtrW(h, GWL_STYLE) & ~WS_POPUP) | WS_CHILD);
            SetParent(h, host);
        }
        SetWindowPos(h, HWND_TOP, slot.left, slot.top, w, ht, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SetWindowRgn(h, a, TRUE);                          // 之後這塊區域歸系統管
    });
#else
    Q_UNUSED(id) Q_UNUSED(x) Q_UNUSED(y) Q_UNUSED(w) Q_UNUSED(h) Q_UNUSED(rTop) Q_UNUSED(rBottom)
#endif
}

void WindowHost::park(int id, qreal w, qreal h) {
#ifdef Q_OS_WIN
    Win *win = find(id);
    QQuickWindow *qw = window();
    if (!win || !qw || !IsWindow(win->h)) return;
    const qreal dpr = qw->devicePixelRatio();
    const int in = edge(win->h);                           // 內容大小跟放進相框時一樣，換過去不用重新排版
    win->live = false;
    win->later([h = win->h, host = HWND(qw->winId()), w = qMax(80, qRound(w * dpr)) + 2 * in, ht = qMax(80, qRound(h * dpr)) + in] {
        if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
        detach(h, host);
        SetWindowRgn(h, nullptr, FALSE);
        SetWindowPos(h, HWND_BOTTOM, kAway, 0, w, ht, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    });
#else
    Q_UNUSED(id) Q_UNUSED(w) Q_UNUSED(h)
#endif
}

void WindowHost::conceal(int id) {
#ifdef Q_OS_WIN
    if (Win *w = find(id)) { w->live = false; w->later([h = w->h] { ShowWindow(h, SW_HIDE); }); }
#else
    Q_UNUSED(id)
#endif
}

void WindowHost::grab(int id) {
#ifdef Q_OS_WIN
    Win *w = find(id);
    if (!w || w->grabbing) return;
    w->grabbing = true;
    const HWND h = w->h;
    QPointer<WindowHost> self(this);
    w->queue->start([self, h, id] {
        const QImage img = IsWindowVisible(h) ? capture(h) : QImage();
        if (qApp) QMetaObject::invokeMethod(qApp, [self, id, img] {
            if (!self) return;
            Win *w = self->find(id);
            if (!w) return;
            w->grabbing = false;
            if (!img.isNull()) w->shot = img;
            emit self->shot(id);
        });
    });
#else
    Q_UNUSED(id)
#endif
}

void WindowHost::popOut(int id, qreal x, qreal y) {
#ifdef Q_OS_WIN
    for (int i = 0; i < m_wins.size(); ++i) {
        if (m_wins[i]->id != id) continue;
        if (x >= 0 || y >= 0) {
            POINT c; GetCursorPos(&c);
            OffsetRect(&m_wins[i]->rect, c.x - m_wins[i]->rect.left - 120, c.y - m_wins[i]->rect.top - 16);
        }
        m_released << m_wins[i]->h;                        // 不然下一次掃描又會收回來
        drop(i, true);
        m_titles.clear();
        for (auto *w : m_wins) m_titles << ::titleOf(w->h);
        emit countChanged();
        emit titlesChanged();
        return;
    }
#else
    Q_UNUSED(id) Q_UNUSED(x) Q_UNUSED(y)
#endif
}

void WindowHost::closeOne(int id) {
#ifdef Q_OS_WIN
    if (Win *w = find(id)) PostMessageW(w->h, WM_CLOSE, 0, 0);
#else
    Q_UNUSED(id)
#endif
}

WindowShot::WindowShot(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    connect(this, &WindowShot::changed, this, &QQuickItem::update);
}

void WindowShot::load(QQuickItem *host, int id) {
    auto *h = qobject_cast<WindowHost *>(host);
    const QImage img = h ? h->image(id) : QImage();
    if (img.isNull()) return;
    m_img = img;
    m_dirty = true;
    emit changed();
}

void WindowShot::geometryChange(const QRectF &n, const QRectF &o) {
    QQuickItem::geometryChange(n, o);
    update();
}

QSGNode *WindowShot::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    if (m_img.isNull() || width() < 2 || height() < 2) { delete old; m_dirty = !m_img.isNull(); return nullptr; }
    constexpr int kArc = 12;
    auto *node = static_cast<QSGGeometryNode *>(old);
    if (!node) {
        node = new QSGGeometryNode;
        auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4 * (kArc + 1) * 3);
        g->setDrawingMode(QSGGeometry::DrawTriangles);     // Direct3D 沒有扇形，改用一個個三角形
        node->setGeometry(g);
        node->setMaterial(new QSGTextureMaterial);
        node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        m_dirty = true;
    }
    auto *mat = static_cast<QSGTextureMaterial *>(node->material());
    if (m_dirty) {
        delete mat->texture();
        QSGTexture *t = window()->createTextureFromImage(m_img, QQuickWindow::CreateTextureOptions(QQuickWindow::TextureHasMipmaps | QQuickWindow::TextureIsOpaque));
        mat->setTexture(t);
        mat->setFiltering(QSGTexture::Linear);
        mat->setMipmapFiltering(QSGTexture::Linear);
        node->markDirty(QSGNode::DirtyMaterial);
        m_dirty = false;
    }
    const qreal w = width(), h = height(), k = qMax(w / m_img.width(), h / m_img.height());
    const qreal uw = w / (k * m_img.width()), vh = h / (k * m_img.height()), u0 = 0;
    QVector<QPointF> ring;
    auto arc = [&](qreal cx, qreal cy, qreal r, qreal from) {
        for (int i = 0; i <= kArc; ++i) {
            const qreal a = from + M_PI_2 * i / kArc;
            ring << QPointF(cx + r * qCos(a), cy + r * qSin(a));
        }
    };
    const qreal lim = qMin(w, h) / 2, rt = qMin(m_rt, lim), rb = qMin(m_rb, lim);
    arc(rt, rt, rt, M_PI); arc(w - rt, rt, rt, 1.5 * M_PI); arc(w - rb, h - rb, rb, 0); arc(rb, h - rb, rb, M_PI_2);
    if (node->geometry()->vertexCount() != ring.size() * 3) node->geometry()->allocate(ring.size() * 3);
    auto *v = node->geometry()->vertexDataAsTexturedPoint2D();
    auto set = [&](const QPointF &p) { (v++)->set(float(p.x()), float(p.y()), float(u0 + p.x() / w * uw), float(p.y() / h * vh)); };
    for (int i = 0; i < ring.size(); ++i) { set(QPointF(w / 2, h / 2)); set(ring[i]); set(ring[(i + 1) % ring.size()]); }
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}
