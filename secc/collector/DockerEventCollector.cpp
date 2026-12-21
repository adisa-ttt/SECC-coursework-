#include "DockerEventCollector.h"
#include <QDateTime>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

DockerEventCollector::DockerEventCollector(QObject *parent)
    : QObject(parent), process(new QProcess(this)), retryTimer(new QTimer(this)) {
    retryTimer->setInterval(5000);
    retryTimer->setSingleShot(true);

    //в основной журнал передаём только события из стандартного вывода
    process->setStandardErrorFile(QProcess::nullDevice());

    connect(process, &QProcess::started, this, [this] {
        awaitingFirstEvent = true;
        emit waitingForEvent();
    });

    connect(process, &QProcess::readyReadStandardOutput, this, &DockerEventCollector::readEvents);

    connect(process, &QProcess::finished, this, [this] {
        readEvents();
        scheduleRetry();
    });

    connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            scheduleRetry();
        }
    });

    connect(retryTimer, &QTimer::timeout, this, &DockerEventCollector::start);
}

DockerEventCollector::~DockerEventCollector() {
    retryTimer->stop();
    disconnect(process, nullptr, this, nullptr);

    //завершаем наш процесс чтения при закрытии окна.
    if (process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(1000);
    }
}

void DockerEventCollector::start() {
    if (process->state() != QProcess::NotRunning) {
        return;
    }
    //у exec после двоеточия может идти команда с её аргументами, поэтому передаём только название действия и нужные для журнала поля.
    const QString format = QStringLiteral(
        R"tpl({{$a := printf "%s" .Action}}{{$kind := index (split $a ":") 0}})tpl"
        R"tpl({"time":{{.Time}},"id":{{json .Actor.ID}},"name":{{json (index .Actor.Attributes "name")}},)tpl"
        R"tpl("action":{{if le (len $kind) 48}}{{json $kind}}{{else}}"unknown"{{end}},)tpl"
        R"tpl("health":{{if eq $a "health_status: healthy"}}"healthy"{{else if eq $a "health_status: unhealthy"}}"unhealthy"{{else if eq $a "health_status: starting"}}"starting"{{else if eq $a "health_status: running"}}"running"{{else}}""{{end}},)tpl"
        R"tpl("exitCode":{{if or (eq $kind "die") (eq $kind "exec_die")}}{{json (index .Actor.Attributes "exitCode")}}{{else}}""{{end}},)tpl"
        R"tpl("strictExec":{{eq (index .Actor.Attributes "org.secc.audit-exec") "strict"}},)tpl"
        R"tpl("critical":{{eq (index .Actor.Attributes "org.secc.critical") "true"}}})tpl"
        );
    process->start("/usr/bin/docker", {"events", "--filter", "type=container", "--format", format});
}

void DockerEventCollector::readEvents() {
    static const QHash<QString, QString> messages = {
        {"create", "Контейнер создан"},
        {"start", "Контейнер запущен"},
        {"restart", "Зарегистрирован перезапуск контейнера"},
        {"stop", "Контейнер остановлен"},
        {"die", "Основной процесс контейнера завершился"},
        {"kill", "Основному процессу контейнера отправлен сигнал"},
        {"destroy", "Контейнер удалён"},
        {"pause", "Процессы контейнера приостановлены"},
        {"unpause", "Выполнение процессов контейнера возобновлено"},
        {"rename", "Имя контейнера изменено"},
        {"update", "Настройки контейнера изменены"},
        {"oom", "Docker зарегистрировал нехватку памяти"},
        {"health_status", "Изменилось состояние проверки работоспособности"},
        {"health_status: starting", "Начальный период проверки работоспособности"},
        {"health_status: running", "Docker сообщил состояние проверки running"},
        {"health_status: healthy", "Контейнер прошёл проверку работоспособности"},
        {"health_status: unhealthy", "Контейнер не прошёл проверку работоспособности"},
        {"attach", "К потокам контейнера подключился клиент"},
        {"detach", "Клиент отключился от потоков контейнера"},
        {"exec_create", "Создан запрос на выполнение команды в контейнере"},
        {"exec_start", "Через Docker exec запущена команда в контейнере"},
        {"exec_die", "Команда Docker exec завершилась"},
        {"exec_detach", "Клиент отключился от сеанса Docker exec"},
        {"resize", "Изменён размер терминала контейнера"},
        {"top", "Запрошен список процессов контейнера"},
        {"copy", "Зарегистрирована операция копирования файлов"},
        {"commit", "Из изменений в контейнере создан образ"},
        {"export", "Зарегистрирован экспорт файловой системы контейнера"},
        {"checkpoint", "Создана контрольная точка контейнера"},
        {"archive-path","Запрошено чтение пути контейнера в виде архива"},
        {"extract-to-dir", "Зарегистрировано извлечение архива в каталог контейнера"},
        {"prune", "Docker завершил очистку остановленных контейнеров"}};

    static const QRegularExpression idFormat(QStringLiteral("^[0-9a-f]{64}\\z"));
    static const QRegularExpression nameFormat(QStringLiteral("^[a-zA-Z0-9][a-zA-Z0-9_.-]*\\z"));
    static const QRegularExpression actionFormat(QStringLiteral("^[a-z][a-z0-9_-]{0,47}\\z"));

    while (process->canReadLine()) {
        const auto record = QJsonDocument::fromJson(process->readLine()).object();
        const qint64 seconds = record.value("time").toInteger(-1);
        const QDateTime time = QDateTime::fromSecsSinceEpoch(seconds, Qt::UTC);
        if (seconds <= 0 || !time.isValid() || !record.value("action").isString()) {
            continue;
        }

        DockerEvent event;
        event.time = time.toString(Qt::ISODate);
        event.containerId = record.value("id").toString();
        event.containerName = record.value("name").toString();
        event.action = record.value("action").toString();
        event.strictExec = record.value("strictExec").toBool();
        event.criticalService = record.value("critical").toBool();

        if (event.action == "prune" && event.containerId.isEmpty()) {
            event.containerName = "Docker (общая очистка)";
        } else if (!idFormat.match(event.containerId).hasMatch()) {
            continue;
        } else if (!nameFormat.match(event.containerName).hasMatch()) {
            event.containerName = event.containerId;
        }

        if (!actionFormat.match(event.action).hasMatch()) {
            event.action = "unknown";
        }
        if (event.action == "health_status") {
            const QString key = "health_status: " + record.value("health").toString();
            if (messages.contains(key)) {
                event.action = key;
            }
        }

        event.message = messages.value(event.action);
        if (event.message.isEmpty()) {
            event.message = QString("Действие Docker: %1").arg(event.action);
        }
        if (event.action == "die" || event.action == "exec_die") {
            bool ok = false;
            const int code = record.value("exitCode").toString().toInt(&ok);
            if (ok && code >= 0 && code <= 255) {
                event.message += QString(" (код %1)").arg(code);
            }
        }

        if (awaitingFirstEvent) {
            awaitingFirstEvent = false;
            emit streamConfirmed();
        }
        emit eventReceived(event);
    }
}

void DockerEventCollector::scheduleRetry() {
    if (!retryTimer->isActive()) {
        emit connectionLost();
        retryTimer->start();
    }
}
