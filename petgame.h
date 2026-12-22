#pragma once
// 寵物小遊戲：把寵物抓起來甩出去，投進籃框、踢進球門、打過羽球網就得分。
// 一局 60 秒，積分會存起來；可以在區域網路上多人連線，比誰分數高。
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QRect>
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
    enum class Sport { Basket, Soccer, Badminton };
    static constexpr quint16 kPort = 47321;

    explicit PetGame(DeskPet *pet);
    ~PetGame() override;

    bool active() const { return m_active; }
    Sport sport() const { return m_sport; }
    int score() const { return m_score; }
    int remaining() const;
    static QString sportName(Sport s);
    static QString sportKey(Sport s);

    void start(Sport s, int secs = 60, quint32 seed = 0);   // 單人，或多人時由主持人／收到開賽訊息時呼叫
    void stop();
    void step();                                            // 寵物每一格動作後呼叫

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
    struct Hit { int pts = 0; QString text; bool netTouch = false; };

    void layout();
    void finish();
    Hit rule(const QPointF &prev, const QPointF &cur, const QPointF &launch) const;
    void award(const Hit &h, const QPointF &where);
    void autoplay();
    bool simulate(double vx, double vy, const QPointF &start) const;
    QPointF center() const;
    void saveResult();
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
    int m_secs = 60, m_score = 0, m_combo = 0;
    quint32 m_seed = 1, m_rng = 1;
    QElapsedTimer m_clock;
    QRect m_a;                                              // 場地（寵物所在螢幕的可用範圍）
    // 目標
    bool m_right = true;                                    // 籃框／球門在哪一側
    double m_hy = 0;                                        // 籃框高度
    QPointF m_prev, m_launch;
    bool m_flying = false, m_scored = false;
    qint64 m_lastCross = 0;
    int m_lastDir = 0;
    qint64 m_restSince = 0;
    int m_auto = -1;                                        // 測試：COOL_GAME_AUTOPLAY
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
