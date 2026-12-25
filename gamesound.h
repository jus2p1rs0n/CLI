#pragma once
// 小遊戲的聲音：全部當場合成，不帶音檔，也不需要額外的程式庫（只用 Windows 內建的 waveOut）。
#include "arena.h"
#include <QVector>
#include <atomic>
#include <mutex>
#include <thread>

class GameSound {
public:
    enum Sfx { Jump, Dash, Hit, Bounce, Smash, Tick, Good, Big, Bad, Count, Go, Win, Lose, SfxCount };
    static constexpr int Rate = 22050;

    ~GameSound() { close(); }
    void setMuted(bool on);
    bool muted() const { return m_muted; }
    void sfx(Sfx s);
    void setSong(const QVector<Arena::Note> &chart, double secs);      // 跟節拍的音樂照著譜做，按對了就是在彈旋律
    void follow(double t);                                             // 每一格呼叫：讓音樂跟遊戲時間對齊
    void hush();                                                       // 音樂先停（暫停、結束）
    void close();

    static QVector<qint16> render(Sfx s);
    static QVector<qint16> song(const QVector<Arena::Note> &chart, double secs);

private:
    void run();                                                        // 混音：自己一條執行緒，遊戲那邊只是登記要播什麼，不會被拖慢
    void open();
    struct Voice { Sfx s; int at; };

    std::thread m_thread;
    std::mutex m_lock;
    std::atomic<bool> m_quit{ false };
    QVector<qint16> m_sfx[SfxCount], m_song;
    QVector<Voice> m_voices;
    qint64 m_cursor = -1;                                              // 音樂播到第幾個取樣；-1＝沒在播
    double m_gain = 0;                                                 // 換位置時淡入，不會有爆音
    bool m_muted = false;
};
