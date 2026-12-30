#include "history.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

static QJsonObject readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

void History::open(const QString &sourceKey)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    m_path = dir + "/history.json";
    m_key = sourceKey;
    m_entries.clear();
    for (const QJsonValue v : readAll(m_path)[m_key].toArray()) {
        const QJsonObject o = v.toObject();
        Entry e;
        e.item.id = o["id"].toString();
        e.item.parentId = o["parent"].toString();
        e.item.name = o["name"].toString();
        e.item.size = qint64(o["size"].toDouble());
        e.item.modified = QDateTime::fromString(o["modified"].toString(), Qt::ISODate);
        e.position = o["position"].toDouble();
        e.duration = o["duration"].toDouble();
        e.finished = o["finished"].toBool();
        e.when = QDateTime::fromString(o["when"].toString(), Qt::ISODate);
        m_entries.insert(e.item.id, e);
    }
}

void History::save() const
{
    QJsonArray list;
    for (const Entry &e : m_entries)
        list << QJsonObject{{"id", e.item.id}, {"parent", e.item.parentId}, {"name", e.item.name},
                            {"size", double(e.item.size)}, {"modified", e.item.modified.toString(Qt::ISODate)},
                            {"position", e.position}, {"duration", e.duration}, {"finished", e.finished},
                            {"when", e.when.toString(Qt::ISODate)}};
    QJsonObject all = readAll(m_path);
    all[m_key] = list;
    QSaveFile f(m_path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(all).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void History::update(const Item &item, double position, double duration, bool finished)
{
    m_entries.insert(item.id, {item, position, duration, finished, QDateTime::currentDateTimeUtc()});
    save();
}

void History::remove(const QString &id)
{
    if (m_entries.remove(id))
        save();
}

const History::Entry *History::find(const QString &id) const
{
    const auto it = m_entries.constFind(id);
    return it == m_entries.constEnd() ? nullptr : &*it;
}

QVector<History::Entry> History::unfinished() const
{
    QVector<Entry> out;
    for (const Entry &e : m_entries)
        if (!e.finished)
            out << e;
    std::sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) { return a.when > b.when; });
    return out;
}
