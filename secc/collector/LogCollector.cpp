#include "LogCollector.h"
#include <QDateTime>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <memory>

LogCollector::LogCollector(QObject *parent) : QObject(parent), sessionStart(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)), inventory(new QProcess(this)) {
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &LogCollector::start);
    timer->start(5000);

    connect(inventory, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            emit collectionFailed("Docker", tr("Не удалось запустить Docker CLI"));
    });

    connect(inventory, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        const QByteArray output = inventory->readAllStandardOutput();
        inventory->readAllStandardError();

        if (exit != QProcess::NormalExit || code != 0) {
            emit collectionFailed("Docker", tr("Не удалось получить список контейнеров"));
            return;
        }
        static const QRegularExpression idFormat("^[0-9a-f]{64}$");
        QHash<QString, QString> current;

        for (const auto &row : output.split('\n')) {
            const auto fields = row.trimmed().split('\t');
            if (fields.size() != 2 || fields[1].isEmpty())
                continue;

            const QString id = QString::fromLatin1(fields[0]);
            if (idFormat.match(id).hasMatch())
                current.insert(id, QString::fromLatin1(fields[1]));
        }
        names = current;
        for (auto it = names.cbegin(); it != names.cend(); ++it) {
            if (!processes.contains(it.key()))
                follow(it.key(), it.value());
        }
        emit inventoryReady(names.size());
    });
}

void LogCollector::start() {
    if (inventory->state() == QProcess::NotRunning) {
        inventory->start("/usr/bin/docker", {"ps", "--no-trunc", "--format", "{{.ID}}\t{{.Names}}"});
    }
}

void LogCollector::containerStarted(const QString &id, const QString &name) {
    names.insert(id, name);
    if (!processes.contains(id)) {
        follow(id, name);
    }
}

LogCollector::~LogCollector() {
    const auto children = findChildren<QProcess *>();

    for (auto *p : children) {
        disconnect(p, nullptr, this, nullptr);
        if (p->state() != QProcess::NotRunning) {
            p->kill();
        }
    }
    for (auto *p : children) {
        if (p->state() != QProcess::NotRunning) {
            p->waitForFinished(1000);
        }
    }
}

void LogCollector::follow(const QString &id, const QString &name) {
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    processes.insert(id, p);

    const auto resume = cursors.value(id);
    struct Reader {
        bool skipping;
        qint64 replay;
    };
    auto state = std::make_shared<Reader>(Reader{false, resume.count});

    auto read = [this, p, id, name, resume, state](bool end) {
        constexpr int limit = 16384;

        while (p->canReadLine() || p->bytesAvailable() > limit
               || (end && p->bytesAvailable())) {
            QByteArray bytes = p->readLine(limit + 2);
            if (bytes.isEmpty())
                break;
\
            const bool newline = bytes.endsWith('\n');
            if (state->skipping || bytes.size() > limit) {
                state->skipping = !newline;
                continue;
            }

            if (newline) bytes.chop(1);
            if (bytes.endsWith('\r')) bytes.chop(1);

            const auto split = bytes.indexOf(' ');
            const auto stamp = bytes.left(split);

            if (split <= 0 || !stamp.endsWith('Z') || !QDateTime::fromString(QString::fromLatin1(stamp), Qt::ISODate).isValid()) {
                continue;
            }
            if (stamp == resume.stamp && state->replay > 0) {//при переподключении Docker может повторить последнюю метку времени
                --state->replay;
                continue;
            }

            auto &cursor = cursors[id];
            if (stamp > cursor.stamp){
                cursor = {stamp, 1};
            } else if (stamp == cursor.stamp){
                ++cursor.count;
            }

            emit lineReceived(id, names.value(id, name), QString::fromUtf8(bytes));
        }
    };
    connect(p, &QProcess::readyReadStandardOutput, this, [read] {
        read(false);
    });

    auto release = [this, p, id] {
        processes.remove(id);
        p->deleteLater();
    };

    connect(p, &QProcess::finished, this, [this, id, name, read, release](int code, QProcess::ExitStatus exit) {
        read(true);
        if (exit != QProcess::NormalExit || code != 0) {
            emit collectionFailed(names.value(id, name), tr("Чтение журнала прервано"));}
        release();
    });

    connect(p, &QProcess::errorOccurred, this, [this, name, release](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit collectionFailed(name, tr("Не удалось запустить Docker CLI"));
            release();
        }
    });
    const QString since = resume.stamp.isEmpty() ? sessionStart : QString::fromLatin1(resume.stamp);
    p->start("/usr/bin/docker", {"logs", "--follow", "--timestamps", "--since", since, "--", id});
}
