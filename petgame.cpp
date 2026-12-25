#include "petgame.h"
#include "arenaview.h"
#include "deskpet.h"
#include "gamesound.h"
#include "petdash.h"

#include <QApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QNetworkInterface>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QScreen>
#include <QTcpServer>
#include <QTcpSocket>
#include <algorithm>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr int kMaxPeers = 7;
constexpr int kCols = 5;                     // 選單一排幾種遊戲
constexpr int kProtocol = 4;                 // 4＝衝刺、長音、暫存、相撲與塗地盤；規則不同的版本不能一起玩
constexpr double kPauseLimit = 180;          // 暫停太久就自動結束
using C = CourtSim;

QString clean(QString n) {
    n = n.simplified().left(12);
    return n.isEmpty() ? QStringLiteral("玩家") : n;
}

struct Hint { const char *move, *up, *down; };               // up 是空的＝四個鍵同一種用途
Hint hintOf(Sport s, bool solo) {
    switch (s) {
    case Sport::Basket: return { "跑，連點兩下衝刺", "跳", solo ? "按住集氣，放開投籃" : "投籃，防守時抄球" };
    case Sport::Soccer: return solo ? Hint{ "帶球跑", "按住放開，踢高球", "按住放開，踢低球" } : Hint{ "跑，連點兩下衝刺", "跳", "踢球，方向不同踢法不同" };
    case Sport::Badminton: return { "跑位，擊球時控制落點", "高遠球", "殺球、平抽球" };
    case Sport::Snake: return { "轉彎，按住前進的方向會加速", nullptr, nullptr };
    case Sport::Coins: return solo ? Hint{ "跑，連點兩下衝刺", "跳", "穿過平台往下" } : Hint{ "跑，衝刺可以撞人", "跳", "往下，空中按是踩人" };
    case Sport::Rhythm: return { "箭頭落到框框時按下，有尾巴的要按住", nullptr, nullptr };
    case Sport::Run: return { "煞車、衝刺", "跳過欄架和水窪", "蹲過橫桿" };
    case Sport::Sumo: return { "移動", "跳", "按住蓄力，放開衝撞" };
    case Sport::Paint: return { "走過的地方變成你的顏色", nullptr, nullptr };
    default: return { "移動", "旋轉", "加速落下" };
    }
}
QString ruleOf(Sport s) {
    const int t = Arena::target(s);
    switch (s) {
    case Sport::Basket: return QStringLiteral("被貼住太久球會被抄走。過半場外投算 3 分，先得 %1 分贏").arg(t);
    case Sport::Soccer: return QStringLiteral("能量滿了，下一次平射就是必殺球。先進 %1 球贏").arg(t);
    case Sport::Badminton: return QStringLiteral("來回 10 拍以上，那一分算 2 分。先得 %1 分贏").arg(t);
    case Sport::Snake: return QStringLiteral("撞到牆或蛇身，對方加 3 分。先得 %1 分贏").arg(t);
    case Sport::Coins: return QStringLiteral("踩到或撞到對方會掉金幣。時間到，多的贏");
    case Sport::Rhythm: return QStringLiteral("連續按對 12 個會干擾對方。時間到，分數高的贏");
    case Sport::Run: return QStringLiteral("吃到星星，對方前面會多一個欄架。先跑完 550 公尺贏");
    case Sport::Sumo: return QStringLiteral("把對方推下擂台得 1 分，擂台會越縮越小。先得 %1 分贏").arg(t);
    case Sport::Paint: return QStringLiteral("走過的格子變成你的顏色，圍起來的整塊都算。時間到，多的贏");
    default: return QStringLiteral("一次消越多、連著消越久，送給對方的越多。時間到，分數高的贏");
    }
}

// 玩法說明卡。keys：< > ^ v 是方向鍵，+ 是同時按，2 是連點兩下，h 是按住
struct Guide { const char *goal; QVector<QPair<const char *, const char *>> moves; QVector<const char *> tips; };
Guide guideOf(Sport s, bool solo) {
    switch (s) {
    case Sport::Basket:
        if (solo) return { "撿球、投進任何一邊的籃框，60 秒內得越多分越好。", { { "<>", "跑去撿球，朝哪邊就投哪邊" }, { "hv", "集氣，白條走到綠色區時放開，一定進" }, { "^", "跳起來再投，或在籃下按 ↓ 灌籃" }, { "2>", "衝刺追球" } },
                           { "過半場外投算 3 分。", "連進三球會手感火熱，每球多 1 分。", "進五球之後籃框會開始移動。" } };
        return { "拿著球就進攻，沒拿球就防守。被貼住時紅圈會變滿，滿了球就換對方。", { { "hv", "投籃：白條走到綠色區時放開，一定進" }, { "v", "防守時伸手抄球，紅圈漲得更快" }, { "2>", "衝刺，衝刺中不會被抄" }, { "^", "跳起來投，或跳起來攔對方的球" } },
                 { "剛出手的球要跳起來才攔得到。", "伸手揮空會慢下來，靠近一點再按。", "紅圈漲起來時衝刺或跳開，它會慢慢退掉。", "連進三球會手感火熱，每球多 1 分。" } };
    case Sport::Soccer:
        if (solo) return { "帶球到射程內，看守門員站著還是跳起來，選高球或低球。", { { "<>", "帶球跑" }, { "h^", "踢高球，守門員站著時用" }, { "hv", "踢低球，守門員跳起來時用" } }, { "守門員蹲下就是準備跳了，這時踢低球。", "遠射進球多 1 分，連進三球再多 1 分。" } };
        return { "把球踢進對面的球門，也要自己守門。球下面的能量條滿了會踢出必殺球。", { { ">+v", "往前踢：平射" }, { "v", "原地踢：高吊過頭" }, { "<+v", "往後踢：把球挑高給自己" }, { "^+v", "跳起來踢：凌空抽射" }, { "2>", "衝刺追球或回防" } },
                 { "先把球挑高，再跳起來抽射，對手很難擋。", "落後兩球時，能量會漲得比較快。", "用身體擋必殺球會被撞飛，但守得住。" } };
    case Sport::Badminton: return { "球要在落地前打過網。先跑到地上的圈圈裡，再按擊球。", { { "^", "高遠球，低的球用這個接" }, { "v", "球高的時候殺球，球低的時候平抽" }, { ">+^", "按著前進：打到後場" }, { "<+^", "按著後退：放短球" }, { "2>", "墊步衝過去救球" } },
                 { "站在球的正下方殺球會是重殺，快很多。", "對手站前面就打後場，站後面就放短球。", "亂揮會來不及收拍，看準了再按。" } };
    case Sport::Snake: return { "吃蘋果變長得分，不要撞到牆或蛇身。", { { "<>^v", "轉彎" }, { "h>", "按住前進的方向：加速，但會慢慢變短" } },
                 { "快撞到時會多給你一點時間，趕快轉彎。", "金蘋果加 3 分，過幾秒就不見。", "加速衝到對方前面，讓他撞上你的身體。" } };
    case Sport::Coins: return { solo ? "在平台上搶金幣，躲開掉下來的炸彈。寶石算 5 枚。" : "在平台上搶金幣，躲開炸彈，也可以踩對方讓他掉錢。寶石算 5 枚。", { { "^", "跳，按越久跳越高" }, { "v", "穿過平台往下，空中按是用力往下踩" }, { "2>", "衝刺，可以撞掉對方的金幣" } },
                 { "寶石只會出現在最上面的平台。", "磁鐵會把附近的金幣吸過來，拿到就往金幣多的地方跑。", "最後 15 秒金幣加倍，先佔好位置。" } };
    case Sport::Rhythm: return { "音樂響起後，箭頭落到最下面的框框時按同一個方向。", { { "<v^>", "四個方向對應四條線" }, { "hv", "有尾巴的箭頭要按住，直到尾巴走完" } },
                 { "跟著鼓聲按，比用眼睛看更準。", "連擊 10 個以上每個多 1 分，30 個以上多 2 分。", "沒有箭頭時不要亂按，連擊會斷。" } };
    case Sport::Run: return { solo ? "60 秒內跑得越遠越好。" : "先跑完 550 公尺的贏。", { { "^", "跳過欄架、水窪，也用來吃星星" }, { "v", "蹲過橫桿，空中按會快速落地" }, { "h>", "衝刺，會用掉體力" }, { "<", "煞車" } },
                 { "越靠近障礙才跳或才蹲，動作越漂亮，會補體力。", "體力留到直線再衝刺。", "輕點 ↑ 是小跳，落地比較快，適合連續兩個欄架。" } };
    case Sport::Sumo: return { "把對方推下擂台。擂台會慢慢變小，站在邊緣很危險。", { { "hv", "蓄力，放開就往前衝撞，按越久越用力" }, { "v", "對方衝過來的瞬間按下：把他彈回去" }, { "^", "跳過對方的衝撞，或踩他的頭" }, { "<>", "移動，被推之後要自己煞住" } },
                 { "對撞時蓄力多的人贏。", "蹲著蓄力時比較不容易被推遠。", "踩到頭會讓對方暈一下，趁機衝撞。" } };
    case Sport::Paint: return { "走過的格子變成你的顏色，時間到時顏色多的贏。", { { "<>^v", "按住就一直走" } },
                 { "繞一小圈圍起來，裡面會整塊變成你的（最多 24 格）。", "油漆桶會潑出一大片，看到就去搶。", "走在自己的顏色上最快，走在對方的顏色上最慢。" } };
    default: return { "排滿一橫排就會消掉。疊到頂會清空重來。", { { "<>", "左右移動，按住會連續移動" }, { "^", "旋轉" }, { "hv", "加速落下" }, { "s", "直接落到底，馬上固定" }, { "S", "把這一塊暫存起來，之後再按就換回來" } },
                 { "留一直排給長條，一次消四行最賺。", "一塊接一塊連著消，分數越來越多。", "落地後還能稍微移動或旋轉，把它塞進縫裡。" } };
    }
}
}

// ───────────────────────── 場地：蓋在桌面上的透明視窗，負責鍵盤與畫面 ─────────────────────────
class GameField : public QWidget {
public:
    enum class Stage { Off, Pick, Count, Play };
    enum Foot { FootStart, FootHow, FootClose };

    explicit GameField(PetGame *g) : m_g(g) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_InputMethodEnabled, false);           // 中文輸入法不要攔按鍵
        setFocusPolicy(Qt::StrongFocus);
        setWindowTitle(QStringLiteral("cool 小遊戲"));
        setMouseTracking(true);
        m_view.pet = [this](QPainter &p, int who, const QString &act, bool flip, const QPointF &foot, double sx, double sy, double turn) { drawPet(p, m_g->m_species[who], act, flip, foot, sx, sy, turn); };
        m_view.font = [this](int px, bool bold) { return font(px, bold); };
        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.setInterval(16);
        connect(&m_timer, &QTimer::timeout, this, [this] { frame(); });
#ifdef Q_OS_WIN
        m_hotkey = RegisterHotKey(HWND(winId()), 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'G');
#endif
    }
    ~GameField() override {
#ifdef Q_OS_WIN
        if (m_hotkey) UnregisterHotKey(HWND(winId()), 1);
#endif
    }

    bool hotkey() const { return m_hotkey; }
    Stage stage() const { return m_stage; }
    bool paused() const { return m_paused; }

    void open(Stage s) {
        const QRect a = m_g->m_pet->area();
        m_stage = s;
        m_paused = false;
        m_pausedFor = m_acc = 0;
        m_count = 3;
        for (int i = 0; i < 2; ++i) m_held[i] = m_tapped[i] = Keys();
        m_overFor = 0;
        m_hadKeys = false;
        m_board0 = QRegion();
        m_note.clear();
        m_parts.clear();
        m_texts.clear();
        m_since.start();
        m_guard = 700;
        m_last.start();
        m_look = m_g->m_pet->menuLook();
        m_back = QPixmap();
        m_moved = QRegion();
        m_hud.clear();
        m_guide = false;
        m_beep = 4;
        m_music = false;
        m_sound.setMuted(m_g->muted());
        if (s == Stage::Pick) { m_pick = int(m_g->m_sport); m_row = 1 + m_pick / kCols; m_hover = -1; m_foot = FootStart; }
        if (s == Stage::Count) {
            const QByteArray seen = "gameSeen4_" + PetGame::sportKey(m_g->m_sport).toLatin1() + (m_g->duel() ? "" : "_solo");
            if (m_g->m_mode != PetGame::Mode::Net && !m_g->hosting() && !m_g->joined() && !m_g->m_bot && !m_g->m_pet->setting(seen.constData(), false).toBool()) {      // 第一次玩：先看玩法，準備好再開始
                m_guide = true;
                m_g->m_pet->setSetting(seen.constData(), true);
            }
            if (m_g->useArena() && m_g->m_sport == Sport::Rhythm) m_sound.setSong(Arena::chart(m_g->m_seed, m_g->m_arena.left), m_g->m_arena.left);
        }
        m_view.me = m_g->m_me;
        setCursor(Qt::ArrowCursor);
        setGeometry(a);
        show();
        letThrough(false);
        grabKeys();
        m_timer.start();
        update();
    }
    void close() {
        m_stage = Stage::Off;
        m_timer.stop();
        m_sound.close();
        m_result.clear();
        hide();
    }
    void setResult(const QStringList &lines) { m_result = lines; }
    void ending(int won) { m_sound.hush(); m_sound.sfx(won > 0 ? GameSound::Win : won < 0 ? GameSound::Lose : GameSound::Big); }
    void toggleSound() {
        m_g->setMuted(!m_g->muted());
        m_sound.setMuted(m_g->muted());
        m_sound.sfx(GameSound::Good);
        m_hud.clear();
        if (m_stage == Stage::Pick || m_guide) update();
    }
    void remoteState(const QVector<Arena::Event> &events) {       // 主持人送來新的一格
        if (m_stage == Stage::Count) { m_stage = Stage::Play; update(); }
        for (const auto &e : events) pop(e);
    }
    bool hasKeys() const {                                        // 開賽時搶不到前景，Qt 仍會以為自己是使用中，所以直接問系統
#ifdef Q_OS_WIN
        return GetForegroundWindow() == HWND(winId());
#else
        return isActiveWindow();
#endif
    }
    void grabKeys() {
        raise();
        activateWindow();
#ifdef Q_OS_WIN
        SetForegroundWindow(HWND(winId()));
#endif
        setFocus();
    }

protected:
    bool nativeEvent(const QByteArray &type, void *msg, qintptr *res) override {
#ifdef Q_OS_WIN
        if (static_cast<MSG *>(msg)->message == WM_HOTKEY) { m_g->summon(); return true; }
#endif
        return QWidget::nativeEvent(type, msg, res);
    }
    bool focusNextPrevChild(bool) override { return false; }

    void keyPressEvent(QKeyEvent *e) override {
        if (e->isAutoRepeat()) return;
        const int k = e->key();
        if (k == Qt::Key_Escape) { if (m_guide && m_stage == Stage::Pick) { m_guide = false; update(); } else m_g->stop(); return; }
        if (k == Qt::Key_M || e->nativeVirtualKey() == 'M') { toggleSound(); return; }
        if (m_guide) { if (m_since.elapsed() > 500) closeGuide(); return; }
        if (m_stage == Stage::Pick) {
            if (m_since.elapsed() < m_guard) return;                  // 時間到的那一刻手還在按，不要誤開下一局
            pickKey(k);
            update();
            return;
        }
        set(e, true);
    }
    void keyReleaseEvent(QKeyEvent *e) override { if (!e->isAutoRepeat()) set(e, false); }

    // 滑鼠：選項目、換對手、關閉都能點；遊戲中點到場地不會有反應，也不會點到後面的視窗
    void mouseMoveEvent(QMouseEvent *e) override {
        const int h = hit(e->position());
        setCursor(h >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (h == m_hover) return;
        m_hover = h;
        if (m_stage == Stage::Pick) {
            if (h >= kGame0 && h < kGame0 + kSportCount) { m_pick = h - kGame0; m_row = 1 + m_pick / kCols; }
            update();
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton) return;
        const int h = hit(e->position());
        if (m_paused) { grabKeys(); return; }
        if (h == kSound) { toggleSound(); return; }
        if (m_guide) { if (m_since.elapsed() > 350) closeGuide(); return; }
        if (m_stage == Stage::Pick) {
            if (!hasKeys()) grabKeys();
            if (m_since.elapsed() < m_guard / 2 || h < 0) return;
            if (h < kGame0) chooseMode(h);
            else if (h < kStart) { m_pick = h - kGame0; m_row = 1 + m_pick / kCols; go(); }
            else if (h == kStart) go();
            else if (h == kHow) openGuide();
            else { m_g->stop(); return; }
            update();
        } else if (h == kClose) m_g->stop();
    }
    void leaveEvent(QEvent *) override { if (m_hover >= 0) { m_hover = -1; update(); } }

    void paintEvent(QPaintEvent *e) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        if (m_stage == Stage::Off) return;
        if (m_paused) { drawPaused(p); return; }                  // 暫停時讓出整個桌面，只留一條提示
        const QTransform world = this->world();
        if (m_back.isNull() || m_backSport != m_g->m_sport || m_backPick != (m_stage == Stage::Pick)) makeBack(world);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        const qreal dpr = m_back.devicePixelRatio();
        for (const QRect &r : e->region()) p.drawPixmap(QRectF(r), m_back, QRectF(QPointF(r.topLeft()) * dpr, QSizeF(r.size()) * dpr));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setTransform(world);
        if (m_stage == Stage::Pick) { if (m_guide) drawGuide(p, Sport(m_pick), m_g->modes()[m_g->modeIndex()].first == PetGame::Mode::Solo); else drawPick(p); return; }
        drawPlay(p);
        const QRegion &dirty = e->region();
        if (dirty.intersects(world.mapRect(kTop.adjusted(0, 0, 0, 250)).toAlignedRect()) || dirty.intersects(world.mapRect(QRectF(0, C::Floor + 16, C::W, 60)).toAlignedRect())) drawHud(p);
        if (m_guide) { drawGuide(p, m_g->m_sport, !m_g->duel()); return; }
        if (m_stage == Stage::Count) {
            p.setFont(font(150, true));
            const QRectF r(0, 190, C::W, 200);
            const QString n = QString::number(int(std::ceil(m_count)));
            p.setPen(QColor(0, 0, 0, 90));
            p.drawText(r.translated(0, 5), Qt::AlignCenter, n);
            p.setPen(Qt::white);
            p.drawText(r, Qt::AlignCenter, n);
            if (m_g->duel()) pill(p, { C::W / 2, 430 }, ruleOf(m_g->m_sport));
            if (m_g->m_mode == PetGame::Mode::Local) pill(p, { C::W / 2, 490 }, (m_g->m_sport == Sport::Blocks ? QStringLiteral("左邊用 W A S D、空白鍵、左 Shift，右邊用方向鍵、Enter、右 Shift") : QStringLiteral("左邊用 W A S D，右邊用方向鍵")));
            if (m_g->m_mode == PetGame::Mode::Net) pill(p, { C::W / 2, 490 }, m_g->m_me < 0 ? QStringLiteral("這一局你觀戰") : m_g->m_me ? QStringLiteral("你在右邊（藍色）") : QStringLiteral("你在左邊（橘色）"));
        }
    }

private:
    struct Part { QPointF pos, vel; QColor c; double life; };
    struct Txt { QPixmap img; QPointF pos; double life; };

    QFont font(int px, bool bold = false) const { QFont f(m_look.family); f.setPixelSize(px); f.setBold(bold); return f; }

    void set(QKeyEvent *e, bool on) {
        struct Map { int key; quint32 vk; int hand; bool Keys::*k; };      // 用鍵盤位置的代碼認 WASD，注音輸入法開著也能用
        static const Map map[] = { { Qt::Key_Left, 0, 1, &Keys::left }, { Qt::Key_Right, 0, 1, &Keys::right }, { Qt::Key_Up, 0, 1, &Keys::up }, { Qt::Key_Down, 0, 1, &Keys::down },
                                   { Qt::Key_A, 'A', 0, &Keys::left }, { Qt::Key_D, 'D', 0, &Keys::right }, { Qt::Key_W, 'W', 0, &Keys::up }, { Qt::Key_S, 'S', 0, &Keys::down },
                                   { Qt::Key_Space, 0, 0, &Keys::drop }, { Qt::Key_Return, 0, 1, &Keys::drop }, { Qt::Key_Enter, 0, 1, &Keys::drop }, { Qt::Key_Shift, 0, 0, &Keys::hold } };
        for (const Map &m : map) {
            if (e->key() != m.key && (!m.vk || e->nativeVirtualKey() != m.vk)) continue;
            const int who = m.key == Qt::Key_Shift && (e->nativeScanCode() & 0xff) == 0x36 ? 1 : m.hand;      // 右邊的 Shift 是另一個人的
            m_held[who].*m.k = on;
            if (on) m_tapped[who].*m.k = true;                 // 比一格還短的輕點也要算
            m_g->sendKeys(both(false));
            return;
        }
    }
    void pollShift() {                                            // 兩個 Shift 一起按時，Windows 會少送事件；直接問鍵盤
#ifdef Q_OS_WIN
        static const int vk[] = { VK_LSHIFT, VK_RSHIFT };
        bool changed = false;
        for (int i = 0; i < 2; ++i) {
            const bool on = GetAsyncKeyState(vk[i]) & 0x8000;
            if (on == m_held[i].hold) continue;
            m_held[i].hold = on;
            m_tapped[i].hold = m_tapped[i].hold || on;
            changed = true;
        }
        if (changed) m_g->sendKeys(both(false));
#endif
    }
    static Keys merge(const Keys &a, const Keys &b) { return { a.left || b.left, a.right || b.right, a.up || b.up, a.down || b.down, a.drop || b.drop, a.hold || b.hold }; }
    Keys hand(int i, bool taps = true) const { return taps ? merge(m_held[i], m_tapped[i]) : m_held[i]; }
    Keys both(bool taps = true) const { return merge(hand(0, taps), hand(1, taps)); }      // 一個人玩的時候兩組鍵都可以用

    void letThrough(bool on) {                                    // 滑鼠要不要穿過去
#ifdef Q_OS_WIN
        const HWND h = HWND(winId());
        const LONG_PTR now = GetWindowLongPtrW(h, GWL_EXSTYLE), want = on ? now | WS_EX_TRANSPARENT : now & ~LONG_PTR(WS_EX_TRANSPARENT);
        if (want != now) SetWindowLongPtrW(h, GWL_EXSTYLE, want);
#else
        Q_UNUSED(on)
#endif
    }

    void pop(const Arena::Event &e) {
        const bool song = m_g->useArena() && m_g->m_sport == Sport::Rhythm;      // 按對了旋律自己會響，不要再疊音效
        using G = GameSound;
        static const G::Sfx byCue[] = { G::Good, G::Jump, G::Dash, G::Hit, G::Bounce, G::Smash, G::Tick, G::Tick };
        if (e.cue == Arena::Auto) { if (!song || e.big) m_sound.sfx(!e.good ? G::Bad : e.big ? G::Big : G::Good); }
        else if (e.cue != Arena::Quiet && !(song && e.cue == Arena::Hit)) m_sound.sfx(byCue[qBound(0, e.cue, 7)]);
        if (e.text.isEmpty()) return;
        m_texts.push_back({ caption(e.text, e.good), e.at + QPointF(0, -46), 1.3 });
        if (m_texts.size() > 14) m_texts.removeFirst();
        if (e.big) burst(e.at);
    }

    void openGuide() { m_guide = true; m_since.start(); update(); }
    void closeGuide() {
        m_guide = false;
        m_since.start();
        m_guard = 150;
        for (int i = 0; i < 2; ++i) m_held[i] = m_tapped[i] = Keys();
        if (m_stage == Stage::Count) m_count = 3;
        update();
    }

    void frame() {
        const double dt = m_last.restart() / 1000.0;
        const bool focus = hasKeys(), online = m_g->hosting() || m_g->joined();
        if (!m_g->m_pet->m_held) m_g->m_pet->setHeld(true);        // 選單收起時會把桌面上的寵物叫回來，遊戲中牠在場上
        if (focus) m_hadKeys = true;
        if (m_stage == Stage::Pick) {
            if (focus) m_lost = 0;
            else if ((m_lost += dt) > 0.8 && m_hadKeys) m_g->stop();      // 去做別的事了：收起來
            return;
        }
        if (!focus) {
            const Keys was = both(false);
            m_held[0] = m_held[1] = Keys();
            if (was.left || was.right || was.up || was.down || was.drop || was.hold) m_g->sendKeys(Keys());
            if ((m_lost += dt) < 0.5 && m_stage == Stage::Count) grabKeys();      // 剛從選單開局：把鍵盤要過來
        } else { m_lost = 0; if (m_g->m_sport == Sport::Blocks) pollShift(); }
        const bool pause = !focus && !online && m_lost > 0.3;
        if (pause != m_paused) { m_paused = pause; m_pausedFor = 0; if (pause) m_sound.hush(); update(); }
        letThrough(!focus && online && m_lost > 0.3);             // 連線時人去做別的事，不要擋住他的滑鼠
        if (m_paused) {
            if ((m_pausedFor += dt) > kPauseLimit) m_g->stop();
            return;
        }
        CourtSim &sim = m_g->m_sim;
        Arena &arena = m_g->m_arena;
        const bool useArena = m_g->useArena();
        if (m_guide) return;                                      // 還在看玩法：等他按鍵
        if (m_stage == Stage::Count) {
            if (const int n = int(std::ceil(m_count)); n < m_beep) { m_beep = n; m_sound.sfx(GameSound::Count); }
            if ((m_count -= dt) <= 0 && !m_g->remote()) m_stage = Stage::Play;
            m_count = qMax(m_count, 0.01);
            m_tapped[0] = m_tapped[1] = Keys();                   // 倒數時按的不算，不然一開始就把方塊丟下去
            m_moved += QRect(QPoint(0, 0), size());
        } else if (m_g->remote()) {                               // 連線對打的客人：照主持人送來的畫
            m_shown = both(false);
        } else {
            if (!useArena) m_g->m_left -= dt;
            m_acc = qMin(m_acc + dt, 0.1);
            QVector<Arena::Event> sent;
            bool stepped = false;
            while (m_acc >= C::Dt && (useArena ? !arena.over : m_g->m_left > 0)) {
                m_acc -= C::Dt;
                stepped = true;
                const Keys k = both();
                if (m_g->m_bot) m_g->pressAsBot(useArena ? arena.think(0, 4) : CourtSim::bot(sim));
                m_shown = k;
                if (useArena) {
                    Keys in[2] = { m_g->m_mode == PetGame::Mode::Local ? hand(0) : k, Keys() };
                    if (m_g->m_mode == PetGame::Mode::Local) in[1] = hand(1);
                    else if (m_g->m_mode == PetGame::Mode::Net) { in[1] = merge(m_g->m_netHeld, m_g->m_netTapped); m_g->m_netTapped = Keys(); }
                    else if (m_g->m_mode == PetGame::Mode::Cpu) in[1] = arena.think(1, m_g->m_level);
                    const int before = arena.score[0];
                    arena.step(in);
                    for (const auto &e : arena.events) pop(e);
                    sent += arena.events;
                    if (!m_g->duel() && arena.score[0] != before) m_g->scored();
                } else {
                    sim.step(k);
                    for (const auto &e : sim.events) {
                        pop({ e.text, e.at, e.good, e.good && (e.pts > 1 || m_g->m_sport != Sport::Badminton) });
                        if (e.pts) m_g->scored();
                    }
                }
                m_tapped[0] = m_tapped[1] = Keys();
            }
            if (stepped && m_g->m_mode == PetGame::Mode::Net) m_g->sendState(sent);
            if (useArena ? arena.over && (m_overFor += dt) > (m_g->duel() ? 0.9 : 0) : m_g->m_left <= 0) { m_g->finish(); return; }
        }
        if (m_stage == Stage::Play && !m_music) { m_music = true; m_sound.sfx(GameSound::Go); }
        if (m_stage == Stage::Play && useArena && m_g->m_sport == Sport::Rhythm && !arena.over) m_sound.follow(arena.time);
        for (auto &q : m_parts) { q.pos += q.vel * dt; q.vel.ry() += 900 * dt; q.life -= dt; }
        for (auto &t : m_texts) { t.pos.ry() -= 46 * dt; t.life -= dt; }
        m_parts.erase(std::remove_if(m_parts.begin(), m_parts.end(), [](const Part &q) { return q.life <= 0; }), m_parts.end());
        m_texts.erase(std::remove_if(m_texts.begin(), m_texts.end(), [](const Txt &t) { return t.life <= 0; }), m_texts.end());
        // 只重畫會動的地方：上一格畫過的加上這一格要畫的
        QRegion now = moving(), board;
        QRegion dirty = now + m_moved;
        m_moved = now;
        if (useArena && !m_view.still(arena)) {
            const QTransform t = world();
            for (const QRectF &r : m_view.moving(arena)) board += t.mapRect(r).toAlignedRect().adjusted(-2, -2, 2, 2);
            dirty += board + m_board0;
            m_board0 = board;
        }
        update(dirty);
    }

    QTransform world() const {
        const double s = qMin(width() / C::W, height() / C::H);
        return QTransform::fromTranslate((width() - C::W * s) / 2, height() - C::H * s).scale(s, s);
    }

    QRegion moving() {
        const CourtSim &s = m_g->m_sim;
        const QTransform t = world();
        QRegion out;
        auto add = [&](const QRectF &r) { out += t.mapRect(r).toAlignedRect().adjusted(-2, -2, 2, 2); };
        auto around = [&](const QPointF &c, double w, double h) { add(QRectF(c.x() - w, c.y() - h, w * 2, h * 2)); };
        if (!m_g->useArena()) {
            around(s.pet, 100, 98);
            around({ s.pet.x(), C::Floor + 3 }, 40, 10);
            around(s.ball, 24, 24);
            around({ s.ball.x(), C::Floor + 3 }, 20, 10);
            if (s.sport == Sport::Soccer) add(QRectF(QPointF(s.right ? s.goalX() - 60 : 0, C::Floor - C::GoalH - 16), QSizeF(C::GoalW + 60, C::GoalH + 30)));
            if (s.sport == Sport::Badminton) {
                around(s.rival, 100, 98);
                if (s.live) around({ s.landing(), C::Floor + 3 }, 34, 12);
            }
        }
        QRectF box;
        if (!m_g->useArena()) for (const QPointF &q : s.aim()) box |= QRectF(q.x() - 7, q.y() - 7, 14, 14);
        for (const Part &q : m_parts) box |= QRectF(q.pos.x() - 6, q.pos.y() - 6, 12, 12);
        if (!box.isNull()) add(box);
        for (const Txt &x : m_texts) add(QRectF(qBound(0.0, x.pos.x() - 200, C::W - 400), x.pos.y() - 26, 400, 52));
        // 時間、分數、按鍵、排行只有變了才重畫
        const Keys h = both(false);
        const QVector<int> hud{ m_g->remaining(), m_g->score(), m_g->m_arena.score[0], m_g->m_arena.score[1], m_g->m_arena.golden, h.left, h.right, h.up, h.down, h.drop, h.hold, hasKeys(), m_hover, m_g->muted() };
        if (hud != m_hud || m_board != m_g->board()) {
            m_hud = hud;
            m_board = m_g->board();
            add(kTop);
            if (m_board.size() > 1) add(QRectF(C::W / 2 - 124, 78, 248, 240));
            add(QRectF(0, C::Floor + 16, C::W, 60));
            around({ C::W / 2, 330 }, 300, 40);
        }
        return out;
    }


    QPixmap caption(const QString &t, bool good) const {          // 描邊字很花時間，出現時畫一次就好
        const double k = devicePixelRatioF() * world().m11();
        QPixmap pm(QSizeF(400 * k, 50 * k).toSize());
        pm.setDevicePixelRatio(k);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const QFont f = font(27, true);
        const QFontMetricsF fm(f);
        QPainterPath path;
        path.addText(200 - fm.horizontalAdvance(t) / 2, 25 + fm.ascent() / 2 - 3, f, t);
        p.strokePath(path, QPen(QColor(30, 26, 20, 220), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.fillPath(path, good ? QColor("#ffd54f") : QColor("#ffab9b"));
        return pm;
    }

    void burst(const QPointF &at) {
        auto *r = QRandomGenerator::global();
        static const QColor cols[] = { QColor("#ffcc33"), QColor("#ff6b6b"), QColor("#4dd0e1"), QColor("#9ccc65"), QColor("#ffffff") };
        for (int i = 0; i < 26; ++i) {
            const double a = r->generateDouble() * 6.2832, v = 120 + r->generateDouble() * 330;
            m_parts.push_back({ at, QPointF(std::cos(a) * v, std::sin(a) * v - 120), cols[i % 5], 0.6 + r->generateDouble() * 0.5 });
        }
    }

    // 不會動的部分只畫一次
    void makeBack(const QTransform &world) {
        m_backSport = m_g->m_sport;
        m_backPick = m_stage == Stage::Pick;
        const qreal dpr = devicePixelRatioF();
        m_back = QPixmap(size() * dpr);
        m_back.setDevicePixelRatio(dpr);
        m_back.fill(Qt::transparent);
        QPainter p(&m_back);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient g(0, 0, 0, height());                     // 桌面稍微壓暗，才看得清楚，也知道現在鍵盤歸遊戲用
        g.setColorAt(0, QColor(24, 22, 18, 70));
        g.setColorAt(1, QColor(24, 22, 18, 130));
        p.fillRect(rect(), g);
        if (m_backPick) return;
        p.setTransform(world);
        const GameArt::Court c = GameArt::courtOf(m_backSport);
        const QRectF slab(0, C::Floor - 6, C::W, C::H - C::Floor + 40);
        QPainterPath clip;
        clip.addRoundedRect(slab, 26, 26);
        p.setClipPath(clip);
        p.fillRect(slab, c.floor);
        p.fillRect(QRectF(0, C::Floor + 14, C::W, 100), c.floor.darker(118));
        p.setPen(QPen(c.line, 3));
        p.drawLine(QPointF(0, C::Floor + 14), QPointF(C::W, C::Floor + 14));
        p.setPen(QPen(c.line, 4));
        if (m_backSport == Sport::Soccer || m_backSport == Sport::Basket || m_backSport == Sport::Badminton)
        for (double x : { m_backSport == Sport::Badminton ? 60.0 : C::W / 2, m_backSport == Sport::Badminton ? C::W - 60 : C::W / 2 }) p.drawLine(QPointF(x, C::Floor - 6), QPointF(x, C::Floor + 14));
        p.setClipping(false);
        if (m_g->useArena()) m_view.back(p, m_g->m_arena);
    }

    QPixmap sprite(const QString &species, const QString &action, int tick, bool flip) {
        const QString key = species + action + QString::number(tick) + (flip ? 'L' : 'R');
        auto it = m_sprites.constFind(key);
        if (it != m_sprites.constEnd()) return *it;
        QImage img = m_g->m_pet->portrait(action, tick, species, species.isEmpty() ? QString() : QStringLiteral("auto"));
        if (img.isNull()) img = m_g->m_pet->portrait(QStringLiteral("idle"), 0);
        if (flip) img = img.mirrored(true, false);
        const QPixmap pm = QPixmap::fromImage(img.scaled(img.size() * 8, Qt::IgnoreAspectRatio, Qt::FastTransformation));
        if (m_sprites.size() > 200) m_sprites.clear();
        m_sprites.insert(key, pm);
        return pm;
    }
    // foot＝腳底中央
    void drawPet(QPainter &p, const QString &species, const QString &action, bool flip, const QPointF &foot, double sx = 1, double sy = 1, double turn = 0) {
        const QPixmap pm = sprite(species, action, int((m_g->useArena() ? m_g->m_arena.time : m_g->m_sim.time) * 8) % 8, flip);
        p.save();
        p.translate(foot);
        if (turn != 0) { p.translate(0, -32); p.rotate(turn); p.translate(0, 32); }
        p.drawPixmap(QRectF(-40 * sx, -64 * sy, 80 * sx, 64 * sy), pm, QRectF(pm.rect()));
        p.restore();
    }
    void shadow(QPainter &p, double x, double height, double w) {
        const double k = qBound(0.35, 1 - height / 500, 1.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, int(80 * k)));
        p.drawEllipse(QPointF(x, C::Floor + 3), w * k, 6 * k);
    }

    void drawPlay(QPainter &p) {
        if (m_g->useArena()) { m_view.paint(p, m_g->m_arena); drawEffects(p); return; }
        const CourtSim &s = m_g->m_sim;
        const QString rival = m_g->rivalSpecies();
        const bool moving = m_shown.left != m_shown.right && m_stage == Stage::Play;
        const QPointF foot = s.pet + QPointF(0, C::PetH);

        if (s.sport == Sport::Soccer) drawGoal(p, s);
        if (s.sport == Sport::Badminton) GameArt::net(p);

        // 集氣時的預測路線
        const auto path = s.aim();
        p.setPen(Qt::NoPen);
        for (int i = 0; i < path.size(); ++i) {
            p.setBrush(QColor(255, 255, 255, 235 - 150 * i / qMax(1, int(path.size()))));
            p.drawEllipse(path[i], 5 - 2.5 * i / path.size(), 5 - 2.5 * i / path.size());
        }

        if (s.sport == Sport::Soccer) {
            const double kx = s.goalX() + (s.right ? 16 : -16);
            const bool ready = s.keeperY <= 0 && s.keeperWait < 0.3, up = s.keeperY > 0;
            shadow(p, kx, s.keeperY, 34);
            drawPet(p, rival, up ? QStringLiteral("grab") : QStringLiteral("idle"), s.right, { kx, C::Floor - s.keeperY }, ready ? 1.15 : 1, ready ? 0.72 : up ? 1.18 : 1);
        }
        if (s.sport == Sport::Badminton) {
            shadow(p, s.rival.x(), 0, 34);
            drawPet(p, rival, QStringLiteral("walk"), true, s.rival + QPointF(0, C::PetH));
            GameArt::racket(p, s.rival + QPointF(-26, 2), -35 - 80 * std::sin(s.rivalSwing / 0.22 * 3.14159));
            if (s.live) {                                         // 球會落在哪：先跑到圈圈裡
                const double x = s.landing();
                p.setPen(QPen(s.side < 0 ? QColor("#ffd54f") : QColor(255, 255, 255, 130), 3));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(QPointF(x, C::Floor + 3), 30, 8);
            }
        }

        shadow(p, s.pet.x(), C::Floor - foot.y(), 34);
        const double sq = s.charge > 0 ? 0.28 * s.charge : 0;
        QString act = moving ? QStringLiteral("walk") : QStringLiteral("idle");
        if (s.air) act = QStringLiteral("grab");
        else if (s.charge >= 0) act = QStringLiteral("sit");
        drawPet(p, QString(), act, s.face < 0, foot, 1 + sq * 0.6, 1 - sq);
        if (s.sport == Sport::Badminton) GameArt::racket(p, s.pet + QPointF(26, 2), 35 + 80 * std::sin(s.swing / 0.22 * 3.14159));
        if (s.sport == Sport::Soccer) shadow(p, s.ball.x(), C::Floor - s.ball.y() - 15, 15);
        GameArt::ball(p, s.sport, s.ball, s.sport == Sport::Soccer ? 15 : 11, s.live ? s.ballV : QPointF(0, 1), s.ball.x() * 3.8);

        if (s.charge >= 0) {                                      // 力道條
            const QRectF r(s.pet.x() - 45, foot.y() - 92, 90, 12);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(30, 26, 20, 190));
            p.drawRoundedRect(r, 6, 6);
            p.setBrush(QColor::fromHsvF(0.33 * (1 - s.charge), 0.75, 0.95));
            p.drawRoundedRect(QRectF(r.x() + 2, r.y() + 2, qMax(8.0, 86 * s.charge), 8), 4, 4);
        }
        drawEffects(p);
    }

    void drawEffects(QPainter &p) {
        p.setPen(Qt::NoPen);
        for (const Part &q : m_parts) { QColor c = q.c; c.setAlphaF(qBound(0.0, q.life * 2.5, 1.0)); p.setBrush(c); p.drawEllipse(q.pos, 4.5, 4.5); }
        for (const Txt &t : m_texts) {
            p.setOpacity(qBound(0.0, t.life * 2.2, 1.0));
            p.drawPixmap(QPointF(qBound(0.0, t.pos.x() - 200, C::W - 400), t.pos.y() - 25), t.img);
            p.setOpacity(1);
        }
    }

    void drawGoal(QPainter &p, const CourtSim &s) {
        const double gx = s.goalX();
        GameArt::goal(p, s.right);
        const double box = gx + (s.right ? -C::Box : C::Box);     // 帶球只能到這條線
        p.setPen(QPen(QColor("#eef7e6"), 5));
        p.drawLine(QPointF(box, C::Floor - 6), QPointF(box, C::Floor + 14));
    }

    void drawHud(QPainter &p) {
        const bool duel = m_g->duel();
        const Arena &a = m_g->m_arena;
        const double half = duel ? 310 : 210;
        const QRectF bar(C::W / 2 - half, 14, half * 2, 58);
        p.setPen(QPen(m_look.border, 2));
        p.setBrush(m_look.bg);
        p.drawRoundedRect(bar, 29, 29);
        const int left = m_g->remaining();
        p.setFont(font(32, true));
        p.setPen(left <= 10 || (duel && a.golden) ? QColor("#d43c2a") : m_look.accent);
        p.drawText(bar, Qt::AlignCenter, QString::number(left));
        if (duel) {                                               // 兩邊各一組：名字、分數，顏色跟腳下的圈一樣
            for (int i = 0; i < 2; ++i) {
                const double x = i ? bar.right() - 22 : bar.left() + 22;
                p.setPen(Qt::NoPen);
                p.setBrush(m_view.side[i]);
                p.drawEllipse(QPointF(x + (i ? -6 : 6), bar.center().y()), 8, 8);
                p.setPen(m_look.ink);
                p.setFont(font(19, true));
                const QRectF name = i ? QRectF(bar.center().x() + 112, bar.y(), 154, 58) : QRectF(bar.left() + 44, bar.y(), 154, 58);
                p.drawText(name, Qt::AlignVCenter | (i ? Qt::AlignRight : Qt::AlignLeft), QFontMetricsF(p.font()).elidedText(m_g->m_names[i], Qt::ElideRight, 154));
                p.setFont(font(32, true));
                p.drawText(QRectF(bar.center().x() + (i ? 42 : -112), bar.y(), 70, 58), Qt::AlignCenter, QString::number(a.score[i]));
            }
        } else {
            p.setPen(m_look.ink);
            p.setFont(font(20, true));
            p.drawText(bar.adjusted(28, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, PetGame::sportName(m_g->m_sport));
            p.drawText(bar.adjusted(0, 0, -28, 0), Qt::AlignVCenter | Qt::AlignRight, QStringLiteral("%1 分").arg(m_g->score()));
        }
        auto rows = m_g->board();
        if (rows.size() > 1 && !duel) {
            std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
            p.setFont(font(16, true));
            double y = 82;
            for (int i = 0; i < rows.size() && i < 8; ++i, y += 29) {
                const bool me = rows[i].first == m_g->m_myName;
                p.setPen(Qt::NoPen);
                p.setBrush(me ? m_look.accent : QColor(30, 26, 20, 170));
                const QRectF r(C::W / 2 - 120, y, 240, 25);
                p.drawRoundedRect(r, 12, 12);
                p.setPen(Qt::white);
                p.drawText(r.adjusted(14, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("%1. %2").arg(i + 1).arg(rows[i].first));
                p.drawText(r.adjusted(0, 0, -14, 0), Qt::AlignVCenter | Qt::AlignRight, QString::number(rows[i].second));
            }
        }
        // 下方：按鍵說明，按著的鍵會亮；最右邊的結束可以點
        const Hint h = hintOf(m_g->m_sport, !duel);
        p.setFont(font(18, true));
        const QFontMetricsF fm(p.font());
        const double cap = 36, gap = 10, sep = 34;
        const QString t[] = { QString::fromUtf8(h.move), QString::fromUtf8(h.up), QString::fromUtf8(h.down) };
        const int n = h.up ? 3 : 1;
        double w = cap * 4 + (h.up ? 6 + gap * 3 : 18 + gap) + sep * n + 120 + 124;
        for (int i = 0; i < n; ++i) w += fm.horizontalAdvance(t[i]);
        QVector<std::tuple<QVector<int>, bool, QString>> more;    // 疊方塊多兩個鍵；兩人同一台時右邊的人用 Enter
        const Keys held = both(false);
        if (m_g->m_sport == Sport::Blocks) more = { { m_g->m_mode == PetGame::Mode::Local ? QVector<int>{ Qt::Key_Space, Qt::Key_Return } : QVector<int>{ Qt::Key_Space }, held.drop, QStringLiteral("直接落下") }, { { Qt::Key_Shift }, held.hold, QStringLiteral("暫存") } };
        const double word = 58;
        for (const auto &[ks, dn, tx] : more) w += ks.size() * (word + 6) - 6 + gap + fm.horizontalAdvance(tx) + sep;
        double x = (C::W - w) / 2;
        const double y = C::Floor + 27;
        const QColor on = m_look.accent;
        auto label = [&](const QString &v) { p.setPen(Qt::white); p.drawText(QRectF(x, y, 600, cap), Qt::AlignVCenter | Qt::AlignLeft, v); x += fm.horizontalAdvance(v) + sep; };
        auto key = [&](int k, bool down, double after) { GameArt::keycap(p, { x, y, cap, cap }, k, down, m_look.ink, on); x += cap + after; };
        key(Qt::Key_Left, held.left, 6);
        key(Qt::Key_Right, held.right, h.up ? gap : 6);
        if (h.up) label(t[0]);
        key(Qt::Key_Up, held.up, h.up ? gap : 6);
        if (h.up) label(t[1]);
        key(Qt::Key_Down, held.down, gap);
        label(h.up ? t[2] : t[0]);
        for (const auto &[ks, dn, tx] : more) {
            for (int k : ks) { GameArt::keycap(p, { x, y, word, cap }, k, dn, m_look.ink, on); x += word + 6; }
            x += gap - 6;
            label(tx);
        }
        m_quit = QRectF(x, y - 2, 120, 40);
        p.setPen(Qt::NoPen);
        p.setBrush(m_hover == kClose ? m_look.accent : QColor(0, 0, 0, 90));
        p.drawRoundedRect(m_quit, 20, 20);
        p.setPen(Qt::white);
        p.drawText(m_quit, Qt::AlignCenter, QStringLiteral("Esc 結束"));
        m_mute = m_quit.translated(130, 0);
        p.setPen(Qt::NoPen);
        p.setBrush(m_hover == kSound ? m_look.accent : QColor(0, 0, 0, 90));
        p.drawRoundedRect(m_mute, 20, 20);
        p.setPen(Qt::white);
        p.drawText(m_mute, Qt::AlignCenter, m_g->muted() ? QStringLiteral("M 靜音中") : QStringLiteral("M 聲音"));
        if (!hasKeys() && m_stage == Stage::Play) pill(p, QPointF(C::W / 2, 330), back());                 // 連線時不能暫停，提醒怎麼拿回鍵盤
    }

    QString back() const { return m_hotkey ? QStringLiteral("按 Ctrl + Alt + G 回到遊戲") : QStringLiteral("從寵物選單的「小遊戲」回到遊戲"); }
    void pill(QPainter &p, const QPointF &c, const QString &t) {
        p.setFont(font(20, true));
        const double w = QFontMetricsF(p.font()).horizontalAdvance(t) + 56;
        const QRectF r(c.x() - w / 2, c.y() - 24, w, 48);
        p.setPen(QPen(m_look.border, 2));
        p.setBrush(m_look.bg);
        p.drawRoundedRect(r, 24, 24);
        p.setPen(m_look.ink);
        p.drawText(r, Qt::AlignCenter, t);
    }
    void drawPaused(QPainter &p) { pill(p, QPointF(width() / 2.0, 40), QStringLiteral("遊戲暫停中，剩 %1 秒。點這裡，或").arg(m_g->remaining()) + back()); }

    // ── 選遊戲與對手／這一局的結果 ──
    enum { kMode0 = 0, kGame0 = 10, kStart = 40, kClose = 41, kHow = 42, kSound = 43 };
    struct Layout { QRectF card, start, how, close; QVector<QRectF> modes, games; double top = 0; };
    Layout pickLayout() const {
        Layout l;
        const int rows = m_result.size();
        const double head = rows ? 40 + (rows - 1) * 27 + 10 : 0;
        const double w = 1010, h = 24 + head + 46 + 16 + 2 * 142 + 12 + 16 + 46 + 22;
        l.card = QRectF((C::W - w) / 2, (C::H - h) / 2, w, h);
        l.top = l.card.top() + 24;
        double y = l.top + head;
        const int n = m_g->modes().size();
        const double mw = (w - 56 - (n - 1) * 8) / n;
        for (int i = 0; i < n; ++i) l.modes << QRectF(l.card.left() + 28 + i * (mw + 8), y, mw, 46);
        y += 62;
        for (int i = 0; i < kSportCount; ++i) l.games << QRectF(l.card.left() + 28 + i % kCols * 193.4, y + i / kCols * 154, 181, 142);
        y += 2 * 142 + 12 + 16;
        l.start = QRectF(l.card.right() - 28 - 190, y, 190, 46);
        l.how = QRectF(l.start.left() - 12 - 100, y, 100, 46);
        l.close = QRectF(l.how.left() - 12 - 90, y, 90, 46);
        return l;
    }
    int hit(const QPointF &px) const {
        const QPointF q = world().inverted().map(px);
        if (m_guide) return -1;
        if (m_stage != Stage::Pick) return m_quit.contains(q) ? kClose : m_mute.contains(q) ? kSound : -1;
        const Layout l = pickLayout();
        if (l.close.contains(q)) return kClose;
        if (m_g->joined()) return -1;                             // 客人只能等主持人選
        if (l.start.contains(q)) return kStart;
        if (l.how.contains(q)) return kHow;
        for (int i = 0; i < l.modes.size(); ++i) if (l.modes[i].contains(q)) return kMode0 + i;
        for (int i = 0; i < l.games.size(); ++i) if (l.games[i].contains(q)) return kGame0 + i;
        return -1;
    }
    void chooseMode(int i) {
        m_note.clear();
        if (i >= 0 && i < m_g->modes().size()) m_g->setMode(m_g->modes()[i].first);
    }
    void go() {
        if (m_g->joined()) return;
        const QString why = m_g->play(Sport(m_pick));
        if (!why.isEmpty()) m_note = why;
    }
    // 上下換列、左右換選項；停在「開始」再按一次下就開始，所以只用四個方向鍵也能玩
    void pickKey(int k) {
        if (m_g->joined()) return;
        const int modes = m_g->modes().size();
        const int d = k == Qt::Key_Right || k == Qt::Key_D ? 1 : k == Qt::Key_Left || k == Qt::Key_A ? -1 : 0;
        if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) foot();
        else if (k == Qt::Key_Down || k == Qt::Key_S) {
            if (m_row == 3) { foot(); return; }
            if (m_row == 1) m_pick += kCols;
            else if (m_row == 0) m_pick %= kCols;
            m_foot = FootStart;
            ++m_row;
        } else if (k == Qt::Key_Up || k == Qt::Key_W) {
            if (m_row == 0) return;
            if (m_row == 2) m_pick -= kCols;
            else if (m_row == 3 && m_pick < kCols) m_pick += kCols;
            --m_row;
        } else if (d) {
            if (m_row == 0) chooseMode((m_g->modeIndex() + d + modes) % modes);
            else if (m_row < 3) m_pick = m_pick / kCols * kCols + (m_pick % kCols + d + kCols) % kCols;
            else m_foot = Foot((m_foot - d + 3) % 3);
        }
    }

    void foot() {
        if (m_row < 3 || m_foot == FootStart) go();
        else if (m_foot == FootHow) openGuide();
        else m_g->stop();
    }

    // 玩法：目標、每個按鍵做什麼、一個小技巧
    void drawGuide(QPainter &p, Sport s, bool solo) {
        const Guide g = guideOf(s, solo);
        p.setFont(font(19));
        const double w = 820, rowH = 46;
        QString goal = QString::fromUtf8(g.goal);
        const auto mode = m_stage == Stage::Count ? m_g->m_mode : m_g->modes()[m_g->modeIndex()].first;
        if (s == Sport::Blocks && mode == PetGame::Mode::Local) goal += QStringLiteral("\n左邊的人用 W A S D、空白鍵、左 Shift；右邊的人用方向鍵、Enter、右 Shift。");
        const double goalH = QFontMetricsF(font(19)).boundingRect(QRectF(0, 0, w - 80, 400), Qt::TextWordWrap, goal).height() + 6;
        const double h = 26 + 62 + goalH + 14 + g.moves.size() * rowH + 12 + 44 + 14 + 44 + 24;
        const QRectF card((C::W - w) / 2, (C::H - h) / 2, w, h);
        p.setPen(QPen(m_look.border, 2));
        p.setBrush(m_look.bg);
        p.drawRoundedRect(card, 34, 34);
        double y = card.top() + 26;
        GameArt::icon(p, s, { card.left() + 68, y + 25 }, 24);
        p.setPen(m_look.accent);
        p.setFont(font(28, true));
        p.drawText(QRectF(card.left() + 112, y, w - 150, 50), Qt::AlignVCenter | Qt::AlignLeft, PetGame::sportName(s));
        y += 62;
        p.setPen(m_look.ink);
        p.setFont(font(19));
        p.drawText(QRectF(card.left() + 40, y, w - 80, goalH), Qt::TextWordWrap, goal);
        y += goalH + 14;
        for (const auto &m : g.moves) {
            double x = card.left() + 40;
            p.setFont(font(17, true));
            for (const char *c = m.first; *c; ++c) {
                const int key = *c == '<' ? Qt::Key_Left : *c == '>' ? Qt::Key_Right : *c == '^' ? Qt::Key_Up : *c == 'v' ? Qt::Key_Down : *c == 's' ? Qt::Key_Space : *c == 'S' ? Qt::Key_Shift : 0;
                if (key) { const double cw = GameArt::keyword(key).isEmpty() ? 34 : 62; GameArt::keycap(p, { x, y + 5, cw, 34 }, key, false, m_look.ink, m_look.accent); x += cw + 6; continue; }
                const QString word = *c == '+' ? QStringLiteral("加") : *c == '2' ? QStringLiteral("連點") : QStringLiteral("按住");
                const double tw = QFontMetricsF(p.font()).horizontalAdvance(word);
                p.setPen(m_look.muted);
                p.drawText(QRectF(x, y, tw + 4, 44), Qt::AlignVCenter | Qt::AlignLeft, word);
                x += tw + 10;
            }
            p.setPen(m_look.ink);
            p.setFont(font(18, true));
            p.drawText(QRectF(card.left() + 230, y, w - 270, 44), Qt::AlignVCenter | Qt::AlignLeft, QString::fromUtf8(m.second));
            y += rowH;
        }
        y += 12;
        const QRectF tip(card.left() + 40, y, w - 80, 44);
        p.setPen(Qt::NoPen);
        p.setBrush(m_look.hover);
        p.drawRoundedRect(tip, 22, 22);
        p.setPen(m_look.ink);
        p.setFont(font(17));
        p.drawText(tip.adjusted(22, 0, -16, 0), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("小技巧：") + QString::fromUtf8(g.tips[0]));
        y += 58;
        const bool ready = m_stage == Stage::Count;
        const QRectF ok(card.center().x() - 150, y, 300, 44);
        p.setPen(Qt::NoPen);
        p.setBrush(m_look.accent);
        p.drawRoundedRect(ok, 22, 22);
        p.setPen(Qt::white);
        p.setFont(font(18, true));
        p.drawText(ok, Qt::AlignCenter, ready ? QStringLiteral("按任意鍵開始") : QStringLiteral("按任意鍵回選單"));
    }

    void drawPick(QPainter &p) {
        const bool guest = m_g->joined();
        const Layout l = pickLayout();
        p.setPen(QPen(m_look.border, 2));
        p.setBrush(m_look.bg);
        p.drawRoundedRect(l.card, 34, 34);
        double y = l.top;
        for (int i = 0; i < m_result.size(); ++i) {
            p.setFont(font(i ? 19 : 28, true));
            p.setPen(i ? m_look.ink : m_look.accent);
            p.drawText(QRectF(l.card.left(), y, l.card.width(), i ? 27 : 40), Qt::AlignCenter, m_result[i]);
            y += i ? 27 : 40;
        }
        if (guest) p.setOpacity(0.45);                            // 由主持人選，這裡只能看
        const auto modes = m_g->modes();
        for (int i = 0; i < l.modes.size(); ++i) {
            const bool on = i == m_g->modeIndex() && !guest, focus = m_row == 0 && on && !guest;
            p.setPen(focus ? QPen(m_look.accent, 4) : QPen(m_look.line, 2));
            p.setBrush(on ? m_look.accent : m_hover == kMode0 + i ? m_look.hover : m_look.bg.lighter(102));
            p.drawRoundedRect(l.modes[i], 23, 23);
            if (focus) { p.setPen(QPen(m_look.bg, 2)); p.setBrush(Qt::NoBrush); p.drawRoundedRect(l.modes[i].adjusted(4, 4, -4, -4), 19, 19); }
            p.setPen(on ? QColor(Qt::white) : m_look.ink);
            p.setFont(font(18, true));
            p.drawText(l.modes[i], Qt::AlignCenter, modes[i].second);
        }
        for (int i = 0; i < l.games.size(); ++i) {
            const Sport s = Sport(i);
            const bool on = i == m_pick && !guest, focus = on && (m_row == 1 || m_row == 2);
            const QRectF r = focus ? l.games[i].adjusted(-3, -3, 3, 3) : l.games[i];
            p.setPen(on ? QPen(m_look.accent, focus ? 4 : 2) : QPen(m_look.line, 2));
            p.setBrush(on ? m_look.hover : m_look.bg.lighter(102));
            p.drawRoundedRect(r, 24, 24);
            GameArt::icon(p, s, { r.center().x(), r.top() + 47 }, 28);
            p.setPen(m_look.ink);
            p.setFont(font(20, true));
            p.drawText(QRectF(r.left(), r.top() + 84, r.width(), 26), Qt::AlignCenter, PetGame::sportName(s));
            p.setPen(m_look.muted);
            p.setFont(font(15));
            p.drawText(QRectF(r.left(), r.top() + 110, r.width(), 22), Qt::AlignCenter, m_g->subtitle(s));
        }
        p.setOpacity(1);
        const QRectF foot(l.card.left() + 28, l.start.top(), l.close.left() - l.card.left() - 44, 46);
        p.setFont(font(17, true));
        if (guest || !m_note.isEmpty()) {
            p.setPen(m_note.isEmpty() ? m_look.muted : QColor("#c8452f"));
            p.drawText(foot, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, guest ? QStringLiteral("等主持人開下一局") : m_note);
        } else {
            double x = foot.left();
            for (int k : { Qt::Key_Left, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down }) { GameArt::keycap(p, { x, foot.top() + 7, 32, 32 }, k, false, m_look.ink, m_look.accent); x += 38; }
            p.setPen(m_look.muted);
            p.drawText(QRectF(x + 8, foot.top(), foot.right() - x - 8, 46), Qt::AlignVCenter | Qt::AlignLeft, m_row == 3 ? (m_foot == FootStart ? QStringLiteral("再按一次 ↓ 開始") : m_foot == FootHow ? QStringLiteral("再按一次 ↓ 看玩法") : QStringLiteral("再按一次 ↓ 關閉")) : QStringLiteral("選擇，也可以用滑鼠點"));
        }
        auto button = [&](const QRectF &r, const QString &t, bool strong, bool hot, bool focus) {
            p.setPen(focus ? QPen(m_look.ink, 4) : QPen(strong ? m_look.accent : m_look.line, 2));
            p.setBrush(strong ? (hot ? m_look.accent.darker(112) : m_look.accent) : hot ? m_look.hover : m_look.bg);
            p.drawRoundedRect(r, 23, 23);
            p.setPen(strong ? QColor(Qt::white) : m_look.ink);
            p.setFont(font(18, true));
            p.drawText(r, Qt::AlignCenter, t);
        };
        button(l.close, QStringLiteral("關閉"), false, m_hover == kClose, m_row == 3 && m_foot == FootClose);
        if (!guest) button(l.how, QStringLiteral("玩法"), false, m_hover == kHow, m_row == 3 && m_foot == FootHow);
        if (!guest) button(l.start, m_result.isEmpty() ? QStringLiteral("開始") : m_pick == int(m_g->m_sport) ? QStringLiteral("再玩一局") : QStringLiteral("玩這個"), true, m_hover == kStart, m_row == 3 && m_foot == FootStart);
    }

    PetGame *m_g;
    Stage m_stage = Stage::Off;
    DeskPet::MenuLook m_look;
    QTimer m_timer;
    QElapsedTimer m_last, m_since;
    Keys m_held[2], m_tapped[2], m_shown;                         // [0] 是 WASD，[1] 是方向鍵
    ArenaView m_view;
    double m_acc = 0, m_count = 3, m_lost = 0, m_pausedFor = 0, m_overFor = 0;
    bool m_paused = false, m_hotkey = false, m_backPick = false, m_hadKeys = false;
    int m_pick = 0, m_row = 1, m_hover = -1;                      // m_row：0 對手、1–2 遊戲、3 開始
    QRectF m_quit, m_mute;
    GameSound m_sound;
    int m_guard = 700;                                            // 剛換畫面，這麼久（毫秒）之內不收按鍵
    int m_beep = 4;                                               // 倒數響到第幾聲
    bool m_music = false, m_guide = false;                        // 開場音響過了；正在看玩法
    Foot m_foot = FootStart;
    QString m_note;
    QRegion m_board0;
    QPixmap m_back;
    Sport m_backSport = Sport::Basket;
    QHash<QString, QPixmap> m_sprites;
    QVector<Part> m_parts;
    QVector<Txt> m_texts;
    QStringList m_result;
    QRegion m_moved;                                              // 上一格畫過、這一格要蓋掉的範圍
    QVector<int> m_hud;
    QVector<QPair<QString, int>> m_board;
    const QRectF kTop{ C::W / 2 - 316, 8, 632, 68 };
};

// ───────────────────────── 遊戲本體 ─────────────────────────
PetGame::PetGame(DeskPet *pet) : QObject(pet), m_pet(pet), m_field(new GameField(this)) {
    m_choice = Mode(qBound(0, pet->setting("gameMode", int(Mode::Cpu)).toInt(), 3));
    m_bot = qEnvironmentVariableIsSet("COOL_GAME_BOT");                      // 測試用：真的送出上下左右按鍵來玩
    const QString go = qEnvironmentVariable("COOL_GAME_START");              // 測試用：開機後自動開一局
    if (!go.isEmpty()) {
        const int secs = qEnvironmentVariableIntValue("COOL_GAME_SECS");
        QTimer::singleShot(9000, this, [this, go, secs] {
            const QString mode = qEnvironmentVariable("COOL_GAME_MODE");
            m_choice = mode == "cpu" ? Mode::Cpu : mode == "local" ? Mode::Local : Mode::Solo;
            if (go == "pick") summon();
            else begin(sportOf(go), m_choice, secs > 0 ? secs : 60, 0);
        });
    }
    if (qEnvironmentVariableIsSet("COOL_GAME_HOST"))                        // 測試用：自動主持並開賽
        QTimer::singleShot(8000, this, [this] {
            host();
            const QString duel = qEnvironmentVariable("COOL_GAME_DUEL");
            if (duel.isEmpty()) { QTimer::singleShot(9000, this, [this] { startMatch(Sport::Basket); }); return; }
            auto *t = new QTimer(this);                               // 有人加入就跟他對打
            connect(t, &QTimer::timeout, this, [this, t, duel] { if (startDuel(sportOf(duel))) t->deleteLater(); });
            t->start(1500);
        });
    const QString joinTo = qEnvironmentVariable("COOL_GAME_JOIN");           // 測試用：自動加入
    if (!joinTo.isEmpty()) QTimer::singleShot(12000, this, [this, joinTo] { joinHost(joinTo); });
    m_joinTimeout.setSingleShot(true);
    connect(&m_joinTimeout, &QTimer::timeout, this, [this] { if (m_sock && !m_connected) { leave(); setStatus(QStringLiteral("連線逾時，請確認位址與防火牆。")); } });
}

PetGame::~PetGame() { leave(); delete m_field; }

namespace {
struct Named { const char *key, *name; };
const Named kNamed[kSportCount] = { { "basket", "籃球" }, { "soccer", "足球" }, { "badminton", "羽球" }, { "snake", "貪食蛇" }, { "coins", "搶金幣" }, { "rhythm", "跟節拍" }, { "run", "障礙賽跑" }, { "blocks", "疊方塊" }, { "sumo", "推擠相撲" }, { "paint", "塗地盤" } };
QString rowsText(int a, int b) { return QStringLiteral("%1：%2").arg(a).arg(b); }
}
QString PetGame::sportName(Sport s) { return QString::fromUtf8(kNamed[int(s)].name); }
QString PetGame::sportKey(Sport s) { return QString::fromLatin1(kNamed[int(s)].key); }
Sport PetGame::sportOf(const QString &key) {
    for (int i = 0; i < kSportCount; ++i) if (key == QLatin1String(kNamed[i].key)) return Sport(i);
    return Sport::Basket;
}
bool PetGame::hasHotkey() const { return m_field->hotkey(); }

int PetGame::score() const { return useArena() ? m_arena.score[qMax(0, m_me)] : m_sim.score; }
int PetGame::remaining() const { return m_active ? qMax(0, int(std::ceil(useArena() ? m_arena.left : m_left))) : 0; }
int PetGame::points() const { return m_pet->setting("gamePoints", 0).toInt(); }
// 籃球改成撿球投籃之後計分不同，最佳紀錄另外記
static QByteArray bestKey(Sport s) { return (s == Sport::Basket ? "gameBallBest_" : "gameKeyBest_") + PetGame::sportKey(s).toLatin1(); }
int PetGame::best(Sport s) const { return m_pet->setting(bestKey(s).constData(), 0).toInt(); }
int PetGame::wins(Sport s) const { return m_pet->setting(("gameWins_" + sportKey(s).toLatin1()).constData(), 0).toInt(); }
int PetGame::level(Sport s) const { return qBound(1, m_pet->setting(("gameLevel_" + sportKey(s).toLatin1()).constData(), 2).toInt(), 5); }
QString PetGame::rivalSpecies() const { return m_pet->m_species == QLatin1String("penguin") ? QStringLiteral("panda") : QStringLiteral("penguin"); }

QVector<QPair<PetGame::Mode, QString>> PetGame::modes() const {
    if (hosting()) return { { Mode::Net, QStringLiteral("連線對打") }, { Mode::Solo, QStringLiteral("一起比分數") } };
    return { { Mode::Cpu, QStringLiteral("對電腦") }, { Mode::Local, QStringLiteral("兩人同一台") }, { Mode::Net, QStringLiteral("連線對打") }, { Mode::Solo, QStringLiteral("單人計分") } };
}
int PetGame::modeIndex() const {
    const auto m = modes();
    for (int i = 0; i < m.size(); ++i) if (m[i].first == m_choice) return i;
    return 0;
}
bool PetGame::muted() const { return m_pet->setting("gameMute", false).toBool(); }
void PetGame::setMuted(bool on) { m_pet->setSetting("gameMute", on); }

void PetGame::setMode(Mode m) {
    m_choice = m;
    m_pet->setSetting("gameMode", int(m));
}

QString PetGame::subtitle(Sport s) const {
    switch (modes()[modeIndex()].first) {
    case Mode::Solo: return QStringLiteral("最佳 %1 分").arg(best(s));
    case Mode::Cpu: return QStringLiteral("贏 %1 次，對手等級 %2").arg(wins(s)).arg(level(s));
    default: break;
    }
    const int t = Arena::target(s);
    return t ? QStringLiteral("先得 %1 分").arg(t) : s == Sport::Run ? QStringLiteral("先跑完 %1 公尺").arg(int(Arena::RaceMeters)) : QStringLiteral("%1 秒比分數").arg(int(Arena::duelSecs(s)));
}

// 從選單開始；不能開始時回傳原因
QString PetGame::play(Sport s) {
    if (joined()) return QStringLiteral("等主持人開下一局");
    const Mode m = modes()[modeIndex()].first;
    if (hosting()) {
        if (m == Mode::Net) return startDuel(s) ? QString() : QStringLiteral("還沒有人加入");
        startMatch(s);
        return {};
    }
    if (m == Mode::Net) {                                         // 還沒連線：帶去主持或加入的地方
        stop();
        m_pet->m_dash->popup(PetDash::Page::Games);
        return {};
    }
    start(s);
    return {};
}

void PetGame::enter() {
    if (m_pet->m_dash && m_pet->m_dash->isVisible()) m_pet->m_dash->hide();
    m_pet->m_bubble.hide();
    m_pet->setHeld(true);                                    // 桌面上的寵物上場去了
}

void PetGame::summon() {
    if (m_active) { m_field->grabKeys(); return; }
    if (m_field->stage() == GameField::Stage::Pick) { m_field->grabKeys(); return; }
    enter();
    m_field->setResult({});
    m_field->open(GameField::Stage::Pick);
}

void PetGame::start(Sport s) {
    const Mode m = modes()[modeIndex()].first;
    begin(s, m == Mode::Net ? Mode::Cpu : m, 60, 0);
}

void PetGame::begin(Sport s, Mode mode, int secs, quint32 seed) {
    m_sport = s;
    m_mode = mode;
    if (mode != Mode::Net) m_me = 0;
    m_left = qBound(10, secs, 300);
    if (!seed) seed = QRandomGenerator::global()->generate() | 1u;
    m_seed = seed;
    m_sim.reset(s, seed);
    m_arena.reset(s, duel() ? 2 : 1, seed, duel() && secs == 60 ? Arena::duelSecs(s) : m_left);
    m_myName = hosting() || !joined() || m_myName.isEmpty() ? clean(m_pet->m_name) : m_myName;
    m_level = level(s);
    if (mode != Mode::Net) {
        m_species[0].clear();                                     // 空的＝自己的寵物，含毛色
        m_species[1] = rivalSpecies();
        m_names[0] = mode == Mode::Local ? QStringLiteral("W A S D") : m_myName;
        m_names[1] = mode == Mode::Local ? QStringLiteral("方向鍵") : QStringLiteral("電腦 等級 %1").arg(m_level);
    }
    m_netHeld = m_netTapped = Keys();
    m_active = true;
    for (auto &p : m_peers) p.score = 0;
    rebuildBoard();
    enter();
    m_field->setResult({});
    m_field->open(GameField::Stage::Count);
}

void PetGame::stop() {
    if (m_active && m_mode == Mode::Net) {
        if (hosting()) broadcast("{\"t\":\"stop\"}\n");
        else if (m_me == 1) sendLine(m_sock, QJsonObject{ { "t", "quit" } });
    }
    m_active = false;
    m_field->close();
    m_pet->setHeld(false);
}

// 連線對打中途有人離開
void PetGame::abortDuel(const QString &why) {
    if (!m_active || m_mode != Mode::Net) return;
    m_active = false;
    m_field->setResult({ why });
    m_field->open(GameField::Stage::Pick);
}

QString PetGame::tip() const {
    const auto tips = guideOf(m_sport, !duel()).tips;
    return QStringLiteral("小技巧：") + QString::fromUtf8(tips[QRandomGenerator::global()->bounded(int(tips.size()))]);
}

void PetGame::finish() {
    m_active = false;
    QStringList lines;
    if (duel()) {
        const int w = m_arena.winner;
        const QString pts = rowsText(m_arena.score[0], m_arena.score[1]) + (m_sport == Sport::Run ? QStringLiteral(" 公尺") : QString());
        if (m_mode == Mode::Local || m_me < 0)
            lines << (w < 0 ? QStringLiteral("平手　") : (m_mode == Mode::Local ? (w ? QStringLiteral("右邊（方向鍵）贏了　") : QStringLiteral("左邊（W A S D）贏了　")) : QStringLiteral("%1 贏了　").arg(m_names[w]))) + pts;
        else {
            const bool won = w == m_me;
            const int gain = won ? 20 : w < 0 ? 10 : 5;
            m_pet->setSetting("gamePoints", points() + gain);
            lines << (won ? QStringLiteral("你贏了　") : w < 0 ? QStringLiteral("平手　") : QStringLiteral("%1 贏了　").arg(m_mode == Mode::Cpu ? QStringLiteral("電腦") : m_names[w])) + pts;
            QString more = QStringLiteral("積分 +%1，累積 %2").arg(gain).arg(points());
            if (m_mode == Mode::Cpu && w >= 0) {                  // 電腦跟著你的程度調整
                const QByteArray k = sportKey(m_sport).toLatin1();
                const int next = qBound(1, m_level + (won ? 1 : -1), 5);
                if (won) m_pet->setSetting(("gameWins_" + k).constData(), wins(m_sport) + 1);
                m_pet->setSetting(("gameLevel_" + k).constData(), next);
                if (next != m_level) more += QStringLiteral("。下一局對手是等級 %1").arg(next);
            }
            lines << more;
        }
        if (m_mode == Mode::Local || w != m_me) lines << tip();
        if (hosting()) broadcast("{\"t\":\"end\"}\n");
        m_field->setResult(lines);
        m_field->open(GameField::Stage::Pick);
        m_field->ending(m_mode == Mode::Local || m_me < 0 || w == m_me ? 1 : w < 0 ? 0 : -1);
        return;
    }
    const int score = this->score();
    const bool record = score > best(m_sport);
    m_pet->setSetting("gamePoints", points() + score);
    if (record) m_pet->setSetting(bestKey(m_sport).constData(), score);
    lines << QStringLiteral("時間到！%1 %2 分").arg(sportName(m_sport)).arg(score);
    if (m_board.size() > 1) {
        auto rows = m_board;
        std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        for (int i = 0; i < rows.size() && i < 5; ++i) lines << QStringLiteral("%1. %2　%3 分").arg(i + 1).arg(rows[i].first).arg(rows[i].second);
    } else {
        lines << (record && score ? QStringLiteral("新紀錄！累積積分 %1").arg(points()) : QStringLiteral("最佳 %1 分，累積積分 %2").arg(best(m_sport)).arg(points()));
        lines << tip();
    }
    if (hosting()) {
        QJsonArray arr;
        for (const auto &b : m_board) arr.append(QJsonArray{ b.first, b.second });
        broadcast(QJsonDocument(QJsonObject{ { "t", "board" }, { "players", arr }, { "final", true } }).toJson(QJsonDocument::Compact) + "\n");
    }
    m_field->setResult(lines);
    m_field->open(GameField::Stage::Pick);
    m_field->ending(record ? 1 : 0);
}

void PetGame::scored() {
    if (!hosting() && joined()) sendLine(m_sock, QJsonObject{ { "t", "score" }, { "score", score() } });
    else rebuildBoard();
}

// 測試用：把電腦玩家想按的鍵送成真正的鍵盤事件，走完整條路（系統、視窗焦點、按鍵處理）
void PetGame::pressAsBot(const Keys &k) {
#ifdef Q_OS_WIN
    if (!m_field->hasKeys()) return;
    const std::pair<bool Keys::*, WORD> map[] = { { &Keys::left, VK_LEFT }, { &Keys::right, VK_RIGHT }, { &Keys::up, VK_UP }, { &Keys::down, VK_DOWN }, { &Keys::drop, VK_SPACE }, { &Keys::hold, VK_LSHIFT } };
    for (const auto &[m, vk] : map) {
        if (k.*m == m_botKeys.*m) continue;
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = vk;
        in.ki.dwFlags = (vk == VK_SPACE || vk == VK_LSHIFT ? 0 : KEYEVENTF_EXTENDEDKEY) | (k.*m ? 0 : KEYEVENTF_KEYUP);
        SendInput(1, &in, sizeof(in));
    }
    m_botKeys = k;
#else
    Q_UNUSED(k)
#endif
}

// ───────────────────────── 連線 ─────────────────────────
void PetGame::setStatus(const QString &s) { m_status = s; }

QStringList PetGame::localAddresses() const {
    QStringList out;
    for (const QHostAddress &a : QNetworkInterface::allAddresses())
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.toString().startsWith(QLatin1String("169.254")))
            out << a.toString();
    return out;
}

int PetGame::peers() const { return m_peers.size(); }

void PetGame::sendLine(QTcpSocket *s, const QJsonObject &o) {
    if (s && s->state() == QAbstractSocket::ConnectedState) s->write(QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n");
}

void PetGame::broadcast(const QByteArray &line) {
    for (const Peer &p : m_peers) if (p.sock->state() == QAbstractSocket::ConnectedState) p.sock->write(line);
}

void PetGame::rebuildBoard() {
    if (joined()) return;                                    // 加入者的排行榜來自主持人
    m_board.clear();
    m_board.push_back({ m_myName.isEmpty() ? clean(m_pet->m_name) : m_myName, m_active && !duel() ? score() : 0 });
    for (const Peer &p : m_peers) if (!p.name.isEmpty()) m_board.push_back({ p.name, p.score });
    if (hosting()) {
        QJsonArray arr;
        for (const auto &b : m_board) arr.append(QJsonArray{ b.first, b.second });
        broadcast(QJsonDocument(QJsonObject{ { "t", "board" }, { "players", arr }, { "final", false } }).toJson(QJsonDocument::Compact) + "\n");
    }
}

bool PetGame::host() {
    if (m_server) return true;
    leave();
    m_server = new QTcpServer(this);
    if (!m_server->listen(QHostAddress::AnyIPv4, kPort)) {
        setStatus(QStringLiteral("無法主持：%1").arg(m_server->errorString()));
        delete m_server;
        m_server = nullptr;
        return false;
    }
    m_myName = clean(m_pet->m_name);
    connect(m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *s = m_server->nextPendingConnection()) {
            if (m_peers.size() >= kMaxPeers) { s->disconnectFromHost(); s->deleteLater(); continue; }
            s->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            m_peers.push_back({ s, QString(), QString(), 0, {} });
            connect(s, &QTcpSocket::readyRead, this, [this, s] {
                for (Peer &p : m_peers) {
                    if (p.sock != s) continue;
                    p.buf += s->readAll();
                    if (p.buf.size() > 8192 && !p.buf.contains('\n')) { s->disconnectFromHost(); return; }   // 亂送資料就斷線
                    int i;
                    while ((i = p.buf.indexOf('\n')) >= 0) {
                        const QByteArray line = p.buf.left(i);
                        p.buf.remove(0, i + 1);
                        if (line.size() <= 4096) onHostLine(p, line);
                    }
                    return;
                }
            });
            connect(s, &QTcpSocket::disconnected, this, [this, s] {
                for (int i = 0; i < m_peers.size(); ++i)
                    if (m_peers[i].sock == s) { m_peers.remove(i); break; }
                s->deleteLater();
                if (s == m_duelSock) { m_duelSock = nullptr; duelLeft(QStringLiteral("%1 離線了，這一局不算").arg(m_names[1])); }
                rebuildBoard();
            });
        }
    });
    setStatus(QStringLiteral("等待其他人加入"));
    rebuildBoard();
    return true;
}

void PetGame::onHostLine(Peer &p, const QByteArray &line) {
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    const QString t = o.value("t").toString();
    if (t == "hello" && p.name.isEmpty()) {
        if (o.value("v").toInt() != kProtocol) {                 // 舊版是甩寵物的玩法，分數不能一起比
            setStatus(QStringLiteral("%1 的版本不同，要更新到一樣的版本才能一起玩").arg(clean(o.value("name").toString())));
            QTcpSocket *s = p.sock;
            QTimer::singleShot(0, s, [s] { s->disconnectFromHost(); });
            return;
        }
        QString n = clean(o.value("name").toString());
        QString uniq = n;
        for (int k = 2;; ++k) {
            bool dup = uniq == m_myName;
            for (const Peer &q : m_peers) if (q.name == uniq) dup = true;
            if (!dup) break;
            uniq = QStringLiteral("%1#%2").arg(n).arg(k);
        }
        p.name = uniq;
        p.species = speciesOf(o.value("species").toString());
        sendLine(p.sock, QJsonObject{ { "t", "welcome" }, { "name", uniq }, { "v", kProtocol } });
        rebuildBoard();
    } else if (t == "k" && p.sock == m_duelSock) {                // 對打的對手按了什麼
        const int b = o.value("k").toInt();
        const Keys k{ bool(b & 1), bool(b & 2), bool(b & 4), bool(b & 8), bool(b & 16), bool(b & 32) };
        for (bool Keys::*m : { &Keys::left, &Keys::right, &Keys::up, &Keys::down, &Keys::drop, &Keys::hold }) if (k.*m && !(m_netHeld.*m)) m_netTapped.*m = true;
        m_netHeld = k;
    } else if (t == "quit" && p.sock == m_duelSock) {
        m_duelSock = nullptr;
        duelLeft(QStringLiteral("%1 離開了，這一局不算").arg(p.name));
    } else if (t == "score" && !p.name.isEmpty()) {
        p.score = qBound(0, o.value("score").toInt(), 100000);
        rebuildBoard();
    }
}

void PetGame::joinHost(const QString &addrIn) {
    leave();
    QString host = addrIn.trimmed();
    quint16 port = kPort;
    const int colon = host.lastIndexOf(':');
    if (colon > 0) { port = host.mid(colon + 1).toUShort(); host = host.left(colon); }
    if (host.isEmpty() || port == 0) { setStatus(QStringLiteral("請輸入主持人的位址，例如 192.168.1.5")); return; }
    m_sock = new QTcpSocket(this);
    m_connected = false;
    m_guestBuf.clear();
    connect(m_sock, &QTcpSocket::connected, this, [this] {
        m_connected = true;
        m_sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        m_joinTimeout.stop();
        m_myName = clean(m_pet->m_name);
        sendLine(m_sock, QJsonObject{ { "t", "hello" }, { "name", m_myName }, { "species", m_pet->m_species }, { "v", kProtocol } });
        setStatus(QStringLiteral("已連上，等主持人開賽"));
    });
    connect(m_sock, &QTcpSocket::readyRead, this, [this] {
        m_guestBuf += m_sock->readAll();
        if (m_guestBuf.size() > 65536) { leave(); return; }
        int i;
        while (m_sock && (i = m_guestBuf.indexOf('\n')) >= 0) {
            const QByteArray line = m_guestBuf.left(i);
            m_guestBuf.remove(0, i + 1);
            onGuestLine(line);
        }
    });
    connect(m_sock, &QTcpSocket::disconnected, this, [this] { const bool was = m_connected; abortDuel(QStringLiteral("與主持人的連線中斷了")); leave(); if (was) setStatus(QStringLiteral("與主持人的連線中斷了")); });
    connect(m_sock, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (!m_sock || m_connected) return;
        const QString why = m_sock->errorString();
        leave();
        setStatus(QStringLiteral("連線失敗：%1").arg(why));
    });
    m_sock->connectToHost(host, port);
    setStatus(QStringLiteral("連線中…"));
    m_joinTimeout.start(6000);
}

void PetGame::onGuestLine(const QByteArray &line) {
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    const QString t = o.value("t").toString();
    if (t == "welcome") {
        if (o.value("v").toInt() != kProtocol) { leave(); setStatus(QStringLiteral("主持人的版本不同，要更新到一樣的版本才能一起玩")); return; }
        m_myName = clean(o.value("name").toString());
    } else if (t == "start") {
        const Sport s = sportOf(o.value("sport").toString());
        const quint32 seed = quint32(o.value("seed").toDouble(1));
        const QJsonArray names = o.value("names").toArray(), kinds = o.value("species").toArray();
        if (names.size() == 2 && kinds.size() == 2) {             // 對打：you 是 1 就是右邊那個，-1 是觀戰
            m_me = o.value("you").toInt() == 1 ? 1 : -1;
            for (int i = 0; i < 2; ++i) { m_names[i] = clean(names[i].toString()); m_species[i] = i == m_me ? QString() : speciesOf(kinds[i].toString()); }
            begin(s, Mode::Net, 60, seed);
        } else begin(s, Mode::Solo, o.value("secs").toInt(60), seed);
    } else if (t == "s" && m_active && m_mode == Mode::Net) {
        QVector<Arena::Event> ev;
        for (const QJsonValue &v : o.value("ev").toArray()) {
            const QJsonArray a = v.toArray();
            if (a.size() == 6 && ev.size() < 12) ev.push_back({ a[0].toString().left(24), { qBound(0.0, a[1].toDouble(), Arena::W), qBound(0.0, a[2].toDouble(), Arena::Floor) }, a[3].toBool(), a[4].toBool(), qBound(0, a[5].toInt(), int(Arena::Quiet)) });
        }
        Arena next;
        if (next.load(QByteArray::fromBase64(o.value("d").toString().toLatin1())) && next.sport == m_sport && next.players == 2) {
            m_arena = next;
            m_field->remoteState(ev);
        }
    } else if (t == "end" && m_active && m_mode == Mode::Net) {
        finish();
    } else if (t == "stop") {
        abortDuel(QStringLiteral("這一局提早結束了"));
    } else if (t == "board") {
        m_board.clear();
        for (const QJsonValue &v : o.value("players").toArray()) {
            const QJsonArray a = v.toArray();
            if (a.size() == 2 && m_board.size() < 16) m_board.push_back({ clean(a.at(0).toString()), a.at(1).toInt() });
        }
    }
}

void PetGame::startMatch(Sport s) {
    if (!hosting()) return;
    const quint32 seed = QRandomGenerator::global()->generate() | 1u;
    begin(s, Mode::Solo, 60, seed);
    broadcast(QJsonDocument(QJsonObject{ { "t", "start" }, { "sport", sportKey(s) }, { "secs", 60 }, { "seed", double(seed) } }).toJson(QJsonDocument::Compact) + "\n");
    rebuildBoard();
}

// 主持人：跟下一位加入的人對打，其他人觀戰
bool PetGame::startDuel(Sport s) {
    QVector<int> ready;
    for (int i = 0; i < m_peers.size(); ++i) if (!m_peers[i].name.isEmpty()) ready << i;
    if (!hosting() || ready.isEmpty()) return false;
    const Peer &foe = m_peers[ready[m_turn++ % ready.size()]];
    m_duelSock = foe.sock;
    m_me = 0;
    m_myName = clean(m_pet->m_name);
    m_names[0] = m_myName;
    m_names[1] = foe.name;
    m_species[0].clear();
    m_species[1] = foe.species;
    const quint32 seed = QRandomGenerator::global()->generate() | 1u;
    for (const Peer &p : m_peers)
        sendLine(p.sock, QJsonObject{ { "t", "start" }, { "sport", sportKey(s) }, { "secs", 60 }, { "seed", double(seed) }, { "names", QJsonArray{ m_names[0], m_names[1] } },
                                      { "species", QJsonArray{ m_pet->m_species, foe.species } }, { "you", p.sock == m_duelSock ? 1 : -1 } });
    begin(s, Mode::Net, 60, seed);
    return true;
}

void PetGame::duelLeft(const QString &why) {
    if (!m_active || m_mode != Mode::Net) return;
    broadcast("{\"t\":\"stop\"}\n");
    abortDuel(why);
}

void PetGame::sendKeys(const Keys &k) {
    if (!m_active || !remote() || m_me != 1) return;
    const int b = int(k.left) | int(k.right) << 1 | int(k.up) << 2 | int(k.down) << 3 | int(k.drop) << 4 | int(k.hold) << 5;
    sendLine(m_sock, QJsonObject{ { "t", "k" }, { "k", b } });
}

void PetGame::sendState(const QVector<Arena::Event> &events) {
    QJsonArray ev;
    for (const auto &e : events) ev.append(QJsonArray{ e.text, qRound(e.at.x()), qRound(e.at.y()), e.good, e.big, e.cue });
    const QByteArray line = QJsonDocument(QJsonObject{ { "t", "s" }, { "d", QString::fromLatin1(m_arena.save().toBase64()) }, { "ev", ev } }).toJson(QJsonDocument::Compact) + "\n";
    for (const Peer &p : m_peers)                                 // 網路塞住時跳過，不要越積越多
        if (!p.name.isEmpty() && p.sock->state() == QAbstractSocket::ConnectedState && p.sock->bytesToWrite() < 65536) p.sock->write(line);
}

QString PetGame::speciesOf(const QString &s) const { return m_pet->portrait(QStringLiteral("idle"), 0, s, QStringLiteral("auto")).isNull() || s.isEmpty() ? QStringLiteral("cat") : s; }

void PetGame::leave() {
    if (m_active && m_mode == Mode::Net) stop();
    m_duelSock = nullptr;
    m_joinTimeout.stop();
    if (m_server) { m_server->close(); m_server->deleteLater(); m_server = nullptr; }
    for (Peer &p : m_peers) { p.sock->disconnect(this); p.sock->abort(); p.sock->deleteLater(); }
    m_peers.clear();
    if (m_sock) { QTcpSocket *s = m_sock; m_sock = nullptr; m_connected = false; s->disconnect(this); s->abort(); s->deleteLater(); }
    m_connected = false;
    m_board.clear();
    m_status.clear();
}
