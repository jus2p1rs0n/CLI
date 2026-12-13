#include "window_host.h"
#include <QQuickWindow>
#include <QHash>
#include <QDebug>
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
}

WindowHost::~WindowHost() { releaseAll(); }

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

    // 1) 已接管但視窗已不存在 → 移除
    for (int i = m_wins.size() - 1; i >= 0; --i)
        if (!IsWindow(m_wins[i]->h)) { drop(i, false); changed = true; }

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
            if (known) continue;

            auto *w = new Win;
            w->h = h;
            w->style = GetWindowLongPtrW(h, GWL_STYLE);
            w->ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
            w->parent = GetParent(h);
            if (IsZoomed(h)) ShowWindow(h, SW_RESTORE);
            GetWindowRect(h, &w->rect);
            LONG_PTR st = (w->style & ~(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_POPUP))
                          | WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
            SetWindowLongPtrW(h, GWL_STYLE, st);
            SetWindowLongPtrW(h, GWL_EXSTYLE, w->ex & ~(WS_EX_APPWINDOW | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_DLGMODALFRAME));
            SetParent(h, parentHwnd);
            m_wins.append(w);
            changed = true;
        }
    }
    if (changed) {
        m_titles.clear();
        for (auto *w : m_wins) m_titles << titleOf(w->h);
        emit countChanged();
        emit titlesChanged();
        relayout();
    } else {
        // 標題會隨頁面變動
        QStringList t;
        for (auto *w : m_wins) t << titleOf(w->h);
        if (t != m_titles) { m_titles = t; emit titlesChanged(); }
    }
#endif
}

// 版型（仿 Hyprland dwindle）：第 1 個視窗佔整塊；之後每個新視窗，都把「最後一個視窗的區域」沿較長的邊對半切
// （寬 >= 高就左右切，否則上下切）。例：2 個 = 左右各半；3 個 = 左半 + 右上 + 右下；4 個 = 再把右下切成左右。
void WindowHost::relayout() {
#ifdef Q_OS_WIN
    QQuickWindow *qw = window();
    if (!qw || m_wins.isEmpty()) return;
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
    const HWND parentHwnd = reinterpret_cast<HWND>(qw->winId());
    const bool down = GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000;
    auto offSlot = [&](Win *w) {
        if (!IsWindow(w->h)) return false;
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
            if (fix) relayout();
            return;
        }
        for (int i = 0; i < m_wins.size(); ++i)            // 按著滑鼠，且有視窗離開了格子 = 開始拖動
            if (offSlot(m_wins[i])) { m_drag = i; break; }
        return;
    }
    if (down) return;                                      // 還在拖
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
        for (auto *w : m_wins) m_titles << titleOf(w->h);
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
        SetWindowLongPtrW(w->h, GWL_STYLE, w->style);
        SetWindowLongPtrW(w->h, GWL_EXSTYLE, w->ex);
        SetParent(w->h, w->parent);
        SetWindowPos(w->h, HWND_TOP, w->rect.left, w->rect.top, w->rect.right - w->rect.left, w->rect.bottom - w->rect.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    delete w;
#else
    Q_UNUSED(i) Q_UNUSED(restore)
#endif
}

void WindowHost::releaseAll() {
    if (m_wins.isEmpty()) return;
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
