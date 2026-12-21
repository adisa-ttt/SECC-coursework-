#ifndef EVENTWINDOW_H
#define EVENTWINDOW_H

#include <QCache>
#include <QDateTime>
#include <QList>
#include <QString>

class EventWindow {
public:
    explicit EventWindow(int threshold) : limit(threshold) {}

    bool reached(const QString &id, const QString &utc) {
        const QDateTime timestamp = QDateTime::fromString(utc, Qt::ISODate);
        if (!timestamp.isValid()) return false;
        const qint64 now = timestamp.toMSecsSinceEpoch();
        auto *times = byContainer.object(id);
        if (!times) {
            times = new QList<qint64>;
            byContainer.insert(id, times);
        }
        if (!times->isEmpty() && now < times->last()) return false;
        while (!times->isEmpty() && now - times->first() >= 60000)
            times->removeFirst();
        times->append(now);
        if (times->size() < limit) return false;
        times->removeFirst();
        return true;
    }

private:
    int limit;
    QCache<QString, QList<qint64>> byContainer{4096};
};

#endif // EVENTWINDOW_H
