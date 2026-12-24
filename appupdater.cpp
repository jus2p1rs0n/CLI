#include "appupdater.h"
#include "backend.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QUrl>
#include <QVersionNumber>
#include <algorithm>
#include <functional>
#include <memory>

AppUpdater::AppUpdater(Backend *b, QObject *parent) : QObject(parent), m_b(b)
{
    s_instance = this;
    m_current = m_b->cliVersion();                 // 沒檢查過更新，也要知道自己是哪一版
    m_timer.setInterval(6 * 3600 * 1000);
    connect(&m_timer, &QTimer::timeout, this, [this] { if (!busy() && m_b->settings().value("updateCheck", true).toBool()) check(false); });
    m_timer.start();
    startupReport();
    if (m_b->settings().value("updateCheck", true).toBool() && qEnvironmentVariableIsEmpty("COOL_SHOT"))
        QTimer::singleShot(10000, this, [this] { if (!busy()) check(false); });   // 啟動後稍等再查，不拖慢開啟
}

QString AppUpdater::projectDir() const { return QDir(QDir(m_b->cliDir()).filePath("..")).canonicalPath(); }

bool AppUpdater::run(const QStringList &args, const std::function<void(const QJsonObject &)> &onLine, const std::function<void()> &onEnd)
{
    const QString py = m_b->pythonForCli();
    const QString script = QDir(m_b->cliDir()).filePath("updater.py");
    if (py.isEmpty() || !QFile::exists(script)) {
        set("error", QStringLiteral("找不到 Python 或 updater.py，無法更新。"));
        return false;
    }
    m_proc = new QProcess(this);
    m_proc->setWorkingDirectory(m_b->cliDir());
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONUTF8", "1");
    m_proc->setProcessEnvironment(env);
    m_proc->setProcessChannelMode(QProcess::SeparateChannels);
    auto *buf = new QByteArray;
    connect(m_proc, &QProcess::readyReadStandardOutput, this, [this, buf, onLine] {
        buf->append(m_proc->readAllStandardOutput());
        int nl;
        while ((nl = buf->indexOf('\n')) >= 0) {
            const QJsonObject o = QJsonDocument::fromJson(buf->left(nl)).object();
            buf->remove(0, nl + 1);
            if (!o.isEmpty()) onLine(o);
        }
    });
    QProcess *p = m_proc;
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p, buf, onEnd](int, QProcess::ExitStatus) {
        delete buf;
        if (m_proc == p) m_proc = nullptr;
        p->deleteLater();
        onEnd();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) { if (m_proc == p) m_proc = nullptr; set("error", QStringLiteral("無法啟動 Python。")); }
    });
    p->start(py, QStringList{ script } + args);
    return true;
}

void AppUpdater::set(const QString &state, const QString &error)
{
    m_state = state;
    m_error = error;
    emit changed();
}

void AppUpdater::check(bool force)
{
    if (busy()) return;
    set("checking");
    auto result = std::make_shared<QJsonObject>();
    auto err = std::make_shared<QString>();
    run(force ? QStringList{ "check", "--force" } : QStringList{ "check" },
        [result, err](const QJsonObject &o) {
            if (o.value("stage").toString() == "result") *result = o;
            else if (o.value("stage").toString() == "error") *err = o.value("error").toString();
        },
        [this, result, err] {
            if (!err->isEmpty() || result->isEmpty()) {
                set(m_latest.isEmpty() ? "idle" : "error", err->isEmpty() ? QStringLiteral("檢查更新失敗。") : *err);
                return;
            }
            m_current = result->value("current").toString();
            m_latest = result->value("latest").toString();
            m_notes = result->value("notes").toString();
            m_page = result->value("page").toString();
            m_size = qint64(result->value("asset").toObject().value("size").toDouble());
            const QString blocked = result->value("blocked").toString();
            if (!result->value("available").toBool()) { set("uptodate"); return; }
            if (!blocked.isEmpty()) set("blocked", blocked);
            else set(QDir(projectDir()).exists(".update/ready.json") ? "ready" : "available");
            if (m_announced != m_latest) { m_announced = m_latest; emit found(m_latest); }
            if (!qEnvironmentVariableIsEmpty("COOL_UPDATE_AUTO") && m_state == "available") updateNow();   // 只給自動測試用
        });
}

void AppUpdater::updateNow()
{
    if (m_state == "ready") { installNow(); return; }
    if (m_state == "available") { m_auto = true; download(); }
}

void AppUpdater::download()
{
    if (m_state != "available" || busy()) return;
    m_progress = 0;
    set("downloading");
    auto err = std::make_shared<QString>();
    auto ok = std::make_shared<bool>(false);
    run({ "download" },
        [this, err, ok](const QJsonObject &o) {
            const QString st = o.value("stage").toString();
            if (st == "download") {
                const double total = o.value("total").toDouble();
                m_progress = total > 0 ? o.value("done").toDouble() / total : 0;
                emit changed();
            } else if (st == "result") *ok = true;
            else if (st == "error") *err = o.value("error").toString();
        },
        [this, err, ok] {
            const bool go = m_auto;
            m_auto = false;
            if (*ok) { m_progress = 1; set("ready"); if (go) installNow(); else emit toast(QStringLiteral("更新已下載並驗證完成")); }
            else set("error", err->isEmpty() ? QStringLiteral("下載失敗。") : *err);
        });
}

void AppUpdater::installNow()
{
    if (m_state != "ready") return;
    const QString py = m_b->pythonForCli();
    const QString script = QDir(m_b->cliDir()).filePath("updater.py");
    set("applying");
    // 換檔必須在本程式結束之後，所以交給獨立的 Python 程序：等這個 PID 結束 → 換檔 → 重新開啟。
    const bool started = QProcess::startDetached(py, { script, "apply", "--pid", QString::number(QCoreApplication::applicationPid()), "--restart" }, m_b->cliDir());
    if (!started) { set("error", QStringLiteral("無法啟動更新程式。")); return; }
    QTimer::singleShot(300, m_b, &Backend::quitApp);
}

void AppUpdater::openPage()
{
    if (m_page.startsWith("https://github.com/")) QDesktopServices::openUrl(QUrl(m_page));
}

// 每一版改了什麼（隨程式附的 changelog.json），加上這台電腦是什麼時候更新到那一版（.update/history.json）
QVariantList AppUpdater::log()
{
    if (!m_log.isEmpty()) return m_log;
    auto read = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()) : QJsonDocument();
    };
    const QDir state(QDir(projectDir()).filePath(".update"));
    QHash<QString, qint64> when;
    // 1.1.1 以前的更新程式只留最後一次（last.json），一併算進來
    const QJsonObject last = read(state.filePath("last.json")).object();
    if (last.contains("to")) when.insert(last.value("to").toString(), qint64(last.value("at").toDouble()));
    for (const auto &v : read(state.filePath("history.json")).array()) {
        const QJsonObject o = v.toObject();
        if (!o.value("undo").toBool()) when.insert(o.value("to").toString(), qint64(o.value("at").toDouble()));
    }
    const QString cur = m_b->cliVersion();
    for (const auto &v : read(QDir(m_b->cliDir()).filePath("changelog.json")).array()) {
        QVariantMap e = v.toObject().toVariantMap();
        const QString ver = e.value("version").toString();
        if (ver.isEmpty()) continue;
        e["current"] = ver == cur;
        e["when"] = when.value(ver) > 0 ? QDateTime::fromSecsSinceEpoch(when.value(ver)).toString("yyyy-MM-dd HH:mm:ss") : QString();
        for (const char *k : { "new", "better", "fixed" }) if (!e.contains(k)) e[k] = QVariantList();
        m_log << e;
    }
    std::stable_sort(m_log.begin(), m_log.end(), [](const QVariant &a, const QVariant &b) {
        return QVersionNumber::fromString(a.toMap().value("version").toString()) > QVersionNumber::fromString(b.toMap().value("version").toString());
    });
    return m_log;
}

// 上次更新的結果：成功就說一聲，失敗就顯示原因（那一次更新是在本程式已經結束後進行的，所以只能事後告知）
void AppUpdater::startupReport()
{
    const QString dir = QDir(projectDir()).filePath(".update");
    QFile ef(QDir(dir).filePath("error.txt"));
    if (ef.open(QIODevice::ReadOnly)) {
        const QString msg = QString::fromUtf8(ef.readAll()).trimmed();
        ef.close();
        ef.remove();
        if (!msg.isEmpty()) QTimer::singleShot(3000, this, [this, msg] { set("error", msg); emit toast(QStringLiteral("上次更新失敗：") + msg); });
    }
    QFile lf(QDir(dir).filePath("last.json"));
    if (lf.open(QIODevice::ReadOnly)) {
        QJsonObject o = QJsonDocument::fromJson(lf.readAll()).object();
        lf.close();
        if (!o.value("seen").toBool() && !o.value("to").toString().isEmpty()) {
            const QString to = o.value("to").toString(), from = o.value("from").toString();
            const bool setup = o.value("setup").toBool();
            o["seen"] = true;
            if (lf.open(QIODevice::WriteOnly | QIODevice::Truncate)) { lf.write(QJsonDocument(o).toJson(QJsonDocument::Compact)); lf.close(); }
            QTimer::singleShot(3000, this, [this, from, to, setup] {
                if (receivers(SIGNAL(updated(QString, QString))) > 0) emit updated(from, to);      // 新介面會列出改了什麼
                else emit toast(QStringLiteral("已更新到 v") + to);
                if (setup) emit toast(QStringLiteral("這一版需要新的 Python 套件，請執行一次 setup-app.bat"));
            });
        }
    }
}
