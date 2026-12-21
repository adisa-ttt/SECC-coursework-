#include "CollectorMode.h"
#include "DockerEventCollector.h"
#include "LogCollector.h"
#include "../analysis/DockerEventAnalyzer.h"
#include "../analysis/ServiceParser.h"
#include "../auth/JournalLogin.h"
#include "../storage/EventJournal.h"
#include "../storage/JournalDirectory.h"
#include "../storage/JournalOperationLock.h"
#include <QCoreApplication>
#include <QDebug>
#include <QLockFile>

int runCollector(QCoreApplication &app) {
    const QString directoryError = enterJournalDirectory();
    if (!directoryError.isEmpty()) {
        qCritical().noquote() << directoryError;
        return 1;
    }
    QLockFile lock("secc-collector.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) {
        qCritical() << "Не удалось занять блокировку сборщика. Возможно, он уже запущен.";
        return 1;
    }
    {
        JournalOperationLock operation;
        if (!operation.acquire()) {
            qCritical() << "Не удалось получить доступ к файлам журнала.";
            return 1;
        }
        const QString fileError = secureJournalFiles();
        if (!fileError.isEmpty()) {
            qCritical().noquote() << fileError;
            return 1;
        }

        if (!credentialsFileValid()) {
            qCritical() << "Файл пароля отсутствует или повреждён.";
            return 1;
        }

        if (!journalIntegrityOk("events.bin")) {
            qCritical() << "Проверка целостности основного журнала не пройдена.";
            return 1;
        }
    }
    DockerEventAnalyzer analyzer;
    QStringList errors;
    const auto parsers = loadParsers(&app, errors);
    if (!errors.isEmpty()) {
        qWarning() << "Не удалось загрузить плагины:" << errors;
    }
    bool writeFailed = false;//оба источника сохраняют события через одну функцию
    auto save = [&](const QString &time, const QString &container, const QString &message, const QString &level) {
        if (writeFailed){
            return;
        }
        QString error;
        if (!appendEvent(QUuid::createUuid(), time, container, message, level, error)) {
            writeFailed = true;
            qCritical().noquote() << error;
            app.exit(1);
        }
    };

    DockerEventCollector events(nullptr);
    LogCollector logs;

    QObject::connect(&events, &DockerEventCollector::eventReceived, &app, [&](const DockerEvent &event) {//события самого Docker: start, stop, die и др
        const auto result = analyzer.analyze(event);
        save(event.time, event.containerName, result.message, result.level);

        if (event.action == "start")
            logs.containerStarted(event.containerId, event.containerName);
    });


    QObject::connect(&logs, &LogCollector::lineReceived, &app, [&](const QString &id, const QString &name, const QString &line) {//логи сервисов, плагины по очереди разобирают строку
        ParsedLog result;
        for (auto *parser : parsers) {
            if (parser->parse(id, line, result)) {
                save(result.time, name, result.message, result.level);
                break;
            }
        }
    });

    QObject::connect(&logs, &LogCollector::collectionFailed, &app, [](const QString &source, const QString &error) {
        qWarning().noquote() << source << error;
    });

    qInfo() << "Режим сбора запущен. Загружено плагинов:" << parsers.size();
    logs.start();
    events.start();
    return app.exec();
}
