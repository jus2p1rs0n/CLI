#pragma once
// 寵物小遊戲：投籃、足球、羽球，全部用上下左右玩，不用滑鼠。規則在 courtsim。
// 一局 60 秒，積分會存起來；可以在區域網路上多人連線，比誰分數高。
#include "courtsim.h"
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
    static constexpr quint16 kPort = 47321;

    explicit PetGame(DeskPet *pet);
    ~PetGame() override;

    bool active() const { return m_active; }
    Sport sport() const { return m_sport; }
    int score() const { return m_sim.score; }
    int remaining() const;
    static QString sportName(Sport s);
    static QString sportKey(Sport s);

    void start(Sport s, int secs = 60, quint32 seed = 0);   // 單人，或多人時由主持人／收到開賽訊息時呼叫
    void stop();
    void summon();                                          // 快捷鍵：選項目，或把鍵盤交還給進行中的遊戲
    bool hasHotkey() const;

    int points() const;                                     // 累積積分
    int best(Sport s) const;

    // 多人連線
    bool hosting() const { return m_server != nullptr; }
    bool joined() const { return m_sock != nullptr && m_connected; }
    bool joining() const { return m_sock != nullptr && !m_connected; }
    bool host();
    void joinHost(const QString &addr);
    void leave();
    void startMatch(Sport s);                               // 主持人：大家一起開賽
    QStringList localAddresses() const;
    QString netStatus() const { return m_status; }
    int peers() const;
    const QVector<QPair<QString, int>> &board() const { return m_board; }

private:
    friend class GameField;
    struct Peer { QTcpSocket *sock; QString name; int score = 0; QByteArray buf; };

    void enter();
    void finish();
    void scored(const CourtSim::Event &e);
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
    CourtSim m_sim;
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
