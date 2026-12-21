#include "mainwindow.h"
#include "auth/JournalLogin.h"
#include "storage/JournalDirectory.h"
#include "storage/JournalOperationLock.h"
#include <sys/stat.h>
#include "collector/CollectorMode.h"
#include <QCoreApplication>
#include <cstring>
#include <QApplication>
#include <QCommandLineParser>
#include <QLockFile>
#include <QMessageBox>

int main(int argc, char *argv[]) {
    ::umask(0077);
    if (argc == 2 && std::strcmp(argv[1], "--collect") == 0) {
        QCoreApplication app(argc, argv);
        return runCollector(app);
    }
    QApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.process(app);

    const QString directoryError = enterJournalDirectory();
    if (!directoryError.isEmpty()) {
        QMessageBox::warning(nullptr, "SECC", directoryError);
        return 1;
    }
    QLockFile journalLock("secc-window.lock");
    journalLock.setStaleLockTime(0);

    if (!journalLock.tryLock(0)) {
        if (journalLock.error() == QLockFile::LockFailedError) {
            QMessageBox::information(nullptr, "SECC", "Этот журнал уже открыт в другом экземпляре SECC.");
            return 0;
        }

        QMessageBox::warning(nullptr, "SECC", "Не удалось создать файл блокировки. Проверьте права на рабочую папку и свободное место.");
        return 1;
    }

    QString startupError;
    {
        JournalOperationLock operation;
        if (!operation.acquire()) {
            startupError = "Не удалось получить доступ к файлам журнала.";
        } else {
            startupError = secureJournalFiles();
        }
    }

    if (!startupError.isEmpty()) {
        QMessageBox::warning(nullptr, "SECC", startupError);
        return 1;
    }
    if (!authorizeJournal()) {
        return 0;
    }
    MainWindow w;
    w.show();
    return app.exec();
}

