#ifndef DOCKEREVENTCOLLECTOR_H
#define DOCKEREVENTCOLLECTOR_H

#include <QObject>
#include <QString>

class QProcess;
class QTimer;

struct DockerEvent {
    QString time;
    QString containerId;
    QString containerName;
    QString action;
    QString message;
    bool strictExec = false;
    bool criticalService = false;
};

class DockerEventCollector : public QObject {
    Q_OBJECT

public:
    explicit DockerEventCollector(QObject *parent);
    ~DockerEventCollector() override;

    void start();

signals:
    void eventReceived(const DockerEvent &event);
    void waitingForEvent();
    void streamConfirmed();
    void connectionLost();

private:
    void readEvents();
    void scheduleRetry();

    QProcess *process;
    QTimer *retryTimer;
    bool awaitingFirstEvent = true;
};

#endif // DOCKEREVENTCOLLECTOR_H
