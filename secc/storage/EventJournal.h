#ifndef EVENTJOURNAL_H
#define EVENTJOURNAL_H

#include <QString>
#include <QUuid>
#include <QMap>

bool appendEvent(const QUuid &id, const QString &time, const QString &container
                 , const QString &message, const QString &level, QString &error);
struct JournalFields {
    QString time;
    QString container;
    QString message;
    QString level;
};

bool updateEventLevel(const QUuid &id, const QString &level);
bool removeEvent(const QUuid &targetId);
bool validJournalRecord(const QUuid &id, const JournalFields &fields);
bool suspiciousJournal();
bool countEventsByLevel(QMap<QString, QMap<QString, int>> &counts);
bool journalIntegrityOk(const QString &path);

#endif // EVENTJOURNAL_H
