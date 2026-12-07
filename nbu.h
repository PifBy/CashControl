#ifndef NBU_H
#define NBU_H

#include <QDate>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

// Офіційні курси НБУ (https://bank.gov.ua, відкритий API без ключа).
// Знайдені курси кешуються, тож для минулих дат запит робиться лише один раз.
class NbuRates : public QObject
{
    Q_OBJECT

public:
    explicit NbuRates(QObject* parent = nullptr);

    // Валюти, які пропонує програма
    static QStringList currencies();   // UAH, USD, EUR, PLN, GBP

    // Адреса сервісу (для тестів можна підмінити змінною CASHCONTROL_NBU_URL)
    static QString baseUrl();

    // Асинхронно запитує курс на дату (майбутні дати замінюються на сьогодні).
    // Якщо курс уже є в кеші, rateReady надсилається одразу.
    void request(const QString& currency, const QDate& date);

    // Розбір відповіді НБУ: [{"rate":41.5,"cc":"USD","exchangedate":"17.11.2026",...}]
    static bool parseRate(const QByteArray& json, double* rate, QString* error);

signals:
    void rateReady(const QString& currency, const QDate& date, double rate);
    void failed(const QString& currency, const QDate& date, const QString& message);

private:
    QNetworkAccessManager m_network;

    void fetch(const QString& currency, const QDate& requested, const QDate& day, int attempt, int serial);

    int m_serial = 0;
};

#endif // NBU_H
