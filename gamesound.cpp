#include "gamesound.h"

#include <algorithm>
#include <cmath>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {
constexpr double kTau = 6.283185307179586;
constexpr int kChunk = 256, kChunks = 5;                          // 一次混 12 毫秒，排 5 段：不會斷，也還來得及跟上動作
constexpr double kLatency = double(kChunk) * (kChunks - 1) / GameSound::Rate + 0.015;      // 混好到真的聽見，大約差這麼多

double noise(quint32 &x) { x = x * 1664525u + 1013904223u; return double(x >> 8) / double(0x7fffff) - 1; }
double tri(double phase) { const double f = phase - std::floor(phase); return 4 * std::abs(f - 0.5) - 1; }

struct Tone { double at, len, f0, f1, vol, hiss; };               // 起點、長度、起訖音高、音量、雜訊比例
void add(QVector<float> &out, const Tone &t) {
    const int a = int(t.at * GameSound::Rate), n = int(t.len * GameSound::Rate);
    double phase = 0;
    quint32 seed = quint32(a * 31 + n) | 1u;
    for (int i = 0; i < n && a + i < out.size(); ++i) {
        const double u = double(i) / n, attack = std::min(1.0, i / 90.0);
        phase += (t.f0 * std::pow(t.f1 / t.f0, u)) / GameSound::Rate;
        out[a + i] += float((tri(phase) * (1 - t.hiss) + noise(seed) * t.hiss) * t.vol * attack * (1 - u) * (1 - u));
    }
}
QVector<qint16> pack(const QVector<float> &in) {
    QVector<qint16> out(in.size());
    for (int i = 0; i < in.size(); ++i) out[i] = qint16(std::tanh(in[i]) * 30000);      // 太大聲時柔和地壓住，不會爆音
    return out;
}
}

QVector<qint16> GameSound::render(Sfx s) {
    QVector<Tone> t;
    switch (s) {
    case Jump: t = { { 0, 0.14, 300, 620, 0.16, 0 } }; break;
    case Dash: t = { { 0, 0.18, 900, 300, 0.2, 0.85 } }; break;
    case Hit: t = { { 0, 0.09, 240, 130, 0.4, 0.25 } }; break;
    case Bounce: t = { { 0, 0.1, 420, 330, 0.22, 0.05 } }; break;
    case Smash: t = { { 0, 0.22, 340, 60, 0.55, 0.4 } }; break;
    case Tick: t = { { 0, 0.04, 200, 160, 0.16, 0.3 } }; break;
    case Good: t = { { 0, 0.1, 784, 784, 0.16, 0 }, { 0.06, 0.14, 1047, 1047, 0.16, 0 } }; break;
    case Big: t = { { 0, 0.14, 523, 523, 0.22, 0 }, { 0.08, 0.14, 659, 659, 0.22, 0 }, { 0.16, 0.3, 784, 784, 0.24, 0 }, { 0.16, 0.3, 1047, 1047, 0.14, 0 } }; break;
    case Bad: t = { { 0, 0.2, 260, 150, 0.24, 0.05 } }; break;
    case Count: t = { { 0, 0.12, 587, 587, 0.2, 0 } }; break;
    case Go: t = { { 0, 0.35, 1175, 1175, 0.22, 0 } }; break;
    case Win: t = { { 0, 0.16, 523, 523, 0.24, 0 }, { 0.12, 0.16, 659, 659, 0.24, 0 }, { 0.24, 0.16, 784, 784, 0.24, 0 }, { 0.36, 0.6, 1047, 1047, 0.26, 0 }, { 0.36, 0.6, 659, 659, 0.16, 0 } }; break;
    default: t = { { 0, 0.22, 392, 392, 0.22, 0 }, { 0.18, 0.22, 349, 349, 0.22, 0 }, { 0.36, 0.5, 294, 294, 0.22, 0 } }; break;
    }
    double len = 0;
    for (const Tone &x : t) len = std::max(len, x.at + x.len);
    QVector<float> out(int(len * Rate) + 1, 0.f);
    for (const Tone &x : t) add(out, x);
    return pack(out);
}

QVector<qint16> GameSound::song(const QVector<Arena::Note> &chart, double secs) {
    static const double root[4] = { 130.81, 110.0, 87.31, 98.0 };                       // C、Am、F、G
    static const double chord[4][3] = { { 1, 1.26, 1.498 }, { 1, 1.189, 1.498 }, { 1, 1.26, 1.498 }, { 1, 1.26, 1.498 } };
    const double b = Arena::Beat, bar = b * 4;
    QVector<float> out(int((secs + 0.6) * Rate), 0.f);
    for (int n = 0; n * b < secs; ++n) {                          // 鼓與低音：從第一拍就有，前四拍可以先抓速度
        const double t = n * b;
        add(out, { t, 0.16, 150, 45, n % 4 ? 0.32 : 0.46, 0.02 });
        add(out, { t + b / 2, 0.05, 6000, 5000, 0.09, 1 });
        if (n % 4 == 1 || n % 4 == 3) add(out, { t, 0.12, 240, 160, 0.16, 0.8 });
        if (n < 4) { add(out, { t, 0.1, 1047, 1047, 0.12, 0 }); continue; }
        const int c = (n / 4 - 1) % 4;
        add(out, { t, b * 0.9, root[c], root[c], 0.2, 0 });
        if (n % 4 == 0) for (double k : chord[c]) add(out, { t, bar * 0.95, root[c] * 2 * k, root[c] * 2 * k, 0.055, 0 });
    }
    for (const Arena::Note &n : chart) {                          // 旋律：四個方向是和弦裡由低到高的四個音
        const int c = int(std::floor(n.t / bar - 1 + 1e-6)) & 3;
        const double f = root[c] * 4 * (n.lane == 3 ? 2 : chord[c][n.lane % 3]);
        add(out, { n.t, n.dur > 0 ? n.dur + 0.15 : 0.32, f, f, 0.24, 0 });
        if (n.dur > 0) add(out, { n.t, n.dur + 0.15, f * 1.004, f * 1.004, 0.14, 0 });
    }
    return pack(out);
}

void GameSound::setMuted(bool on) {
    std::lock_guard<std::mutex> g(m_lock);
    m_muted = on;
    if (on) { m_voices.clear(); m_cursor = -1; }
}

void GameSound::setSong(const QVector<Arena::Note> &chart, double secs) {
    QVector<qint16> s = song(chart, secs);
    std::lock_guard<std::mutex> g(m_lock);
    m_song = std::move(s);
    m_cursor = -1;
}

void GameSound::open() {
#ifdef Q_OS_WIN
    if (m_thread.joinable()) return;
    m_quit = false;
    for (int i = 0; i < SfxCount; ++i) if (m_sfx[i].isEmpty()) m_sfx[i] = render(Sfx(i));
    m_thread = std::thread([this] { run(); });
#endif
}

void GameSound::sfx(Sfx s) {
    if (m_muted) return;
    open();
    std::lock_guard<std::mutex> g(m_lock);
    if (m_voices.size() >= 8) m_voices.removeFirst();
    m_voices.push_back({ s, 0 });
}

void GameSound::hush() {
    std::lock_guard<std::mutex> g(m_lock);
    m_cursor = -1;
}

void GameSound::follow(double t) {
    if (m_muted || t < 0) return;
    open();
    std::lock_guard<std::mutex> g(m_lock);
    const qint64 want = qint64((t + kLatency) * Rate);
    if (m_cursor >= 0 && std::abs(m_cursor - want) < Rate * 0.045) return;      // 差一點點聽不出來，不用動
    m_cursor = want;
    m_gain = 0;
}

void GameSound::close() {
    m_quit = true;
    if (m_thread.joinable()) m_thread.join();
    m_voices.clear();
    m_cursor = -1;
}

#ifdef Q_OS_WIN
void GameSound::run() {
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 1;
    f.nSamplesPerSec = Rate;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 2;
    f.nAvgBytesPerSec = Rate * 2;
    const HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HWAVEOUT out = nullptr;
    if (waveOutOpen(&out, WAVE_MAPPER, &f, DWORD_PTR(done), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { CloseHandle(done); return; }      // 沒有喇叭：安靜地玩
    qint16 data[kChunks][kChunk];
    WAVEHDR head[kChunks]{};
    for (int i = 0; i < kChunks; ++i) {
        head[i].lpData = LPSTR(data[i]);
        head[i].dwBufferLength = sizeof data[i];
        waveOutPrepareHeader(out, &head[i], sizeof head[i]);
        head[i].dwFlags |= WHDR_DONE;
    }
    while (!m_quit) {
        for (int i = 0; i < kChunks; ++i) {
            if (!(head[i].dwFlags & WHDR_DONE)) continue;
            float mix[kChunk] = {};
            {
                std::lock_guard<std::mutex> g(m_lock);
                for (Voice &v : m_voices) for (int n = 0; n < kChunk && v.at < m_sfx[v.s].size(); ++n) mix[n] += m_sfx[v.s][v.at++];
                m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(), [this](const Voice &v) { return v.at >= m_sfx[v.s].size(); }), m_voices.end());
                if (m_cursor >= 0) for (int n = 0; n < kChunk; ++n, ++m_cursor) {
                    m_gain = std::min(1.0, m_gain + 1.0 / 300);
                    if (m_cursor < m_song.size()) mix[n] += float(m_song[m_cursor] * m_gain);
                }
            }
            for (int n = 0; n < kChunk; ++n) data[i][n] = qint16(std::tanh(mix[n] / 32000) * 30000);
            head[i].dwFlags &= ~DWORD(WHDR_DONE);
            waveOutWrite(out, &head[i], sizeof head[i]);
        }
        WaitForSingleObject(done, 40);
    }
    waveOutReset(out);
    for (WAVEHDR &h : head) waveOutUnprepareHeader(out, &h, sizeof h);
    waveOutClose(out);
    CloseHandle(done);
}
#else
void GameSound::run() {}
#endif
