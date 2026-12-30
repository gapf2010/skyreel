#pragma once
#include <QDateTime>
#include <QObject>
#include <QSet>
#include <QUrl>
#include <QVector>
#include <functional>

struct Item {
    QString id;         // Graph item id, or path for rclone
    QString parentId;
    QString name;
    bool folder = false;
    qint64 size = 0;
    QDateTime modified;

    QString suffix() const { return name.section('.', -1).toLower(); }
    bool isVideo() const
    {
        static const QSet<QString> ext{"mp4", "m4v", "mkv", "webm", "avi", "mov", "wmv", "flv", "mpg", "mpeg",
                                       "ts", "m2ts", "mts", "vob", "ogv", "3gp", "divx", "asf", "rm", "rmvb"};
        return !folder && name.contains('.') && ext.contains(suffix());
    }
    bool isSubtitle() const
    {
        static const QSet<QString> ext{"srt", "ass", "ssa", "vtt"};
        return !folder && name.contains('.') && ext.contains(suffix());
    }
};

// Case-insensitive, with "Episode 2" before "Episode 10" whatever the system locale is.
inline int naturalCompare(const QString &a, const QString &b)
{
    qsizetype i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const bool digits = a[i].isDigit() && b[j].isDigit();
        const qsizetype i0 = i, j0 = j;
        while (i < a.size() && a[i].isDigit() == digits) ++i;
        while (j < b.size() && b[j].isDigit() == digits) ++j;
        if (i == i0 || j == j0) break;          // text against a number
        QString x = a.mid(i0, i - i0), y = b.mid(j0, j - j0);
        int c;
        if (digits) {
            while (x.size() > 1 && x[0] == '0') x.remove(0, 1);
            while (y.size() > 1 && y[0] == '0') y.remove(0, 1);
            c = x.size() != y.size() ? (x.size() < y.size() ? -1 : 1) : x.compare(y);
        } else {
            c = x.toLower().localeAwareCompare(y.toLower());
        }
        if (c) return c;
    }
    return a.mid(i).compare(b.mid(j), Qt::CaseInsensitive);
}

// Everything the player needs to open a file.
struct Stream {
    QUrl url;
    QByteArray authorization;   // value of the Authorization header, or empty
    bool expires = false;       // the URL stops working after a while
};

// A place videos come from. Both implementations are read-only.
class Source : public QObject
{
    Q_OBJECT
public:
    using ListCb = std::function<void(const QVector<Item> &, const QString &error)>;
    using StreamCb = std::function<void(const Stream &, const QString &error)>;
    using QObject::QObject;

    virtual QString key() const = 0;                 // separates watch history between accounts
    virtual QString title() const = 0;
    virtual void list(const QString &folderId, ListCb cb) = 0;   // "" = root
    virtual void search(const QString &text, ListCb cb) = 0;
    virtual void resolve(const Item &item, StreamCb cb) = 0;
};
