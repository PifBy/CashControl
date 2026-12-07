#ifndef RECURRING_H
#define RECURRING_H

#include <QDate>
#include <QString>
#include <QVector>

class TransactionManager;

// Регулярний платіж: щомісяця в певний день створює операцію автоматично
struct RecurringRule
{
    bool income = false;
    double amount = 0.0;
    QString category;
    QString description;
    int day = 1;                 // 1..31 (у коротких місяцях береться останній день)
    QDate start;                 // з якої дати діє правило
    QString lastGenerated;       // "yyyy-MM" - останній оброблений місяць
};

namespace Recurring {

QString filePathForUser(int userId);

QVector<RecurringRule> load(const QString& path);
bool save(const QString& path, const QVector<RecurringRule>& rules, QString* error = nullptr);

// Дата платежу в заданому місяці (з урахуванням довжини місяця)
QDate occurrence(const RecurringRule& rule, int year, int month);

// Додає в manager усі платежі, строк яких настав. Повертає кількість нових операцій.
int generateDue(QVector<RecurringRule>& rules, TransactionManager& manager, const QDateTime& now);

} // namespace Recurring

#endif // RECURRING_H
