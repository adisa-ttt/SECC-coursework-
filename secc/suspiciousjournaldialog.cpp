#include "suspiciousjournaldialog.h"
#include "ui_suspiciousjournaldialog.h"
#include "storage/JournalOperationLock.h"
#include <QTableWidget>
#include <QFile>
#include <QDataStream>
#include <QUuid>
#include "storage/EventJournal.h"

SuspiciousJournalDialog::SuspiciousJournalDialog(QWidget *parent) : QDialog(parent), ui(new Ui::SuspiciousJournalDialog) {
    ui->setupUi(this);
    ui->tableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
}

SuspiciousJournalDialog::~SuspiciousJournalDialog() {
    delete ui;
}

void SuspiciousJournalDialog::openJournal() {
    JournalOperationLock lock;
    if (!lock.acquire()) {
        ui->resultLabel->setText("Не удалось получить доступ к журналам.");
        return;
    }
    auto *table = ui->tableWidget;

    QFile file("suspicious.bin");
    table->setRowCount(0);
    if (!QFile::exists("events.bin") && !file.exists()
        && journalIntegrityOk("events.bin") && journalIntegrityOk("suspicious.bin")) {
        ui->resultLabel->setText("Основной журнал пока не создан.");
        return;
    }
    if (!suspiciousJournal()) {
        ui->resultLabel->setText("Не удалось сформировать журнал. Проверьте целостность файлов и права доступа.");
        return;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        ui->resultLabel->setText("Не удалось открыть suspicious.bin: " + file.errorString());
        return;
    }

    QDataStream in(&file);
    while (!in.atEnd()) {
        QUuid id;
        QString time, container, message, level;
        in >> id >> time >> container >> message >> level;

        if (in.status() != QDataStream::Ok || !validJournalRecord(id, {time, container, message, level})) {
            table->setRowCount(0);
            ui->resultLabel->setText("Не удалось прочитать suspicious.bin. Проверьте формат файла.");
            return;
        }
        int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(time));
        table->setItem(row, 1, new QTableWidgetItem(container));
        table->setItem(row, 2, new QTableWidgetItem(message));
        table->setItem(row, 3, new QTableWidgetItem(level));
    }
    if (file.error() != QFileDevice::NoError) {
        table->setRowCount(0);
        ui->resultLabel->setText("Не удалось дочитать suspicious.bin.");
        return;
    }
    if (table->rowCount() == 0) {
        ui->resultLabel->setText("Подозрительные события не найдены");
    } else {
        ui->resultLabel->setText(QString("Подозрительных событий: %1").arg(table->rowCount()));
    }
}

void SuspiciousJournalDialog::on_refreshButton_clicked() {
    openJournal();
}

