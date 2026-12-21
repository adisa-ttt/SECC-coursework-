#ifndef NGINXACCESSLOG_H
#define NGINXACCESSLOG_H

#include <QString>
#include <QElapsedTimer>
#include <QHash>
#include <QQueue>

class NginxAccessRule {
public:
    NginxAccessRule();
    bool isRepeated404(const QString &container, int status);

private:
    QElapsedTimer timer;
    QHash<QString, QQueue<qint64>> recent404;
};

bool parseNginxLine(const QString &line, QString &time, int &status);

#endif // NGINXACCESSLOG_H
