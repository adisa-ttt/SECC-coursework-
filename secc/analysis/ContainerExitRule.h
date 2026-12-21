#ifndef CONTAINEREXITRULE_H
#define CONTAINEREXITRULE_H

#include <QHash>
#include <QList>
#include <QString>

class ContainerExitRule {
public:
    bool recordExit(const QString &containerId, qint64 seconds);

private:
    QHash<QString, QList<qint64>> exits;
};

#endif // CONTAINEREXITRULE_H
