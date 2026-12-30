#include "rclonesource.h"
#include "platform.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTimer>

QString RcloneSource::program()
{
    const QString beside = QStandardPaths::findExecutable("rclone", {QCoreApplication::applicationDirPath()});
    return beside.isEmpty() ? QStandardPaths::findExecutable("rclone") : beside;
}

QList<QPair<QString, QString>> RcloneSource::remotes(QString *error)
{
    QProcess p;
    platform::tieToParent(&p);
    p.start(program(), {"listremotes", "--long", "--ask-password=false"});
    if (!p.waitForFinished(8000) || p.exitCode() != 0) {
        *error = QString::fromUtf8(p.readAllStandardError()).trimmed();
        if (error->isEmpty())
            *error = p.errorString();
        return {};
    }
    QList<QPair<QString, QString>> out;
    for (const QString &line : QString::fromUtf8(p.readAllStandardOutput()).split('\n')) {
        const int colon = line.indexOf(':');
        if (colon > 0)
            out << qMakePair(line.left(colon).trimmed(), line.mid(colon + 1).trimmed().section(' ', 0, 0));
    }
    return out;
}

RcloneSource::RcloneSource(const QString &remote, QObject *parent) : Source(parent), m_remote(remote)
{
    m_net.setProxy(QNetworkProxy::NoProxy);
    m_proc.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_proc, &QProcess::readyRead, this, [this] { m_log = (m_log + m_proc.readAll()).right(4000); });
    connect(&m_proc, &QProcess::started, this, [this] { platform::adoptChild(&m_proc); poll(100); });
    connect(&m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finishStart(tr("Could not start rclone: %1").arg(m_proc.errorString()));
    });
    connect(&m_proc, &QProcess::finished, this, [this] {
        m_ready = false;
        finishStart(tr("rclone stopped: %1").arg(QString::fromUtf8(m_log).trimmed().section('\n', -1)));
    });
}

RcloneSource::~RcloneSource()
{
    m_proc.disconnect(this);
    if (m_proc.state() != QProcess::NotRunning) {
        m_proc.kill();          // read-only helper: nothing to flush
        m_proc.waitForFinished(2000);
    }
}

void RcloneSource::finishStart(const QString &error)
{
    const auto waiting = std::exchange(m_waiting, {});
    for (const auto &w : waiting)
        w(error);
}

void RcloneSource::ensureRunning(std::function<void(const QString &)> cb)
{
    if (m_ready)
        return cb({});
    m_waiting << cb;
    if (m_waiting.size() > 1)
        return;
    if (program().isEmpty())
        return finishStart(tr("rclone is not installed."));

    QTcpServer probe;
    probe.listen(QHostAddress::LocalHost, 0);
    const QString addr = QString("127.0.0.1:%1").arg(probe.serverPort());
    probe.close();
    quint32 rnd[6];
    QRandomGenerator::system()->fillRange(rnd);
    const QByteArray pass = QByteArray(reinterpret_cast<char *>(rnd), sizeof rnd).toHex();
    m_auth = "Basic " + ("skyreel:" + pass).toBase64();
    m_base = "http://" + addr + "/";
    m_log.clear();

    // Through the environment, so other users can't read the password with ps.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("RCLONE_RC_USER", "skyreel");
    env.insert("RCLONE_RC_PASS", pass);
    m_proc.setProcessEnvironment(env);
    platform::tieToParent(&m_proc);
    m_proc.start(program(), {"rcd", "--rc-serve", "--rc-addr", addr, "--ask-password=false"});
}

void RcloneSource::poll(int left)
{
    QNetworkRequest req(QUrl(m_base + "rc/noop"));
    req.setRawHeader("Authorization", m_auth);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *r = m_net.post(req, "{}");
    connect(r, &QNetworkReply::finished, this, [this, r, left] {
        r->deleteLater();
        if (m_proc.state() != QProcess::Running)
            return;
        if (r->error() == QNetworkReply::NoError) {
            m_ready = true;
            finishStart({});
        } else if (left > 0) {
            QTimer::singleShot(100, this, [this, left] { poll(left - 1); });
        } else {
            finishStart(tr("rclone did not answer."));
        }
    });
}

void RcloneSource::list(const QString &path, ListCb cb)
{
    ensureRunning([=, this](const QString &err) {
        if (!err.isEmpty())
            return cb({}, err);
        QNetworkRequest req(QUrl(m_base + "operations/list"));
        req.setRawHeader("Authorization", m_auth);
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        const QJsonObject body{{"fs", m_remote + ":"}, {"remote", path},
                               {"opt", QJsonObject{{"noMimeType", true}}}};
        QNetworkReply *r = m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(r, &QNetworkReply::finished, this, [=] {
            r->deleteLater();
            const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
            if (r->error() != QNetworkReply::NoError) {
                const QString msg = o["error"].toString();
                return cb({}, msg.isEmpty() ? r->errorString() : msg);
            }
            QVector<Item> out;
            for (const QJsonValue v : o["list"].toArray()) {
                const QJsonObject f = v.toObject();
                Item i;
                i.id = f["Path"].toString();
                i.parentId = i.id.contains('/') ? i.id.section('/', 0, -2) : QString();
                i.name = f["Name"].toString();
                i.folder = f["IsDir"].toBool();
                i.size = qMax<qint64>(0, qint64(f["Size"].toDouble()));
                i.modified = QDateTime::fromString(f["ModTime"].toString(), Qt::ISODateWithMs);
                out << i;
            }
            cb(out, {});
        });
    });
}

// Reads the whole tree, a few folders at a time. rclone's own recursive listing gives up
// entirely when one folder can't be read, and OneDrive's locked Personal Vault can be such a folder.
struct RcloneSource::Crawl {
    QStringList todo{QString()};
    QVector<Item> found;
    int running = 0;
    ListCb done;
};

void RcloneSource::crawl(std::shared_ptr<Crawl> c)
{
    while (c->running < 6 && !c->todo.isEmpty()) {
        const QString path = c->todo.takeFirst();
        ++c->running;
        list(path, [this, c, path](const QVector<Item> &items, const QString &err) {
            --c->running;
            if (!err.isEmpty() && path.isEmpty())
                return c->done({}, err);
            for (const Item &i : items) {
                if (i.folder) c->todo.append(i.id);
                else c->found.append(i);
            }
            if (c->todo.isEmpty() && c->running == 0)
                return c->done(c->found, {});
            crawl(c);
        });
    }
}

void RcloneSource::search(const QString &text, ListCb cb)
{
    // rclone can't use OneDrive's own search, so read the whole tree once and keep it a while.
    auto filter = [this, text, cb] {
        QVector<Item> hits;
        for (const Item &i : std::as_const(m_all))
            if (i.name.contains(text, Qt::CaseInsensitive))
                hits << i;
        cb(hits, {});
    };
    if (m_allAt.isValid() && m_allAt.secsTo(QDateTime::currentDateTimeUtc()) < 600)
        return filter();
    auto c = std::make_shared<Crawl>();
    c->done = [this, filter, cb](const QVector<Item> &items, const QString &err) {
        if (!err.isEmpty())
            return cb({}, err);
        m_all = items;
        m_allAt = QDateTime::currentDateTimeUtc();
        filter();
    };
    crawl(c);
}

void RcloneSource::resolve(const Item &item, StreamCb cb)
{
    ensureRunning([=, this](const QString &err) {
        if (!err.isEmpty())
            return cb({}, err);
        Stream s;
        s.url = QUrl::fromEncoded(m_base.toLatin1() + '[' + QUrl::toPercentEncoding(m_remote + ":") + "]/"
                                  + QUrl::toPercentEncoding(item.id, "/"));
        s.authorization = m_auth;
        cb(s, {});
    });
}
