#ifndef EXPENSE_H
#define EXPENSE_H

#include "transaction.h"

class Expense : public Transaction
{
public:
    Expense();

    Expense(double amount, const QString& category, const QString& date, const QString& description);

    QString getType() const override;
    double signedAmount() const override;
};

#endif // EXPENSE_H
