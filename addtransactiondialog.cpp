#include "addtransactiondialog.h"
#include "ui_addtransactiondialog.h"

#include "finance.h"
#include "nbu.h"
#include "theme.h"
#include "transactionmanager.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringListModel>
#include <QStyle>
#include <QVBoxLayout>

#include <cmath>
#include <stdexcept>

namespace {

QString popupStyle()
{
    return Theme::styled(QStringLiteral(
        "QListView { color: #172033; background-color: #FFFFFF; border: 1px solid #D0D5DD; border-radius: 9px;"
        " padding: 4px; outline: 0; font-size: 10pt; }"
        "QListView::item { padding: 7px 10px; border-radius: 6px; }"
        "QListView::item:selected { background-color: #E3F5EB; color: #0B6B3F; }"));
}

QCompleter* makeCompleter(const QStringList& items, QObject* parent)
{
    auto* completer = new QCompleter(items, parent);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    completer->setMaxVisibleItems(8);
    completer->popup()->setStyleSheet(popupStyle());
    return completer;
}

} // namespace

AddTransactionDialog::AddTransactionDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::AddTransactionDialog)
{
    ui->setupUi(this);

    if (Theme::isDark()) setStyleSheet(Theme::toDark(styleSheet()));

    // Висоту визначають поля (блок валюти може з'являтися), ширина фіксована
    setMinimumSize(440, 0);
    setMaximumSize(440, QWIDGETSIZE_MAX);
    ui->mainLayout->setSizeConstraint(QLayout::SetMinimumSize);

    ui->dateEdit->setDateTime(QDateTime::currentDateTime());
    ui->spinAmount->setValue(0.01);

    buildExtraFields();

    // М'яка тінь під основною кнопкою
    auto *shadow = new QGraphicsDropShadowEffect(ui->btnAdd);
    shadow->setBlurRadius(18);
    shadow->setOffset(0, 4);
    shadow->setColor(QColor(16, 24, 40, 60));
    ui->btnAdd->setGraphicsEffect(shadow);

    // Кнопка неактивна, поки не вказана категорія
    auto updateEnabled = [this]() {
        const bool ok = !ui->editCategory->text().trimmed().isEmpty();

        ui->btnAdd->setEnabled(ok);
        ui->btnAdd->setToolTip(ok ? (m_editMode ? "Зберегти зміни (Enter)" : "Зберегти операцію (Enter)")
                                  : "Вкажи категорію, щоб додати операцію");
    };

    connect(ui->comboType, &QComboBox::currentIndexChanged, this, [this]() { refreshAddButton(); });
    connect(ui->editCategory, &QLineEdit::textChanged, this, updateEnabled);
    connect(ui->editCategory, &QLineEdit::textEdited, this, [this]() { m_categoryAutofilled = false; });

    refreshAddButton();
    updateEnabled();
    ui->editCategory->setFocus();

    connect(ui->btnAdd, &QPushButton::clicked, this, [this]() {
        if (ui->spinAmount->value() <= 0 || amountInUah() <= 0) {
            QMessageBox::warning(this, "Некоректна сума", "Введи суму, більшу за нуль.");

            return;
        }

        if (ui->editCategory->text().trimmed().isEmpty()) {
            QMessageBox::warning( this, "Не вказана категорія", "Введи категорію операції.");
            ui->editCategory->setFocus();

            return;
        }

        accept();
    });

    connect(ui->btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void AddTransactionDialog::buildExtraFields()
{
    auto* layout = ui->mainLayout;

    // --- Сума + валюта в одному рядку
    m_currency = new QComboBox;
    m_currency->addItems(NbuRates::currencies());
    m_currency->setFixedWidth(100);
    m_currency->setToolTip("Валюта операції. Для іноземної валюти сума перерахується в гривні за курсом НБУ");

    const int amountIndex = layout->indexOf(ui->spinAmount);
    layout->removeWidget(ui->spinAmount);

    auto* amountRow = new QHBoxLayout;
    amountRow->setSpacing(10);
    amountRow->addWidget(ui->spinAmount, 1);
    amountRow->addWidget(m_currency);
    layout->insertLayout(amountIndex, amountRow);

    // --- Блок курсу (видно лише для іноземної валюти)
    m_foreignBox = new QWidget;
    auto* foreign = new QVBoxLayout(m_foreignBox);
    foreign->setContentsMargins(0, 0, 0, 0);
    foreign->setSpacing(6);

    auto* rateCaption = new QLabel("Курс НБУ, грн за 1 одиницю валюти");
    m_rate = new QDoubleSpinBox;
    m_rate->setDecimals(4);
    m_rate->setRange(0.0001, 100000.0);
    m_rate->setValue(1.0);
    m_rate->setButtonSymbols(QAbstractSpinBox::NoButtons);

    m_refreshRate = new QPushButton("↻");
    m_refreshRate->setFixedSize(44, 44);
    m_refreshRate->setCursor(Qt::PointingHandCursor);
    m_refreshRate->setAutoDefault(false);
    m_refreshRate->setToolTip("Отримати курс НБУ на вибрану дату");
    m_refreshRate->setStyleSheet(Theme::styled(QStringLiteral(
        "QPushButton { color: #344054; background-color: #FFFFFF; border: 1px solid #D0D5DD; border-radius: 9px;"
        " font-size: 14pt; font-weight: 700; }"
        "QPushButton:hover { background-color: #F2F7F4; border: 1px solid #98A2B3; }")));

    auto* rateRow = new QHBoxLayout;
    rateRow->setSpacing(10);
    rateRow->addWidget(m_rate, 1);
    rateRow->addWidget(m_refreshRate);

    m_convertedLabel = new QLabel;
    m_convertedLabel->setWordWrap(true);
    m_convertedLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9pt;").arg(Theme::muted().name()));

    foreign->addWidget(rateCaption);
    foreign->addLayout(rateRow);
    foreign->addWidget(m_convertedLabel);

    layout->insertWidget(amountIndex + 1, m_foreignBox);
    m_foreignBox->hide();

    // --- Місце або магазин після категорії
    auto* placeLabel = new QLabel("Місце або магазин (необов'язково)");
    m_place = new QLineEdit;
    m_place->setPlaceholderText("Наприклад: Сільпо, АТБ, Uber");

    const int categoryIndex = layout->indexOf(ui->editCategory);
    layout->insertWidget(categoryIndex + 1, placeLabel);
    layout->insertWidget(categoryIndex + 2, m_place);

    // Порядок переходу клавішею Tab
    setTabOrder(ui->comboType, ui->spinAmount);
    setTabOrder(ui->spinAmount, m_currency);
    setTabOrder(m_currency, m_rate);
    setTabOrder(m_rate, m_refreshRate);
    setTabOrder(m_refreshRate, ui->editCategory);
    setTabOrder(ui->editCategory, m_place);
    setTabOrder(m_place, ui->dateEdit);

    // --- Курси НБУ
    m_nbu = new NbuRates(this);

    connect(m_nbu, &NbuRates::rateReady, this, [this](const QString& currency, const QDate& date, double rate) {
        if (currency != m_currency->currentText() || date != ui->dateEdit->date()) return;

        m_fetching = false;
        { const QSignalBlocker blocker(m_rate); m_rate->setValue(rate); }
        m_rateManual = false;
        m_rateNote = QStringLiteral("курс НБУ на %1").arg(date.toString("dd.MM.yyyy"));
        updateConverted();
    });
    connect(m_nbu, &NbuRates::failed, this, [this](const QString& currency, const QDate& date, const QString& message) {
        if (currency != m_currency->currentText() || date != ui->dateEdit->date()) return;

        m_fetching = false;
        m_convertedLabel->setText(message + QStringLiteral(". Введіть курс вручну."));
    });

    connect(m_currency, &QComboBox::currentIndexChanged, this, [this]() { onCurrencyChanged(); });
    connect(ui->dateEdit, &QDateTimeEdit::dateChanged, this, [this]() {
        if (!m_loading && isForeign() && !m_rateManual) requestRate();
    });
    connect(m_refreshRate, &QPushButton::clicked, this, [this]() { m_rateManual = false; requestRate(); });
    connect(ui->spinAmount, &QDoubleSpinBox::valueChanged, this, [this]() { updateConverted(); });
    connect(m_rate, &QDoubleSpinBox::valueChanged, this, [this]() {
        if (m_loading) return;
        m_rateManual = true;
        m_rateNote = QStringLiteral("курс введено вручну");
        updateConverted();
    });

    // Підсвічування місця -> категорія
    connect(m_place, &QLineEdit::editingFinished, this, [this]() { applyPlaceSuggestion(m_place->text()); });
}

bool AddTransactionDialog::isForeign() const
{
    return m_currency->currentText() != QLatin1String("UAH");
}

double AddTransactionDialog::amountInUah() const
{
    const double value = ui->spinAmount->value();
    return isForeign() ? std::round(value * m_rate->value() * 100.0) / 100.0 : value;
}

void AddTransactionDialog::onCurrencyChanged(bool fetchRate)
{
    const QString currency = m_currency->currentText();

    const QString unit = isForeign() ? currency : QStringLiteral("грн");
    ui->spinAmount->setSuffix(QStringLiteral(" ") + unit);
    ui->lblAmount->setText(QStringLiteral("Сума, ") + unit);
    m_foreignBox->setVisible(isForeign());

    if (fetchRate && isForeign() && !m_loading) {
        m_rateManual = false;
        requestRate();
    }

    updateConverted();
    adjustSize();
}

void AddTransactionDialog::requestRate()
{
    if (!isForeign()) return;

    m_fetching = true;
    m_convertedLabel->setText(QStringLiteral("Завантаження курсу НБУ…"));
    m_nbu->request(m_currency->currentText(), ui->dateEdit->date());
}

void AddTransactionDialog::updateConverted()
{
    if (!isForeign() || !m_convertedLabel) return;

    if (m_fetching) return;

    m_convertedLabel->setText(QStringLiteral("≈ %1 (%2)").arg(Finance::formatMoney(amountInUah()),
                                                              m_rateNote.isEmpty() ? QStringLiteral("курс не визначено")
                                                                                   : m_rateNote));
}

void AddTransactionDialog::applyPlaceSuggestion(const QString& place)
{
    const auto it = m_placeCategory.constFind(place.trimmed().toLower());
    if (it == m_placeCategory.constEnd()) return;

    if (ui->editCategory->text().trimmed().isEmpty() || m_categoryAutofilled) {
        ui->editCategory->setText(it.value());
        m_categoryAutofilled = true;
    }
}

void AddTransactionDialog::setSuggestions(const TransactionManager& manager)
{
    QMap<QString, int> categories, places, descriptions;
    QHash<QString, QHash<QString, int>> placeCategories;
    QHash<QString, QString> placeDisplay;

    for (const auto& t : manager.getTransactions()) {
        const QString category = t->getCategory().trimmed();
        const QString place = t->getPlace().trimmed();
        const QString description = t->getDescription().trimmed();

        if (!category.isEmpty()) ++categories[category];
        if (!description.isEmpty()) ++descriptions[description];

        if (!place.isEmpty()) {
            ++places[place];
            placeDisplay[place.toLower()] = place;
            if (!category.isEmpty()) ++placeCategories[place.toLower()][category];
        }
    }

    for (auto it = placeCategories.cbegin(); it != placeCategories.cend(); ++it) {
        QString best;
        int bestCount = 0;
        for (auto c = it.value().cbegin(); c != it.value().cend(); ++c) {
            if (c.value() > bestCount) { best = c.key(); bestCount = c.value(); }
        }
        m_placeCategory.insert(it.key(), best);
    }

    // Найчастіші значення - першими
    auto sorted = [](const QMap<QString, int>& map) {
        QList<QPair<int, QString>> list;
        for (auto it = map.cbegin(); it != map.cend(); ++it) list.append({it.value(), it.key()});
        std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) {
            return a.first != b.first ? a.first > b.first : a.second < b.second;
        });
        QStringList result;
        for (const auto& pair : list) result << pair.second;
        return result;
    };

    QCompleter* placeCompleter = makeCompleter(sorted(places), this);
    m_place->setCompleter(placeCompleter);
    connect(placeCompleter, QOverload<const QString&>::of(&QCompleter::activated), this,
            [this](const QString& text) { applyPlaceSuggestion(text); });

    ui->editCategory->setCompleter(makeCompleter(sorted(categories), this));
    ui->editDescription->setCompleter(makeCompleter(sorted(descriptions), this));
}

void AddTransactionDialog::refreshAddButton()
{
    const bool isIncome = ui->comboType->currentText() == "Дохід";

    if (m_editMode) ui->btnAdd->setText("✓  Зберегти зміни");
    else ui->btnAdd->setText(isIncome ? "＋  Додати дохід" : "－  Додати витрату");

    ui->btnAdd->setProperty("txType", isIncome ? "income" : "expense");

    // примусово перемалювати стиль після зміни property
    ui->btnAdd->style()->unpolish(ui->btnAdd);
    ui->btnAdd->style()->polish(ui->btnAdd);
}

void AddTransactionDialog::setTransaction(const Transaction& t)
{
    m_editMode = true;
    m_loading = true;

    setWindowTitle("Редагування операції — CashControl");
    ui->lblTitle->setText("Редагування операції");
    ui->lblSubtitle->setText("Змініть потрібні поля та збережіть");

    const bool income = t.getType() == QLatin1String("Income");
    ui->comboType->setCurrentIndex(income ? 0 : 1);
    ui->editCategory->setText(t.getCategory());
    ui->editDescription->setText(t.getDescription());
    m_place->setText(t.getPlace());

    static const char* formats[] = {"dd.MM.yyyy HH:mm:ss", "dd.MM.yyyy HH:mm", "dd.MM.yyyy"};
    for (const char* format : formats) {
        const QDateTime dt = QDateTime::fromString(t.getDate(), QString::fromLatin1(format));
        if (dt.isValid()) {
            ui->dateEdit->setDateTime(dt);
            break;
        }
    }

    if (t.isForeign()) {
        const int index = m_currency->findText(t.getCurrency());
        if (index < 0) m_currency->addItem(t.getCurrency());
        m_currency->setCurrentIndex(m_currency->findText(t.getCurrency()));

        ui->spinAmount->setValue(t.getOriginalAmount());
        m_rate->setValue(t.getRate());
        m_rateManual = true;
        m_rateNote = QStringLiteral("збережений курс");
    } else {
        m_currency->setCurrentIndex(m_currency->findText(QStringLiteral("UAH")));
        ui->spinAmount->setValue(t.getAmount());
    }

    m_loading = false;
    onCurrencyChanged(false);   // зберігаємо курс, за яким операцію було записано
    updateConverted();

    ui->btnAdd->setToolTip("Зберегти зміни (Enter)");
    refreshAddButton();
}

AddTransactionDialog::~AddTransactionDialog()
{
    delete ui;
}

std::unique_ptr<Transaction>
AddTransactionDialog::createTransaction() const
{
    const double amount = amountInUah();

    QString category =
        ui->editCategory->text().trimmed();

    QString date = ui->dateEdit->dateTime().toString("dd.MM.yyyy HH:mm:ss");

    QString description = ui->editDescription->text().trimmed();

    if (amount <= 0) throw std::invalid_argument( "Сума повинна бути більшою за нуль");


    if (category.isEmpty()) throw std::invalid_argument("Категорія не може бути порожньою");


    const QString type = ui->comboType->currentText();

    if (type != "Дохід" && type != "Витрата") throw std::runtime_error("Невідомий тип фінансової операції");

    const bool foreign = isForeign();

    return Finance::makeTransaction(type == "Дохід", amount, category, date, description,
                                    m_place->text().trimmed(),
                                    foreign ? m_currency->currentText() : QStringLiteral("UAH"),
                                    foreign ? ui->spinAmount->value() : 0.0,
                                    foreign ? m_rate->value() : 1.0);
}
