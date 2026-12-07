#ifndef TRANSACTION_H
#define TRANSACTION_H

#include <QDateTime>
#include <QString>

class Transaction
{
private:
    double amount;
    QString category;
    QString date;
    QDateTime parsedDate;     // розпарсена дата, щоб не парсити рядок щоразу
    QString description;
    QString place;            // місце або магазин оплати
    QString currency = "UAH"; // валюта оригіналу (сума amount завжди в гривнях)
    double originalAmount = 0.0;
    double rate = 1.0;        // курс: гривень за одиницю валюти

    void updateParsedDate();

public:
    Transaction();

    Transaction(double amount, const QString& category, const QString& date, const QString& description);

    virtual ~Transaction();

    static QDateTime parseDateString(const QString& text);

    double getAmount() const;
    QString getCategory() const;
    QString getDate() const;
    const QDateTime& getDateTime() const;
    QString getDescription() const;

    void setAmount(double amount);
    void setCategory(const QString& category);
    void setDate(const QString& date);
    void setDescription(const QString& description);

    QString getPlace() const;
    void setPlace(const QString& place);

    // Операція в іноземній валюті: amount (грн) уже перераховано за курсом
    QString getCurrency() const;
    double getOriginalAmount() const;
    double getRate() const;
    bool isForeign() const;
    void setForeign(const QString& currency, double originalAmount, double rate);

    virtual QString getType() const = 0;
    virtual double signedAmount() const = 0; // зі знаком: + для доходу, - для витрати

    bool operator<(const Transaction& other) const;
    bool operator==(const Transaction& other) const;

};

#endif
