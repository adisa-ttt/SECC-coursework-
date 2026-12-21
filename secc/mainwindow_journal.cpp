#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "reports/ContainerReport.h"
#include "storage/EventJournal.h"
#include "auth/JournalLogin.h"
#include "storage/JournalOperationLock.h"
#include <QFileDialog>
#include <QPushButton>
#include <QInputDialog>
#include <QDataStream>
#include <QSet>
#include <QSignalBlocker>
#include <QDialog>
#include <QFile>
#include <QMessageBox>
#include <QVBoxLayout>

class TimeItem : public QTableWidgetItem {
public:
    using QTableWidgetItem::QTableWidgetItem;
    bool operator<(const QTableWidgetItem &other) const override {
        return sortKey(text()) < sortKey(other.text());
    }
private:
    static QString sortKey(QString time) {
        if (time.endsWith('Z')) {
            time.chop(1);
        }
        const QString seconds = time.left(19);//ГГГГ-ММ-ДДTчч:мм:сс
        const QString fraction = time.mid(20);
        return seconds + fraction.leftJustified(9, '0');
    }
};

static void appendTableRow(QTableWidget *table, const QUuid &id, const JournalFields &event) {
    const int row = table->rowCount();
    table->insertRow(row);
    auto *time = new TimeItem(event.time);
    time->setData(Qt::UserRole, id);
    table->setItem(row, 0, time);
    table->setItem(row, 1, new QTableWidgetItem(event.container));
    table->setItem(row, 2, new QTableWidgetItem(event.message));
    table->setItem(row, 3, new QTableWidgetItem(event.level));
}

void MainWindow::showOperationCancelled() {
    ui->statusbar->showMessage("Операция отменена. Журнал остался в прежнем состоянии.", 3000);
}

void MainWindow::deleteSelectedEvent() {
    auto *table = ui->tableWidget;
    const auto selected = table->selectionModel()->selectedRows();

    if (selected.isEmpty() || table->isRowHidden(selected.first().row())) {
        ui->statusbar->showMessage("Выберите запись в основном журнале");
        return;
    }

    const int row = selected.first().row();
    auto *timeItem = table->item(row, 0);
    const QUuid id = timeItem->data(Qt::UserRole).toUuid();

    const QString question = QString("Удалить запись?\n%1 | %2 | %3").arg(timeItem->text()
                                                                          , table->item(row, 1)->text(), table->item(row, 2)->text());

    if (!verifyJournalPassword()) {
        return;
    }

    const auto answer = QMessageBox::question(
        this, "Удаление события", question,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

    if (answer != QMessageBox::Yes) {
        ui->statusbar->showMessage("Удаление отменено", 3000);
        return;
    }

    if (id.isNull() || !removeEvent(id)) {
        QMessageBox::warning(this, "Удаление", "Не удалось удалить запись из журнала");
        return;
    }

    if (!loadHistory()) {
        return;
    }
    ui->statusbar->showMessage("Запись удалена", 3000);
}

void MainWindow::editSelectedEvent() {
    auto *table = ui->tableWidget;
    const auto selected = table->selectionModel()->selectedRows();

    if (selected.isEmpty() || table->isRowHidden(selected.first().row())) {
        ui->statusbar->showMessage("Выберите запись в основном журнале");
        return;
    }
    const int row = selected.first().row();
    auto *timeItem = table->item(row, 0);
    auto *containerItem = table->item(row, 1);
    auto *messageItem = table->item(row, 2);
    auto *levelItem = table->item(row, 3);

    const QUuid id = timeItem->data(Qt::UserRole).toUuid();
    const QStringList levels = {"INFO", "LOW", "MEDIUM", "HIGH", "CRITICAL"};
    const QString current = levelItem->text();
    bool accepted = false;
    const QString level = QInputDialog::getItem(
        this, "Изменить уровень", "Новый уровень для события «" + messageItem->text() + "»:",
        levels, levels.indexOf(current), false, &accepted);

    if (!accepted) {
        showOperationCancelled();
        return;
    }
    if (level == current) {
        return;
    }

    if (!updateEventLevel(id, level)) {
        QMessageBox::warning(this, "Изменение уровня", "Не удалось сохранить уровень.");
        return;
    }

    levelItem->setText(level);
    if (!matchesSearch(containerItem->text(), timeItem->text(), messageItem->text(), level))
        table->removeRow(table->row(timeItem));
    applyJournalSort();
    ui->statusbar->showMessage("Уровень изменён", 3000);
}

bool MainWindow::matchesSearch(const QString &container, const QString &time
                               , const QString &message, const QString &level) const {
    const QString name = ui->searchEdit->text().trimmed();
    QString utc = ui->timeSearch->text().trimmed();
    utc.replace(' ', 'T');

    return container.contains(name, Qt::CaseInsensitive)
           && (ui->containerFilter->currentIndex() == 0 || container == ui->containerFilter->currentText())
           && message.contains(ui->messageSearch->text().trimmed(), Qt::CaseInsensitive)
           && time.contains(utc, Qt::CaseInsensitive)
           && (ui->levelFilter->currentIndex() == 0 || level == ui->levelFilter->currentText());
}

bool MainWindow::loadHistory() {
    QFile filename("events.bin");
    {
        JournalOperationLock lock;
        if (!lock.acquire()) {
            ui->statusbar->showMessage("Не удалось получить доступ к журналу.");
            return false;
        }
        historyReadable = false;
        ui->tableWidget->setRowCount(0);

        if (!journalIntegrityOk(filename.fileName())) {
            ui->statusbar->showMessage("Не удалось подтвердить целостность events.bin. Журнал закрыт.");
            return false;
        }

        if (!filename.exists()) {
            ui->statusbar->showMessage("Журнал пока не создан. Файл появится при сохранении первой записи.");
            historyReadable = true;
            return true;
        }

        if (!filename.open(QIODevice::ReadOnly)) {
            ui->statusbar->showMessage("Не удалось открыть events.bin: " + filename.errorString());
            return false;
        }
    }
    QSet<QString> containers;
    QDataStream in(&filename);

    while (!in.atEnd()) {
        QUuid id;
        QString time, container, message, level;
        in >> id >> time >> container >> message >> level;
        if (in.status() != QDataStream::Ok || !validJournalRecord(id, {time, container, message, level})) {
            ui->tableWidget->setRowCount(0);
            ui->statusbar->showMessage("Не удалось прочитать запись в events.bin. Проверьте формат файла.");
            return false;
        }

        containers.insert(container);
        if (ui->containerFilter->findText(container) == -1) {
            ui->containerFilter->addItem(container);
        }
        if (!matchesSearch(container, time, message, level)) {
            continue;
        }
        appendTableRow(ui->tableWidget, id, {time, container, message, level});
    }
    if (filename.error() != QFileDevice::NoError) {
        ui->tableWidget->setRowCount(0);
        ui->statusbar->showMessage("Не удалось дочитать events.bin.");
        return false;
    }
    const bool selectedGone = ui->containerFilter->currentIndex() > 0 && !containers.contains(ui->containerFilter->currentText());
    {
        const QSignalBlocker blocker(ui->containerFilter);
        if (selectedGone) ui->containerFilter->setCurrentIndex(0);
        for (int i = ui->containerFilter->count() - 1; i > 0; --i) {
            if (!containers.contains(ui->containerFilter->itemText(i)))
                ui->containerFilter->removeItem(i);
        }
    }
    if (selectedGone) return loadHistory();
    historyReadable = true;
    applyJournalSort();

    if (filename.size() == 0) {
        ui->statusbar->showMessage("Журнал пуст");
    } else if (ui->tableWidget->rowCount() == 0) {
        ui->statusbar->showMessage("Записи не найдены");
    } else {
        ui->statusbar->clearMessage();
    }
    return true;
}

bool MainWindow::saveEvent(const QString &timeText, const QString &container, const QString &msgText, const QString &lvlText) {
    if (!historyReadable) {
        return false;
    }
    const QUuid id = QUuid::createUuid();
    if (!validJournalRecord(id, {timeText, container, msgText, lvlText})) {
        ui->statusbar->showMessage("Событие пропущено: проверьте время, контейнер и сообщение.");
        return false;
    }
    QString error;
    if (!appendEvent(id, timeText, container, msgText, lvlText, error)) {
        historyReadable = false;
        ui->statusbar->showMessage("Не удалось сохранить событие: " + error+ " После исправления измените запрос или сбросьте фильтры.");
        return false;
    }
    if (ui->containerFilter->findText(container) == -1) {
        ui->containerFilter->addItem(container);
    }
    if (!matchesSearch(container, timeText, msgText, lvlText)) {
        if (ui->tableWidget->rowCount() == 0)
            ui->statusbar->showMessage("Записи не найдены");
        return true;
    }

    if (ui->tableWidget->rowCount() == 0) {
        ui->statusbar->clearMessage();
    }
    appendTableRow(ui->tableWidget, id, {timeText, container, msgText, lvlText});

    if (sortColumn >= 0) {
        applyJournalSort();
    }
    return true;
}

void MainWindow::applyJournalSort() {
    if (sortColumn >= 0) {
        ui->tableWidget->sortItems(sortColumn, sortOrder);
    }
}

void MainWindow::showContainerStats() {
    QMap<QString, QMap<QString, int>> counts;
    if (!countEventsByLevel(counts)) {
        QMessageBox::warning(this, "Статистика", "Не удалось прочитать или проверить основной журнал.");
        return;
    }
    if (counts.isEmpty()) {
        QMessageBox::information(this, "Статистика", "Основной журнал пуст.");
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle("Статистика по контейнерам");
    QVBoxLayout layout(&dialog);
    QTableWidget table(&dialog);
    layout.addWidget(&table);

    const QStringList levels = {"LOW", "MEDIUM", "HIGH", "CRITICAL"};
    QStringList headers = {"Контейнер", "Всего подозрительных"};
    headers.append(levels);
    table.setColumnCount(headers.size());
    table.setHorizontalHeaderLabels(headers);
    table.setEditTriggers(QAbstractItemView::NoEditTriggers);

    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        const int row = table.rowCount();
        table.insertRow(row);
        table.setItem(row, 0, new QTableWidgetItem(it.key()));

        int total = 0;
        for (int i = 0; i < levels.size(); ++i) {
            const int count = it.value().value(levels.at(i), 0);
            total += count;
            table.setItem(row, i + 2, new QTableWidgetItem(QString::number(count)));
        }
        table.setItem(row, 1, new QTableWidgetItem(QString::number(total)));
    }
    QHeaderView *header = table.horizontalHeader();
    header->setSectionResizeMode(QHeaderView::Stretch);
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table.setSelectionBehavior(QAbstractItemView::SelectRows);
    table.setSelectionMode(QAbstractItemView::SingleSelection);
    QPushButton exportButton("Сохранить HTML-отчёт…", &dialog);
    layout.addWidget(&exportButton);
    exportButton.setEnabled(false);
    connect(&table, &QTableWidget::itemSelectionChanged, &dialog, [&] {
        exportButton.setEnabled(!table.selectedItems().isEmpty());
    });
    connect(&exportButton, &QPushButton::clicked, &dialog, [&] {
        const auto selected = table.selectionModel()->selectedRows();
        if (selected.isEmpty())
            return;
        const QString container = table.item(selected.first().row(), 0)->text();
        QFileDialog chooser(&dialog, "Сохранить отчёт по контейнеру");
        chooser.setAcceptMode(QFileDialog::AcceptSave);
        chooser.setNameFilter("HTML (*.html)");
        chooser.setDefaultSuffix("html");
        chooser.selectFile("SECC-report.html");
        if (chooser.exec() != QDialog::Accepted)
            return;
        const QString path = chooser.selectedFiles().first();
        const QString error = saveContainerReport(container, path);
        if (!error.isEmpty())
            QMessageBox::warning(&dialog, "Отчёт", error);
        else
            QMessageBox::information(&dialog, "Отчёт", "HTML-отчёт сохранён.");
    });
    dialog.resize(720, 320);
    dialog.exec();
}
