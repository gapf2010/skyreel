#pragma once
#include "source.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <memory>

class QTcpServer;

// Direct access to a personal OneDrive through Microsoft Graph.
class GraphSource : public Source
{
    Q_OBJECT
public:
    explicit GraphSource(const QString &clientId, QObject *parent = nullptr);

    bool hasSavedLogin() const { return !m_refresh.isEmpty(); }
    void signIn();              // opens the browser; ends in signedIn() or signInFailed()
    static void forgetLogin();

    QString key() const override { return "graph"; }
    QString title() const override { return "OneDrive"; }
    void list(const QString &folderId, ListCb cb) override;
    void search(const QString &text, ListCb cb) override;
    void resolve(const Item &item, StreamCb cb) override;

signals:
    void signedIn();
    void signInFailed(const QString &why);

private:
    using JsonCb = std::function<void(const QJsonObject &, const QString &error)>;
    void get(const QUrl &url, JsonCb cb, int tries = 0);
    void collect(const QUrl &url, std::shared_ptr<QVector<Item>> acc, ListCb cb);
    void withToken(std::function<void(const QString &error)> cb);
    void requestToken(QList<QPair<QString, QString>> form, std::function<void(const QString &error)> cb);

    QNetworkAccessManager m_net;
    QString m_clientId;
    QByteArray m_access, m_refresh;
    QElapsedTimer m_age;
    qint64 m_lifetimeMs = 0;
    QVector<std::function<void(const QString &)>> m_waiting;
    QTcpServer *m_server4 = nullptr, *m_server6 = nullptr;
};
