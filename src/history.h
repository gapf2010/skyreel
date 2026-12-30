#pragma once
#include "source.h"

// Where you stopped in each video, kept in history.json next to the settings.
class History
{
public:
    struct Entry {
        Item item;
        double position = 0, duration = 0;
        bool finished = false;
        QDateTime when;
    };
    void open(const QString &sourceKey);
    void update(const Item &item, double position, double duration, bool finished);
    void remove(const QString &id);
    const Entry *find(const QString &id) const;
    QVector<Entry> unfinished() const;      // most recent first

private:
    void save() const;
    QString m_path, m_key;
    QHash<QString, Entry> m_entries;
};
