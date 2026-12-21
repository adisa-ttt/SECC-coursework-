#include "mainwindow.h"
#include "storage/JournalDirectory.h"
#include <QFileDialog>
#include "ui_mainwindow.h"
#include "collector/DockerEventCollector.h"
#include "collector/LogCollector.h"
#include "analysis/ServiceParser.h"
#include "suspiciousjournaldialog.h"
#include "auth/JournalLogin.h"
#include <QMenu>
#include <QSignalBlocker>
#include <QMessageBox>
#include <QLabel>
#include <QApplication>
#include <QFile>
#include <QTimer>
#include <QUuid>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);
    ui->tableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    QHeaderView *header = ui->tableWidget->horizontalHeader();
    header->setSectionResizeMode(2, QHeaderView::Stretch);

    ui->tableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->optionsButton->setMenu(ui->menu);
    ui->menubar->hide();

    ui->tableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->tableWidget->setSelectionMode(QAbstractItemView::SingleSelection);

    connect(ui->actionEditLevel, &QAction::triggered, this, &MainWindow::editSelectedEvent);
    connect(ui->actionDeleteEvent, &QAction::triggered, this, &MainWindow::deleteSelectedEvent);
    connect(ui->actionNewestFirst, &QAction::triggered, this, [this] {
        sortColumn = 0;
        sortOrder = Qt::DescendingOrder;
        applyJournalSort();
    });
    connect(ui->actionOldestFirst, &QAction::triggered, this, [this] {
        sortColumn = 0;
        sortOrder = Qt::AscendingOrder;
        applyJournalSort();
    });

    ui->searchEdit->setClearButtonEnabled(true);
    auto runSearch = [this]() {
        loadHistory();
    };
    connect(ui->searchEdit, &QLineEdit::textChanged, this, runSearch);

    connect(ui->messageSearch, &QLineEdit::textChanged, this, runSearch);
    connect(ui->timeSearch, &QLineEdit::textChanged, this, runSearch);
    connect(ui->levelFilter, &QComboBox::currentTextChanged, this, runSearch);
    connect(ui->containerFilter, &QComboBox::currentTextChanged, this, runSearch);

    connect(ui->actionContainerStats, &QAction::triggered, this, &MainWindow::showContainerStats);
    connect(ui->actionResetFilters, &QAction::triggered, this, [this] {
        const QSignalBlocker blockName(ui->searchEdit);
        const QSignalBlocker blockMessage(ui->messageSearch);
        const QSignalBlocker blockTime(ui->timeSearch);
        const QSignalBlocker blockContainer(ui->containerFilter);
        const QSignalBlocker blockLevel(ui->levelFilter);
        ui->searchEdit->clear();
        ui->messageSearch->clear();
        ui->timeSearch->clear();
        ui->containerFilter->setCurrentIndex(0);
        ui->levelFilter->setCurrentIndex(0);
        loadHistory();
    });
    connect(ui->actionBackupJournal, &QAction::triggered, this, [this] {
        if (!credentialsFileValid()) {
            QMessageBox::warning(this, "Резервная копия", "Не удалось прочитать файл пароля. Копия не создана.");
            return;
        }
        const QString parentPath = QFileDialog::getExistingDirectory(this, "Где сохранить резервную копию?");
        if (parentPath.isEmpty()) return;
        QString savedPath;
        const QString error = backupJournal(parentPath, savedPath);
        if (error.isEmpty()) {
            QMessageBox::information(this, "Резервная копия", "Комплект сохранён в " + savedPath.toHtmlEscaped());
        } else {
            QMessageBox::warning(this, "Резервная копия", error);
        }
    });
    connect(ui->actionChangePassword, &QAction::triggered, this, [this] {
        if (changeJournalPassword())
            ui->statusbar->showMessage("Пароль изменён. Создайте свежую резервную копию через «Действия».", 10000);
    });

    connect(ui->actionExit, &QAction::triggered, this, &QWidget::close);
    susJourn = new SuspiciousJournalDialog(this);

    loadHistory();
    auto *refreshTimer = new QTimer(this);

    connect(refreshTimer, &QTimer::timeout, this, [this, lastHash = QByteArray{}]() mutable {
        //пока пользователь подтверждает удаление или меняет уровень,строки таблицы остаются на своих местах
        if (QApplication::activeModalWidget()){
            return;
        }
        QFile hashFile("events.bin.sha256");
        QByteArray currentHash;
        if (hashFile.exists()) {
            if (!hashFile.open(QIODevice::ReadOnly)) {
                return;
            }
            currentHash = hashFile.read(65);
        }

        if (currentHash == lastHash) {
            return;
        }
        // запоминаем выбранную запись, после обновления её строка может оказаться в другом месте
        QUuid selectedId;
        const auto rows = ui->tableWidget->selectionModel()->selectedRows();
        if (!rows.isEmpty()) {
            auto *item = ui->tableWidget->item(rows.first().row(), 0);
            if (item) {
                selectedId = item->data(Qt::UserRole).toUuid();
            }
        }
        if (!loadHistory()) {
            return;
        }
        lastHash = currentHash;

        if (!selectedId.isNull()) {
            for (int row = 0; row < ui->tableWidget->rowCount(); ++row) {
                auto *item = ui->tableWidget->item(row, 0);
                if (item && item->data(Qt::UserRole).toUuid() == selectedId) {
                    ui->tableWidget->selectRow(row);
                    break;
                }
            }
        }
    });

    refreshTimer->start(2000);
}

MainWindow::~MainWindow() {
    delete ui;
}

void MainWindow::on_suspiciousButton_clicked() {
    susJourn->openJournal();
    susJourn->show();
    susJourn->raise();
}
