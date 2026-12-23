#include "petmenu.h"
#include "backend.h"
#include "deskpet.h"
#include "petdash.h"

#define NOMINMAX
#include <windows.h>
#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QWidgetAction>
#include <cmath>

// 寵物身體外殼（petdash.cpp）
int headPxOf(const DeskPet::PetBody &b, double cell);
void drawShell(QPainter &p, const DeskPet::PetBody &b, const QRectF &r, double cell);

namespace {
constexpr int kMargin = 22;                 // 留給陰影
constexpr int kOpenMs = 300, kStagger = 16, kCloseMs = 130, kPageMs = 190;
constexpr double kPi = 3.14159265358979;

double clamp01(double v) { return qBound(0.0, v, 1.0); }
double easeOut(double t) { t = clamp01(t); return 1 - std::pow(1 - t, 3); }
double easeBack(double t) { t = clamp01(t); return 1 + 2.5 * std::pow(t - 1, 3) + 1.5 * std::pow(t - 1, 2); }     // 衝過頭一點再彈回來

QString prop(const QAction *a, const char *key) { return a->property(key).toString(); }
bool usable(const QAction *a) { return !a->isSeparator() && !qobject_cast<const QWidgetAction *>(a); }

}

namespace PetPaint {
void shadow(QPainter &p, const QRectF &r, double radius, const QColor &c, int size, double strength) {
    p.setPen(Qt::NoPen);
    for (int i = size; i > 0; i -= 2) {
        QColor k = c;
        k.setAlphaF(strength * std::pow(1.0 - double(i) / (size + 1), 2) * 0.32);
        p.setBrush(k);
        p.drawRoundedRect(r.adjusted(-i, -i + 4, i, i + 4), radius + i, radius + i);
    }
}

// 珍珠面：上亮下深，邊緣一圈高光
void pearl(QPainter &p, const QRectF &r, double radius, const QColor &top, const QColor &bottom) {
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, top);
    g.setColorAt(1, bottom);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(r, radius, radius);
    QLinearGradient rim(r.topLeft(), r.bottomLeft());
    rim.setColorAt(0, QColor(255, 255, 255, 215));
    rim.setColorAt(0.5, QColor(255, 255, 255, 30));
    rim.setColorAt(1, QColor(255, 255, 255, 90));
    p.setPen(QPen(QBrush(rim), 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r.adjusted(1, 1, -1, -1), radius - 1, radius - 1);
}

void icon(QPainter &p, const QRectF &r, const QString &name, int px, const QColor &c, bool fill) {
    QFont f(QStringLiteral("Material Symbols Rounded"));
    f.setPixelSize(px);
    f.setVariableAxis("FILL", fill ? 1 : 0);
    f.setVariableAxis("wght", 500);
    p.setFont(f);
    p.setPen(c);
    p.drawText(r, Qt::AlignCenter, name);
}
}
using namespace PetPaint;

QList<QPair<QString, QString>> PetMenu::styles() {
    return { { "body", QStringLiteral("寵物身體") }, { "bubbles", QStringLiteral("水滴環繞") }, { "grid", QStringLiteral("控制中心") },
             { "list", QStringLiteral("圓角清單") }, { "dock", QStringLiteral("懸浮列") }, { "classic", QStringLiteral("經典") } };
}

PetMenu::PetMenu(DeskPet *pet) : m_pet(pet) {
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    m_anim.setInterval(15);
    connect(&m_anim, &QTimer::timeout, this, &PetMenu::step);
    // 點到選單以外的地方（桌面、別的程式）就收起。透明的地方也算外面
    connect(&m_watch, &QTimer::timeout, this, [this] {
        const int keys = GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON);
        const bool down = keys & 0x8001;                         // 0x0001：上次檢查之後按過，很短的輕點也不會漏掉
        if (down && !m_wasDown && !m_drag && !solid(mapFromGlobal(QPointF(QCursor::pos())))) dismiss();
        m_wasDown = keys & 0x8000;
    });
}

bool PetMenu::anim() const { return m_pet->setting("petDashAnim", true).toBool(); }

QMenu *PetMenu::menu() const {
    QMenu *m = m_pet->m_menu;
    for (int i : m_path) {
        const auto acts = m->actions();
        if (i >= acts.size() || !acts.at(i)->menu()) return nullptr;
        m = acts.at(i)->menu();
    }
    return m;
}

void PetMenu::open(const QRect &anchor, bool onPet) {
    if (isVisible() && !m_closing) { dismiss(); return; }
    if (m_closed.isValid() && m_closed.elapsed() < 250) return;      // 剛剛那一下就是用來收起的
    if (m_closing) hide();
    m_anchor = anchor;
    m_onPet = onPet;
    m_path.clear();
    m_scroll = 0;
    m_pet->buildMenu();
    m_open.start();
    m_page.invalidate();
    m_wasDown = true;
    relayout();
    show();
    raise();
    activateWindow();
    m_watch.start(30);
    wake();
    if (m_body) QTimer::singleShot(50, this, [this] { if (isVisible() && !m_closing) m_pet->setHeld(true); });      // 選單第一格畫好了，小的才藏起來
}

void PetMenu::dismiss() {
    if (!isVisible() || m_closing) return;
    if (!anim()) { hide(); return; }
    m_closing = true;
    m_open.start();
    wake();
}

void PetMenu::hideEvent(QHideEvent *) {
    m_anim.stop();
    m_watch.stop();
    m_closing = false;
    m_hot = m_down = -1;
    m_mag = 0;
    m_closed.start();
    m_drag = false;
    if (m_body && !m_handOver && !QCoreApplication::closingDown()) m_pet->setHeld(false);
}

void PetMenu::wake() { if (!m_anim.isActive()) m_anim.start(); update(); }

void PetMenu::step() {
    bool busy = false;
    if (m_closing) {
        if (m_open.elapsed() >= kCloseMs + (m_body ? 130 : 0)) { hide(); return; }
        if (m_body && m_open.elapsed() >= kCloseMs + 50) m_pet->setHeld(false);      // 縮到一樣大了：小的先出來，選單再收
        busy = true;
    } else if (anim() && m_open.elapsed() < kOpenMs + kStagger * m_items.size() + 30) busy = true;
    if (m_page.isValid()) { if (m_page.elapsed() < kPageMs) busy = true; else m_page.invalidate(); }
    for (int i = 0; i < m_items.size(); ++i) {
        const double to = i == m_hot ? 1 : 0;
        double &h = m_items[i].hover;
        if (std::abs(h - to) > 0.01) { h += (to - h) * 0.28; busy = true; } else h = to;
    }
    if (m_style == "dock" && m_path.isEmpty()) {
        const double to = m_hot >= 0 ? 1 : 0;
        if (std::abs(m_mag - to) > 0.01) { m_mag += (to - m_mag) * 0.25; busy = true; } else m_mag = to;
        magnify();
    }
    update();
    if (!busy) m_anim.stop();
}

// ───────────────────────── 排版 ─────────────────────────
void PetMenu::relayout() {
    const DeskPet::MenuLook k = m_pet->menuLook();
    m_bg = k.bg; m_soft = k.hover; m_line = k.line; m_ink = k.ink; m_muted = k.muted; m_accent = k.accent; m_border = k.border; m_family = k.family;
    m_style = m_pet->setting("petMenuStyle", "bubbles").toString();
    m_items.clear();
    m_header = m_view = m_card = QRectF();
    m_hot = m_down = -1;
    m_scrollMax = 0;
    while (!menu()) m_path.removeLast();
    const bool root = m_path.isEmpty();
    const DeskPet::PetBody shell = m_pet->body(QStringLiteral("idle"), 0);
    m_body = m_style == "body" && m_onPet && !shell.img.isNull();
    if (root && m_style == "bubbles") { layoutFan(); return; }
    if (root && m_style == "dock") { layoutDock(); return; }

    const QScreen *s = QApplication::screenAt(m_anchor.center());
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    const double x = kMargin, y = kMargin;
    double w = 300, left = x + 14, top = y + 14, inner = w - 28, foot = 14;
    if (m_body) {
        w = 36 * m_hs;
        left = x + 3 * m_hs + 9; inner = w - 2 * (3 * m_hs + 9); top = y + headPxOf(shell, m_hs) + 14; foot = 2 * m_hs + 10;
        auto mix = [](const QColor &a, const QColor &b, double t) {
            return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t);
        };
        m_soft = mix(k.hover, QColor("#fffdf8"), 0.62);                  // 直接寫在肚子上，按鈕要比毛色亮
        m_muted = mix(k.muted, k.ink, 0.5);
    }
    const double maxH = qMin(m_body ? 700.0 : 560.0, a.height() - 40.0) - (top - y) - foot;
    const double bottom = root ? layoutRoot(left, top, inner, !m_body) : layoutSub(left, top, inner, maxH);
    m_card = QRectF(x, y, w, bottom + foot - y);
    if (m_body) m_card.setHeight(std::ceil(m_card.height() / m_hs) * m_hs);      // 整數格，像素才不會大小不一
    place(m_card.size(), m_body);
}

void PetMenu::place(const QSizeF &card, bool overPet) {
    const QScreen *s = QApplication::screenAt(m_anchor.center());
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    const int w = int(card.width()), h = int(card.height());
    const int x = qBound(a.left() + 6, m_anchor.center().x() - w / 2, qMax(a.left() + 6, a.right() - w - 6));
    const int want = overPet ? m_anchor.bottom() - h + 1 : m_anchor.top() - h - 6;
    const int y = qBound(a.top() + 6, want, qMax(a.top() + 6, a.bottom() - h - (overPet ? 0 : 6)));
    setGeometry(x - kMargin, y - kMargin, w + 2 * kMargin, h + 2 * kMargin);
    m_origin = QPointF(m_anchor.center() - pos());
}

// 水滴繞著寵物排成兩圈：常用的在裡面，其他的在外面
void PetMenu::layoutFan() {
    constexpr double d = 62, r1 = 116, r2 = 196;
    QVector<QPair<QAction *, int>> in, out;
    const auto acts = menu()->actions();
    for (int i = 0; i < acts.size(); ++i)
        if (usable(acts.at(i))) (prop(acts.at(i), "kind") == "main" ? in : out).append({ acts.at(i), i });
    if (in.isEmpty()) in.swap(out);
    const double cx = r2 + d / 2 + kMargin, cy = r2 + d / 2 + kMargin;
    auto ring = [&](const QVector<QPair<QAction *, int>> &list, double r) {
        const int n = list.size();
        const double stepA = n > 1 ? qMin(kPi / (n - 1), 78 / r) : 0;
        for (int i = 0; i < n; ++i) {
            const double ang = -kPi / 2 + (i - (n - 1) / 2.0) * stepA;
            m_items.append({ Kind::Bubble, QRectF(cx + r * std::cos(ang) - d / 2, cy + r * std::sin(ang) - d / 2, d, d), list.at(i).first, list.at(i).second });
        }
    };
    ring(in, r1);
    ring(out, r2);
    const QScreen *s = QApplication::screenAt(m_anchor.center());
    const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
    const int half = int(r2 + d / 2) + 6;
    const int px = qBound(a.left() + half, m_anchor.center().x(), qMax(a.left() + half, a.right() - half));
    const int lift = m_onPet && qAbs(px - m_anchor.center().x()) > 30 ? m_anchor.height() : 0;      // 靠近螢幕邊緣時整圈往上，才不會蓋住牠
    const int py = qBound(a.top() + half, m_anchor.bottom() - 30 - lift, qMax(a.top() + half, a.bottom() - 34));
    setGeometry(px - int(cx), py - int(cy), int(cx * 2), int(cy + d / 2 + kMargin));
    m_origin = QPointF(m_anchor.center() - pos());
}

void PetMenu::layoutDock() {
    const auto acts = menu()->actions();
    for (int i = 0; i < acts.size(); ++i) if (usable(acts.at(i))) m_items.append({ Kind::Dock, QRectF(), acts.at(i), i });
    const double w = m_items.size() * 44 + 20 + 90;             // 90：放大時會變寬
    m_card = QRectF(kMargin, kMargin + 66, w, 58);
    place(QSizeF(w, 124), false);
    magnify();
}

void PetMenu::magnify() {
    const double cx = width() / 2.0, base = 44;
    const int n = m_items.size();
    const double x0 = cx - n * base / 2;
    double total = 0;
    QVector<double> ws(n);
    for (int i = 0; i < n; ++i) {
        const double dx = m_mouse.x() - (x0 + (i + 0.5) * base);
        ws[i] = base * (1 + 0.55 * m_mag * std::exp(-dx * dx / (58 * 58)));
        total += ws[i];
    }
    const double bottom = kMargin + 66 + 58 - 7;
    double x = cx - total / 2;
    for (int i = 0; i < n; ++i) { m_items[i].r = QRectF(x, bottom - ws[i], ws[i], ws[i]).adjusted(2, 2, -2, -2); x += ws[i]; }
    m_card = QRectF(cx - total / 2 - 10, kMargin + 66, total + 20, 58);
}

// 第一層：標題、主要功能（格子或清單）、開關、最下面兩顆
double PetMenu::layoutRoot(double x, double y, double w, bool face) {
    m_face = face;
    m_header = QRectF(x + (m_body ? 9 : 0), y, w - (m_body ? 18 : 0), face ? 60 : 42);
    y += m_header.height() + 10;
    QVector<QPair<QAction *, int>> body, toggles, ends;
    const auto acts = menu()->actions();
    for (int i = 0; i < acts.size(); ++i) {
        if (!usable(acts.at(i))) continue;
        const QString k = prop(acts.at(i), "kind");
        (k == "toggle" ? toggles : k == "end" ? ends : body).append({ acts.at(i), i });
    }
    if (m_style == "list") {
        for (const auto &e : body) { m_items.append({ Kind::Row, QRectF(x, y, w, 37), e.first, e.second }); y += 38; }
        y += 6;
    } else {
        const double gap = 8, tw = (w - 2 * gap) / 3, th = m_body ? 68 : 76;
        for (int i = 0; i < body.size(); ++i)
            m_items.append({ Kind::Tile, QRectF(x + (i % 3) * (tw + gap), y + (i / 3) * (th + gap), tw, th), body.at(i).first, body.at(i).second });
        y += (body.size() + 2) / 3 * (th + gap) + 2;
    }
    if (!toggles.isEmpty()) {
        const double tw = w / toggles.size();
        for (int i = 0; i < toggles.size(); ++i) m_items.append({ Kind::Toggle, QRectF(x + i * tw, y, tw, 62), toggles.at(i).first, toggles.at(i).second });
        y += 70;
    }
    for (int i = 0; i < ends.size(); ++i) {
        const double pw = (w - 8 * (ends.size() - 1)) / ends.size();
        m_items.append({ Kind::Pill, QRectF(x + i * (pw + 8), y, pw, 36), ends.at(i).first, ends.at(i).second });
    }
    return y + (ends.isEmpty() ? 0 : 36);
}

double PetMenu::layoutSub(double x, double y, double w, double maxH) {
    m_title = menu()->title();
    m_items.append({ Kind::Back, QRectF(x, y, w, 36) });
    y += 44;
    const auto acts = menu()->actions();
    double yy = y;
    int col = 0;
    for (int i = 0; i < acts.size(); ++i) {
        QAction *a = acts.at(i);
        if (a->isSeparator()) { yy += 9; continue; }
        if (!usable(a)) continue;
        Item it{ Kind::SubRow, QRectF(x, yy, w, 36), a, i };
        it.scrolls = true;
        if (a->property("pic").isValid()) {                     // 有圖的（品種、毛色）排成格子
            const double tw = (w - 18) / 4;
            it.kind = Kind::Pic;
            it.r = QRectF(x + col * (tw + 6), yy, tw, 66);
            if (++col == 4) { col = 0; yy += 72; }
        } else yy += 38;
        m_items.append(it);
    }
    if (col) yy += 72;
    const double all = yy - y, seen = qMin(all, qMax(120.0, maxH - 44));
    m_view = QRectF(x, y, w, seen);
    m_scrollMax = all - seen;
    m_scroll = qBound(0.0, m_scroll, m_scrollMax);
    return y + seen;
}

// ───────────────────────── 操作 ─────────────────────────
int PetMenu::itemAt(const QPointF &p) const {
    for (int i = m_items.size() - 1; i >= 0; --i) {
        const Item &it = m_items.at(i);
        if (it.a && !it.a->isEnabled()) continue;
        if (it.kind == Kind::Bubble) { if (QLineF(p, it.r.center()).length() <= it.r.width() / 2 + 3) return i; }
        else if (it.scrolls) { if (m_view.contains(p) && it.r.translated(0, -m_scroll).contains(p)) return i; }
        else if (it.r.contains(p)) return i;
    }
    return -1;
}

bool PetMenu::solid(const QPointF &p) const { return itemAt(p) >= 0 || m_card.contains(p); }

void PetMenu::setHover(int i) {
    if (i == m_hot) return;
    m_hot = i;
    setCursor(i >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    wake();
}

void PetMenu::mouseMoveEvent(QMouseEvent *e) {
    // 寵物身體：按住哪裡都能拖著牠走，沒移動才算點
    const QPoint g = e->globalPosition().toPoint();
    if (m_body && m_press && !m_drag && !m_closing && (g - m_pressAt).manhattanLength() > 7) {
        m_drag = true;
        m_down = -1;
        setHover(-1);
        setCursor(Qt::SizeAllCursor);
    }
    if (m_drag) {
        const QScreen *s = QApplication::screenAt(g);
        const QRect a = (s ? s : QApplication::primaryScreen())->availableGeometry();
        const QPoint want = g - m_grab + m_card.topLeft().toPoint();                      // 身體左上角
        const QPoint at(qBound(a.left(), want.x(), a.right() + 1 - int(m_card.width())), qBound(a.top(), want.y(), a.bottom() + 1 - int(m_card.height())));
        move(at - m_card.topLeft().toPoint());
        m_anchor.moveBottomLeft(QPoint(at.x() + int(m_card.width() - m_anchor.width()) / 2, at.y() + int(m_card.height()) - 1));
        m_pet->m_pos = m_anchor.topLeft();                       // 收起來時就縮回現在這個位置
        m_pet->move(m_anchor.topLeft());
        m_origin = QPointF(m_anchor.center() - pos());
        return;
    }
    m_mouse = e->position();
    setHover(itemAt(m_mouse));
    if (m_style == "dock" && m_path.isEmpty()) wake();
}

void PetMenu::leaveEvent(QEvent *) { setHover(-1); }

void PetMenu::mousePressEvent(QMouseEvent *e) {
    if (m_closing) return;
    m_down = e->button() == Qt::LeftButton ? itemAt(e->position()) : -1;
    m_press = e->button() == Qt::LeftButton && solid(e->position());
    m_pressAt = e->globalPosition().toPoint();
    m_grab = m_pressAt - pos();
    if (e->button() == Qt::RightButton && !m_path.isEmpty()) back();
    else if (!solid(e->position())) dismiss();
    update();
}

void PetMenu::mouseReleaseEvent(QMouseEvent *e) {
    const int i = m_down;
    m_down = -1;
    m_press = false;
    if (m_drag) { m_drag = false; setCursor(Qt::ArrowCursor); return; }
    update();
    if (i >= 0 && !m_closing && !m_handOver && itemAt(e->position()) == i) activate(i);
}

void PetMenu::wheelEvent(QWheelEvent *e) {
    if (m_scrollMax <= 0) return;
    m_scroll = qBound(0.0, m_scroll - e->angleDelta().y() / 2.0, m_scrollMax);
    update();
}

void PetMenu::keyPressEvent(QKeyEvent *e) {
    const int n = m_items.size();
    auto move = [&](int by) {
        for (int k = 0, i = m_hot; k < n; ++k) {
            i = i < 0 ? (by > 0 ? 0 : n - 1) : (i + by + n) % n;
            if (m_items.at(i).a && !m_items.at(i).a->isEnabled()) continue;
            m_mouse = m_items.at(i).r.center();
            setHover(i);
            if (m_items.at(i).scrolls) {                         // 捲到看得見
                const QRectF r = m_items.at(i).r;
                m_scroll = qBound(0.0, qBound(r.bottom() - m_view.bottom(), m_scroll, r.top() - m_view.top()), m_scrollMax);
            }
            return;
        }
    };
    switch (e->key()) {
    case Qt::Key_Escape: case Qt::Key_Backspace: if (m_path.isEmpty()) dismiss(); else back(); break;
    case Qt::Key_Down: case Qt::Key_Right: case Qt::Key_Tab: move(1); break;
    case Qt::Key_Up: case Qt::Key_Left: case Qt::Key_Backtab: move(-1); break;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space: if (m_hot >= 0) activate(m_hot); break;
    default: QWidget::keyPressEvent(e);
    }
}

void PetMenu::back() {
    if (m_path.isEmpty()) return;
    m_path.removeLast();
    m_scroll = 0;
    if (m_path.isEmpty()) m_open.start();
    m_page.start();
    relayout();
    wake();
}

void PetMenu::activate(int i) {
    const Item it = m_items.at(i);
    if (it.kind == Kind::Back) { back(); return; }
    if (!it.a || !it.a->isEnabled()) return;
    if (it.a->menu()) {
        m_path.append(it.index);
        m_scroll = 0;
        m_page.start();
        relayout();
        wake();
        return;
    }
    // 開關和多選一：留在原地讓人看到結果；其他的先收起選單再做事
    if (it.a->isCheckable() || it.a->property("stay").toBool()) {
        const QString was = m_style;
        const bool held = m_body;
        it.a->trigger();
        m_pet->buildMenu();
        if (m_onPet && !held) m_anchor = m_pet->geometry();
        if (m_pet->setting("petMenuStyle", "bubbles").toString() != was) {
            m_path.clear();
            if (held) m_pet->setHeld(false);
            hide();
            m_closed.invalidate();
            m_pet->showMenu();                                   // 換了樣子：馬上用新的樣子打開
            return;
        }
        const double y = m_scroll;
        relayout();
        m_scroll = qMin(y, m_scrollMax);
        wake();
        return;
    }
    if (m_body && it.a->property("panel").toBool()) {            // 同一隻寵物換上面板的內容：先換好再收掉選單，中間不會空一格
        m_handOver = true;
        m_pet->m_dash->takeOver();
        it.a->trigger();
        m_watch.stop();
        QTimer::singleShot(m_pet->m_dash->busy() ? 70 : 0, this, [this] {      // 等面板畫好
            hide();
            m_handOver = false;
            if (!m_pet->m_dash->busy()) m_pet->setHeld(false);
        });
        return;
    }
    hide();
    it.a->trigger();
}

// ───────────────────────── 畫 ─────────────────────────
QFont PetMenu::fnt(int px, bool bold) const {
    QFont f(m_family);
    f.setPixelSize(px);
    f.setBold(bold);
    return f;
}

void PetMenu::label(QPainter &p, const QRectF &r, const QString &t, int px, const QColor &c, bool bold, int flags) const {
    const QFont f = fnt(px, bold);
    p.setFont(f);
    p.setPen(c);
    p.drawText(r, flags | Qt::TextSingleLine, QFontMetricsF(f).elidedText(t, Qt::ElideRight, r.width()));
}

void PetMenu::icon(QPainter &p, const QRectF &r, const QString &name, int px, const QColor &c, bool fill) const { PetPaint::icon(p, r, name, px, c, fill); }

void PetMenu::drawHeader(QPainter &p) {
    QRectF r = m_header;
    if (m_face) {
        const QImage img = m_pet->portrait(QStringLiteral("idle"), 0);
        p.drawImage(QRectF(r.left(), r.top() + 2, 70, 56), img);
        r.setLeft(r.left() + 82);
    }
    const DeskPet::MonthState m = m_pet->monthState();
    const bool muted = m_pet->m_muteUntil > QDateTime::currentDateTime();
    label(p, QRectF(r.left(), r.top(), r.width() - 48, 24), m_pet->m_name, 18, m_ink, true, Qt::AlignVCenter | Qt::AlignLeft);
    label(p, QRectF(r.right() - 48, r.top(), 48, 24), QTime::currentTime().toString(QStringLiteral("HH:mm")), 13, m_muted, false, Qt::AlignVCenter | Qt::AlignRight);
    const bool secret = m_pet->locked();
    const QString line = secret ? QStringLiteral("程式已鎖定") : muted ? QStringLiteral("勿擾中，到 %1").arg(m_pet->m_muteUntil.toString("HH:mm"))
                       : m.has ? QStringLiteral("本月 %1").arg(m.text) : QStringLiteral("還沒有本月資料");
    label(p, QRectF(r.left(), r.top() + 23, r.width(), 18), line, 12, m_muted, false, Qt::AlignVCenter | Qt::AlignLeft);
    if (!m_face || secret || !m.has || m.ratio < 0) return;
    const QRectF bar(r.left(), r.top() + 47, r.width(), 7);
    p.setPen(Qt::NoPen);
    p.setBrush(m_soft);
    p.drawRoundedRect(bar, 3.5, 3.5);
    p.setBrush(m_accent);
    p.drawRoundedRect(QRectF(bar.topLeft(), QSizeF(qMax(7.0, bar.width() * clamp01(m.ratio)), 7)), 3.5, 3.5);
}

void PetMenu::drawItem(QPainter &p, const Item &it, double alpha) {
    const QAction *a = it.a;
    const bool pressed = m_down >= 0 && &it == &m_items.at(m_down);
    const bool on = a && (a->isChecked() || a->property("on").toBool()), off = a && !a->isEnabled();
    const double h = it.hover;
    const QColor paper("#fffdf8");
    const QString ic = a ? prop(a, "glyph") : QString(), sh = a ? prop(a, "short") : QString(), info = a ? prop(a, "info") : QString();
    auto mix = [](const QColor &x, const QColor &y, double t) {
        return QColor::fromRgbF(x.redF() + (y.redF() - x.redF()) * t, x.greenF() + (y.greenF() - x.greenF()) * t, x.blueF() + (y.blueF() - x.blueF()) * t);
    };
    p.save();
    p.setOpacity(p.opacity() * alpha);
    const double grow = (it.kind == Kind::Bubble ? 1 + 0.11 * h : it.kind == Kind::Tile || it.kind == Kind::Pic ? 1 + 0.03 * h : 1) * (pressed ? 0.93 : 1);
    if (grow != 1) { const QPointF c = it.r.center(); p.translate(c); p.scale(grow, grow); p.translate(-c); }
    const QRectF r = it.r;
    switch (it.kind) {
    case Kind::Bubble: {
        shadow(p, r, r.width() / 2, m_ink, 12, 0.55);
        if (on) pearl(p, r, r.width() / 2, m_accent.lighter(122), m_accent);
        else pearl(p, r, r.width() / 2, mix(paper, m_soft, 0.35 * h), mix(m_soft, m_border, 0.35 + 0.35 * h));
        const QColor c = on ? paper : m_ink;
        icon(p, QRectF(r.left(), r.top() + 8, r.width(), 28), ic, 24, on ? paper : m_accent, h > 0.5 || on);
        label(p, QRectF(r.left() + 3, r.top() + 36, r.width() - 6, 16), sh, sh.size() > 3 ? 11 : 12, c, true, Qt::AlignCenter);
        break;
    }
    case Kind::Dock: {
        if (on || h > 0.02) {
            QColor k = on ? m_accent : m_soft;
            if (!on) k.setAlphaF(h);
            p.setPen(Qt::NoPen); p.setBrush(k); p.drawRoundedRect(r, r.width() * 0.36, r.width() * 0.36);
        }
        icon(p, r, ic, int(r.width() * 0.6), on ? paper : m_accent, on || h > 0.5);
        break;
    }
    case Kind::Tile: {
        p.setPen(Qt::NoPen);
        pearl(p, r, 22, mix(mix(paper, m_soft, 0.45), m_soft, h), mix(m_soft, m_border, 0.35 * h));
        const bool two = !info.isEmpty();
        const double top = r.top() + (r.height() - (two ? 58 : 46)) / 2;
        icon(p, QRectF(r.left(), top, r.width(), 28), ic, 25, m_accent, h > 0.5);
        label(p, QRectF(r.left() + 4, top + 28, r.width() - 8, 17), sh, 13, m_ink, true, Qt::AlignCenter);
        if (two) label(p, QRectF(r.left() + 5, top + 44, r.width() - 10, 14), info, 10, m_muted, false, Qt::AlignCenter);
        break;
    }
    case Kind::Toggle: {
        const QRectF c(r.center().x() - 21, r.top(), 42, 42);
        if (on) pearl(p, c, 21, m_accent.lighter(122), m_accent);
        else { p.setPen(Qt::NoPen); p.setBrush(mix(m_soft, m_border, 0.6 * h)); p.drawEllipse(c); }
        icon(p, c, ic, 21, on ? paper : m_ink, on);
        label(p, QRectF(r.left(), r.top() + 45, r.width(), 16), sh, 11, on ? m_ink : m_muted, on, Qt::AlignCenter);
        break;
    }
    case Kind::Row: {
        QColor k = m_soft;
        k.setAlphaF(h);
        p.setPen(Qt::NoPen); p.setBrush(k); p.drawRoundedRect(r, 14, 14);
        const QRectF badge(r.left() + 5, r.center().y() - 14, 28, 28);
        p.setBrush(mix(m_soft, m_accent, h)); p.drawRoundedRect(badge, 10, 10);
        icon(p, badge, ic, 18, mix(m_accent, paper, h), h > 0.5);
        const double tw = QFontMetricsF(fnt(14, true)).horizontalAdvance(sh) + 4;
        label(p, QRectF(r.left() + 43, r.top(), tw, r.height()), sh, 14, m_ink, true, Qt::AlignVCenter);
        label(p, QRectF(r.left() + 51 + tw, r.top(), r.width() - tw - 77, r.height()), info, 12, m_muted, false, Qt::AlignVCenter | Qt::AlignRight);
        if (a->menu()) icon(p, QRectF(r.right() - 23 + 2 * h, r.top(), 18, r.height()), QStringLiteral("chevron_right"), 18, m_muted);
        break;
    }
    case Kind::Pill:
        p.setPen(Qt::NoPen); p.setBrush(mix(m_soft, m_border, 0.6 * h)); p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
        icon(p, QRectF(r.left() + 13, r.top(), 20, r.height()), ic, 18, m_accent);
        label(p, QRectF(r.left() + 36, r.top(), r.width() - 46, r.height()), a->text().startsWith(QStringLiteral("開啟應用程式解鎖")) ? a->text() : sh, 13, m_ink, true, Qt::AlignVCenter | Qt::AlignLeft);
        break;
    case Kind::Back: {
        const QRectF c(r.left(), r.top() + 1, 34, 34);
        p.setPen(Qt::NoPen); p.setBrush(mix(m_soft, m_border, 0.6 * h)); p.drawEllipse(c);
        icon(p, c, QStringLiteral("arrow_back"), 19, m_accent);
        label(p, QRectF(r.left() + 46, r.top(), r.width() - 46, r.height()), m_title, 17, m_ink, true, Qt::AlignVCenter);
        break;
    }
    case Kind::SubRow: {
        QColor k = on ? m_soft : mix(m_soft, m_border, 0.25);
        if (!on) k.setAlphaF(h);
        p.setPen(Qt::NoPen); p.setBrush(k); p.drawRoundedRect(r, 14, 14);
        const bool mark = on || a->menu();
        label(p, QRectF(r.left() + 14, r.top(), r.width() - (mark ? 44 : 26), r.height()), QString(a->text()), 13, off ? m_muted : m_ink, on, Qt::AlignVCenter);
        if (mark) icon(p, QRectF(r.right() - 28, r.top(), 20, r.height()), on ? QStringLiteral("check") : QStringLiteral("chevron_right"), 18, on ? m_accent : m_muted);
        break;
    }
    case Kind::Pic:
        p.setPen(on ? QPen(m_accent, 2) : QPen(Qt::NoPen));
        p.setBrush(mix(mix(paper, m_soft, 0.6), m_soft, h));
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 17, 17);
        p.drawImage(QRectF(r.center().x() - 25, r.top() + 5, 50, 40), a->property("pic").value<QImage>());
        label(p, QRectF(r.left() + 3, r.bottom() - 20, r.width() - 6, 16), sh, 11, on ? m_ink : m_muted, on, Qt::AlignCenter);
        break;
    }
    p.restore();
}

void PetMenu::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    const bool live = anim(), root = m_path.isEmpty();
    const double ms = m_open.elapsed();
    const double out = m_closing ? 1 - clamp01(ms / kCloseMs) : 1;
    const double pg = m_page.isValid() && live ? easeOut(double(m_page.elapsed()) / kPageMs) : 1;

    if (root && m_style == "bubbles") {
        for (int pass = 0; pass < 2; ++pass)                     // 滑鼠指著的那顆畫在最上面
            for (int i = 0; i < m_items.size(); ++i) {
                if ((i == m_hot) != (pass == 1)) continue;
                const double t = live && !m_closing ? (ms - i * kStagger) / kOpenMs : 1;
                const double e = m_closing ? out : easeBack(t);
                if (e <= 0.01) continue;
                const QPointF c = m_items.at(i).r.center();
                p.save();
                p.translate(m_origin + (c - m_origin) * e);
                p.scale(qMax(0.05, e), qMax(0.05, e));
                p.translate(-c);
                drawItem(p, m_items.at(i), m_closing ? out : clamp01(t * 2.5));
                p.restore();
            }
        return;
    }

    if (m_body) {                                                // 小寵物長成這麼大（收起時縮回去）
        const DeskPet::PetBody bd = m_pet->body(QStringLiteral("idle"), 0);
        const double g = m_closing ? 1 - easeOut(clamp01(ms / (kCloseMs + 50))) : live ? easeOut(clamp01(ms / (kOpenMs + 60))) : 1, s = m_pet->spriteScale();
        const QPointF o = QPointF(m_anchor.topLeft() - pos()) + QPointF(bd.crop.topLeft()) * s;
        auto mix = [g](double a, double b) { return a + (b - a) * g; };
        const QRectF r(mix(o.x(), m_card.x()), mix(o.y(), m_card.y()), mix(bd.crop.width() * s, m_card.width()), mix(bd.crop.height() * s, m_card.height()));
        drawShell(p, bd, r, mix(s, m_hs));
        if (g < 1) {
            p.translate(r.topLeft());
            p.scale(r.width() / m_card.width(), r.height() / m_card.height());
            p.translate(-m_card.topLeft());
        }
        p.setOpacity(clamp01((g - 0.45) / 0.55));
    }
    const double e = m_body ? 1 : m_closing ? out : live ? easeBack(ms / kOpenMs) : 1;
    if (!m_body) p.setOpacity(m_closing ? out : live ? clamp01(ms / 140) : 1);
    if (e != 1) {
        const double s = 0.72 + 0.28 * e;
        const QPointF c(qBound(m_card.left(), m_origin.x(), m_card.right()), m_card.bottom());
        p.translate(c); p.scale(s, s); p.translate(-c);
    }
    if (!m_body) {
        const double rad = root && m_style == "dock" ? 24 : 30;
        shadow(p, m_card, rad, m_ink, 18, 0.6);
        pearl(p, m_card, rad, QColor("#fffdf8"), m_bg);
    }
    if (!m_header.isNull()) drawHeader(p);
    const double base = p.opacity();
    for (const Item &it : std::as_const(m_items)) {
        if (it.scrolls && !it.r.translated(0, -m_scroll).intersects(m_view)) continue;
        p.save();
        if (it.scrolls) { p.setClipRect(m_view.adjusted(-2, 0, 2, 0)); p.translate((1 - pg) * 26, -m_scroll); }
        p.setOpacity(base);
        drawItem(p, it, pg);
        p.restore();
    }
    if (m_scrollMax > 0) {
        const double all = m_view.height() + m_scrollMax, th = qMax(24.0, m_view.height() * m_view.height() / all);
        QColor k = m_accent;
        k.setAlpha(110);
        p.setPen(Qt::NoPen);
        p.setBrush(k);
        p.drawRoundedRect(QRectF(m_view.right() + 5, m_view.top() + (m_view.height() - th) * m_scroll / m_scrollMax, 3, th), 1.5, 1.5);
    }
    if (root && m_style == "dock" && m_hot >= 0 && m_hot < m_items.size()) {      // 圖示上方的名字
        const Item &it = m_items.at(m_hot);
        const QString info = prop(it.a, "info"), t = prop(it.a, "short") + (info.isEmpty() ? QString() : QStringLiteral("　") + info);
        const double w = qMin(260.0, QFontMetricsF(fnt(13, true)).horizontalAdvance(t) + 28);
        const QRectF tip(qBound(4.0, it.r.center().x() - w / 2, width() - w - 4.0), it.r.top() - 40, w, 30);
        p.setOpacity(base * it.hover);
        shadow(p, tip, 15, m_ink, 8, 0.5);
        p.setPen(Qt::NoPen);
        p.setBrush(m_ink);
        p.drawRoundedRect(tip, 15, 15);
        label(p, tip.adjusted(12, 0, -12, 0), t, 13, QColor("#fffdf8"), true, Qt::AlignCenter);
    }
}
