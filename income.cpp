#include "income.h"

Income::Income() : Transaction() {}

Income::Income(double amount, const QString& category, const QString& date, const QString& description)
    : Transaction(amount, category, date, description) {}

QString Income::getType() const {
    return "Income";
}

double Income::signedAmount() const {
    return getAmount();
}