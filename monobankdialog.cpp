#include "monobankdialog.h"

#include "perioddialog.h"
#include "theme.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

MonobankImportDialog::MonobankImportDialog(const QString& token, QWidget* parent)
    : QDialog(parent), m_token(token.trimmed()), m_client(new MonobankClient(this))
{
    setWindowTitle("Імпорт з monobank — CashControl");
    setModal(true);
    setMinimumWidth(500);
    setStyleSheet(Theme::styled(Theme::dialogQss()) + Theme::styled(QStringLiteral(
        "QProgressBar { background-color: #E4E7EC; border: none; border-radius: 4px; max-height: 8px; min-height: 8px; }"
        "QProgressBar::chunk { background-color: #16A765; border-radius: 4px; }")));

    auto* title = new QLabel("Імпорт з monobank");
    title->setProperty("role", "title");
    auto* hint = new QLabel("Операції завантажуються через особистий API. Сервіс дозволяє один запит на хвилину, "
                            "тому довгі періоди завантажуються частинами.");
    hint->setProperty("role", "hint");
    hint->setWordWrap(true);

    m_status = new QLabel("Завантаження списку карток…");
    m_status->setWordWrap(true);

    m_account = new QComboBox;
    m_account->setEnabled(false);

    m_period = new QComboBox;
    m_period->addItems({"Останні 7 днів", "Останні 31 день", "Останні 2 місяці", "Останні 3 місяці",
                        "Останні 6 місяців", "Свій діапазон…"});
    m_period->setCurrentIndex(1);
    m_period->setEnabled(false);

    m_estimate = new QLabel;
    m_estimate->setProperty("role", "hint");
    m_estimate->setWordWrap(true);

    m_bar = new QProgressBar;
    m_bar->setTextVisible(false);
    m_bar->hide();

    auto* form = new QFormLayout;
    form->setSpacing(10);
    form->addRow("Картка", m_account);
    form->addRow("Період", m_period);

    m_cancel = new QPushButton("Скасувати");
    m_cancel->setProperty("ghost", true);
    m_cancel->setCursor(Qt::PointingHandCursor);
    m_cancel->setAutoDefault(false);

    m_start = new QPushButton("Завантажити");
    m_start->setProperty("accent", true);
    m_start->setCursor(Qt::PointingHandCursor);
    m_start->setDefault(true);
    m_start->setEnabled(false);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(m_cancel);
    buttons->addWidget(m_start);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(26, 22, 26, 22);
    root->setSpacing(12);
    root->addWidget(title);
    root->addWidget(hint);
    root->addWidget(m_status);
    root->addLayout(form);
    root->addWidget(m_estimate);
    root->addWidget(m_bar);
    root->addSpacing(4);
    root->addLayout(buttons);

    connect(m_period, &QComboBox::activated, this, [this](int index) {
        if (index == 5) {
            PeriodDialog dialog(m_customFrom, m_customTo, this);
            if (dialog.exec() != QDialog::Accepted) {
                const QSignalBlocker blocker(m_period);
                m_period->setCurrentIndex(1);
                updateEstimate();
                return;
            }
            m_customFrom = dialog.from();
            m_customTo = dialog.to();
            m_period->setItemText(5, QStringLiteral("%1 – %2").arg(m_customFrom.toString("dd.MM.yy"),
                                                                    m_customTo.toString("dd.MM.yy")));
        }
        updateEstimate();
    });

    connect(m_cancel, &QPushButton::clicked, this, [this]() {
        if (m_client->isBusy()) m_client->cancel();
        reject();
    });
    connect(m_start, &QPushButton::clicked, this, &MonobankImportDialog::startImport);

    connect(m_client, &MonobankClient::clientInfoReady, this, [this](const MonoClientInfo& info) {
        m_info = info;
        fillAccounts();
    });
    connect(m_client, &MonobankClient::clientInfoFailed, this, [this](const QString& message) {
        m_status->setText(message);
    });

    connect(m_client, &MonobankClient::progress, this, [this](int number, int total) {
        m_bar->setMaximum(total);
        m_bar->setValue(number - 1);
        m_status->setText(QStringLiteral("Запит %1 з %2…").arg(number).arg(total));
    });
    connect(m_client, &MonobankClient::waiting, this, [this](int seconds) {
        m_status->setText(QStringLiteral("%1 Наступний запит через %2 с (ліміт monobank — 1 запит на хвилину).")
                              .arg(m_status->text().section('\n', 0, 0)).arg(seconds));
    });
    connect(m_client, &MonobankClient::importFinished, this,
            [this](const QVector<ImportedRow>& rows, int skippedHold, const QString& error) {
                if (!error.isEmpty()) {
                    setBusy(false);
                    m_status->setText(error);
                    return;
                }

                m_rows = rows;
                m_skippedHold = skippedHold;
                accept();
            });

    updateEstimate();
    m_client->loadClientInfo(m_token);
}

void MonobankImportDialog::fillAccounts()
{
    m_account->clear();
    m_accountIndexes.clear();

    for (int i = 0; i < m_info.accounts.size(); ++i) {
        // Перерахунок іноземних рахунків у гривні не підтримується, тож показуємо лише гривневі
        if (m_info.accounts[i].currencyCode != 980) continue;

        m_accountIndexes << i;
        m_account->addItem(m_info.accounts[i].title());
    }

    if (m_accountIndexes.isEmpty()) {
        m_status->setText("У вашому акаунті немає гривневих карток для імпорту.");
        return;
    }

    m_status->setText(QStringLiteral("Вітаємо, %1! Оберіть картку й період.").arg(m_info.name.isEmpty()
                                                                                     ? QStringLiteral("клієнте")
                                                                                     : m_info.name));
    m_account->setEnabled(true);
    m_period->setEnabled(true);
    m_start->setEnabled(true);
}

void MonobankImportDialog::periodRange(QDateTime* from, QDateTime* to) const
{
    const QDateTime now = QDateTime::currentDateTime();
    *to = now;

    switch (m_period->currentIndex()) {
    case 0: *from = now.addDays(-7); break;
    case 1: *from = now.addDays(-31); break;
    case 2: *from = now.addMonths(-2); break;
    case 3: *from = now.addMonths(-3); break;
    case 4: *from = now.addMonths(-6); break;
    default:
        *from = QDateTime(m_customFrom.isValid() ? m_customFrom : now.date().addMonths(-1), QTime(0, 0));
        *to = QDateTime(m_customTo.isValid() ? m_customTo : now.date(), QTime(23, 59, 59));
        if (*to > now) *to = now;
        break;
    }
}

void MonobankImportDialog::updateEstimate()
{
    QDateTime from, to;
    periodRange(&from, &to);

    const int requests = Monobank::requestsForPeriod(from, to);
    const int minutes = requests - 1;

    m_estimate->setText(requests <= 1
                            ? QStringLiteral("Потрібен 1 запит — кілька секунд.")
                            : QStringLiteral("Потрібно запитів: %1, орієнтовно %2 хв (пауза між запитами 1 хвилина).")
                                  .arg(requests).arg(minutes));
}

void MonobankImportDialog::startImport()
{
    const int row = m_account->currentIndex();
    if (row < 0 || row >= m_accountIndexes.size()) return;

    const MonoAccount account = m_info.accounts[m_accountIndexes[row]];
    m_accountTitle = account.title();

    QDateTime from, to;
    periodRange(&from, &to);
    if (from >= to) {
        m_status->setText("Некоректний період.");
        return;
    }

    setBusy(true);
    m_bar->setRange(0, Monobank::requestsForPeriod(from, to));
    m_bar->setValue(0);
    m_client->startImport(m_token, account, from, to);
}

void MonobankImportDialog::setBusy(bool busy)
{
    m_account->setEnabled(!busy);
    m_period->setEnabled(!busy);
    m_start->setEnabled(!busy);
    m_bar->setVisible(busy);
}
