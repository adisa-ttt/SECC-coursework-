#include "JournalDirectory.h"
#include "EventJournal.h"
#include "JournalOperationLock.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <unistd.h>
#include <sys/stat.h>

namespace {
const QStringList files = {"events.bin", "events.bin.sha256", "events.bin.pending", "events.bin.next", "suspicious.bin"
                           , "suspicious.bin.sha256", "suspicious.bin.pending", "suspicious.bin.next", "journal.auth"};

bool present(const QFileInfo &f) { return f.exists() || f.isSymLink(); }

bool securePath(const QString &path, bool directory) {
    const QFileInfo f(path);
    if (f.isSymLink() || f.ownerId() != ::geteuid() || (directory ? !f.isDir() : !f.isFile())) {
        return false;
    }
    const auto name = QFile::encodeName(path);
    const mode_t mode = directory ? 0700 : 0600;
    struct stat s;
    if (::lstat(name.constData(), &s) != 0 || (!directory && s.st_nlink != 1))
        return false;
    if ((s.st_mode & 07777) != mode && ::chmod(name.constData(), mode) != 0)
        return false;
    return ::lstat(name.constData(), &s) == 0 && (s.st_mode & 07777) == mode;
}

QString copyFiles(const QDir &source, const QDir &dest) {
    for (const QString &name : files) {
        const QFileInfo f(source.filePath(name));
        if (!present(f)) continue;
        const QString target = dest.filePath(name);
        if (!f.isFile() || f.isSymLink() || f.ownerId() != ::geteuid() || !QFile::copy(f.filePath(), target) || !securePath(target, false)) {
            return "Не удалось безопасно скопировать " + name;
        }
    }
    return {};
}
}

bool hasJournalArtifacts() {
    for (const QString &name : files) {
        if (name != "journal.auth" && present(QFileInfo(name))) return true;
    }
    return false;
}

QString secureJournalFiles() {
    for (const QString &name : files) {
        if (present(QFileInfo(name)) && !securePath(name, false)) {
            return "Небезопасный тип, владелец или права файла: " + name;
        }
    }
    return {};
}

QString enterJournalDirectory() {
    const QDir base(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    const QString target = base.filePath("SECC");
    if (!QDir().mkpath(base.absolutePath()))
        return "Не удалось открыть каталог данных пользователя.";

    if (!present(QFileInfo(target))) {
        QTemporaryDir stage(base.filePath(".SECC-init-XXXXXX"));
        if (!stage.isValid() || !securePath(stage.path(), true)) {
            return "Не удалось подготовить закрытую папку SECC.";
        }
        const QDir legacy(QCoreApplication::applicationDirPath());
        if (legacy.dirName() == "Desktop-Debug" && !legacy.entryList(files, QDir::AllEntries | QDir::System).isEmpty()) {
            const QFileInfo info(legacy.absolutePath());

            if (info.ownerId() != ::geteuid() || info.isSymLink() || !securePath(legacy.absolutePath(), true)){
                return "Проверьте владельца и права исходной папки журнала.";
            }
            QLockFile lock(legacy.filePath("events.bin.lock"));
            lock.setStaleLockTime(0);
            if (!lock.tryLock(0)) return "Закройте прежний экземпляр SECC и повторите запуск.";
            for (const QString &name : files) {
                const QString path = legacy.filePath(name);
                if (present(QFileInfo(path)) && !securePath(path, false)){
                    return "Не удалось защитить исходный файл: " + name;
                }
            }
            const QString error = copyFiles(legacy, QDir(stage.path()));
            if (!error.isEmpty()) return error;
        }
        if (!QDir().rename(stage.path(), target) && !QFileInfo(target).isDir()) {
            return "Не удалось создать каталог журнала.";
        }
    }
    if (!securePath(target, true) || !QDir::setCurrent(target)) {
        return "Не удалось защитить рабочую папку SECC: " + target;
    }
    return {};
}

QString backupJournal(const QString &parentPath, QString &backupPath) {
    const QString parent = QFileInfo(parentPath).canonicalFilePath();
    const QString active = QFileInfo(QDir::currentPath()).canonicalFilePath();
    if (parent.isEmpty() || parent == active || parent.startsWith(active + "/")) {
        return "Выберите папку за пределами рабочего журнала.";
    }
    JournalOperationLock lock;
    if (!lock.acquire()) {
        return "Не удалось получить доступ к журналу для резервного копирования.";
    }
    if (!QFileInfo("journal.auth").isFile() || !journalIntegrityOk("events.bin") || !journalIntegrityOk("suspicious.bin")) {
        return "Не удалось подтвердить целостность комплекта. Копия не создана.";
    }

    QTemporaryDir stage(QDir(parent).filePath(".SECC-backup-XXXXXX"));//файловые операции SECC выполняются в одном потоке под общей блокировкой.
    const QString error = copyFiles(QDir::current(), QDir(stage.path()));
    if (!error.isEmpty()) return error;
    const QString name = "SECC-backup-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss") + "-" + stage.path().right(6);
    backupPath = QDir(parent).filePath(name);
    if (!QDir().rename(stage.path(), backupPath)) {
        return "Не удалось завершить копирование.";
    }
    return {};
}
