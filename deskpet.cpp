#include "deskpet.h"
#include "backend.h"
#include "petdash.h"
#include "petgame.h"
#include "appupdater.h"

#include <QActionGroup>
#include <utility>
#include <QApplication>
#include <QContextMenuEvent>
#include <QCloseEvent>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QFontDatabase>
#include <QLabel>
#include <QWidgetAction>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QScreen>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QWindow>
#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace {
constexpr int kSpriteW = 20, kSpriteRows = 16, kTickMs = 40;

QJsonObject readJsonFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

int rnd(int lo, int hi) { return QRandomGenerator::global()->bounded(lo, hi); }

// 多久沒有鍵盤滑鼠動作（秒）。
// 不拿 dwTime 跟 GetTickCount 相減：有些電腦（睡眠喚醒後）兩者差了好幾小時。只看 dwTime 有沒有變。
int idleSeconds() {
#ifdef Q_OS_WIN
    static DWORD last = 0;
    static QElapsedTimer since;
    LASTINPUTINFO li{ sizeof(LASTINPUTINFO), 0 };
    if (GetLastInputInfo(&li)) {
        if (!since.isValid() || li.dwTime != last) { last = li.dwTime; since.start(); }
        return int(since.elapsed() / 1000);
    }
#endif
    return 0;
}

// 目前露在畫面上的工作列佔掉多高（邏輯像素）。自動隱藏的工作列不算在「可用範圍」裡，彈出時要讓寵物站上去。
int taskbarHeight(qreal dpr) {
#ifdef Q_OS_WIN
    HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    RECT r;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!bar || !IsWindowVisible(bar) || !GetWindowRect(bar, &r)
        || !GetMonitorInfoW(MonitorFromWindow(bar, MONITOR_DEFAULTTOPRIMARY), &mi)) return 0;
    const int shown = int(mi.rcMonitor.bottom - r.top), full = int(r.bottom - r.top);
    const bool atBottom = r.right - r.left > full && shown > 8 && shown <= full + 2;   // 收起來時只露 1～2 像素
    return atBottom ? int(shown / dpr) : 0;
#else
    Q_UNUSED(dpr);
    return 0;
#endif
}

// 簡報、全螢幕影片或遊戲中：寵物要躲起來
// 不能只看 QUNS_BUSY：工作列自動隱藏時，一般的最大化視窗也會被系統當成忙碌。
bool userIsBusyFullscreen() {
#ifdef Q_OS_WIN
    QUERY_USER_NOTIFICATION_STATE state;
    if (SUCCEEDED(SHQueryUserNotificationState(&state))
        && (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE)) return true;
    HWND w = GetForegroundWindow();
    if (!w || w == GetShellWindow() || (GetWindowLongW(w, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) return false;   // 有標題列的一般視窗
    wchar_t cls[64] = {};
    GetClassNameW(w, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd")) return false;   // 桌面本身
    RECT r;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    return GetWindowRect(w, &r) && GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi)
        && r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top
        && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;               // 無邊框且蓋滿整個螢幕
#else
    return false;
#endif
}

QImage spriteImage(const QJsonArray &rows, const QJsonObject &palette) {
    QImage img(kSpriteW, kSpriteRows, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    for (int y = 0; y < rows.size() && y < kSpriteRows; ++y) {
        const QString row = rows.at(y).toString();
        for (int x = 0; x < row.size() && x < kSpriteW; ++x) {
            const QJsonArray c = palette.value(QString(row.at(x))).toArray();
            if (c.size() == 3) img.setPixelColor(x, y, QColor(c[0].toInt(), c[1].toInt(), c[2].toInt()));
        }
    }
    return img;
}

void overlayFlags(QWidget *w) {
    w->setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::NoDropShadowWindowHint
                      | Qt::WindowDoesNotAcceptFocus);
    w->setAttribute(Qt::WA_TranslucentBackground);
    w->setAttribute(Qt::WA_ShowWithoutActivating);
}

const char *kRunKey = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
}

// ───────────────────────── 提醒泡泡 ─────────────────────────
PetBubble::PetBubble() {
    overlayFlags(this);
    setCursor(Qt::PointingHandCursor);
    m_hide.setSingleShot(true);
    connect(&m_hide, &QTimer::timeout, this, &QWidget::hide);
}

void PetBubble::say(const QString &text, const QPoint &petTop, int page) {
    m_text = text;
    m_page = page;
    QFont f(QStringLiteral("Microsoft JhengHei UI"));
    f.setPixelSize(14);
    setFont(f);
    const QRect r = QFontMetrics(f).boundingRect(QRect(0, 0, 250, 1000), Qt::TextWordWrap, text);
    resize(r.width() + 30, r.height() + 30);
    follow(petTop);
    show();
    update();
    m_hide.start(12000);
}

void PetBubble::follow(const QPoint &petTop) {
    QScreen *s = QApplication::screenAt(petTop);
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    int x = petTop.x() - width() / 2, y = petTop.y() - height() - 2;
    x = qBound(a.left() + 4, x, a.right() - width() - 4);
    move(x, qMax(a.top() + 4, y));
}

void PetBubble::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(1, 1, width() - 2, height() - 9), 12, 12);
    QPainterPath tail;
    tail.moveTo(width() / 2 - 8, height() - 9);
    tail.lineTo(width() / 2, height() - 1);
    tail.lineTo(width() / 2 + 8, height() - 9);
    path = path.united(tail);
    p.setPen(QPen(QColor("#9a6b3f"), 1.5));
    p.setBrush(QColor("#fffcf5"));
    p.drawPath(path);
    p.setPen(QColor("#2f2a22"));
    p.drawText(QRect(15, 10, width() - 30, height() - 28), Qt::TextWordWrap, m_text);
}

void PetBubble::mousePressEvent(QMouseEvent *) {
    hide();
    emit clicked(m_page);
}

// ───────────────────────── 寵物 ─────────────────────────
DeskPet::DeskPet(Backend *backend, QObject *window, const QString &rootDir)
    : m_backend(backend), m_window(window), m_root(rootDir) {
    overlayFlags(this);
    setCursor(Qt::OpenHandCursor);
    m_sprites = readJsonFile(QDir(rootDir).filePath("assets/pet/sprites.json"));
    m_cliSettings = readJsonFile(QDir(rootDir).filePath("cli/cli_settings.json"));
    connect(&m_bubble, &PetBubble::clicked, this, [this](int page) { if (page >= 0) m_dash->popup(PetDash::fromAppPage(page)); });
    // 視窗收起來時，程式本來要在畫面下方跳的訊息改由寵物說
    connect(m_backend, &Backend::toast, this, [this](const QString &text) { if (mainHidden() && !m_dash->isVisible()) say(text, -1); });
    m_focus.setSingleShot(true);
    connect(&m_focus, &QTimer::timeout, this, [this] {
        m_focusUntil = QDateTime();
        setMode(Mode::Happy, 4000);
        QApplication::beep();
        say(QStringLiteral("專注時間到！起來動一動，休息 5 分鐘。"), -1);
    });

    m_dash = new PetDash(this);
    if (!qEnvironmentVariableIsEmpty("COOL_PET_MENU"))        // 只給截圖驗收用
        QTimer::singleShot(4000, this, [this] { buildMenu(); m_menu->popup(QPoint(120, 120)); });
    m_game = new PetGame(this);
    if (AppUpdater *u = AppUpdater::instance())
        connect(u, &AppUpdater::found, this, [this](const QString &v) { say(QStringLiteral("有新版本 v%1 了，點我就能更新。").arg(v), 6); });
    m_menu = new QMenu();
    connect(m_menu, &QMenu::aboutToShow, this, &DeskPet::buildMenu);
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_tray = new QSystemTrayIcon(this);
        m_tray->setContextMenu(m_menu);
        connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
            if (r == QSystemTrayIcon::Trigger) m_dash->popup();                    // 系統匣左鍵＝袖珍儀表板
            else if (r == QSystemTrayIcon::DoubleClick) showMainWindow();
        });
        connect(m_tray, &QSystemTrayIcon::messageClicked, this, [this] { m_dash->popup(); });
    }

    const QRect a = QApplication::primaryScreen()->availableGeometry();
    m_pos = QPointF(a.left() + a.width() * 0.7, a.top());          // 從上面掉下來登場
    applySettings();
    if (m_tray) m_tray->show();
    connect(m_backend, &Backend::settingsChanged, this, &DeskPet::applySettings);

    m_clock.start();
    setMode(Mode::Fall, 0);
    connect(&m_tick, &QTimer::timeout, this, &DeskPet::tick);
    m_tick.start(kTickMs);
    connect(&m_minute, &QTimer::timeout, this, &DeskPet::remind);
    m_minute.start(60 * 1000);
    QTimer::singleShot(4000, this, &DeskPet::greet);
    // 測試用：COOL_PET_DASH=0,1,2… 每 5 秒依序開一頁袖珍頁面（截圖驗收用）
    const QStringList tour = qEnvironmentVariable("COOL_PET_DASH").split(',', Qt::SkipEmptyParts);
    if (!tour.isEmpty()) {
        auto *step = new QTimer(this);
        auto idx = std::make_shared<int>(0);
        connect(step, &QTimer::timeout, this, [this, tour, idx, step] {
            if (*idx >= tour.size()) { step->stop(); return; }
            m_dash->popup(static_cast<PetDash::Page>(tour.at((*idx)++).toInt()));
        });
        QTimer::singleShot(6000, step, [step] { step->start(5000); });
    }
}

DeskPet::~DeskPet() {
    delete m_dash;
    delete m_menu;
}

QVariant DeskPet::setting(const char *key, const QVariant &fallback) const {
    return m_backend->settings().value(QLatin1String(key), fallback);
}

void DeskPet::setSetting(const char *key, const QVariant &value) {
    m_backend->updateSetting(QVariant(QString::fromLatin1(key)), value);
    applySettings();
}

void DeskPet::applySettings() {
    const QJsonObject all = m_sprites.value("species").toObject();
    if (all.isEmpty()) { hide(); return; }
    // 沒在桌面版選過，就用命令列版的那一隻
    m_species = setting("petSpecies", m_cliSettings.value("pet.species").toString("cat")).toString();
    if (!all.contains(m_species)) m_species = "cat";
    m_color = setting("petColor", m_cliSettings.value("pet.color").toString("auto")).toString();
    const QString cliName = m_cliSettings.value("pet.name").toString();
    const QString mine = setting("petName", "").toString().trimmed();          // 桌面版自己取的名字優先，其次是命令列版的 /pet name
    m_name = !mine.isEmpty() ? mine : cliName.isEmpty() ? all.value(m_species).toObject().value("name").toString() : cliName;
    const QString size = setting("petSize", "medium").toString();
    m_scale = size == "small" ? 3 : size == "large" ? 6 : 4;
    setFixedSize(kSpriteW * m_scale, kSpriteRows * m_scale);

    if (m_tray) {
        const QJsonObject sp = all.value(m_species).toObject();
        const QImage img = spriteImage(sp.value("frames").toObject().value("idleR").toArray().at(0).toArray(),
                                       sp.value("colors").toObject().value(m_color).toObject());
        m_tray->setIcon(QIcon(QPixmap::fromImage(img.copy(0, 0, kSpriteW, kSpriteRows).scaled(64, 52))));
        m_tray->setToolTip(QStringLiteral("cool · 學習工作台\n%1 在桌面上").arg(m_name));
    }
    const bool on = setting("petEnabled", true).toBool();
    if (on && !m_fullscreen && !m_held) show(); else { hide(); m_bubble.hide(); }
    update();
}

QRect DeskPet::area() const {
    const QPoint foot(int(m_pos.x()) + width() / 2, int(m_pos.y()) + height() - 2);
    QScreen *s = QApplication::screenAt(foot);
    if (!s) s = QApplication::screenAt(foot - QPoint(0, height()));
    if (!s) s = QApplication::primaryScreen();
    QRect a = s->availableGeometry();
    if (s == QApplication::primaryScreen())
        a.setBottom(qMin(a.bottom(), s->geometry().bottom() - taskbarHeight(s->devicePixelRatio())));
    return a;
}

void DeskPet::setMode(Mode m, int ms) {
    m_mode = m;
    m_frame = 0;
    m_modeUntil = m_clock.elapsed() + ms;
}

void DeskPet::chooseNext() {
    const int hour = QTime::currentTime().hour();
    const bool night = hour >= 23 || hour < 6;
    if (idleSeconds() > 180 || (night && rnd(0, 100) < 25)) { setMode(Mode::Sleep, rnd(8000, 20000)); return; }
    const int roll = rnd(0, 100);
    if (roll < 60) { m_dir = rnd(0, 2) ? 1 : -1; setMode(Mode::Walk, rnd(3000, 11000)); }
    else if (roll < 78) setMode(Mode::Idle, rnd(2000, 6000));
    else if (roll < 90) setMode(Mode::Sit, rnd(4000, 10000));
    else setMode(Mode::Happy, 1800);
}

void DeskPet::tick() {
    static int slow = 0;
    if (++slow % (2000 / kTickMs) == 0) {                     // 每 2 秒看一次有沒有全螢幕程式
        idleSeconds();
        if (isVisible()) raise();                               // 保持在工作列之上
        const bool full = userIsBusyFullscreen();
        if (full != m_fullscreen) { m_fullscreen = full; applySettings(); }
    }
    if (!isVisible()) return;
    ++m_frame;
    // 面板開在頭上時，寵物坐著陪看；被拖走時面板跟著走
    const bool dash = m_dash->isVisible();
    if (dash && (m_mode == Mode::Walk || m_mode == Mode::Sleep || m_mode == Mode::Idle)) setMode(Mode::Sit, 1000);   // 儀表板開著，坐著陪看

    const QRect a = area();
    const double floor = a.bottom() + 1 - height();
    if (m_mode == Mode::Grab) {
    } else if (m_mode == Mode::Fall) {
        m_velocity.ry() += 1.6;
        m_velocity.rx() *= 0.99;
        m_pos += m_velocity;
        if (m_pos.x() < a.left()) { m_pos.setX(a.left()); m_velocity.rx() = -m_velocity.x() * 0.6; }
        if (m_pos.x() > a.right() + 1 - width()) { m_pos.setX(a.right() + 1 - width()); m_velocity.rx() = -m_velocity.x() * 0.6; }
        if (m_pos.y() < a.top()) { m_pos.setY(a.top()); m_velocity.ry() = 0; }
        const double f = area().bottom() + 1 - height();
        if (m_pos.y() >= f) {
            m_pos.setY(f);
            const double hit = m_velocity.y();
            if (hit > 9) { m_velocity.setY(-hit * 0.38); }
            else {
                const bool hard = m_dragged && qAbs(m_velocity.x()) > 8;
                m_velocity = QPointF();
                m_dragged = false;
                setMode(hard ? Mode::Dizzy : Mode::Idle, hard ? 1800 : 1200);
            }
        }
    } else {
        if (m_pos.y() < floor - 40) { m_velocity = QPointF(); setMode(Mode::Fall, 0); }  // 解析度或螢幕變了
        else m_pos.setY(floor);                                                   // 工作列彈出／收起：直接跟著
        if (m_mode == Mode::Walk) {
            const double step = 1.1 + m_scale * 0.25;
            m_pos.rx() += m_dir * step;
            const bool past = m_dir > 0 ? m_pos.x() + width() > a.right() + 1 : m_pos.x() < a.left();
            if (past) {
                // 隔壁還有螢幕就走過去，沒有就回頭
                const QPoint beyond(m_dir > 0 ? a.right() + 40 : a.left() - 40, a.center().y());
                if (!QApplication::screenAt(beyond)) { m_dir = -m_dir; m_pos.rx() += m_dir * step * 2; }
            }
        }
        if (!dash && !m_game->active() && m_clock.elapsed() > m_modeUntil) chooseNext();   // 遊戲中寵物不亂跑
    }
    move(m_pos.toPoint());
    m_game->step();
    if (dash) m_dash->follow();
    if (m_bubble.isVisible()) m_bubble.follow(QPoint(x() + width() / 2, y()));
    update();
}

QString DeskPet::frameKey() const {
    const char *k = "idle";
    switch (m_mode) {
    case Mode::Walk: k = "walk"; break;
    case Mode::Sit: k = "sit"; break;
    case Mode::Sleep: k = "sleep"; break;
    case Mode::Happy: k = "happy"; break;
    case Mode::Grab: case Mode::Fall: k = "grab"; break;
    case Mode::Dizzy: k = "dizzy"; break;
    case Mode::Idle: k = (m_frame % 90 < 4) ? "blink" : "idle"; break;
    }
    return QLatin1String(k) + QLatin1String(m_dir > 0 ? "R" : "L");
}

void DeskPet::paintEvent(QPaintEvent *) {
    const QJsonObject sp = m_sprites.value("species").toObject().value(m_species).toObject();
    const QJsonArray frames = sp.value("frames").toObject().value(frameKey()).toArray();
    if (frames.isEmpty()) return;
    const QImage img = spriteImage(frames.at((m_frame / 5) % frames.size()).toArray(),
                                   sp.value("colors").toObject().value(m_color).toObject());
    QPainter p(this);
    p.drawImage(rect(), img);
}

void DeskPet::closeEvent(QCloseEvent *e) { e->ignore(); }

QImage DeskPet::portrait(const QString &action, int tick) const {
    const QJsonObject sp = m_sprites.value("species").toObject().value(m_species).toObject();
    const QJsonArray frames = sp.value("frames").toObject().value(action + "R").toArray();
    if (frames.isEmpty()) return QImage();
    return spriteImage(frames.at(tick % frames.size()).toArray(), sp.value("colors").toObject().value(m_color).toObject());
}

DeskPet::PetBody DeskPet::body(const QString &action, int tick) const {
    PetBody b;
    const QJsonObject sp = m_sprites.value("species").toObject().value(m_species).toObject();
    const QJsonObject pal = sp.value("colors").toObject().value(m_color).toObject();
    const QJsonObject fr = sp.value("frames").toObject();
    auto rowsOf = [&](const QString &key, int t) {
        const QJsonArray a = fr.value(key).toArray();
        return a.isEmpty() ? QJsonArray() : a.at(t % a.size()).toArray();
    };
    QJsonArray rows = rowsOf(action + "R", tick);
    const QJsonArray idle = rowsOf(QStringLiteral("idleR"), 0);
    if (rows.isEmpty()) rows = idle;
    if (rows.isEmpty()) return b;
    int eye = -1;
    for (int y = 0; y < idle.size() && eye < 0; ++y) if (idle.at(y).toString().contains('E')) eye = y;
    // 表情只換臉（眼睛附近），身體下半一律用待機的樣子，不然開心時的嘴巴會跑到面板最下面
    const int faceRows = (eye < 0 ? 0 : eye + 3);
    QImage img(kSpriteW, kSpriteRows, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    auto colorOf = [&](QChar ch) {
        const QJsonArray c = pal.value(QString(ch)).toArray();
        return c.size() == 3 ? QColor(c[0].toInt(), c[1].toInt(), c[2].toInt()) : QColor();
    };
    for (int y = 0; y < rows.size() && y < kSpriteRows; ++y) {
        const QString row = (y < faceRows || faceRows == 0 ? rows : idle).at(y).toString();
        for (int x = 0; x < row.size() && x < kSpriteW; ++x) {
            if (row.at(x) == 'T' && sp.value("tintable").toBool()) continue;           // 尾巴拉伸會很怪，拿掉
            const QColor c = colorOf(row.at(x));
            if (c.isValid()) img.setPixelColor(x, y, c);
        }
    }
    // 輪廓重畫：凡是鄰著空白的像素都換成輪廓色，拿掉尾巴後邊緣才完整
    const QColor outline = colorOf('O');
    QImage fixed = img;
    auto empty = [&](int x, int y) { return x < 0 || y < 0 || x >= kSpriteW || y >= kSpriteRows || img.pixelColor(x, y).alpha() == 0; };
    for (int y = 0; y < kSpriteRows; ++y)
        for (int x = 0; x < kSpriteW; ++x)
            if (!empty(x, y) && outline.isValid() && (empty(x - 1, y) || empty(x + 1, y) || empty(x, y - 1) || empty(x, y + 1)))
                fixed.setPixelColor(x, y, outline);
    QRect box;
    for (int y = 0; y < kSpriteRows; ++y)
        for (int x = 0; x < kSpriteW; ++x)
            if (fixed.pixelColor(x, y).alpha() > 0) box = box.isNull() ? QRect(x, y, 1, 1) : box.united(QRect(x, y, 1, 1));
    if (box.isNull()) return b;
    b.crop = box;
    b.img = fixed.copy(box);
    b.eyeRow = qBound(0, (eye < 0 ? box.height() / 2 : eye) - box.y(), box.height() - 5);
    return b;
}

// 身體最常出現的顏色（略過黑色輪廓與眼睛）
QColor DeskPet::bodyColor() const {
    const QImage img = portrait(QStringLiteral("idle"), 0);
    QHash<QRgb, int> count;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QColor c = img.pixelColor(x, y);
            if (c.alpha() > 200 && c.lightnessF() > 0.22) ++count[c.rgb()];
        }
    QRgb best = 0; int n = 0;
    for (auto it = count.cbegin(); it != count.cend(); ++it) if (it.value() > n) { n = it.value(); best = it.key(); }
    return n ? QColor(best) : QColor("#9a6b3f");
}

void DeskPet::setHeld(bool held) {
    if (held == m_held) return;
    m_held = held;
    if (held) {
        m_heldWasVisible = isVisible();
        hide();
        m_bubble.hide();
    } else if (m_heldWasVisible && setting("petEnabled", true).toBool() && !m_fullscreen) {
        show();
        setMode(Mode::Happy, 2500);
        raise();
    }
}

void DeskPet::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) return;
    m_grabOffset = e->globalPosition().toPoint() - pos();
    m_lastMouse = e->globalPosition().toPoint();
    m_velocity = QPointF();
    m_dragged = false;
    m_mouseClock.start();
    setMode(Mode::Grab, 0);
    setCursor(Qt::ClosedHandCursor);
    update();
}

void DeskPet::mouseMoveEvent(QMouseEvent *e) {
    if (m_mode != Mode::Grab) return;
    const QPoint g = e->globalPosition().toPoint();
    const QPointF d = g - m_lastMouse;
    if (d.manhattanLength() > 2) m_dragged = true;
    const double ms = qMax<qint64>(8, m_mouseClock.restart());
    m_velocity = m_velocity * 0.4 + d * (kTickMs / ms) * 0.6;       // 甩出去的速度
    m_lastMouse = g;
    m_pos = g - m_grabOffset;
    move(m_pos.toPoint());
}

void DeskPet::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton || m_mode != Mode::Grab) return;
    setCursor(Qt::OpenHandCursor);
    if (!m_dragged) {                                              // 摸一下：開心，順便報告現況
        setMode(Mode::Happy, 2000);
        m_bubble.hide();
        m_dash->popup();
        return;
    }
    if (m_mouseClock.elapsed() > 120) m_velocity = QPointF();
    m_velocity.setX(qBound(-40.0, m_velocity.x(), 40.0));
    m_velocity.setY(qBound(-40.0, m_velocity.y(), 40.0));
    setMode(Mode::Fall, 0);
}

void DeskPet::contextMenuEvent(QContextMenuEvent *e) { m_menu->popup(e->globalPos()); }

// ───────────────────────── 系統匣／右鍵選單 ─────────────────────────
bool DeskPet::mainHidden() const {
    auto *w = qobject_cast<QWindow *>(m_window);
    return w && (!w->isVisible() || (w->windowState() & Qt::WindowMinimized));
}

bool DeskPet::locked() const { return m_window->property("locked").toBool(); }

void DeskPet::showMainWindow(int page) {
    if (page >= 0) QMetaObject::invokeMethod(m_window, "go", Q_ARG(QVariant, QVariant(page)));
    QMetaObject::invokeMethod(m_window, "showFull");
}

void DeskPet::startFocus(int minutes) {
    m_focusUntil = minutes > 0 ? QDateTime::currentDateTime().addSecs(minutes * 60) : QDateTime();
    if (minutes > 0) {
        m_focus.start(minutes * 60 * 1000);
        say(QStringLiteral("開始專注 %1 分鐘，我安靜陪你。").arg(minutes), -1);
    } else {
        m_focus.stop();
    }
}

void DeskPet::onWantsAttention() { showMainWindow(); }   // 開出瀏覽器：要看得到，只能在完整視窗裡

bool DeskPet::autostart() const {
    return QSettings(QString::fromLatin1(kRunKey), QSettings::NativeFormat).contains("CoolDesktop");
}

void DeskPet::setAutostart(bool on) {
    QSettings reg(QString::fromLatin1(kRunKey), QSettings::NativeFormat);
    if (!on) reg.remove("CoolDesktop");
    else reg.setValue("CoolDesktop", "\"" + QDir::toNativeSeparators(QApplication::applicationFilePath()) + "\" --tray");   // 開機只出現寵物和系統匣
}

void DeskPet::onHiddenToTray() {
    if (m_toldTray || !m_tray) return;
    m_toldTray = true;
    m_tray->showMessage(QStringLiteral("還在這裡"),
                        QStringLiteral("視窗收到系統匣了。點圖示打開，按右鍵可以結束程式。"), m_tray->icon(), 5000);
}

// 選單的外觀跟著目前的寵物：底色、文字色、強調色取自牠現在的毛色，字體依品種挑選。
void DeskPet::styleMenu() {
    const QJsonObject sp = m_sprites.value("species").toObject().value(m_species).toObject();
    const QJsonObject pal = sp.value("colors").toObject().value(m_color).toObject();
    auto colorOf = [&](const char *key, const QColor &fallback) {
        const QJsonArray c = pal.value(QString(QLatin1String(key))).toArray();
        return c.size() == 3 ? QColor(c[0].toInt(), c[1].toInt(), c[2].toInt()) : fallback;
    };
    const QColor body = colorOf("B", QColor("#c9a46a"));
    float h, sat, l;
    body.getHslF(&h, &sat, &l);
    if (h < 0) h = 0.1f;                                           // 灰階（熊貓、白色）沒有色相：用暖米色當底
    const bool neutral = sat < 0.12f;
    if (neutral) { h = 0.10f; }
    auto hsl = [&](float s, float light) { return QColor::fromHslF(h, qBound(0.f, s, 1.f), qBound(0.f, light, 1.f)); };
    const float s0 = neutral ? 0.30f : qMin(sat, 0.55f);
    const QColor bg = hsl(s0 * 0.75f, 0.955f), hover = hsl(s0, 0.86f), line = hsl(s0 * 0.7f, 0.84f);
    const QColor ink = hsl(s0 * 0.9f, 0.16f), muted = hsl(s0 * 0.5f, 0.45f);
    const QColor accent = hsl(qMax(s0, 0.40f), 0.40f), border = hsl(s0, 0.72f);

    // 字體：每個品種一個個性，找不到就退回預設
    static const QHash<QString, QStringList> fonts = {
        { "cat", { "Microsoft JhengHei UI" } }, { "dog", { "Microsoft JhengHei UI" } }, { "rabbit", { "Microsoft JhengHei UI Light", "Microsoft JhengHei UI" } },
        { "fox", { "DFKai-SB", "標楷體", "Microsoft JhengHei UI" } }, { "panda", { "DFKai-SB", "標楷體", "Microsoft JhengHei UI" } },
        { "penguin", { "Bahnschrift", "Microsoft JhengHei UI" } }, { "chick", { "Segoe UI Semibold", "Microsoft JhengHei UI" } },
        { "slime", { "Segoe UI Variable Text", "Microsoft JhengHei UI" } } };
    QString family = QStringLiteral("Microsoft JhengHei UI");
    const QStringList have = QFontDatabase::families();
    for (const QString &f : fonts.value(m_species)) if (have.contains(f)) { family = f; break; }
    const bool serif = family == "DFKai-SB" || family == "標楷體";
    const int px = serif ? 15 : 14;

    // 子選單的小箭頭：用強調色畫一個，存成圖檔給樣式表用
    QImage arrow(16, 16, QImage::Format_ARGB32);
    arrow.fill(Qt::transparent);
    {
        QPainter p(&arrow);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(accent, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({ QPointF(5.5, 3.5), QPointF(10.5, 8), QPointF(5.5, 12.5) }));
    }
    const QString arrowPath = QDir::temp().filePath(QStringLiteral("cool_menu_arrow_%1.png").arg(accent.name().mid(1)));
    arrow.save(arrowPath);

    const QString css = QStringLiteral(
        "QMenu{background:%1;border:1px solid %2;border-radius:14px;padding:6px;font-family:'%3';font-size:%4px;}"
        "QMenu::item{padding:7px 30px 7px 26px;margin:1px 2px;border-radius:9px;color:%5;background:transparent;}"
        "QMenu::item:selected{background:%6;color:%5;}"
        "QMenu::item:disabled{color:%7;}"
        "QMenu::separator{height:1px;background:%8;margin:5px 12px;}"
        "QMenu::indicator{width:8px;height:8px;left:9px;border-radius:4px;}"
        "QMenu::indicator:checked{background:%9;}"
        "QMenu::right-arrow{image:url(%10);width:16px;height:16px;margin-right:8px;}"
        "QLabel#petMenuName{color:%5;font-size:%11px;font-weight:600;background:transparent;}"
        "QLabel#petMenuSub{color:%7;font-size:12px;background:transparent;}")
        .arg(bg.name(), border.name(), family).arg(px).arg(ink.name(), hover.name(), muted.name(), line.name(), accent.name(),
             QString(arrowPath).replace('\\', '/')).arg(px + 3);
    m_menu->setStyleSheet(css);
    auto frame = [](QMenu *m) {
        m->setWindowFlags(m->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
        m->setAttribute(Qt::WA_TranslucentBackground);
    };
    frame(m_menu);
    for (QMenu *m : m_menu->findChildren<QMenu *>()) frame(m);
}

void DeskPet::buildMenu() {
    qDeleteAll(m_menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
    m_menu->clear();
    {   // 選單最上面：寵物的臉和名字，一眼看出這是誰的選單
        const QJsonObject all = m_sprites.value("species").toObject();
        auto *w = new QWidget;
        w->setStyleSheet("QWidget{background:transparent;}");
        auto *row = new QHBoxLayout(w);
        row->setContentsMargins(10, 6, 12, 6);
        row->setSpacing(10);
        auto *face = new QLabel;
        const QImage pic = portrait(QStringLiteral("idle"), 0);
        if (!pic.isNull()) face->setPixmap(QPixmap::fromImage(pic.scaled(pic.width() * 2, pic.height() * 2, Qt::KeepAspectRatio, Qt::FastTransformation)));
        face->setStyleSheet("background:transparent;");
        auto *col = new QVBoxLayout;
        col->setSpacing(0);
        auto *nm = new QLabel(m_name);
        nm->setObjectName("petMenuName");
        auto *sub = new QLabel(all.value(m_species).toObject().value("label").toString() + QStringLiteral("　在桌面上"));
        sub->setObjectName("petMenuSub");
        col->addWidget(nm);
        col->addWidget(sub);
        row->addWidget(face);
        row->addLayout(col);
        row->addStretch();
        auto *wa = new QWidgetAction(m_menu);
        wa->setDefaultWidget(w);
        m_menu->addAction(wa);
        m_menu->addSeparator();
    }
    auto add = [this](QMenu *m, const QString &text, std::function<void()> fn) {
        return m->addAction(text, this, fn);
    };
    const bool secret = locked();
    // 鎖定中只能打開畫面解鎖，不能從選單直接操作資料
    if (!secret) {
        add(m_menu, QStringLiteral("儀表板"), [this] { m_dash->popup(); });
        QMenu *mini = m_menu->addMenu(QStringLiteral("袖珍頁面"));
        const std::pair<const char *, PetDash::Page> pages[] = {
            { "報表", PetDash::Page::Reports }, { "帳號", PetDash::Page::Accounts }, { "課程", PetDash::Page::Courses },
            { "工作紀錄", PetDash::Page::Work }, { "指令搜尋", PetDash::Page::Quick }, { "迷你終端機", PetDash::Page::Terminal },
            { "設定", PetDash::Page::Settings }, { "說明", PetDash::Page::Help } };
        for (const auto &pg : pages) add(mini, QString::fromUtf8(pg.first), [this, page = pg.second] { m_dash->popup(page); });
        m_menu->addSeparator();

        const QVariantList accounts = m_backend->accounts();
        const int current = m_backend->property("selected").toInt();
        QMenu *acc = m_menu->addMenu(QStringLiteral("帳號"));
        auto *group = new QActionGroup(acc);
        for (int i = 0; i < accounts.size(); ++i) {
            const QVariantMap a = accounts.at(i).toMap();
            const bool expired = a.value("cookie").toString() == "expired";
            QAction *act = add(acc, a.value("name").toString() + (expired ? QStringLiteral("（已過期）") : QString()),
                               [this, i] { m_backend->select(i); });
            act->setCheckable(true);
            act->setChecked(i == current);
            group->addAction(act);
        }
        acc->addSeparator();
        if (!accounts.isEmpty())
            add(acc, QStringLiteral("重新登入目前帳號（背景）"), [this] { m_backend->loginSelected(QStringLiteral("headless")); });
        add(acc, QStringLiteral("新增帳號…"), [this] { m_dash->popup(PetDash::Page::AddAccount); });
        add(acc, QStringLiteral("重新讀取帳號與紀錄"), [this] { m_backend->refresh(); });

        QMenu *course = m_menu->addMenu(QStringLiteral("開啟課程"));
        QStringList categories;
        QHash<QString, QVariantList> urls;
        for (const QVariant &v : m_backend->courses()) {
            const QVariantMap c = v.toMap();
            const QString cat = c.value("category").toString();
            if (!urls.contains(cat)) categories << cat;
            urls[cat].append(c.value("url"));
        }
        for (const QString &cat : categories) {
            const QVariantList list = urls.value(cat);
            QMenu *m = course->addMenu(QStringLiteral("%1（%2）").arg(cat).arg(list.size()));
            add(m, QStringLiteral("整組開啟（看得到瀏覽器，會開應用程式）"),
                [this, list, cat] { m_backend->openCourses(list, QStringLiteral("headed"), QStringLiteral("分類「%1」").arg(cat)); });
            add(m, QStringLiteral("整組開啟（在背景）"),
                [this, list, cat] { m_backend->openCourses(list, QStringLiteral("headless"), QStringLiteral("分類「%1」").arg(cat)); });
        }
        if (!categories.isEmpty()) course->addSeparator();
        add(course, QStringLiteral("管理課程網址…"), [this] { m_dash->popup(PetDash::Page::Courses); });

        QMenu *report = m_menu->addMenu(QStringLiteral("學習時數"));
        add(report, QStringLiteral("更新本月報表"), [this] { m_backend->refreshReports(); });
        add(report, QStringLiteral("查看報表"), [this] { m_dash->popup(PetDash::Page::Reports); });
        for (const auto &f : { std::pair{ "txt", "匯出文字檔" }, std::pair{ "csv", "匯出 CSV" }, std::pair{ "json", "匯出 JSON" } })
            add(report, QString::fromUtf8(f.second), [this, fmt = QString::fromLatin1(f.first)] { m_backend->exportReport(fmt); });
        add(report, QStringLiteral("打開匯出資料夾"), [this] { m_backend->openFolder(m_backend->property("exportDir")); });

        QMenu *running = m_menu->addMenu(QStringLiteral("正在執行"));
        for (const QVariant &v : m_backend->property("sessions").toList()) {
            const QVariantMap s = v.toMap();
            if (s.value("status").toString() != "active") continue;
            add(running, QStringLiteral("停止：%1").arg(s.value("label").toString()),
                [this, id = s.value("id")] { m_backend->stopSession(id); });
        }
        if (running->isEmpty()) running->addAction(QStringLiteral("目前沒有"))->setEnabled(false);
    }

    {
        QMenu *game = m_menu->addMenu(m_game->active() ? QStringLiteral("小遊戲（進行中）") : QStringLiteral("小遊戲"));
        for (auto s : { PetGame::Sport::Basket, PetGame::Sport::Soccer, PetGame::Sport::Badminton })
            add(game, QStringLiteral("%1（60 秒）").arg(PetGame::sportName(s)), [this, s] { m_game->start(s); });
        if (m_game->active()) add(game, QStringLiteral("結束這一局"), [this] { m_game->stop(); });
        game->addSeparator();
        add(game, QStringLiteral("多人連線…"), [this] { m_dash->popup(PetDash::Page::Games); });
        game->addAction(QStringLiteral("累積積分：%1").arg(m_game->points()))->setEnabled(false);
    }
    QMenu *focus = m_menu->addMenu(m_focusUntil.isValid()
        ? QStringLiteral("專注鐘（剩 %1 分）").arg((QDateTime::currentDateTime().secsTo(m_focusUntil) + 59) / 60)
        : QStringLiteral("專注鐘"));
    if (m_focusUntil.isValid()) add(focus, QStringLiteral("停止"), [this] { startFocus(0); });
    else for (int minutes : { 15, 25, 50 })
        add(focus, QStringLiteral("專注 %1 分鐘").arg(minutes), [this, minutes] { startFocus(minutes); });

    if (!secret) add(m_menu, m_backend->property("dark").toBool() ? QStringLiteral("切換成淺色") : QStringLiteral("切換成深色"), [this] {
        m_backend->setScheme(m_backend->property("seed"), m_backend->property("variant"),
                             !m_backend->property("dark").toBool(), m_backend->property("contrast"));
    });
    m_menu->addSeparator();

    QMenu *pet = m_menu->addMenu(QStringLiteral("寵物：%1").arg(m_name));
    const bool on = setting("petEnabled", true).toBool();
    add(pet, on ? QStringLiteral("讓牠休息（收起來）") : QStringLiteral("叫牠出來"), [this, on] { setSetting("petEnabled", !on); });
    add(pet, QStringLiteral("改名字…"), [this] {
        bool ok = false;
        const QString t = QInputDialog::getText(nullptr, QStringLiteral("幫寵物取名字"),
            QStringLiteral("新名字（最多 12 個字，留空＝改回預設）："), QLineEdit::Normal, m_name, &ok);
        if (ok) setSetting("petName", t.trimmed().left(12));
    });
    add(pet, QStringLiteral("叫牠過來"), [this] {
        const QRect a = QApplication::screenAt(QCursor::pos()) ? QApplication::screenAt(QCursor::pos())->availableGeometry() : area();
        m_pos = QPointF(qBound(a.left(), QCursor::pos().x() - width() / 2, a.right() - width()), a.center().y());
        m_velocity = QPointF();
        setSetting("petEnabled", true);
        setMode(Mode::Fall, 0);
    });
    auto choices = [&](const QString &title, const char *key, const QList<QPair<QString, QString>> &items, const QString &current) {
        QMenu *m = pet->addMenu(title);
        auto *group = new QActionGroup(m);
        for (const auto &it : items) {
            QAction *act = add(m, it.second, [this, key, v = it.first] { setSetting(key, v); });
            act->setCheckable(true);
            act->setChecked(it.first == current);
            group->addAction(act);
        }
    };
    const QJsonObject all = m_sprites.value("species").toObject();
    QList<QPair<QString, QString>> species, tints;
    for (const auto &v : m_sprites.value("order").toArray())
        species.append({ v.toString(), all.value(v.toString()).toObject().value("label").toString() });
    for (const auto &v : m_sprites.value("tints").toArray()) tints.append({ v.toArray().at(0).toString(), v.toArray().at(1).toString() });
    choices(QStringLiteral("面板樣式"), "petDashStyle", { { "body", QStringLiteral("寵物身體（放大成面板）") }, { "card", QStringLiteral("簡約卡片") } },
            setting("petDashStyle", "body").toString());
    {
        QAction *an = add(pet, QStringLiteral("展開與收起動畫"), [this] { setSetting("petDashAnim", !setting("petDashAnim", true).toBool()); });
        an->setCheckable(true);
        an->setChecked(setting("petDashAnim", true).toBool());
    }
    choices(QStringLiteral("品種"), "petSpecies", species, m_species);
    if (all.value(m_species).toObject().value("tintable").toBool()) choices(QStringLiteral("毛色"), "petColor", tints, m_color);
    choices(QStringLiteral("大小"), "petSize", { { "small", QStringLiteral("小") }, { "medium", QStringLiteral("中") }, { "large", QStringLiteral("大") } },
            setting("petSize", "medium").toString());

    const bool reminders = setting("petReminders", true).toBool();
    QAction *r = add(m_menu, QStringLiteral("寵物提醒"), [this, reminders] { setSetting("petReminders", !reminders); });
    r->setCheckable(true);
    r->setChecked(reminders);
    const bool muted = m_muteUntil > QDateTime::currentDateTime();
    add(m_menu, muted ? QStringLiteral("解除勿擾") : QStringLiteral("勿擾 1 小時"), [this, muted] {
        m_muteUntil = muted ? QDateTime() : QDateTime::currentDateTime().addSecs(3600);
        if (!muted) m_bubble.hide();
    });
    const bool autostartOn = autostart();
    QAction *boot = add(m_menu, QStringLiteral("開機時自動啟動"), [this, autostartOn] { setAutostart(!autostartOn); });
    boot->setCheckable(true);
    boot->setChecked(autostartOn);
    m_menu->addSeparator();
    add(m_menu, secret ? QStringLiteral("開啟應用程式解鎖") : QStringLiteral("開啟應用程式"), [this] { showMainWindow(); });
    add(m_menu, QStringLiteral("結束程式"), [] { QApplication::quit(); });
    styleMenu();
}

// ───────────────────────── 提醒 ─────────────────────────
void DeskPet::say(const QString &text, int page) {
    if (m_dash->isVisible()) { m_dash->flash(text); return; }     // 儀表板開著：說在儀表板上
    if (!isVisible()) {
        if (m_tray) m_tray->showMessage(m_name, text, m_tray->icon(), 8000);
        return;
    }
    m_bubble.say(text, QPoint(x() + width() / 2, y()), page);
}

void DeskPet::greet() {
    const int h = QTime::currentTime().hour();
    const QString hello = h < 5 ? QStringLiteral("這麼晚還在") : h < 11 ? QStringLiteral("早安") : h < 18 ? QStringLiteral("午安") : QStringLiteral("晚安");
    if (isVisible()) say(QStringLiteral("%1！我是 %2。抓得起來、丟得出去，右鍵有選單。").arg(hello, m_name), -1);
}

// 挑一件現在該說的事。forced＝使用者自己摸牠，不管冷卻時間。
bool DeskPet::nextReminder(QString *text, int *page, QString *id, bool forced) {
    const QDateTime now = QDateTime::currentDateTime();
    auto due = [&](const QString &key, int hours) {
        return forced || !m_said.contains(key) || m_said.value(key).secsTo(now) >= hours * 3600;
    };
    auto give = [&](const QString &key, const QString &t, int p) { *id = key; *text = t; *page = p; return true; };

    const QVariantList accounts = m_backend->accounts();
    if (accounts.isEmpty())
        return due("account", 4) && give("account", QStringLiteral("還沒有帳號。點我去新增第一個吧。"), 1);
    int expired = 0;
    for (const QVariant &a : accounts) if (a.toMap().value("cookie").toString() == "expired") ++expired;
    if (expired && due("cookie", 6))
        return give("cookie", QStringLiteral("有 %1 個帳號的登入過期了，點我去重新登入。").arg(expired), 1);

    const QDate today = now.date();
    const QString month = today.toString(QStringLiteral("yyyy-MM"));
    const int threshold = setting("reportThreshold", 720).toInt();
    bool haveMonth = false;
    double minutes = 0;
    for (const QVariant &v : m_backend->reports())
        if (v.toMap().value("month").toString() == month) { haveMonth = true; minutes = v.toMap().value("platform").toDouble(); }
    const QDateTime updated = QDateTime::fromString(m_backend->reportUpdated(), Qt::ISODate);
    const QString asOf = updated.isValid() ? QStringLiteral("（%1 的資料）").arg(updated.toString("M/d")) : QString();
    if (haveMonth && threshold > 0) {
        if (minutes >= threshold) {
            if (due("done-" + month, 24 * 40))
                return give("done-" + month, QStringLiteral("本月門檻達成了！辛苦了。"), 3);
        } else if (due("progress", 20)) {
            const int left = int(threshold - minutes), days = today.daysInMonth() - today.day() + 1;
            return give("progress", QStringLiteral("本月還差 %1 小時 %2 分，含今天剩 %3 天%4。每天一點就好。")
                                        .arg(left / 60).arg(left % 60).arg(days).arg(asOf), 3);
        }
    }
    if ((!haveMonth || (updated.isValid() && updated.daysTo(now) >= 3)) && due("stale", 24))
        return give("stale", QStringLiteral("學習時數好幾天沒更新了，點我去報表頁抓最新的。"), 3);

    bool openedToday = false;
    for (const QVariant &c : m_backend->courses())
        if (QDateTime::fromString(c.toMap().value("openedAt").toString(), Qt::ISODate).date() == today) openedToday = true;
    if (!openedToday && now.time().hour() >= 19 && !m_backend->courses().isEmpty() && due("study", 20))
        return give("study", QStringLiteral("今天還沒開過課程。先學 5 分鐘就好？"), 2);
    return false;
}

void DeskPet::remind() {
    const int idle = idleSeconds();
    if (idle >= 300) m_activeMinutes = 0;                          // 離開超過 5 分鐘就算休息過了
    else if (idle < 90) ++m_activeMinutes;

    const QDateTime now = QDateTime::currentDateTime();
    if (!setting("petReminders", true).toBool() || m_muteUntil > now || m_fullscreen || idle >= 90
        || m_focusUntil.isValid() || m_dash->isVisible()) return;
    if (m_lastSaid.isValid() && m_lastSaid.secsTo(now) < 10 * 60) return;      // 最多十分鐘開口一次

    QString text, id;
    int page = -1;
    const int hour = now.time().hour();
    if (m_activeMinutes >= 45) {
        text = QStringLiteral("已經連續用電腦 %1 分鐘了。看遠方 20 秒、喝口水吧。").arg(m_activeMinutes);
        m_activeMinutes = 0;
        id = "rest";
    } else if ((hour >= 23 || hour < 5) && (!m_said.contains("night") || m_said.value("night").secsTo(now) > 12 * 3600)) {
        text = QStringLiteral("很晚了。睡飽了，單字才記得住。");
        id = "night";
    } else if (!nextReminder(&text, &page, &id, false)) {
        return;
    }
    m_said[id] = now;
    m_lastSaid = now;
    setMode(Mode::Happy, 2500);
    say(text, page);
}
