#ifndef JOURNALDIRECTORY_H
#define JOURNALDIRECTORY_H

#include <QString>

QString enterJournalDirectory();
QString secureJournalFiles();
bool hasJournalArtifacts();
QString backupJournal(const QString &parentPath, QString &backupPath);

#endif // JOURNALDIRECTORY_H
