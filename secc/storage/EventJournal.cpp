#include "EventJournal.h"
#include "JournalOperationLock.h"
#include <QFile>
#include <QFileInfo>
#include <cstdio>
#include <QDataStream>
#include <QDebug>
#include <QUuid>
#include <QSaveFile>
#include <QDate>
#include <QRegularExpression>
#include <QStringList>
#include <QCryptographicHash>

bool validJournalRecord(const QUuid &id, const JournalFields &fields) {
    static const QRegularExpression utcFormat(R"(^[0-9]{4}-[0-9]{2}-[0-9]{2}T(?:[01][0-9]|2[0-3]):[0-5][0-9]:[0-5][0-9](?:\.[0-9]{1,9})?Z\z)");

    static const QStringList levels = {
        "INFO", "LOW", "MEDIUM", "HIGH", "CRITICAL"
    };

    return !id.isNull() && !fields.container.trimmed().isEmpty()
           && !fields.message.trimmed().isEmpty()
           && levels.contains(fields.level)
           && utcFormat.match(fields.time).hasMatch()
           && QDate::fromString(fields.time.left(10), Qt::ISODate).isValid();
}

static QByteArray journalHash(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};

    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file) || file.error() != QFileDevice::NoError)
        return {};

    return hash.result().toHex();
}

static bool replaceFile(const QString &source, const QString &target) {
    return ::rename(QFile::encodeName(source).constData(), QFile::encodeName(target).constData()) == 0;
}
static QByteArray readReference(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() != 64)
        return {};
    return file.read(64);
}
static bool publishJournal(const QString &path, QSaveFile &next) {
    if (QFileInfo::exists(path) && !QFileInfo(path).isWritable())
        return false;
    if (!next.commit())
        return false;
    const QString staged = path + ".next";
    const QString pending = path + ".pending";
    const QByteArray hash = journalHash(staged);
    QSaveFile intent(pending);
    if (hash.size() != 64 || !intent.open(QIODevice::WriteOnly)
        || intent.write(hash) != hash.size() || !intent.commit())
        return false;
    if (!replaceFile(staged, path))
        return false;
    return replaceFile(pending, path + ".sha256");
}

bool appendEvent(const QUuid &id, const QString &time, const QString &container, const QString &message, const QString &level, QString &error) {
    JournalOperationLock lock;
    if (!lock.acquire()) {
        error = "Не удалось получить блокировку журнала.";
        return false;
    }
    if (!validJournalRecord(id, {time, container, message, level})) {
        error = "Некорректные поля события.";
        return false;
    }
    if (!journalIntegrityOk("events.bin")) {
        error = "Контрольная сумма events.bin не совпадает или недоступна.";
        return false;
    }

    QByteArray record;
    QDataStream out(&record, QIODevice::WriteOnly);
    out << id << time << container << message << level;
    if (out.status() != QDataStream::Ok) {
        error = "Не удалось подготовить запись.";
        return false;
    }

    QSaveFile next("events.bin.next");
    if (!next.open(QIODevice::WriteOnly)) {
        error = next.errorString();
        return false;
    }
    QFile old("events.bin");
    if (old.exists()) {
        if (!old.open(QIODevice::ReadOnly)) {
            error = old.errorString();
            return false;
        }
        char buffer[65536];
        qint64 size;
        while ((size = old.read(buffer, sizeof buffer)) > 0) {
            if (next.write(buffer, size) != size) {
                error = next.errorString();
                return false;
            }
        }
        if (size < 0) {
            error = old.errorString();
            return false;
        }
    }
    if (next.write(record) != record.size() || !publishJournal("events.bin", next)) {
        error = "Не удалось завершить сохранение журнала. Проверьте права и свободное место.";
        return false;
    }
    return true;
}

static bool rewriteEvent(const QUuid &targetId, const QString *newLevel) {
    JournalOperationLock lock;
    if (!lock.acquire()) {
        return false;
    }
    if (!journalIntegrityOk("events.bin")) {
        return false;
    }
    QFile source("events.bin");
    if (!source.open(QIODevice::ReadOnly)) {
        return false;
    }

    QSaveFile updated("events.bin.next");
    if (!updated.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) {
        return false;
    }

    QDataStream in(&source);
    QDataStream out(&updated);
    bool found = false;
    while (!in.atEnd()) {
        QUuid id;
        QString time, container, message, level;
        in >> id >> time >> container >> message >> level;

        if (in.status() != QDataStream::Ok || !validJournalRecord(id, {time, container, message, level})) {
            return false;
        }

        if (id == targetId) {
            if (found) {
                return false;
            }
            found = true;

            if (newLevel == nullptr) {
                continue;
            }
            level = *newLevel;
            if (!validJournalRecord(id, {time, container, message, level}))
                return false;
        }
        out << id << time << container << message << level;
        if (out.status() != QDataStream::Ok) {
            return false;
        }
    }

    if (source.error() != QFileDevice::NoError || !found) return false;
    source.close();
    return publishJournal("events.bin", updated);
}

bool removeEvent(const QUuid &targetId) {
    return rewriteEvent(targetId, nullptr);
}

bool updateEventLevel(const QUuid &targetId, const QString &level) {
    return rewriteEvent(targetId, &level);
}

bool suspiciousJournal() {
    if (!journalIntegrityOk("events.bin") || !journalIntegrityOk("suspicious.bin")){
        return false;
    }
    QFile first("events.bin");
    QSaveFile second("suspicious.bin.next");

    if (!first.open(QIODevice::ReadOnly)) {
        qWarning() << first.errorString();
        return false;
    }
    if (!second.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) {
        qWarning() << second.errorString();
        return false;
    }
    QDataStream in(&first);
    QDataStream out(&second);
    QUuid id;
    QString time, container, message, level;

    while (!in.atEnd()) {
        in >> id >> time >> container >> message >> level;
        if (in.status() != QDataStream::Ok || !validJournalRecord(id, {time, container, message, level})) {
            qWarning() << "не удалось прочитать исходные записи.";
            return false;
        }
        if (level == "LOW" || level == "MEDIUM" || level == "HIGH" || level == "CRITICAL") {
            out << id << time << container << message << level;
            if (out.status() != QDataStream::Ok) {
                qWarning() << "не удалось сделать запись журнала";
                return false;
            }
        }
    }
    return first.error() == QFileDevice::NoError && publishJournal("suspicious.bin", second);
}

bool countEventsByLevel(QMap<QString, QMap<QString, int>> &counts) {
    counts.clear();
    JournalOperationLock lock;
    if (!lock.acquire()) {
        return false;
    }
    if (!journalIntegrityOk("events.bin")) return false;
    QFile file("events.bin");
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << file.errorString();
        return false;
    }

    QDataStream in(&file);
    while (!in.atEnd()) {
        QUuid id;
        QString time, container, message, level;
        in >> id >> time >> container >> message >> level;
        if (in.status() != QDataStream::Ok || !validJournalRecord(id, {time, container, message, level})) {
            qWarning() << "Не удалось прочитать запись журнала.";
            return false;
        }
        ++counts[container][level];
    }
    return file.error() == QFileDevice::NoError;
}

bool journalIntegrityOk(const QString &path) {
    const QString reference = path + ".sha256";
    const QString pending = path + ".pending";
    const bool hasPending = QFile::exists(pending);

    if (!QFile::exists(path)) {
        if (QFile::exists(reference)) {
            return false;
        }
        return !hasPending || QFile::remove(pending);// прервано первое сохранение ещё до публикации файла
    }
    const QByteArray actual = journalHash(path);
    if (actual.size() != 64)
        return false;
    if (readReference(reference) == actual)
        return !hasPending || QFile::remove(pending);
    //восстановление только по эталону, подготовленному ДО замены журнала
    return hasPending && readReference(pending) == actual && replaceFile(pending, reference);
}
