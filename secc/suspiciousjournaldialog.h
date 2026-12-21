#ifndef SUSPICIOUSJOURNALDIALOG_H
#define SUSPICIOUSJOURNALDIALOG_H

#include <QDialog>

namespace Ui {
class SuspiciousJournalDialog;
}

class SuspiciousJournalDialog : public QDialog {
    Q_OBJECT

public:
    explicit SuspiciousJournalDialog(QWidget *parent = nullptr);
    ~SuspiciousJournalDialog();
    void openJournal();

private slots:
    void on_refreshButton_clicked();

private:
    Ui::SuspiciousJournalDialog *ui;
};

#endif
