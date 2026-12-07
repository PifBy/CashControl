#include "transaction.h"

#include <cmath>

QDateTime Transaction::parseDateString(const QString& text)
{
    static const QString formats[] = {
        QStringLiteral("dd.MM.yyyy HH:mm:ss"),
        QStringLiteral("dd.MM.yyyy HH:mm"),
        QStringLiteral("dd.MM.yyyy")
    };

    for (const QString& format : formats) {
        const QDateTime dt = QDateTime::fromString(text, format);
        if (dt.isValid()) return dt;
    }

    return QDateTime();
}

void Transaction::updateParsedDate()
{
    parsedDate = parseDateString(date);
}

Transaction::Transaction() {
    amount = 0.00;
    category = "";
    date = "";
    description = "";
}

Transaction::Transaction(double amount, const QString& category, const QString& date, const QString& description)
    : amount(amount), category(category), date(date), description(description)
{
    updateParsedDate();
}


Transaction::~Transaction() {}

double Transaction::getAmount() const {
    return amount;
}

QString Transaction::getCategory() const {
    return category;
}

QString Transaction::getDate() const {
    return date;
}

const QDateTime& Transaction::getDateTime() const {
    return parsedDate;
}

QString Transaction::getDescription() const {
    return description;
}


void Transaction::setAmount(double amount) {
    this -> amount = amount;
}

void Transaction::setCategory(const QString& category) {
    this -> category = category;
}

void Transaction::setDate(const QString& date) {
    this -> date = date;
    updateParsedDate();
}

void Transaction::setDescription(const QString& description) {
    this -> description = description;
}


QString Transaction::getPlace() const { return place; }
void Transaction::setPlace(const QString& value) { place = value; }

QString Transaction::getCurrency() const { return currency; }
double Transaction::getOriginalAmount() const { return originalAmount; }
double Transaction::getRate() const { return rate; }
bool Transaction::isForeign() const { return currency != QLatin1String("UAH") && originalAmount > 0.0; }

void Transaction::setForeign(const QString& newCurrency, double newOriginalAmount, double newRate)
{
    if (newCurrency.isEmpty() || newCurrency == QLatin1String("UAH") || newOriginalAmount <= 0.0 || newRate <= 0.0) {
        currency = QStringLiteral("UAH");
        originalAmount = 0.0;
        rate = 1.0;
        return;
    }

    currency = newCurrency;
    originalAmount = newOriginalAmount;
    rate = newRate;
}

bool Transaction::operator<(const Transaction& other) const {
    return amount < other.amount;
}

bool Transaction::operator==(const Transaction& other) const {
    return getType() == other.getType()
        && std::fabs(amount - other.amount) < 1e-6
        && category == other.category
        && date == other.date
        && description == other.description
        && place == other.place
        && currency == other.currency;
}