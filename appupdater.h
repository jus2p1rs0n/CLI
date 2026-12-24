#pragma once
// 應用程式內更新：呼叫 cli/updater.py（命令列版共用同一份），檢查、下載、驗證、關閉後換檔並重新開啟。
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariant>

class Backend;

class AppUpdater : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString current READ current NOTIFY changed)
    Q_PROPERTY(QString latest READ latest NOTIFY changed)
    Q_PROPERTY(QString notes READ notes NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(double sizeMB READ sizeMB NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QVariantList log READ log CONSTANT)          // 更新紀錄（cli/changelog.json），新的在前
public:
    // idle 尚未檢查｜checking｜uptodate｜available｜blocked（有新版但不能自動更新）｜downloading｜ready｜applying｜error
    explicit AppUpdater(Backend *b, QObject *parent = nullptr);
    static AppUpdater *instance() { return s_instance; }
    QString state() const { return m_state; }
    QString current() const { return m_current; }
    QString latest() const { return m_latest; }
    QString notes() const { return m_notes; }
    QString error() const { return m_error; }
    double progress() const { return m_progress; }
    double sizeMB() const { return m_size / 1048576.0; }
    bool busy() const { return m_state == "checking" || m_state == "downloading" || m_state == "applying"; }
    bool available() const { return m_state == "available" || m_state == "ready" || m_state == "blocked"; }
    QVariantList log();
    QString blockedText() const { return m_error; }

    Q_INVOKABLE void check(bool force = true);
    Q_INVOKABLE void updateNow();           // 一鍵：還沒下載就先下載驗證，完成後直接換檔重開
    Q_INVOKABLE void download();            // 下載並驗證，完成後狀態變 ready
    Q_INVOKABLE void installNow();          // 關閉應用程式、換檔、自動重新開啟
    Q_INVOKABLE void openPage();            // 開啟 Release 頁面

signals:
    void changed();
    void found(const QString &version);     // 第一次發現新版時發出一次（寵物用來提醒）
    void toast(const QString &text);
    void updated(const QString &from, const QString &to);   // 更新後第一次打開

private:
    bool run(const QStringList &args, const std::function<void(const QJsonObject &)> &onLine, const std::function<void()> &onEnd);
    void set(const QString &state, const QString &error = QString());
    void startupReport();
    QString projectDir() const;

    static inline AppUpdater *s_instance = nullptr;
    Backend *m_b;
    QProcess *m_proc = nullptr;
    QString m_state = QStringLiteral("idle"), m_current, m_latest, m_notes, m_error, m_page, m_announced;
    QVariantList m_log;
    double m_progress = 0;
    qint64 m_size = 0;
    bool m_auto = false;
    QTimer m_timer;
};
