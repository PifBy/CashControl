#include "expense.h"

Expense::Expense() : Transaction() {}

Expense::Expense(double amount, const QString& category, const QString& date, const QString& description)
    : Transaction(amount, category, date, description) {}

QString Expense::getType() const {
    return "Expense";
}

double Expense::signedAmount() const {
    return -getAmount();
}