#ifndef MONOBANK_H
#define MONOBANK_H

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVector>

#include "transactionimporter.h"

class QNetworkReply;

// Рахунок (картка) з /personal/client-info
struct MonoAccount
{
    QString id;
    QString type;            // black, white, platinum, iron, fop, yellow, eAid
    int currencyCode = 980;  // ISO 4217: 980 - гривня
    QString maskedPan;
    QString iban;
    double balance = 0.0;

    QString title() const;
};

struct MonoClientInfo
{
    QString name;
    QVector<MonoAccount> accounts;
};

// Особистий API monobank (https://api.monobank.ua/docs/).
// Обмеження сервісу: виписка за період до 31 доби, не більше 500 операцій у
// відповіді, і один запит на хвилину - тому довгі періоди завантажуються
// частинами з паузами.
namespace Monobank {

QString baseUrl();          // для тестів: змінна CASHCONTROL_MONO_URL
int requestGapMs();         // пауза між запитами; для тестів: CASHCONTROL_MONO_GAP_MS
QString currencyIso(int code);

bool parseClientInfo(const QByteArray& json, MonoClientInfo* info, QString* error);

// Розбирає відповідь /personal/statement. Незавершені (hold) операції пропускаються.
struct StatementPage
{
    QVector<ImportedRow> rows;
    int itemCount = 0;      // скільки елементів було у відповіді
    int skippedHold = 0;
    qint64 oldestTime = 0;  // час найстарішої операції у відповіді (unix)
};
bool parseStatement(const QByteArray& json, int accountCurrency, StatementPage* page, QString* error);

// Скільки запитів знадобиться на період
int requestsForPeriod(const QDateTime& from, const QDateTime& to);

} // namespace Monobank

class MonobankClient : public QObject
{
    Q_OBJECT

public:
    explicit MonobankClient(QObject* parent = nullptr);

    void loadClientInfo(const QString& token);

    // Завантажує виписку за період частинами. Результат - сигнал importFinished.
    void startImport(const QString& token, const MonoAccount& account, const QDateTime& from, const QDateTime& to);
    void cancel();
    bool isBusy() const { return m_busy; }

signals:
    void clientInfoReady(const MonoClientInfo& info);
    void clientInfoFailed(const QString& message);

    void progress(int requestNumber, int requestTotal);
    void waiting(int secondsLeft);                       // очікування ліміту monobank
    void importFinished(const QVector<ImportedRow>& rows, int skippedHold, const QString& error);

private:
    struct Chunk { qint64 from; qint64 to; };

    QNetworkAccessManager m_network;
    QString m_token;
    MonoAccount m_account;

    QQueue<Chunk> m_chunks;
    QVector<ImportedRow> m_rows;
    QSet<QString> m_seenIds;
    int m_skippedHold = 0;
    int m_done = 0;
    int m_total = 0;
    int m_retries = 0;
    bool m_busy = false;
    bool m_cancelled = false;
    bool m_first = true;

    QPointer<QNetworkReply> m_reply;
    QTimer m_timer;
    int m_secondsLeft = 0;
    Chunk m_current{0, 0};

    QNetworkReply* get(const QString& path);
    static QString errorFromReply(QNetworkReply* reply, const QByteArray& body, int* httpStatus);

    void scheduleNext();
    void sendCurrent();
    void finish(const QString& error);
};

#endif // MONOBANK_H
