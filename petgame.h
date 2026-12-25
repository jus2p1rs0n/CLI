#pragma once
// 寵物小遊戲：十種，全部用上下左右玩，選單也可以用滑鼠點。規則在 arena 與 courtsim，畫面在 arenaview。
// 可以對電腦、兩人同一台、區域網路連線對打，或單人計分（連線時大家一起比分數）。
#include "arena.h"
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVector>

class DeskPet;
class GameField;
class QTcpServer;
class QTcpSocket;

class PetGame : public QObject {
    Q_OBJECT
public:
    using Sport = ::Sport;
    enum class Mode { Solo, Cpu, Local, Net };
    static constexpr quint16 kPort = 47321;

    explicit PetGame(DeskPet *pet);
    ~PetGame() override;

    bool active() const { return m_active; }
    Sport sport() const { return m_sport; }
    int score() const;
    int remaining() const;
    static QString sportName(Sport s);
    static QString sportKey(Sport s);
    static Sport sportOf(const QString &key);
    QVector<QPair<Mode, QString>> modes() const;            // 現在可以選的對手
    int modeIndex() const;
    void setMode(Mode m);
    QString subtitle(Sport s) const;                        // 選單上每種遊戲底下那行字
    bool muted() const;
    void setMuted(bool on);
    QString play(Sport s);                                  // 照目前選的對手開始；不能開始時回傳原因

    void start(Sport s);
    void stop();
    void summon();                                          // 快捷鍵：選項目，或把鍵盤交還給進行中的遊戲
    bool hasHotkey() const;

    int points() const;                                     // 累積積分
    int best(Sport s) const;
    int wins(Sport s) const;                                // 贏電腦的次數
    int level(Sport s) const;                               // 電腦對手目前的等級 1–5，贏了升、輸了降

    // 多人連線
    bool hosting() const { return m_server != nullptr; }
    bool joined() const { return m_sock != nullptr && m_connected; }
    bool joining() const { return m_sock != nullptr && !m_connected; }
    bool host();
    void joinHost(const QString &addr);
    void leave();
    void startMatch(Sport s);                               // 主持人：大家一起比分數
    bool startDuel(Sport s);                                // 主持人：跟一位加入的人對打，其他人觀戰
    QStringList localAddresses() const;
    QString netStatus() const { return m_status; }
    int peers() const;
    const QVector<QPair<QString, int>> &board() const { return m_board; }

private:
    friend class GameField;
    struct Peer { QTcpSocket *sock; QString name, species; int score = 0; QByteArray buf; };

    void enter();
    void finish();
    QString tip() const;
    void begin(Sport s, Mode mode, int secs, quint32 seed);
    bool duel() const { return m_mode != Mode::Solo; }
    bool useArena() const { return duel() || Arena::hasSolo(m_sport); }
    bool remote() const { return m_mode == Mode::Net && !hosting(); }      // 對打的規則由主持人算
    QString rivalSpecies() const;
    QString speciesOf(const QString &s) const;
    void sendKeys(const Keys &k);
    void sendState(const QVector<Arena::Event> &events);
    void abortDuel(const QString &why);
    void duelLeft(const QString &why);
    void scored();
    void pressAsBot(const Keys &k);
    void rebuildBoard();
    void broadcast(const QByteArray &line);
    void sendLine(QTcpSocket *s, const QJsonObject &o);
    void onHostLine(Peer &p, const QByteArray &line);
    void onGuestLine(const QByteArray &line);
    void setStatus(const QString &s);

    DeskPet *m_pet;
    GameField *m_field;
    bool m_active = false;
    Sport m_sport = Sport::Basket;
    CourtSim m_sim;                                         // 足球、羽球的單人練習
    Arena m_arena;                                          // 其他全部
    Mode m_mode = Mode::Solo, m_choice = Mode::Cpu;         // 正在玩的、選單上選的
    QString m_names[2], m_species[2];
    int m_me = 0, m_level = 2;                              // 我是哪一邊；-1＝觀戰
    QTcpSocket *m_duelSock = nullptr;
    int m_turn = 0;
    Keys m_netHeld, m_netTapped;
    quint32 m_seed = 1;
    double m_left = 0;                                      // 剩餘秒數；暫停時不會走
    bool m_bot = false;                                     // 測試：COOL_GAME_BOT
    Keys m_botKeys;
    // 連線
    QTcpServer *m_server = nullptr;
    QTcpSocket *m_sock = nullptr;
    bool m_connected = false;
    QVector<Peer> m_peers;
    QByteArray m_guestBuf;
    QString m_myName, m_status;
    QVector<QPair<QString, int>> m_board;
    QTimer m_joinTimeout;
};
