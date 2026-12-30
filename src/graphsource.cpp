#include "graphsource.h"
#include "platform.h"
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

static const char *kSecret = "onedrive";
static const QString kScope = "Files.Read offline_access";

static QString endpoint(const char *env, const char *real)
{
#ifdef SKYREEL_TESTING
    if (qEnvironmentVariableIsSet(env))
        return qEnvironmentVariable(env);
#else
    Q_UNUSED(env);
#endif
    return real;
}
static QString graphUrl() { return endpoint("SKYREEL_GRAPH", "https://graph.microsoft.com/v1.0"); }
static QString loginUrl() { return endpoint("SKYREEL_LOGIN", "https://login.microsoftonline.com/consumers/oauth2/v2.0"); }

static QByteArray randomToken()
{
    quint32 buf[8];
    QRandomGenerator::system()->fillRange(buf);
    return QByteArray(reinterpret_cast<char *>(buf), sizeof buf)
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

// QUrlQuery leaves '+' alone, which form decoding would turn into a space.
static QByteArray encodeForm(const QList<QPair<QString, QString>> &form)
{
    QByteArrayList parts;
    for (const auto &f : form)
        parts << QUrl::toPercentEncoding(f.first) + '=' + QUrl::toPercentEncoding(f.second);
    return parts.join('&');
}

GraphSource::GraphSource(const QString &clientId, QObject *parent)
    : Source(parent), m_clientId(clientId), m_refresh(platform::loadSecret(kSecret))
{
    m_net.setTransferTimeout(30000);
}

void GraphSource::forgetLogin() { platform::deleteSecret(kSecret); }

// ---- sign-in: authorization code + PKCE, answered on a loopback port ----

void GraphSource::signIn()
{
    delete m_server4;
    delete m_server6;
    m_server4 = new QTcpServer(this);
    m_server6 = new QTcpServer(this);
    if (!m_server4->listen(QHostAddress::LocalHost, 0)) {
        emit signInFailed(tr("Could not open a local port for the sign-in: %1").arg(m_server4->errorString()));
        return;
    }
    // "localhost" may resolve to ::1 first, so answer there as well when IPv6 exists.
    m_server6->listen(QHostAddress::LocalHostIPv6, m_server4->serverPort());

    const QString redirect = QString("http://localhost:%1").arg(m_server4->serverPort());
    const QByteArray verifier = randomToken(), state = randomToken();
    const QByteArray challenge = QCryptographicHash::hash(verifier, QCryptographicHash::Sha256)
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);

    auto accept = [this, redirect, verifier, state](QTcpServer *server) {
        while (QTcpSocket *s = server->nextPendingConnection()) {
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            connect(s, &QTcpSocket::readyRead, this, [this, s, redirect, verifier, state] {
                if (s->bytesAvailable() > 32768)
                    return s->abort();
                if (!s->peek(32768).contains("\r\n\r\n"))
                    return;
                const QList<QByteArray> line = s->readLine().split(' ');
                s->readAll();
                const QUrlQuery q(QUrl::fromEncoded("http://localhost" + (line.size() > 1 ? line[1] : QByteArray("/"))));
                const bool ours = q.queryItemValue("state").toLatin1() == state;
                const QString code = q.queryItemValue("code", QUrl::FullyDecoded);
                const bool answer = ours && (!code.isEmpty() || q.hasQueryItem("error"));
                const QByteArray body = !answer ? QByteArray("Nothing here.")
                    : code.isEmpty() ? QByteArray("Sign-in was not completed. You can close this tab.")
                                     : QByteArray("You are signed in. You can close this tab and return to Skyreel.");
                s->write("HTTP/1.1 " + QByteArray(answer ? "200 OK" : "404 Not Found")
                         + "\r\nContent-Type: text/plain; charset=utf-8\r\nConnection: close\r\nContent-Length: "
                         + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                s->disconnectFromHost();
                if (!answer)
                    return;
                m_server4->close();
                m_server6->close();
                if (code.isEmpty()) {
                    QString why = q.queryItemValue("error_description", QUrl::FullyDecoded).replace('+', ' ');
                    emit signInFailed(why.isEmpty() ? q.queryItemValue("error") : why);
                    return;
                }
                requestToken({{"grant_type", "authorization_code"}, {"code", code}, {"redirect_uri", redirect},
                              {"code_verifier", verifier}}, [this](const QString &err) {
                    if (err.isEmpty())
                        emit signedIn();
                    else
                        emit signInFailed(err);
                });
            });
        }
    };
    for (QTcpServer *srv : {m_server4, m_server6})
        connect(srv, &QTcpServer::newConnection, this, [accept, srv] { accept(srv); });

    const QByteArray query = encodeForm({{"client_id", m_clientId}, {"response_type", "code"},
        {"redirect_uri", redirect}, {"response_mode", "query"}, {"scope", kScope}, {"state", state},
        {"code_challenge", challenge}, {"code_challenge_method", "S256"}, {"prompt", "select_account"}});
    const QUrl url = QUrl::fromEncoded(loginUrl().toUtf8() + "/authorize?" + query);
    if (!QDesktopServices::openUrl(url))
        emit signInFailed(tr("Could not open your web browser."));
}

void GraphSource::requestToken(QList<QPair<QString, QString>> form, std::function<void(const QString &)> cb)
{
    form << qMakePair(QString("client_id"), m_clientId) << qMakePair(QString("scope"), kScope);
    QNetworkRequest req(QUrl(loginUrl() + "/token"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    QNetworkReply *r = m_net.post(req, encodeForm(form));
    connect(r, &QNetworkReply::finished, this, [this, r, cb] {
        r->deleteLater();
        const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        const QByteArray access = o["access_token"].toString().toLatin1();
        if (access.isEmpty()) {
            if (o["error"].toString() == "invalid_grant") {   // revoked or too old
                m_refresh.clear();
                forgetLogin();
                return cb(tr("Your sign-in has expired. Please connect again from the Account menu."));
            }
            const QString d = o["error_description"].toString();
            return cb(d.isEmpty() ? tr("Microsoft sign-in failed: %1").arg(r->errorString()) : d);
        }
        m_access = access;
        m_lifetimeMs = qMax(60, o["expires_in"].toInt(3600) - 120) * 1000LL;
        m_age.start();
        const QByteArray refresh = o["refresh_token"].toString().toLatin1();
        if (!refresh.isEmpty() && refresh != m_refresh) {
            m_refresh = refresh;
            if (!platform::saveSecret(kSecret, refresh))
                qWarning("Could not save the sign-in; you will need to sign in again next time.");
        }
        cb({});
    });
}

void GraphSource::withToken(std::function<void(const QString &)> cb)
{
    if (!m_access.isEmpty() && m_age.isValid() && m_age.elapsed() < m_lifetimeMs)
        return cb({});
    if (m_refresh.isEmpty())
        return cb(tr("You are not signed in. Connect from the Account menu."));
    m_waiting << cb;
    if (m_waiting.size() > 1)       // a refresh is already on its way
        return;
    requestToken({{"grant_type", "refresh_token"}, {"refresh_token", m_refresh}}, [this](const QString &err) {
        const auto waiting = std::exchange(m_waiting, {});
        for (const auto &w : waiting)
            w(err);
    });
}

// ---- Graph calls ----

void GraphSource::get(const QUrl &url, JsonCb cb, int tries)
{
    // The token must never follow a link to some other host.
    if (url.host() != QUrl(graphUrl()).host() || url.scheme() != QUrl(graphUrl()).scheme())
        return cb({}, tr("Refusing an unexpected address: %1").arg(url.host()));
    withToken([=, this](const QString &err) {
        if (!err.isEmpty())
            return cb({}, err);
        QNetworkRequest req(url);
        req.setRawHeader("Authorization", "Bearer " + m_access);
        QNetworkReply *r = m_net.get(req);
        connect(r, &QNetworkReply::finished, this, [=, this] {
            r->deleteLater();
            const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
            if (status == 200)
                return cb(o, {});
            if (status == 401 && tries == 0) {
                m_access.clear();
                return get(url, cb, tries + 1);
            }
            if ((status == 429 || status == 503) && tries < 3) {
                const int wait = qBound(1, r->rawHeader("Retry-After").toInt(), 30);
                QTimer::singleShot(wait * 1000, this, [=, this] { get(url, cb, tries + 1); });
                return;
            }
            const QString msg = o["error"].toObject()["message"].toString();
            cb({}, msg.isEmpty() ? r->errorString() : msg);
        });
    });
}

static Item toItem(const QJsonObject &o)
{
    Item i;
    i.id = o["id"].toString();
    i.parentId = o["parentReference"].toObject()["id"].toString();
    i.name = o["name"].toString();
    i.folder = o.contains("folder");
    i.size = qint64(o["size"].toDouble());
    i.modified = QDateTime::fromString(o["lastModifiedDateTime"].toString(), Qt::ISODate);
    return i;
}

void GraphSource::collect(const QUrl &url, std::shared_ptr<QVector<Item>> acc, ListCb cb)
{
    get(url, [=, this](const QJsonObject &o, const QString &err) {
        if (!err.isEmpty())
            return cb({}, err);
        for (const QJsonValue v : o["value"].toArray())
            acc->append(toItem(v.toObject()));
        const QString next = o["@odata.nextLink"].toString();
        if (next.isEmpty())
            cb(*acc, {});
        else
            collect(QUrl::fromEncoded(next.toUtf8()), acc, cb);
    });
}

static const char *kFields = "?$top=200&$select=id,name,size,folder,file,lastModifiedDateTime,parentReference";

void GraphSource::list(const QString &folderId, ListCb cb)
{
    const QByteArray where = folderId.isEmpty() ? QByteArray("root") : "items/" + QUrl::toPercentEncoding(folderId);
    collect(QUrl::fromEncoded(graphUrl().toUtf8() + "/me/drive/" + where + "/children" + kFields),
            std::make_shared<QVector<Item>>(), cb);
}

void GraphSource::search(const QString &text, ListCb cb)
{
    QString q = text;
    q.replace('\'', "''");
    collect(QUrl::fromEncoded(graphUrl().toUtf8() + "/me/drive/root/search(q='" + QUrl::toPercentEncoding(q, "'")
                              + "')" + kFields), std::make_shared<QVector<Item>>(), cb);
}

void GraphSource::resolve(const Item &item, StreamCb cb)
{
    get(QUrl::fromEncoded(graphUrl().toUtf8() + "/me/drive/items/" + QUrl::toPercentEncoding(item.id)),
        [=, this](const QJsonObject &o, const QString &err) {
            if (!err.isEmpty())
                return cb({}, err);
            Stream s;
            s.expires = true;
            s.url = QUrl::fromEncoded(o["@microsoft.graph.downloadUrl"].toString().toUtf8());
            if (s.url.isEmpty())
                return cb({}, tr("OneDrive did not give a playable link for this file."));
            // Microsoft is moving to links on Graph itself that need the token. Links on any
            // other host carry their own permission and must not be sent ours.
            if (s.url.scheme() == "https" && s.url.host() == "graph.microsoft.com")
                s.authorization = "Bearer " + m_access;
            cb(s, {});
        });
}
