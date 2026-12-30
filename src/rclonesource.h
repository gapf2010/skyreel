#pragma once
#include "source.h"
#include <QNetworkAccessManager>
#include <QPair>
#include <QProcess>
#include <memory>

// Uses a remote already set up in rclone. A private rclone is started on a loopback
// port with a random password; it lists folders and serves byte ranges.
class RcloneSource : public Source
{
    Q_OBJECT
public:
    explicit RcloneSource(const QString &remote, QObject *parent = nullptr);
    ~RcloneSource() override;

    static QString program();   // empty if rclone isn't installed
    static QList<QPair<QString, QString>> remotes(QString *error);   // name, type

    QString key() const override { return "rclone:" + m_remote; }
    QString title() const override { return m_remote; }
    void list(const QString &folderId, ListCb cb) override;
    void search(const QString &text, ListCb cb) override;
    void resolve(const Item &item, StreamCb cb) override;

private:
    void ensureRunning(std::function<void(const QString &error)> cb);
    void poll(int left);
    void finishStart(const QString &error);
    struct Crawl;
    void crawl(std::shared_ptr<Crawl> c);

    QNetworkAccessManager m_net;
    QProcess m_proc;
    QString m_remote, m_base;
    QByteArray m_auth, m_log;
    bool m_ready = false;
    QVector<std::function<void(const QString &)>> m_waiting;
    QVector<Item> m_all;        // whole tree, fetched on the first search
    QDateTime m_allAt;
};
