#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTableWidget>
#include "analysis/DockerEventAnalyzer.h"

QT_BEGIN_NAMESPACE

namespace Ui {
class MainWindow;
}

QT_END_NAMESPACE

class SuspiciousJournalDialog;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();
    bool loadHistory();
private slots:
    void on_suspiciousButton_clicked();

private:
    Ui::MainWindow *ui;
    SuspiciousJournalDialog *susJourn;
    bool saveEvent(const QString &timeText, const QString &container, const QString &msgText, const QString &lvlText);
    DockerEventAnalyzer analyzer;
    void showContainerStats();
    void deleteSelectedEvent();
    void editSelectedEvent();

    int sortColumn = -1;
    Qt::SortOrder sortOrder = Qt::AscendingOrder;
    void applyJournalSort();

    bool matchesSearch(const QString &container, const QString &time, const QString &message, const QString &level) const;
    bool historyReadable = false;
    void showOperationCancelled();
};

#endif
