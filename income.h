#ifndef INCOME_H
#define INCOME_H

#include "transaction.h"

class Income : public Transaction
{
public:
    Income();

    Income(double amount, const QString& category, const QString& date, const QString& description);

    QString getType() const override;
    double signedAmount() const override;
};

#endif // INCOME_H
