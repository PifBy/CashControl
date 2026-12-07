#include "monobank.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace {

constexpr qint64 kChunkSeconds = 31LL * 24 * 3600 + 3540;   // ліміт API: 31 доба + 1 година (2 682 000 с)
constexpr int kMaxItems = 500;

} // namespace

namespace Monobank {

QString baseUrl()
{
    const QByteArray override = qgetenv("CASHCONTROL_MONO_URL");
    return override.isEmpty() ? QStringLiteral("https://api.monobank.ua") : QString::fromUtf8(override);
}

int requestGapMs()
{
    bool ok = false;
    const int value = qEnvironmentVariableIntValue("CASHCONTROL_MONO_GAP_MS", &ok);
    return ok && value >= 0 ? value : 61000; // ліміт - 1 запит на 60 секунд
}

QString currencyIso(int code)
{
    switch (code) {
    case 980: return QStringLiteral("UAH");
    case 840: return QStringLiteral("USD");
    case 978: return QStringLiteral("EUR");
    case 985: return QStringLiteral("PLN");
    case 826: return QStringLiteral("GBP");
    default:  return QString();
    }
}

bool parseClientInfo(const QByteArray& json, MonoClientInfo* info, QString* error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);

    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Некоректна відповідь monobank");
        return false;
    }

    const QJsonObject root = doc.object();
    info->name = root.value("name").toString();
    info->accounts.clear();

    for (const QJsonValue& value : root.value("accounts").toArray()) {
        const QJsonObject o = value.toObject();

        MonoAccount account;
        account.id = o.value("id").toString();
        account.type = o.value("type").toString();
        account.currencyCode = o.value("currencyCode").toInt(980);
        account.iban = o.value("iban").toString();
        account.balance = o.value("balance").toDouble() / 100.0;

        const QJsonArray pans = o.value("maskedPan").toArray();
        if (!pans.isEmpty()) account.maskedPan = pans.at(0).toString();

        if (!account.id.isEmpty()) info->accounts.append(account);
    }

    return true;
}

bool parseStatement(const QByteArray& json, int accountCurrency, StatementPage* page, QString* error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);

    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        if (error) *error = QStringLiteral("Некоректна відповідь monobank");
        return false;
    }

    const QJsonArray items = doc.array();
    page->itemCount = items.size();
    page->oldestTime = 0;

    for (const QJsonValue& value : items) {
        const QJsonObject o = value.toObject();

        const qint64 time = qint64(o.value("time").toDouble());
        if (time > 0 && (page->oldestTime == 0 || time < page->oldestTime)) page->oldestTime = time;

        if (o.value("hold").toBool()) { // ще не проведена - сума може змінитися
            ++page->skippedHold;
            continue;
        }

        const double amountKop = o.value("amount").toDouble();
        if (std::fabs(amountKop) < 0.5 || time <= 0) continue;

        ImportedRow row;
        row.income = amountKop > 0;
        row.amount = std::fabs(amountKop) / 100.0;
        row.date = QDateTime::fromSecsSinceEpoch(time);
        row.place = o.value("description").toString().trimmed();
        row.description = o.value("comment").toString().trimmed();
        row.externalId = o.value("id").toString();

        int mcc = o.value("mcc").toInt();
        if (mcc <= 0) mcc = o.value("originalMcc").toInt();
        row.category = mcc > 0 ? TransactionImporter::categoryForMcc(mcc)
                               : (row.income ? QStringLiteral("Надходження") : QStringLiteral("Інше"));

        // Операція в іноземній валюті: оригінальна сума й ефективний курс
        const int opCode = o.value("currencyCode").toInt();
        const double opAmount = std::fabs(o.value("operationAmount").toDouble()) / 100.0;
        if (accountCurrency == 980 && opCode > 0 && opCode != accountCurrency && opAmount > 0.0) {
            const QString iso = currencyIso(opCode);
            if (!iso.isEmpty()) {
                row.currency = iso;
                row.originalAmount = opAmount;
                row.rate = row.amount / opAmount;
            }
        }

        page->rows.append(row);
    }

    return true;
}

int requestsForPeriod(const QDateTime& from, const QDateTime& to)
{
    const qint64 span = std::max<qint64>(1, to.toSecsSinceEpoch() - from.toSecsSinceEpoch());
    return int((span + kChunkSeconds - 1) / kChunkSeconds);
}

} // namespace Monobank

QString MonoAccount::title() const
{
    static const QHash<QString, QString> names = {
        {"black", "Чорна картка"}, {"white", "Біла картка"}, {"platinum", "Platinum"}, {"iron", "Iron"},
        {"fop", "Рахунок ФОП"}, {"yellow", "Дитяча картка"}, {"eAid", "єПідтримка"},
    };

    QString text = names.value(type, QStringLiteral("Рахунок"));

    if (!maskedPan.isEmpty()) {
        text += maskedPan.size() >= 8
                    ? QStringLiteral(" · %1 **** %2").arg(maskedPan.left(4), maskedPan.right(4))
                    : QStringLiteral(" · ") + maskedPan;
    } else if (iban.size() >= 4) {
        text += QStringLiteral(" · …") + iban.right(4);
    }

    text += QStringLiteral(" · %1 %2").arg(QString::number(balance, 'f', 2), Monobank::currencyIso(currencyCode));
    return text;
}

// ------------------------------------------------------------------ Клієнт

MonobankClient::MonobankClient(QObject* parent) : QObject(parent)
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        if (--m_secondsLeft > 0) {
            emit waiting(m_secondsLeft);
            return;
        }
        m_timer.stop();
        sendCurrent();
    });
}

QNetworkReply* MonobankClient::get(const QString& path)
{
    QNetworkRequest request{QUrl(Monobank::baseUrl() + path)};
    request.setRawHeader("X-Token", m_token.toUtf8());
    request.setTransferTimeout(30000);
    return m_network.get(request);
}

QString MonobankClient::errorFromReply(QNetworkReply* reply, const QByteArray& body, int* httpStatus)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (httpStatus) *httpStatus = status;

    const QString description = QJsonDocument::fromJson(body).object().value("errorDescription").toString();

    if (status == 403) return QStringLiteral("monobank не прийняв ключ (403). Перевірте X-Token у налаштуваннях.");
    if (status == 429) return QStringLiteral("Перевищено ліміт запитів monobank (1 запит на хвилину).");
    if (status > 0) return QStringLiteral("monobank відповів помилкою %1%2")
                               .arg(status).arg(description.isEmpty() ? QString() : QStringLiteral(": ") + description);

    return QStringLiteral("Не вдалося з'єднатися з monobank: %1").arg(reply->errorString());
}

void MonobankClient::loadClientInfo(const QString& token)
{
    m_token = token.trimmed();

    QNetworkReply* reply = get(QStringLiteral("/personal/client-info"));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();

        if (reply->error() != QNetworkReply::NoError) {
            emit clientInfoFailed(errorFromReply(reply, body, nullptr));
            return;
        }

        MonoClientInfo info;
        QString error;
        if (!Monobank::parseClientInfo(body, &info, &error)) {
            emit clientInfoFailed(error);
            return;
        }

        emit clientInfoReady(info);
    });
}

void MonobankClient::startImport(const QString& token, const MonoAccount& account,
                                 const QDateTime& from, const QDateTime& to)
{
    if (m_busy) return;

    m_token = token.trimmed();
    m_account = account;
    m_rows.clear();
    m_seenIds.clear();
    m_chunks.clear();
    m_skippedHold = 0;
    m_done = 0;
    m_retries = 0;
    m_cancelled = false;
    m_first = true;
    m_busy = true;

    // Від нових періодів до старих
    const qint64 start = from.toSecsSinceEpoch();
    qint64 end = to.toSecsSinceEpoch();
    while (end > start) {
        const qint64 chunkStart = std::max(start, end - kChunkSeconds);
        m_chunks.enqueue({chunkStart, end});
        end = chunkStart;
    }

    m_total = m_chunks.size();
    if (m_chunks.isEmpty()) {
        finish(QString());
        return;
    }

    scheduleNext();
}

void MonobankClient::cancel()
{
    if (!m_busy) return;

    m_cancelled = true;
    m_timer.stop();

    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }

    finish(QStringLiteral("Імпорт скасовано"));
}

void MonobankClient::scheduleNext()
{
    if (m_chunks.isEmpty()) {
        finish(QString());
        return;
    }

    m_current = m_chunks.dequeue();
    emit progress(m_done + 1, m_total);

    // Перший запит - одразу, далі чекаємо ліміт сервісу
    const int gap = Monobank::requestGapMs();
    if (m_first || gap <= 0) {
        m_first = false;
        sendCurrent();
        return;
    }

    m_secondsLeft = std::max(1, (gap + 999) / 1000);
    emit waiting(m_secondsLeft);
    m_timer.start();
}

void MonobankClient::sendCurrent()
{
    if (m_cancelled) return;

    const QString path = QStringLiteral("/personal/statement/%1/%2/%3")
                             .arg(m_account.id).arg(m_current.from).arg(m_current.to);

    QNetworkReply* reply = get(path);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_reply = nullptr;
        if (m_cancelled) return;

        const QByteArray body = reply->readAll();

        if (reply->error() != QNetworkReply::NoError) {
            int status = 0;
            const QString message = errorFromReply(reply, body, &status);

            // 429: просто чекаємо ще хвилину й повторюємо (до 3 разів)
            if (status == 429 && m_retries < 3) {
                ++m_retries;
                m_chunks.prepend(m_current);
                m_first = false;
                scheduleNext();
                return;
            }

            finish(message);
            return;
        }

        Monobank::StatementPage page;
        QString error;
        if (!Monobank::parseStatement(body, m_account.currencyCode, &page, &error)) {
            finish(error);
            return;
        }

        m_retries = 0;
        m_skippedHold += page.skippedHold;

        for (const ImportedRow& row : page.rows) {
            if (!row.externalId.isEmpty() && m_seenIds.contains(row.externalId)) continue;
            m_seenIds.insert(row.externalId);
            m_rows.append(row);
        }

        // Відповідь обмежена 500 операціями: решту періоду запитуємо окремо
        if (page.itemCount >= kMaxItems && page.oldestTime > m_current.from && page.oldestTime < m_current.to) {
            m_chunks.prepend({m_current.from, page.oldestTime});
            ++m_total;
        }

        ++m_done;
        scheduleNext();
    });
}

void MonobankClient::finish(const QString& error)
{
    m_timer.stop();
    m_busy = false;

    const QVector<ImportedRow> rows = m_rows;
    const int skipped = m_skippedHold;

    emit importFinished(error.isEmpty() ? rows : QVector<ImportedRow>(), skipped, error);
}
