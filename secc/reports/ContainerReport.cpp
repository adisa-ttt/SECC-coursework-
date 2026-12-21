#include "ContainerReport.h"
#include "../storage/EventJournal.h"
#include "../storage/JournalOperationLock.h"
#include <QDataStream>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringList>

QString saveContainerReport(const QString &container, const QString &path) {
    if (!path.endsWith(".html", Qt::CaseInsensitive) || QFileInfo(path).isSymLink()) {
        return "Выберите обычный файл с расширением .html.";
    }

    QFile journal("events.bin");
    {
        JournalOperationLock lock;
        if (!lock.acquire()) {
            return "Не удалось получить доступ к журналу.";
        }

        if (!journalIntegrityOk(journal.fileName()) ||
            !journal.open(QIODevice::ReadOnly)) {
            return "Не удалось проверить или прочитать основной журнал.";
        }
    }
    const QString timestamp = QDateTime::currentDateTimeUtc().toString("dd.MM.yyyy HH:mm:ss");
    QString rows;
    QMap<QString, int> counts;
    int total = 0;
    QDataStream in(&journal);
    while (!in.atEnd()) {
        QUuid id;
        JournalFields event;
        in >> id >> event.time >> event.container >> event.message >> event.level;
        if (in.status() != QDataStream::Ok || !validJournalRecord(id, event))
            return "В основном журнале обнаружена некорректная запись.";
        if (event.container != container)
            continue;

        ++total;
        ++counts[event.level];
        const QString time = event.time.left(19).replace('T', ' ');
        rows += QStringLiteral("<tr><td>%1</td><td>%2</td><td class='message'>%3</td><td>%4</td></tr>\n")
                    .arg(time.toHtmlEscaped(), event.container.toHtmlEscaped(),
                         event.message.toHtmlEscaped(), event.level.toHtmlEscaped());
    }
    if (journal.error() != QFileDevice::NoError)
        return "Не удалось дочитать основной журнал.";
    if (total == 0)
        return "Для выбранного контейнера нет сохранённых событий.";

    QStringList summary;
    for (const QString &level : QStringList{"INFO", "LOW", "MEDIUM", "HIGH", "CRITICAL"})
        summary << QString("%1 — %2").arg(level).arg(counts.value(level));

    const QString title = "SECC — отчёт по контейнеру " + container.toHtmlEscaped();
    const QString html = QStringLiteral(R"(<!doctype html>
    <html lang="ru"><head><meta charset="utf-8"> <title>%1</title>
    <style> body{font:16px/1.5 system-ui,sans-serif;color:#17283a;margin:2rem auto;padding:0 1rem;max-width:70rem}
    h1{font-size:1.55rem} table{width:100%;border-collapse:collapse}
    th,td{text-align:left;vertical-align:top;padding:.45rem .7rem;border-bottom:1px solid #ccd5dc}
    th{background:#edf2f5} .message{white-space:pre-wrap;overflow-wrap:anywhere}
    </style></head><body>
    <h1>%1</h1><p>Все сохранённые события контейнера на момент %2 UTC</p>
    <p><strong>Всего событий — %3</strong>, из них подозрительных — <strong>%4</strong><br>%5</p>
    <table><thead><tr><th>Время (UTC)</th><th>Контейнер</th><th>Сообщение</th><th>Уровень</th></tr></thead>
    <tbody>%6</tbody></table></body></html>)").arg(title, timestamp, QString::number(total), QString::number(total - counts.value("INFO")), summary.join(" · "), rows);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return file.errorString();
    }
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)){
        return file.errorString();
    }
    const QByteArray bytes = html.toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        return file.errorString();
    }
    return {};
}
