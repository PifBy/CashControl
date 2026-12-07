#include "nbu.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QUrl>
#include <QUrlQuery>

namespace {

QString cacheKey(const QString& currency, const QDate& date)
{
    return QStringLiteral("nbu/%1/%2").arg(currency, date.toString("yyyyMMdd"));
}

} // namespace

NbuRates::NbuRates(QObject* parent) : QObject(parent) {}

QStringList NbuRates::currencies()
{
    return {QStringLiteral("UAH"), QStringLiteral("USD"), QStringLiteral("EUR"),
            QStringLiteral("PLN"), QStringLiteral("GBP")};
}

QString NbuRates::baseUrl()
{
    const QByteArray override = qgetenv("CASHCONTROL_NBU_URL");
    if (!override.isEmpty()) return QString::fromUtf8(override);

    return QStringLiteral("https://bank.gov.ua/NBUStatService/v1/statdirectory/exchange");
}

bool NbuRates::parseRate(const QByteArray& json, double* rate, QString* error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);

    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        if (error) *error = QStringLiteral("Некоректна відповідь сервера НБУ");
        return false;
    }

    const QJsonArray array = doc.array();
    if (array.isEmpty()) {
        if (error) error->clear(); // порожньо: на цю дату курсу немає
        return false;
    }

    const double value = array.at(0).toObject().value("rate").toDouble();
    if (value <= 0.0) {
        if (error) *error = QStringLiteral("У відповіді НБУ немає курсу");
        return false;
    }

    if (rate) *rate = value;
    return true;
}

void NbuRates::request(const QString& currency, const QDate& date)
{
    const QString code = currency.toUpper();
    const QDate requested = date.isValid() ? qMin(date, QDate::currentDate()) : QDate::currentDate();

    if (code == QLatin1String("UAH")) {
        emit rateReady(code, date, 1.0);
        return;
    }

    QSettings settings("CashControl", "CashControl");
    const double cached = settings.value(cacheKey(code, requested)).toDouble();
    if (cached > 0.0) {
        emit rateReady(code, date, cached);
        return;
    }

    fetch(code, date, requested, 0, ++m_serial);
}

void NbuRates::fetch(const QString& currency, const QDate& original, const QDate& day, int attempt, int serial)
{
    QUrl url(baseUrl());
    QUrlQuery query;
    query.addQueryItem("valcode", currency);
    query.addQueryItem("date", day.toString("yyyyMMdd"));
    query.addQueryItem("json", QString());
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setTransferTimeout(10000);

    QNetworkReply* reply = m_network.get(request);

    connect(reply, &QNetworkReply::finished, this, [=]() {
        reply->deleteLater();

        if (serial != m_serial) return; // з'явився новіший запит

        if (reply->error() != QNetworkReply::NoError) {
            emit failed(currency, original, QStringLiteral("Не вдалося отримати курс НБУ (%1)").arg(reply->errorString()));
            return;
        }

        double rate = 0.0;
        QString error;
        if (parseRate(reply->readAll(), &rate, &error)) {
            QSettings settings("CashControl", "CashControl");
            const QDate requested = original.isValid() ? qMin(original, QDate::currentDate()) : QDate::currentDate();
            settings.setValue(cacheKey(currency, requested), rate);

            emit rateReady(currency, original, rate);
            return;
        }

        if (!error.isEmpty()) {
            emit failed(currency, original, error);
            return;
        }

        // Вихідні й свята: беремо останній відомий курс
        if (attempt < 7) {
            fetch(currency, original, day.addDays(-1), attempt + 1, serial);
        } else {
            emit failed(currency, original, QStringLiteral("НБУ не має курсу на цю дату"));
        }
    });
}
