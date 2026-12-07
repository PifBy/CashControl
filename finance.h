#ifndef FINANCE_H
#define FINANCE_H

#include <QDate>
#include <QDateTime>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

#include "transactionmanager.h"

// Спільні розрахунки для вікна програми та PDF-звіту
namespace Finance {

bool isIncome(const Transaction& t);

// Створює Income або Expense з усіма полями (місце, валюта)
std::unique_ptr<Transaction> makeTransaction(bool income, double amount, const QString& category,
                                             const QString& date, const QString& description,
                                             const QString& place = QString(),
                                             const QString& currency = QStringLiteral("UAH"),
                                             double originalAmount = 0.0, double rate = 1.0);
QString formatMoney(double value);
QDateTime parseDate(const QString& text);
QString monthName(int month);          // "Листопад"
QString monthNameShort(int month);     // "Лис"

// Діапазон дат (включно). Невалідна межа означає "без обмеження".
struct Range
{
    QDate from;
    QDate to;

    bool contains(const QDate& d) const
    {
        if (!d.isValid()) return !from.isValid() && !to.isValid();
        return (!from.isValid() || d >= from) && (!to.isValid() || d <= to);
    }
    bool isAll() const { return !from.isValid() && !to.isValid(); }
};

Range monthRange(int year, int month);

struct Totals
{
    double income = 0.0;
    double expense = 0.0;
    int count = 0;
    double balance() const { return income - expense; }
};

Totals totals(const TransactionManager& manager, const Range& range);

QVector<QPair<QString, double>> categoryTotals(const TransactionManager& manager, bool income, const Range& range);

struct CategoryStat
{
    QString name;
    double sum = 0.0;
    int count = 0;
    double average() const { return count > 0 ? sum / count : 0.0; }
};

QVector<CategoryStat> expenseStats(const TransactionManager& manager, const Range& range);

struct TopItem
{
    QDateTime date;
    QString category;
    QString description;
    QString place;
    double amount = 0.0;
};

QVector<TopItem> topExpenses(const TransactionManager& manager, const Range& range, int count);

// Місячні суми: `months` місяців, останній - місяць endMonth
void monthlySeries(const TransactionManager& manager, const QDate& endMonth, int months,
                   QStringList& labels, QVector<double>& income, QVector<double>& expense);

// Порівняння категорій двох періодів
struct CategoryChange
{
    QString name;
    double current = 0.0;
    double previous = 0.0;
    double delta() const { return current - previous; }
};

QVector<CategoryChange> categoryChanges(const TransactionManager& manager, const Range& current, const Range& previous);

// "на 12% більше" / "на 5% менше" / "без змін" / "нова категорія"
QString changeText(double current, double previous);

} // namespace Finance

#endif // FINANCE_H
