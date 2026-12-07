#ifndef PERIODDIALOG_H
#define PERIODDIALOG_H

#include <QDate>
#include <QDialog>

class QDateEdit;

// Вибір власного діапазону дат
class PeriodDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PeriodDialog(const QDate& from, const QDate& to, QWidget* parent = nullptr);

    QDate from() const;
    QDate to() const;

private:
    QDateEdit* m_from;
    QDateEdit* m_to;
};

#endif // PERIODDIALOG_H
