#include "finance.h"

#include "expense.h"
#include "income.h"

#include <QLocale>
#include <QMap>

#include <algorithm>
#include <cmath>

namespace Finance {

bool isIncome(const Transaction& t)
{
    return t.getType() == QLatin1String("Income");
}

std::unique_ptr<Transaction> makeTransaction(bool income, double amount, const QString& category,
                                             const QString& date, const QString& description,
                                             const QString& place, const QString& currency,
                                             double originalAmount, double rate)
{
    std::unique_ptr<Transaction> t;
    if (income) t = std::make_unique<Income>(amount, category, date, description);
    else        t = std::make_unique<Expense>(amount, category, date, description);

    t->setPlace(place);
    t->setForeign(currency, originalAmount, rate);
    return t;
}

QString formatMoney(double value)
{
    // 1 234 567.89 грн (нерозривні пробіли, щоб число не переносилося)
    static const QLocale enLocale(QLocale::English);
    QString text = enLocale.toString(std::fabs(value), 'f', 2);
    text.replace(',', QChar(0x00A0));

    const QString sign = value < -0.005 ? QStringLiteral("−") : QString();
    return sign + text + QStringLiteral(" грн");
}

QDateTime parseDate(const QString& text)
{
    return Transaction::parseDateString(text);
}

QString monthName(int month)
{
    static const char* names[] = {"Січень", "Лютий", "Березень", "Квітень", "Травень", "Червень",
                                  "Липень", "Серпень", "Вересень", "Жовтень", "Листопад", "Грудень"};
    return QString::fromUtf8(names[qBound(1, month, 12) - 1]);
}

QString monthNameShort(int month)
{
    static const char* names[] = {"Січ", "Лют", "Бер", "Кві", "Тра", "Чер",
                                  "Лип", "Сер", "Вер", "Жов", "Лис", "Гру"};
    return QString::fromUtf8(names[qBound(1, month, 12) - 1]);
}

Range monthRange(int year, int month)
{
    const QDate first(year, month, 1);
    return {first, first.addMonths(1).addDays(-1)};
}

Totals totals(const TransactionManager& manager, const Range& range)
{
    Totals result;

    for (const auto& t : manager.getTransactions()) {
        if (!range.contains(t->getDateTime().date())) continue;

        (isIncome(*t) ? result.income : result.expense) += t->getAmount();
        ++result.count;
    }

    return result;
}

QVector<QPair<QString, double>> categoryTotals(const TransactionManager& manager, bool income, const Range& range)
{
    QMap<QString, double> sums;

    for (const auto& t : manager.getTransactions()) {
        if (isIncome(*t) != income) continue;
        if (!range.contains(t->getDateTime().date())) continue;

        QString category = t->getCategory().trimmed();
        if (category.isEmpty()) category = QStringLiteral("Без категорії");

        sums[category] += t->getAmount();
    }

    QVector<QPair<QString, double>> result;
    for (auto it = sums.cbegin(); it != sums.cend(); ++it) result.append({it.key(), it.value()});

    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    return result;
}

QVector<CategoryStat> expenseStats(const TransactionManager& manager, const Range& range)
{
    QMap<QString, CategoryStat> stats;

    for (const auto& t : manager.getTransactions()) {
        if (isIncome(*t)) continue;
        if (!range.contains(t->getDateTime().date())) continue;

        QString category = t->getCategory().trimmed();
        if (category.isEmpty()) category = QStringLiteral("Без категорії");

        CategoryStat& s = stats[category];
        s.name = category;
        s.sum += t->getAmount();
        ++s.count;
    }

    QVector<CategoryStat> result = stats.values().toVector();
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.sum > b.sum; });
    return result;
}

QVector<TopItem> topExpenses(const TransactionManager& manager, const Range& range, int count)
{
    QVector<TopItem> items;

    for (const auto& t : manager.getTransactions()) {
        if (isIncome(*t)) continue;

        const QDateTime& dt = t->getDateTime();
        if (!range.contains(dt.date())) continue;

        items.append({dt, t->getCategory(), t->getDescription(), t->getPlace(), t->getAmount()});
    }

    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.amount > b.amount; });
    if (items.size() > count) items.resize(count);
    return items;
}

void monthlySeries(const TransactionManager& manager, const QDate& endMonth, int months,
                   QStringList& labels, QVector<double>& income, QVector<double>& expense)
{
    const QDate start = QDate(endMonth.year(), endMonth.month(), 1).addMonths(-(months - 1));

    labels.clear();
    income = QVector<double>(months, 0.0);
    expense = QVector<double>(months, 0.0);

    for (int i = 0; i < months; ++i) labels << monthNameShort(start.addMonths(i).month());

    for (const auto& t : manager.getTransactions()) {
        const QDateTime& dt = t->getDateTime();
        if (!dt.isValid()) continue;

        const int index = (dt.date().year() - start.year()) * 12 + dt.date().month() - start.month();
        if (index < 0 || index >= months) continue;

        (isIncome(*t) ? income : expense)[index] += t->getAmount();
    }
}

QVector<CategoryChange> categoryChanges(const TransactionManager& manager, const Range& current, const Range& previous)
{
    QMap<QString, CategoryChange> map;

    for (const auto& item : categoryTotals(manager, false, current)) {
        map[item.first].name = item.first;
        map[item.first].current = item.second;
    }
    for (const auto& item : categoryTotals(manager, false, previous)) {
        map[item.first].name = item.first;
        map[item.first].previous = item.second;
    }

    QVector<CategoryChange> result = map.values().toVector();
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return std::fabs(a.delta()) > std::fabs(b.delta());
    });
    return result;
}

QString changeText(double current, double previous)
{
    if (previous <= 0.005) return current > 0.005 ? QStringLiteral("нова стаття витрат") : QStringLiteral("без змін");

    const double percent = (current - previous) / previous * 100.0;
    if (std::fabs(percent) < 0.5) return QStringLiteral("без змін");

    return QStringLiteral("на %1% %2").arg(QString::number(std::fabs(percent), 'f', 0),
                                           percent > 0 ? QStringLiteral("більше") : QStringLiteral("менше"));
}

} // namespace Finance
