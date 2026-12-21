#pragma once
#include <QObject>
#include <QHash>
#include <QString>
#include <QByteArray>

class QProcess;

class LogCollector : public QObject {
    Q_OBJECT

public:
    explicit LogCollector(QObject *parent = nullptr);
    ~LogCollector() override;

    void start();
    void containerStarted(const QString &id, const QString &name);

signals:
    void lineReceived(const QString &id, const QString &name, const QString &line);
    void collectionFailed(const QString &source, const QString &message);
    void inventoryReady(int count);

private:
    void follow(const QString &id, const QString &name);

    struct Cursor {
        QByteArray stamp;
        qint64 count = 0;
    };
    QString sessionStart;
    QHash<QString, Cursor> cursors;
    QProcess *inventory;
    QHash<QString, QString> names;
    QHash<QString, QProcess *> processes;
};
