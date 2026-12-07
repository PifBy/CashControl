#include "recurring.h"

#include "expense.h"
#include "filemanager.h"
#include "income.h"
#include "transactionmanager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <memory>

namespace Recurring {

QString filePathForUser(int userId)
{
    const QFileInfo info(FileManager::userTransactionsFilePath(userId));
    return QDir(info.absolutePath()).filePath(QStringLiteral("recurring_%1.json").arg(userId));
}

QVector<RecurringRule> load(const QString& path)
{
    QVector<RecurringRule> rules;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return rules;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    for (const QJsonValue& value : doc.array()) {
        const QJsonObject o = value.toObject();

        RecurringRule r;
        r.income = o.value("income").toBool();
        r.amount = o.value("amount").toDouble();
        r.category = o.value("category").toString();
        r.description = o.value("description").toString();
        r.day = qBound(1, o.value("day").toInt(1), 31);
        r.start = QDate::fromString(o.value("start").toString(), Qt::ISODate);
        r.lastGenerated = o.value("lastGenerated").toString();

        if (r.amount > 0.0 && !r.category.isEmpty() && r.start.isValid()) rules.append(r);
    }

    return rules;
}

bool save(const QString& path, const QVector<RecurringRule>& rules, QString* error)
{
    QJsonArray array;
    for (const RecurringRule& r : rules) {
        QJsonObject o;
        o["income"] = r.income;
        o["amount"] = r.amount;
        o["category"] = r.category;
        o["description"] = r.description;
        o["day"] = r.day;
        o["start"] = r.start.toString(Qt::ISODate);
        o["lastGenerated"] = r.lastGenerated;
        array.append(o);
    }

    QDir().mkpath(QFileInfo(path).absolutePath());

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(QJsonDocument(array).toJson(QJsonDocument::Indented)) < 0 || !file.commit()) {
        if (error) *error = QStringLiteral("Не вдалося зберегти регулярні платежі: ") + file.errorString();
        return false;
    }

    return true;
}

QDate occurrence(const RecurringRule& rule, int year, int month)
{
    const QDate first(year, month, 1);
    return QDate(year, month, qMin(rule.day, first.daysInMonth()));
}

int generateDue(QVector<RecurringRule>& rules, TransactionManager& manager, const QDateTime& now)
{
    int created = 0;

    for (RecurringRule& rule : rules) {
        QDate month(rule.start.year(), rule.start.month(), 1);
        const QDate lastMonth(now.date().year(), now.date().month(), 1);

        for (int guard = 0; month <= lastMonth && guard < 600; month = month.addMonths(1), ++guard) {
            const QString key = month.toString("yyyy-MM");
            if (!rule.lastGenerated.isEmpty() && key <= rule.lastGenerated) continue;

            const QDate day = occurrence(rule, month.year(), month.month());
            if (day < rule.start) { rule.lastGenerated = key; continue; }

            const QDateTime moment(day, QTime(9, 0, 0));
            if (moment > now) break; // ще не настав

            const QString date = moment.toString("dd.MM.yyyy HH:mm:ss");
            const QString description = rule.description.isEmpty()
                                            ? QStringLiteral("Регулярний платіж")
                                            : rule.description + QStringLiteral(" (регулярний)");

            if (rule.income) manager.addTransaction(std::make_unique<Income>(rule.amount, rule.category, date, description));
            else             manager.addTransaction(std::make_unique<Expense>(rule.amount, rule.category, date, description));

            rule.lastGenerated = key;
            ++created;
        }
    }

    return created;
}

} // namespace Recurring
