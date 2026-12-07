#ifndef MONOBANKDIALOG_H
#define MONOBANKDIALOG_H

#include <QDateTime>
#include <QDialog>

#include "monobank.h"

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

// Вибір картки та періоду й завантаження виписки з monobank
class MonobankImportDialog : public QDialog
{
    Q_OBJECT

public:
    MonobankImportDialog(const QString& token, QWidget* parent = nullptr);

    QVector<ImportedRow> rows() const { return m_rows; }
    int skippedHold() const { return m_skippedHold; }
    QString accountTitle() const { return m_accountTitle; }

private:
    QString m_token;
    MonobankClient* m_client;
    MonoClientInfo m_info;
    QVector<int> m_accountIndexes;   // індекси UAH-рахунків у m_info.accounts

    QLabel* m_status;
    QComboBox* m_account;
    QComboBox* m_period;
    QLabel* m_estimate;
    QProgressBar* m_bar;
    QPushButton* m_start;
    QPushButton* m_cancel;

    QVector<ImportedRow> m_rows;
    int m_skippedHold = 0;
    QString m_accountTitle;

    QDate m_customFrom;
    QDate m_customTo;

    void fillAccounts();
    void updateEstimate();
    void periodRange(QDateTime* from, QDateTime* to) const;
    void startImport();
    void setBusy(bool busy);
};

#endif // MONOBANKDIALOG_H
