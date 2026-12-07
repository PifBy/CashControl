#ifndef RECURRINGDIALOG_H
#define RECURRINGDIALOG_H

#include <QDialog>

#include "recurring.h"

class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QLineEdit;
class QPushButton;
class QSpinBox;

// Діалог створення / редагування регулярного платежу (інтерфейс будується в коді)
class RecurringDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RecurringDialog(QWidget* parent = nullptr);

    void setRule(const RecurringRule& rule);
    RecurringRule rule() const;

private:
    QComboBox* m_type;
    QDoubleSpinBox* m_amount;
    QLineEdit* m_category;
    QLineEdit* m_description;
    QSpinBox* m_day;
    QDateEdit* m_start;
    QPushButton* m_save;
    QString m_lastGenerated;
};

#endif // RECURRINGDIALOG_H
