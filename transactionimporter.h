#ifndef TRANSACTIONIMPORTER_H
#define TRANSACTIONIMPORTER_H

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

// Одна розпізнана операція з файлу
struct ImportedRow
{
    bool income = true;
    double amount = 0.0;      // завжди додатна; напрям задає income
    QDateTime date;
    QString category;
    QString description;
    QString place;                          // місце або магазин
    QString currency = QStringLiteral("UAH"); // валюта оригіналу
    double originalAmount = 0.0;
    double rate = 1.0;
    QString externalId;                     // id операції в банку (для monobank)
};

struct ImportResult
{
    QVector<ImportedRow> rows;
    int skipped = 0;          // рядки з датою, але з некоректною датою/сумою
    QString format;           // "Excel (.xlsx)" або "CSV"
    QString error;            // порожній, якщо все гаразд

    bool ok() const { return error.isEmpty(); }
};

// Імпорт операцій з Excel (.xlsx) і CSV без сторонніх бібліотек.
//
// Колонки шукаються за заголовками (регістр не важливий):
//   дата  - "Дата", "Date", "Дата і час операції" ...   (обов'язково)
//   сума  - "Сума", "Amount", "Сума в валюті картки" ... (обов'язково)
//   тип   - "Тип", "Type"; якщо колонки немає, тип визначається за знаком суми
//   категорія, опис - "Категорія"/"Category", "Опис"/"Деталі"/"Description"
// Рядок із заголовками може бути не першим (наприклад, після назви звіту).
class TransactionImporter
{
public:
    static ImportResult importFile(const QString& path);

    // Для тестів і повторного використання
    static ImportResult importXlsxData(const QByteArray& data);
    static ImportResult importCsvData(const QByteArray& data);

    // Ключ для пошуку дублікатів (точність до хвилини й копійки)
    static QString duplicateKey(bool income, const QDateTime& date, double amount,
                                const QString& category, const QString& description,
                                const QString& place = QString());

    // Категорія за MCC-кодом банку
    static QString categoryForMcc(int mcc);
};

#endif // TRANSACTIONIMPORTER_H
