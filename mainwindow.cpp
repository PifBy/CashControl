#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "filemanager.h"
#include "addtransactiondialog.h"
#include "excelexporter.h"
#include "transactionimporter.h"
#include "income.h"
#include "expense.h"
#include "chartwidgets.h"
#include "theme.h"
#include "perioddialog.h"
#include "recurringdialog.h"
#include "reportgenerator.h"
#include "monobankdialog.h"
#include "globalhotkey.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMap>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QWindow>
#include <QSet>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <exception>
#include <memory>
#include <vector>

using Finance::formatMoney;
using Finance::isIncome;

namespace {

QString shortDate(const Transaction& t)
{
    const QDateTime& dt = t.getDateTime();
    return dt.isValid() ? dt.toString("dd.MM.yyyy HH:mm") : t.getDate();
}

// Індекси операцій у manager, від нових до старих
std::vector<int> indicesNewestFirst(const TransactionManager& manager)
{
    const auto& all = manager.getTransactions();

    std::vector<int> indices(all.size());
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = int(i);

    std::stable_sort(indices.begin(), indices.end(), [&all](int a, int b) {
        const QDateTime& da = all[size_t(a)]->getDateTime();
        const QDateTime& db = all[size_t(b)]->getDateTime();

        if (da.isValid() != db.isValid()) return da.isValid();
        return da > db;
    });

    return indices;
}

QTableWidgetItem* makeItem(const QString& text, Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignVCenter,
                           const QColor& color = QColor())
{
    auto* item = new QTableWidgetItem(text);
    item->setTextAlignment(alignment);
    if (color.isValid()) item->setForeground(color);
    return item;
}

QTableWidgetItem* categoryItem(const QString& category)
{
    auto* item = makeItem(category);
    item->setIcon(Theme::categoryDot(category));
    return item;
}

void fillTable(QTableWidget* table, const TransactionManager& manager, const std::vector<int>& indices)
{
    const auto& all = manager.getTransactions();

    table->setUpdatesEnabled(false);
    table->clearContents();
    table->setRowCount(int(indices.size()));

    int row = 0;
    for (int index : indices) {
        const Transaction& t = *all[size_t(index)];
        const bool income = isIncome(t);
        const QColor color = income ? Theme::incomeText() : Theme::expenseText();

        auto* dateItem = makeItem(shortDate(t));
        dateItem->setData(Qt::UserRole, index); // зв'язок рядка з операцією в manager
        table->setItem(row, 0, dateItem);

        table->setItem(row, 1, makeItem(income ? "Дохід" : "Витрата", Qt::AlignLeft | Qt::AlignVCenter, color));
        table->setItem(row, 2, categoryItem(t.getCategory()));

        // Повна таблиця має окрему колонку «Місце», компактна (на головній) - ні
        const bool withPlace = table->columnCount() >= 6;
        const int amountColumn = withPlace ? 4 : 3;

        const QString sign = income ? QStringLiteral("+ ") : QStringLiteral("− ");
        auto* amountItem = makeItem(sign + formatMoney(t.getAmount()), Qt::AlignRight | Qt::AlignVCenter, color);

        QString description = t.getDescription();
        if (t.isForeign()) {
            const QString original = QStringLiteral("%1 %2").arg(QString::number(t.getOriginalAmount(), 'f', 2), t.getCurrency());
            amountItem->setToolTip(QStringLiteral("%1 за курсом %2").arg(original, QString::number(t.getRate(), 'f', 4)));
            description = description.isEmpty() ? QStringLiteral("[%1]").arg(original)
                                                : QStringLiteral("[%1] %2").arg(original, description);
        }

        if (withPlace) {
            table->setItem(row, 3, makeItem(t.getPlace()));
        } else if (description.isEmpty()) {
            description = t.getPlace();
        }

        table->setItem(row, amountColumn, amountItem);
        table->setItem(row, amountColumn + 1, makeItem(description));
        ++row;
    }

    table->setUpdatesEnabled(true);
}

void setupSmallTable(QTableWidget* table, int stretchColumn, int rightAlignedFrom)
{
    auto* header = table->horizontalHeader();
    header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    header->setStretchLastSection(false);

    for (int c = 0; c < table->columnCount(); ++c) {
        header->setSectionResizeMode(c, c == stretchColumn ? QHeaderView::Stretch : QHeaderView::ResizeToContents);
        if (c >= rightAlignedFrom) {
            if (auto* h = table->horizontalHeaderItem(c)) h->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
    }

    table->verticalHeader()->setDefaultSectionSize(38);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
}

void fitTableHeight(QTableWidget* table, int minRows = 1)
{
    table->setFixedHeight(40 + 38 * std::max(table->rowCount(), minRows) + 4);
}

QString coloredSpan(const QString& text, const QColor& color)
{
    return QStringLiteral("<span style=\"color:%1; font-weight:600;\">%2</span>").arg(color.name(), text.toHtmlEscaped());
}

} // namespace

MainWindow::MainWindow(const User& user, QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , currentUser(user)
{
    ui->setupUi(this);
    m_lightQss = styleSheet();

    ui->actionToggleTheme->setCheckable(true);

    m_searchTimer = new QTimer(this);
    m_searchTimer->setSingleShot(true);
    m_searchTimer->setInterval(150);

    setupTable(ui->tableTransactions);
    setupTable(ui->tableRecent);
    setupTable(ui->tableRecurring);
    setupSmallTable(ui->tableTop, 2, 3);
    setupSmallTable(ui->tableAvg, 0, 1);
    setupToast();
    setupConnections();

    // Глобальна гаряча клавіша (Windows): відкриває «Нова операція», навіть коли вікно згорнуте
    m_hotkey = new GlobalHotkey(this);
    connect(m_hotkey, &GlobalHotkey::activated, this, &MainWindow::quickAdd);
    ui->lblHotkeyHint->setText(m_hotkey->registered()
        ? QStringLiteral("Швидке додавання операції: Ctrl+N у програмі та %1 у будь-якому місці системи, поки CashControl запущено.")
              .arg(GlobalHotkey::description())
        : QStringLiteral("Швидке додавання операції: Ctrl+N у програмі."));

    // Профіль у боковій панелі
    const QString name = currentUser.getUsername();
    ui->lblUserName->setText(name.isEmpty() ? QStringLiteral("Користувач") : name);
    ui->lblAvatar->setText(name.isEmpty() ? QStringLiteral("U") : name.left(1).toUpper());

    try {
        QString filePath = FileManager::userTransactionsFilePath(currentUser.getID());

        FileManager::loadTransactions(filePath, manager);
    }
    catch (const std::exception& error) {
        QMessageBox::warning(this, "Помилка завантаження", QString::fromUtf8(error.what()));
    }

    // Регулярні платежі: створюємо операції, строк яких настав
    m_rulesPath = Recurring::filePathForUser(currentUser.getID());
    m_rules = Recurring::load(m_rulesPath);
    const int created = processRecurring();

    // Збережені налаштування вигляду
    QSettings settings("CashControl", "CashControl");
    const bool dark = settings.value("ui/dark", false).toBool();

    m_customFrom = QDate::fromString(settings.value("ui/periodFrom").toString(), Qt::ISODate);
    m_customTo = QDate::fromString(settings.value("ui/periodTo").toString(), Qt::ISODate);
    int period = settings.value("ui/period", 0).toInt();
    if (period < 0 || period > 5 || (period == 5 && (!m_customFrom.isValid() || !m_customTo.isValid()))) period = 0;
    m_periodIndex = period;

    int sortBy = settings.value("ui/sortBy", 0).toInt();
    if (sortBy < 0 || sortBy > 4) sortBy = 0;
    m_sortAscending = settings.value("ui/sortAscending", false).toBool();

    {
        const QSignalBlocker b1(ui->comboPeriod), b2(ui->chkDarkTheme), b3(ui->actionToggleTheme), b4(ui->comboSortBy);
        ui->comboPeriod->setCurrentIndex(period);
        ui->chkDarkTheme->setChecked(dark);
        ui->actionToggleTheme->setChecked(dark);
        ui->comboSortBy->setCurrentIndex(sortBy);
    }
    updateSortButtonUi();

    loadMonobankToken();
    showPage(PageDashboard);
    applyTheme(dark); // також оновлює всі дані

    if (created > 0) {
        showToast(QStringLiteral("Додано регулярних платежів: %1").arg(created), false);
    }
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::setupTable(QTableWidget* table)
{
    auto* header = table->horizontalHeader();

    header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    header->setStretchLastSection(false);

    if (table == ui->tableTransactions) {
        header->setMinimumSectionSize(70);
        header->setSectionResizeMode(0, QHeaderView::Interactive);
        header->setSectionResizeMode(1, QHeaderView::Interactive);
        header->setSectionResizeMode(2, QHeaderView::Interactive);
        header->setSectionResizeMode(3, QHeaderView::Stretch);
        header->setSectionResizeMode(4, QHeaderView::Interactive);
        header->setSectionResizeMode(5, QHeaderView::Stretch);

        table->setColumnWidth(0, 142);
        table->setColumnWidth(1, 92);
        table->setColumnWidth(2, 160);
        table->setColumnWidth(4, 135);

        header->setSectionsClickable(true);
        header->setSortIndicatorShown(true);
        connect(header, &QHeaderView::sectionClicked, this, &MainWindow::onTableHeaderClicked);

        if (auto* amountHeader = table->horizontalHeaderItem(4)) {
            amountHeader->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
    } else {
        // Які колонки розтягуються, а яка містить суму
        const QSet<int> stretch = {2, 4};
        const int amountColumn = 3;

        for (int c = 0; c < table->columnCount(); ++c) {
            header->setSectionResizeMode(c, stretch.contains(c) ? QHeaderView::Stretch : QHeaderView::ResizeToContents);
        }

        if (auto* amountHeader = table->horizontalHeaderItem(amountColumn)) {
            amountHeader->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
    }

    table->verticalHeader()->setDefaultSectionSize(40);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
}

void MainWindow::setupToast()
{
    m_toast = new QFrame(ui->stackedWidget);
    m_toast->setObjectName("toast");
    m_toast->hide();

    m_toastLabel = new QLabel(m_toast);
    m_toastUndo = new QPushButton("Скасувати", m_toast);
    m_toastUndo->setObjectName("btnToastUndo");
    m_toastUndo->setCursor(Qt::PointingHandCursor);
    m_toastUndo->setAutoDefault(false);

    auto* layout = new QHBoxLayout(m_toast);
    layout->setContentsMargins(18, 8, 10, 8);
    layout->setSpacing(14);
    layout->addWidget(m_toastLabel);
    layout->addWidget(m_toastUndo);

    m_toastTimer = new QTimer(this);
    m_toastTimer->setInterval(1000);

    connect(m_toastTimer, &QTimer::timeout, this, [this]() {
        if (--m_toastLeft <= 0) {
            hideToast();
            return;
        }
        if (m_hasDeleted) m_toastUndo->setText(QStringLiteral("Скасувати (%1)").arg(m_toastLeft));
    });
    connect(m_toastUndo, &QPushButton::clicked, this, &MainWindow::undoDelete);
}

void MainWindow::setupConnections()
{
    // Навігація: кнопки бічної панелі
    connect(ui->btnDashboard, &QPushButton::clicked, this, [this]() { showPage(PageDashboard); });
    connect(ui->btnTransactions, &QPushButton::clicked, this, [this]() { showPage(PageTransactions); });
    connect(ui->btnStatistics, &QPushButton::clicked, this, [this]() { showPage(PageStatistics); });
    connect(ui->btnRecurring, &QPushButton::clicked, this, [this]() { showPage(PageRecurring); });
    connect(ui->btnSettings, &QPushButton::clicked, this, [this]() { showPage(PageSettings); });
    connect(ui->btnShowAll, &QPushButton::clicked, this, [this]() { showPage(PageTransactions); });

    // Додавання / редагування / видалення операцій
    connect(ui->btnAddTransaction, &QPushButton::clicked, this, &MainWindow::addTransaction);
    connect(ui->btnAddTransactionPage, &QPushButton::clicked, this, &MainWindow::addTransaction);
    connect(ui->btnEditTransaction, &QPushButton::clicked, this, &MainWindow::editSelectedTransaction);
    connect(ui->btnDeleteTransaction, &QPushButton::clicked, this, &MainWindow::deleteSelectedTransaction);
    connect(ui->tableTransactions, &QTableWidget::cellDoubleClicked, this,
            [this](int row, int) { editFromTable(ui->tableTransactions, row); });
    connect(ui->tableRecent, &QTableWidget::cellDoubleClicked, this,
            [this](int row, int) { editFromTable(ui->tableRecent, row); });

    // Фільтри та сортування таблиці операцій
    connect(ui->editSearch, &QLineEdit::textChanged, this, [this]() { m_searchTimer->start(); });
    connect(m_searchTimer, &QTimer::timeout, this, &MainWindow::updateTransactionsTable);
    connect(ui->comboTypeFilter, &QComboBox::currentIndexChanged, this, &MainWindow::updateTransactionsTable);
    connect(ui->comboCategoryFilter, &QComboBox::currentIndexChanged, this, &MainWindow::updateTransactionsTable);
    connect(ui->comboSortBy, &QComboBox::currentIndexChanged, this, [this](int index) {
        QSettings settings("CashControl", "CashControl");
        settings.setValue("ui/sortBy", index);
        updateSortButtonUi();
        updateTransactionsTable();
    });
    connect(ui->btnSortOrder, &QPushButton::clicked, this, [this]() {
        m_sortAscending = !m_sortAscending;
        QSettings settings("CashControl", "CashControl");
        settings.setValue("ui/sortAscending", m_sortAscending);
        updateSortButtonUi();
        updateTransactionsTable();
    });

    // Клік по сектору діаграми відкриває цю категорію в операціях
    connect(ui->donutExpenses, &DonutChart::categoryClicked, this,
            [this](const QString& category) { openCategoryFromChart(category, 2); });
    connect(ui->donutStatExpenses, &DonutChart::categoryClicked, this,
            [this](const QString& category) { openCategoryFromChart(category, 2); });
    connect(ui->donutStatIncome, &DonutChart::categoryClicked, this,
            [this](const QString& category) { openCategoryFromChart(category, 1); });

    // Період
    connect(ui->comboPeriod, &QComboBox::activated, this, &MainWindow::onPeriodChanged);

    // Регулярні платежі
    connect(ui->btnAddRecurring, &QPushButton::clicked, this, &MainWindow::addRecurring);
    connect(ui->btnEditRecurring, &QPushButton::clicked, this, &MainWindow::editRecurring);
    connect(ui->btnDeleteRecurring, &QPushButton::clicked, this, &MainWindow::deleteRecurring);
    connect(ui->tableRecurring, &QTableWidget::cellDoubleClicked, this, [this](int, int) { editRecurring(); });

    // Верхнє меню
    connect(ui->actionAddTransaction, &QAction::triggered, this, &MainWindow::addTransaction);
    connect(ui->actionExportExcel, &QAction::triggered, this, &MainWindow::exportToExcel);
    connect(ui->actionExportPdf, &QAction::triggered, this, &MainWindow::exportToPdf);
    connect(ui->actionImportFile, &QAction::triggered, this, &MainWindow::importFromFile);
    connect(ui->actionExit, &QAction::triggered, this, &QWidget::close);
    connect(ui->actionAbout, &QAction::triggered, this, &MainWindow::showAbout);
    connect(ui->actionMonobank, &QAction::triggered, this, [this]() {
        showPage(PageSettings);
        ui->editMonoToken->setFocus();
    });

    // Тема: перемикач у налаштуваннях і пункт меню синхронізовані
    connect(ui->chkDarkTheme, &QCheckBox::toggled, this, [this](bool dark) {
        { const QSignalBlocker b(ui->actionToggleTheme); ui->actionToggleTheme->setChecked(dark); }
        applyTheme(dark);
    });
    connect(ui->actionToggleTheme, &QAction::toggled, this, [this](bool dark) {
        { const QSignalBlocker b(ui->chkDarkTheme); ui->chkDarkTheme->setChecked(dark); }
        applyTheme(dark);
    });

    // Налаштування: експорт і monobank
    connect(ui->btnExportExcel, &QPushButton::clicked, this, &MainWindow::exportToExcel);
    connect(ui->btnExportPdf, &QPushButton::clicked, this, &MainWindow::exportToPdf);
    connect(ui->btnImportFile, &QPushButton::clicked, this, &MainWindow::importFromFile);
    connect(ui->btnSaveToken, &QPushButton::clicked, this, &MainWindow::saveMonobankToken);
    connect(ui->btnImportMonobank, &QPushButton::clicked, this, &MainWindow::importFromMonobank);
    connect(ui->editMonoToken, &QLineEdit::returnPressed, this, &MainWindow::saveMonobankToken);
    connect(ui->chkShowToken, &QCheckBox::toggled, this, [this](bool visible) {
        ui->editMonoToken->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
    });
}

void MainWindow::showPage(int index)
{
    ui->stackedWidget->setCurrentIndex(index);

    QAbstractButton* buttons[] = {ui->btnDashboard, ui->btnTransactions, ui->btnStatistics,
                                  ui->btnRecurring, ui->btnSettings};
    if (index >= 0 && index < 5) buttons[index]->setChecked(true);

    refreshCurrentPage();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    repositionToast();
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    repositionToast();
}

// ------------------------------------------------------------------ Тема

void MainWindow::applyTheme(bool dark)
{
    Theme::setDark(dark);
    if (dark && m_darkQss.isEmpty()) m_darkQss = Theme::toDark(m_lightQss);
    setStyleSheet(dark ? m_darkQss : m_lightQss);

    QSettings settings("CashControl", "CashControl");
    settings.setValue("ui/dark", dark);

    refreshAll();
}

// ------------------------------------------------------------------ Період

Finance::Range MainWindow::currentRange() const
{
    const QDate today = QDate::currentDate();

    switch (m_periodIndex) {
    case 1: return Finance::monthRange(today.year(), today.month());
    case 2: {
        const QDate prev = today.addMonths(-1);
        return Finance::monthRange(prev.year(), prev.month());
    }
    case 3: return {today.addMonths(-3).addDays(1), today};
    case 4: return {today.addYears(-1).addDays(1), today};
    case 5: return {m_customFrom, m_customTo};
    default: return {};
    }
}

QString MainWindow::periodDescription() const
{
    static const char* names[] = {"весь час", "цей місяць", "минулий місяць", "останні 3 місяці", "останній рік"};

    if (m_periodIndex == 5) {
        return QStringLiteral("%1 – %2").arg(m_customFrom.toString("dd.MM.yyyy"), m_customTo.toString("dd.MM.yyyy"));
    }
    return QString::fromUtf8(names[qBound(0, m_periodIndex, 4)]);
}

void MainWindow::onPeriodChanged(int index)
{
    if (index == 5) {
        PeriodDialog dialog(m_customFrom, m_customTo, this);
        if (dialog.exec() != QDialog::Accepted) {
            const QSignalBlocker blocker(ui->comboPeriod);
            ui->comboPeriod->setCurrentIndex(m_periodIndex);
            return;
        }
        m_customFrom = dialog.from();
        m_customTo = dialog.to();
    }

    m_periodIndex = index;

    QSettings settings("CashControl", "CashControl");
    settings.setValue("ui/period", index);
    settings.setValue("ui/periodFrom", m_customFrom.toString(Qt::ISODate));
    settings.setValue("ui/periodTo", m_customTo.toString(Qt::ISODate));

    refreshAll();
}

void MainWindow::refreshAll()
{
    // Підпис «Свій діапазон» показує вибрані дати
    ui->comboPeriod->setItemText(5, m_periodIndex == 5
                                        ? QStringLiteral("%1 – %2").arg(m_customFrom.toString("dd.MM.yy"),
                                                                        m_customTo.toString("dd.MM.yy"))
                                        : QStringLiteral("Свій діапазон…"));

    const QString suffix = QStringLiteral(" · ") + periodDescription();
    ui->lblDashSubtitle->setText(QStringLiteral("Ваші фінанси в одному місці") + suffix);
    ui->lblTransSubtitle->setText(QStringLiteral("Історія доходів і витрат") + suffix);
    ui->lblStatSubtitle->setText(QStringLiteral("Куди йдуть гроші та звідки вони приходять") + suffix);

    updateCategoryFilter();

    m_dirty[PageDashboard] = true;
    m_dirty[PageTransactions] = true;
    m_dirty[PageStatistics] = true;
    m_dirty[PageRecurring] = true;
    refreshCurrentPage();
}

void MainWindow::refreshCurrentPage()
{
    const int page = ui->stackedWidget->currentIndex();
    if (page < 0 || page >= 5 || !m_dirty[page]) return;

    switch (page) {
    case PageDashboard:
        updateDashboard();
        break;
    case PageTransactions:
        updateTransactionsTable();
        break;
    case PageStatistics:
        updateStatistics();
        break;
    case PageRecurring:
        updateRecurringTable();
        break;
    default:
        break;
    }

    m_dirty[page] = false;
}

// ------------------------------------------------------------------ Головна

void MainWindow::updateDashboard()
{
    const Finance::Range range = currentRange();
    const Finance::Totals totals = Finance::totals(manager, range);
    const double income = totals.income;
    const double expense = totals.expense;

    // Головний баланс завжди за весь час
    ui->lblBalanceValue->setText(formatMoney(manager.getBalance()));
    ui->lblIncomeValue->setText(formatMoney(income));
    ui->lblExpenseValue->setText(formatMoney(expense));

    // "Хот-бар": яку частку доходів уже витрачено
    int percent = 0;
    QString hint;

    if (manager.getTransactions().empty()) {
        hint = QStringLiteral("Ще немає операцій — додайте першу");
    } else if (totals.count == 0) {
        hint = QStringLiteral("За вибраний період операцій немає");
    } else if (income <= 0.0) {
        percent = expense > 0.0 ? 100 : 0;
        hint = QStringLiteral("Є витрати, але ще немає доходів");
    } else {
        const double ratio = expense / income * 100.0;
        percent = int(std::min(100.0, ratio));
        hint = QStringLiteral("Витрачено %1% від доходів (%2)").arg(QString::number(ratio, 'f', 0), periodDescription());
        if (ratio > 100.0) hint += QStringLiteral(" — витрати перевищують доходи");
    }

    ui->spendBar->setValue(percent);
    ui->lblSpendHint->setText(hint);

    // Діаграми
    ui->donutExpenses->setData(Finance::categoryTotals(manager, false, range));

    const QDate today = QDate::currentDate();
    const QDate endMonth = (range.to.isValid() && range.to < today) ? range.to : today;

    QStringList labels;
    QVector<double> incomeSeries, expenseSeries;
    Finance::monthlySeries(manager, endMonth, 6, labels, incomeSeries, expenseSeries);
    ui->barMonths->setData(labels, incomeSeries, expenseSeries);

    // Останні 5 операцій періоду
    std::vector<int> recent;
    const auto& all = manager.getTransactions();
    for (int index : indicesNewestFirst(manager)) {
        if (!range.contains(all[size_t(index)]->getDateTime().date())) continue;
        recent.push_back(index);
        if (recent.size() == 5) break;
    }
    fillTable(ui->tableRecent, manager, recent);
}

// ------------------------------------------------------------------ Операції

void MainWindow::updateCategoryFilter()
{
    const QString previous = ui->comboCategoryFilter->currentIndex() > 0
                                 ? ui->comboCategoryFilter->currentText()
                                 : QString();

    QStringList categories;
    for (const auto& t : manager.getTransactions()) {
        const QString category = t->getCategory().trimmed();
        if (!category.isEmpty() && !categories.contains(category, Qt::CaseInsensitive)) {
            categories << category;
        }
    }
    categories.sort(Qt::CaseInsensitive);

    const QSignalBlocker blocker(ui->comboCategoryFilter);

    ui->comboCategoryFilter->clear();
    ui->comboCategoryFilter->addItem(QStringLiteral("Усі категорії"));
    ui->comboCategoryFilter->addItems(categories);

    const int restored = previous.isEmpty() ? -1 : ui->comboCategoryFilter->findText(previous);
    ui->comboCategoryFilter->setCurrentIndex(restored >= 0 ? restored : 0);
}

void MainWindow::updateSortButtonUi()
{
    ui->btnSortOrder->setText(m_sortAscending ? QStringLiteral("↑") : QStringLiteral("↓"));
    ui->btnSortOrder->setToolTip(m_sortAscending
                                     ? QStringLiteral("Сортування за зростанням (натисніть, щоб змінити)")
                                     : QStringLiteral("Сортування за спаданням (натисніть, щоб змінити)"));

    static constexpr int sortToColumn[] = {0, 4, 2, 1, 3};
    const int sortBy = qBound(0, ui->comboSortBy->currentIndex(), 4);
    ui->tableTransactions->horizontalHeader()->setSortIndicator(
        sortToColumn[sortBy], m_sortAscending ? Qt::AscendingOrder : Qt::DescendingOrder);
}

void MainWindow::onTableHeaderClicked(int logicalIndex)
{
    int targetSort = -1;
    switch (logicalIndex) {
    case 0: targetSort = 0; break; // Дата
    case 1: targetSort = 3; break; // Тип
    case 2: targetSort = 2; break; // Категорія
    case 3: targetSort = 4; break; // Місце
    case 4: targetSort = 1; break; // Сума
    default: return;
    }

    if (ui->comboSortBy->currentIndex() == targetSort) {
        m_sortAscending = !m_sortAscending;
    } else {
        m_sortAscending = (targetSort >= 2); // текст зручніше сортувати А–Я, а дату й суму — від новішого/більшого
        const QSignalBlocker blocker(ui->comboSortBy);
        ui->comboSortBy->setCurrentIndex(targetSort);
    }

    QSettings settings("CashControl", "CashControl");
    settings.setValue("ui/sortBy", ui->comboSortBy->currentIndex());
    settings.setValue("ui/sortAscending", m_sortAscending);

    updateSortButtonUi();
    updateTransactionsTable();
}

void MainWindow::openCategoryFromChart(const QString& category, int typeFilter)
{
    if (m_searchTimer) m_searchTimer->stop();

    {
        const QSignalBlocker b1(ui->editSearch);
        ui->editSearch->clear();
    }
    {
        const QSignalBlocker b2(ui->comboTypeFilter);
        ui->comboTypeFilter->setCurrentIndex(typeFilter);
    }
    {
        const QSignalBlocker b3(ui->comboCategoryFilter);
        const int idx = ui->comboCategoryFilter->findText(category, Qt::MatchFixedString);
        ui->comboCategoryFilter->setCurrentIndex(idx >= 0 ? idx : 0);
    }

    m_dirty[PageTransactions] = true;
    showPage(PageTransactions);
}

void MainWindow::updateTransactionsTable()
{
    const QString query = ui->editSearch->text().trimmed();
    const int typeFilter = ui->comboTypeFilter->currentIndex(); // 0 - усі, 1 - доходи, 2 - витрати
    const QString category = ui->comboCategoryFilter->currentIndex() > 0
                                 ? ui->comboCategoryFilter->currentText()
                                 : QString();
    const Finance::Range range = currentRange();

    const auto& all = manager.getTransactions();

    double income = 0.0;
    double expense = 0.0;
    int inPeriod = 0;

    std::vector<int> shown = manager.filterIndices([&](const Transaction& t) {
        if (!range.contains(t.getDateTime().date())) return false;
        ++inPeriod;

        const bool isInc = isIncome(t);
        if (typeFilter == 1 && !isInc) return false;
        if (typeFilter == 2 && isInc) return false;
        if (!category.isEmpty() && t.getCategory().trimmed().compare(category, Qt::CaseInsensitive) != 0) return false;
        if (!query.isEmpty()
            && !t.getCategory().contains(query, Qt::CaseInsensitive)
            && !t.getDescription().contains(query, Qt::CaseInsensitive)
            && !t.getPlace().contains(query, Qt::CaseInsensitive)) return false;

        (isInc ? income : expense) += t.getAmount();
        return true;
    });

    const int sortBy = ui->comboSortBy->currentIndex();
    const bool asc = m_sortAscending;

    manager.sortIndices(shown, [sortBy, asc](const Transaction& a, const Transaction& b) {
        switch (sortBy) {
        case 1: // Сума
            if (std::fabs(a.getAmount() - b.getAmount()) > 1e-9) {
                return asc ? (a < b) : (b < a);
            }
            break;
        case 2: { // Категорія
            const int cmp = QString::compare(a.getCategory(), b.getCategory(), Qt::CaseInsensitive);
            if (cmp != 0) return asc ? (cmp < 0) : (cmp > 0);
            break;
        }
        case 3: { // Тип
            const bool ia = isIncome(a);
            const bool ib = isIncome(b);
            if (ia != ib) return asc ? ia : ib;
            break;
        }
        case 4: { // Місце
            const int cmp = QString::compare(a.getPlace(), b.getPlace(), Qt::CaseInsensitive);
            if (cmp != 0) return asc ? (cmp < 0) : (cmp > 0);
            break;
        }
        default: // Дата
            break;
        }

        const QDateTime& da = a.getDateTime();
        const QDateTime& db = b.getDateTime();
        if (da.isValid() != db.isValid()) return da.isValid();
        if (sortBy == 0) return asc ? (da < db) : (da > db);
        return da > db;
    });

    fillTable(ui->tableTransactions, manager, shown);

    if (all.empty()) {
        ui->lblTransFooter->setText(QStringLiteral("Операцій ще немає — натисніть «Додати»"));
    } else if (inPeriod == 0) {
        ui->lblTransFooter->setText(QStringLiteral("За вибраний період операцій немає — змініть період зліва внизу"));
    } else if (shown.empty()) {
        ui->lblTransFooter->setText(QStringLiteral("Нічого не знайдено за вибраними фільтрами"));
    } else {
        ui->lblTransFooter->setText(QStringLiteral("Показано: %1 з %2   ·   Доходи: %3   ·   Витрати: %4")
                                        .arg(shown.size()).arg(inPeriod)
                                        .arg(formatMoney(income), formatMoney(expense)));
    }

    ui->btnDeleteTransaction->setEnabled(!shown.empty());
    ui->btnEditTransaction->setEnabled(!shown.empty());
    m_dirty[PageTransactions] = false;
}

void MainWindow::addTransaction()
{
    if (m_dialogOpen) return;
    m_dialogOpen = true;

    AddTransactionDialog dialog(this);
    dialog.setSuggestions(manager);

    const int result = dialog.exec();
    m_dialogOpen = false;

    if (result != QDialog::Accepted) return;

    try {
        manager.addTransaction(dialog.createTransaction());
    } catch (const std::exception& error) {
        QMessageBox::warning(this, "Помилка збереження", QString::fromUtf8(error.what()));
        return;
    }

    saveTransactions();
    refreshAll();
}

void MainWindow::editTransaction(int index)
{
    const auto& all = manager.getTransactions();
    if (index < 0 || size_t(index) >= all.size()) return;

    if (m_dialogOpen) return;
    m_dialogOpen = true;

    AddTransactionDialog dialog(this);
    dialog.setSuggestions(manager);
    dialog.setTransaction(*all[size_t(index)]);

    const int result = dialog.exec();
    m_dialogOpen = false;

    if (result != QDialog::Accepted) return;

    try {
        // Спочатку створюємо нову операцію: якщо дані некоректні, стара залишиться
        auto fresh = dialog.createTransaction();
        manager.removeTransaction(size_t(index));
        manager.addTransaction(std::move(fresh));
    } catch (const std::exception& error) {
        QMessageBox::warning(this, "Помилка збереження", QString::fromUtf8(error.what()));
        refreshAll();
        return;
    }

    saveTransactions();
    refreshAll();
    showToast(QStringLiteral("Зміни збережено"), false);
}

void MainWindow::editFromTable(QTableWidget* table, int row)
{
    const QTableWidgetItem* item = row >= 0 ? table->item(row, 0) : nullptr;
    if (item) editTransaction(item->data(Qt::UserRole).toInt());
}

void MainWindow::editSelectedTransaction()
{
    const int row = ui->tableTransactions->currentRow();
    if (row < 0) {
        QMessageBox::information(this, "Редагування", "Спочатку виберіть операцію в таблиці.");
        return;
    }

    editFromTable(ui->tableTransactions, row);
}

void MainWindow::deleteSelectedTransaction()
{
    const int row = ui->tableTransactions->currentRow();
    const QTableWidgetItem* item = row >= 0 ? ui->tableTransactions->item(row, 0) : nullptr;

    if (!item) {
        QMessageBox::information(this, "Видалення", "Спочатку виберіть операцію в таблиці.");
        return;
    }

    const int index = item->data(Qt::UserRole).toInt();
    const auto& all = manager.getTransactions();
    if (index < 0 || size_t(index) >= all.size()) return;

    // Запам'ятовуємо операцію, щоб її можна було повернути
    const Transaction& t = *all[size_t(index)];
    DeletedTransaction backup;
    backup.income = isIncome(t);
    backup.amount = t.getAmount();
    backup.category = t.getCategory();
    backup.date = t.getDate();
    backup.description = t.getDescription();
    backup.place = t.getPlace();
    backup.currency = t.getCurrency();
    backup.originalAmount = t.getOriginalAmount();
    backup.rate = t.getRate();

    try {
        manager.removeTransaction(size_t(index));
    } catch (const std::exception& error) {
        QMessageBox::warning(this, "Помилка видалення", QString::fromUtf8(error.what()));
        return;
    }

    m_deleted = backup;
    m_hasDeleted = true;

    saveTransactions();
    refreshAll();
    showToast(QStringLiteral("Операцію видалено: %1 · %2").arg(backup.category, formatMoney(backup.amount)), true);
}

bool MainWindow::saveTransactions()
{
    try {
        FileManager::saveTransactions(FileManager::userTransactionsFilePath(currentUser.getID()), manager);
        return true;
    } catch (const std::exception& error) {
        QMessageBox::warning(this, "Помилка збереження", QString::fromUtf8(error.what()));
        return false;
    }
}

void MainWindow::quickAdd()
{
    if (m_dialogOpen) return;

    if (isMinimized()) showNormal();
    show();
    raise();
    activateWindow();

    addTransaction();
}

// ------------------------------------------------------------------ Повідомлення та Undo

void MainWindow::showToast(const QString& text, bool withUndo)
{
    m_hasDeleted = withUndo && m_hasDeleted;

    m_toastLabel->setText(text);
    m_toastUndo->setVisible(withUndo);
    m_toastUndo->setText(QStringLiteral("Скасувати (5)"));

    m_toastLeft = withUndo ? 5 : 3;
    m_toastTimer->start();

    m_toast->show();
    repositionToast();
    m_toast->raise();
}

void MainWindow::hideToast()
{
    m_toastTimer->stop();
    m_toast->hide();
    m_hasDeleted = false;
}

void MainWindow::repositionToast()
{
    if (!m_toast || !m_toast->isVisible()) return;

    m_toast->adjustSize();
    const int x = (ui->stackedWidget->width() - m_toast->width()) / 2;
    m_toast->move(std::max(0, x), 14);
}

void MainWindow::undoDelete()
{
    if (!m_hasDeleted) return;

    try {
        manager.addTransaction(Finance::makeTransaction(m_deleted.income, m_deleted.amount, m_deleted.category,
                                                        m_deleted.date, m_deleted.description, m_deleted.place,
                                                        m_deleted.currency, m_deleted.originalAmount, m_deleted.rate));
    } catch (const std::exception& error) {
        QMessageBox::warning(this, "Помилка відновлення", QString::fromUtf8(error.what()));
        return;
    }

    hideToast();
    saveTransactions();
    refreshAll();
    showToast(QStringLiteral("Операцію повернуто"), false);
}

// ------------------------------------------------------------------ Регулярні платежі

int MainWindow::processRecurring()
{
    const int created = Recurring::generateDue(m_rules, manager, QDateTime::currentDateTime());

    if (created > 0) {
        saveTransactions();
        saveRecurring();
    }

    return created;
}

bool MainWindow::saveRecurring()
{
    QString error;
    if (!Recurring::save(m_rulesPath, m_rules, &error)) {
        QMessageBox::warning(this, "Помилка збереження", error);
        return false;
    }
    return true;
}

void MainWindow::updateRecurringTable()
{
    QTableWidget* table = ui->tableRecurring;

    table->setUpdatesEnabled(false);
    table->clearContents();
    table->setRowCount(m_rules.size());

    double monthlyExpense = 0.0, monthlyIncome = 0.0;

    for (int row = 0; row < m_rules.size(); ++row) {
        const RecurringRule& r = m_rules[row];
        const QColor color = r.income ? Theme::incomeText() : Theme::expenseText();

        auto* dayItem = makeItem(QStringLiteral("%1-го").arg(r.day));
        dayItem->setData(Qt::UserRole, row);
        table->setItem(row, 0, dayItem);
        table->setItem(row, 1, makeItem(r.income ? "Дохід" : "Витрата", Qt::AlignLeft | Qt::AlignVCenter, color));
        table->setItem(row, 2, categoryItem(r.category));
        table->setItem(row, 3, makeItem((r.income ? "+ " : "− ") + formatMoney(r.amount),
                                        Qt::AlignRight | Qt::AlignVCenter, color));
        table->setItem(row, 4, makeItem(r.description));
        table->setItem(row, 5, makeItem(r.start.toString("dd.MM.yyyy")));

        (r.income ? monthlyIncome : monthlyExpense) += r.amount;
    }

    table->setUpdatesEnabled(true);

    ui->btnEditRecurring->setEnabled(!m_rules.isEmpty());
    ui->btnDeleteRecurring->setEnabled(!m_rules.isEmpty());

    ui->lblRecurringFooter->setText(m_rules.isEmpty()
        ? QStringLiteral("Регулярних платежів ще немає — натисніть «Новий платіж»")
        : QStringLiteral("Щомісяця:   доходи %1   ·   витрати %2")
              .arg(formatMoney(monthlyIncome), formatMoney(monthlyExpense)));
}

void MainWindow::addRecurring()
{
    RecurringDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) return;

    m_rules.append(dialog.rule());
    const int created = processRecurring(); // платежі за минулі дні від дати початку
    saveRecurring();

    refreshAll();
    if (created > 0) showToast(QStringLiteral("Додано регулярних платежів: %1").arg(created), false);
}

void MainWindow::editRecurring()
{
    const int row = ui->tableRecurring->currentRow();
    const QTableWidgetItem* item = row >= 0 ? ui->tableRecurring->item(row, 0) : nullptr;
    if (!item) {
        QMessageBox::information(this, "Редагування", "Спочатку виберіть платіж у таблиці.");
        return;
    }

    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_rules.size()) return;

    RecurringDialog dialog(this);
    dialog.setRule(m_rules[index]);
    if (dialog.exec() != QDialog::Accepted) return;

    m_rules[index] = dialog.rule();
    const int created = processRecurring();
    saveRecurring();

    refreshAll();
    if (created > 0) showToast(QStringLiteral("Додано регулярних платежів: %1").arg(created), false);
}

void MainWindow::deleteRecurring()
{
    const int row = ui->tableRecurring->currentRow();
    const QTableWidgetItem* item = row >= 0 ? ui->tableRecurring->item(row, 0) : nullptr;
    if (!item) {
        QMessageBox::information(this, "Видалення", "Спочатку виберіть платіж у таблиці.");
        return;
    }

    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_rules.size()) return;

    QMessageBox box(QMessageBox::Question, "Видалення платежу",
                    QStringLiteral("Видалити регулярний платіж «%1»?").arg(m_rules[index].category),
                    QMessageBox::NoButton, this);
    box.setInformativeText("Уже створені операції залишаться в історії.");
    QPushButton* cancel = box.addButton("Скасувати", QMessageBox::RejectRole);
    QPushButton* remove = box.addButton("Видалити", QMessageBox::DestructiveRole);
    box.setDefaultButton(cancel);
    box.exec();

    if (box.clickedButton() != remove) return;

    m_rules.removeAt(index);
    saveRecurring();
    refreshAll();
}

// ------------------------------------------------------------------ Статистика

void MainWindow::updateStatistics()
{
    const Finance::Range range = currentRange();
    const Finance::Totals totals = Finance::totals(manager, range);

    ui->lblStatIncome->setText(formatMoney(totals.income));
    ui->lblStatExpense->setText(formatMoney(totals.expense));
    ui->lblStatBalance->setText(formatMoney(totals.balance()));
    ui->lblStatCount->setText(QString::number(totals.count));

    ui->donutStatExpenses->setData(Finance::categoryTotals(manager, false, range), 6);
    ui->donutStatIncome->setData(Finance::categoryTotals(manager, true, range), 6);

    const QDate today = QDate::currentDate();
    const QDate endMonth = (range.to.isValid() && range.to < today) ? range.to : today;

    QStringList labels;
    QVector<double> incomeSeries, expenseSeries;
    Finance::monthlySeries(manager, endMonth, 12, labels, incomeSeries, expenseSeries);
    ui->barYear->setData(labels, incomeSeries, expenseSeries);

    // Топ-5 найбільших витрат періоду
    const auto top = Finance::topExpenses(manager, range, 5);
    ui->tableTop->clearContents();
    ui->tableTop->setRowCount(top.size());
    for (int row = 0; row < top.size(); ++row) {
        const Finance::TopItem& item = top[row];
        ui->tableTop->setItem(row, 0, makeItem(item.date.toString("dd.MM.yyyy")));
        ui->tableTop->setItem(row, 1, categoryItem(item.category));
        ui->tableTop->setItem(row, 2, makeItem(item.place.isEmpty() ? item.description
                                               : (item.description.isEmpty() ? item.place
                                                                             : item.place + QStringLiteral(" · ") + item.description)));
        ui->tableTop->setItem(row, 3, makeItem(formatMoney(item.amount), Qt::AlignRight | Qt::AlignVCenter,
                                               Theme::expenseText()));
    }
    fitTableHeight(ui->tableTop, 3);

    // Середній чек за категоріями
    const auto stats = Finance::expenseStats(manager, range);
    ui->tableAvg->clearContents();
    ui->tableAvg->setRowCount(stats.size());
    for (int row = 0; row < stats.size(); ++row) {
        const Finance::CategoryStat& s = stats[row];
        ui->tableAvg->setItem(row, 0, categoryItem(s.name));
        ui->tableAvg->setItem(row, 1, makeItem(QString::number(s.count), Qt::AlignRight | Qt::AlignVCenter));
        ui->tableAvg->setItem(row, 2, makeItem(formatMoney(s.average()), Qt::AlignRight | Qt::AlignVCenter));
        ui->tableAvg->setItem(row, 3, makeItem(formatMoney(s.sum), Qt::AlignRight | Qt::AlignVCenter));
    }
    fitTableHeight(ui->tableAvg, 3);

    updateInsights();
}

void MainWindow::updateInsights()
{
    const QDate today = QDate::currentDate();
    const Finance::Range month = Finance::monthRange(today.year(), today.month());
    const Finance::Totals now = Finance::totals(manager, {month.from, today});

    const QColor bad = Theme::expenseText();
    const QColor good = Theme::incomeText();

    // --- Прогноз до кінця місяця
    QString forecast;
    if (now.expense <= 0.0) {
        forecast = QStringLiteral("У цьому місяці ще немає витрат — прогноз з'явиться після перших операцій.");
    } else {
        const int daysInMonth = today.daysInMonth();
        const double perDay = now.expense / today.day();
        const double remaining = perDay * (daysInMonth - today.day());
        const double endBalance = manager.getBalance() - remaining;

        forecast = QStringLiteral("Витрачено <b>%1</b> за %2 дн. — у середньому <b>%3</b> на день.<br>")
                       .arg(formatMoney(now.expense).toHtmlEscaped()).arg(today.day())
                       .arg(formatMoney(perDay).toHtmlEscaped());

        if (today.day() >= daysInMonth) {
            forecast += QStringLiteral("Місяць завершується. Поточний баланс: <b>%1</b>.")
                            .arg(formatMoney(manager.getBalance()).toHtmlEscaped());
        } else if (endBalance >= 0.0) {
            forecast += QStringLiteral("При такому темпі витрат до кінця місяця залишиться %1.")
                            .arg(coloredSpan(QStringLiteral("~") + formatMoney(endBalance), good));
        } else {
            forecast += QStringLiteral("При такому темпі баланс піде в мінус: %1. Варто скоротити витрати.")
                            .arg(coloredSpan(QStringLiteral("~") + formatMoney(endBalance), bad));
        }
    }
    ui->lblForecast->setText(forecast);

    // --- Порівняння з минулим місяцем (за ті самі дні)
    const QDate prevFirst = month.from.addMonths(-1);
    const QDate prevTo = std::min(prevFirst.addDays(today.day() - 1), prevFirst.addMonths(1).addDays(-1));
    const Finance::Range prevRange{prevFirst, prevTo};
    const Finance::Totals before = Finance::totals(manager, prevRange);

    QString compare;
    if (before.count == 0 && now.count == 0) {
        compare = QStringLiteral("Поки що немає даних для порівняння.");
    } else if (before.count == 0) {
        compare = QStringLiteral("У минулому місяці за цей період операцій не було — порівнювати ще нема з чим.");
    } else {
        const auto line = [&](const QString& title, double cur, double prev, bool expenseLike) {
            const QString text = Finance::changeText(cur, prev);
            const bool up = cur > prev + 0.005;
            const bool down = cur < prev - 0.005;
            const QColor color = (up == expenseLike) && (up || down) ? bad : good;
            return QStringLiteral("%1: <b>%2</b> — %3 <span style=\"color:gray;\">(було %4)</span><br>")
                .arg(title, formatMoney(cur).toHtmlEscaped(),
                     (up || down) ? coloredSpan(text, color) : text.toHtmlEscaped(),
                     formatMoney(prev).toHtmlEscaped());
        };

        compare = line(QStringLiteral("Витрати"), now.expense, before.expense, true);
        compare += line(QStringLiteral("Доходи"), now.income, before.income, false);

        int shown = 0;
        for (const Finance::CategoryChange& c : Finance::categoryChanges(manager, {month.from, today}, prevRange)) {
            if (shown >= 3 || std::fabs(c.delta()) < 0.005) break;

            const bool more = c.delta() > 0;
            compare += QStringLiteral("• %1: %2 (%3%4)<br>")
                           .arg(c.name.toHtmlEscaped(),
                                coloredSpan(Finance::changeText(c.current, c.previous), more ? bad : good),
                                more ? QStringLiteral("+") : QStringLiteral("−"),
                                formatMoney(std::fabs(c.delta())).toHtmlEscaped());
            ++shown;
        }
        compare += QStringLiteral("<span style=\"color:gray;\">Порівняно з тими самими днями минулого місяця</span>");
    }
    ui->lblCompare->setText(compare);
}

// ------------------------------------------------------------------ PDF

void MainWindow::exportToPdf()
{
    if (manager.getTransactions().empty()) {
        QMessageBox::information(this, "Звіт у PDF", "Поки що немає операцій для звіту.");
        return;
    }

    // Місяці, у яких є операції (нові першими) + поточний, а також межі даних
    QSet<QString> keys;
    keys.insert(QDate::currentDate().toString("yyyy-MM"));
    QDate firstDate, lastDate;
    for (const auto& t : manager.getTransactions()) {
        const QDateTime& dt = t->getDateTime();
        if (!dt.isValid()) continue;

        keys.insert(dt.date().toString("yyyy-MM"));
        if (!firstDate.isValid() || dt.date() < firstDate) firstDate = dt.date();
        if (!lastDate.isValid() || dt.date() > lastDate) lastDate = dt.date();
    }
    QStringList sorted = keys.values();
    std::sort(sorted.begin(), sorted.end(), std::greater<QString>());

    QStringList titles;
    for (const QString& key : sorted) {
        titles << QStringLiteral("%1 %2").arg(Finance::monthName(key.mid(5).toInt())).arg(key.left(4));
    }

    // Додаткові варіанти після списку місяців
    const QString optionCurrent = QStringLiteral("Вибраний у програмі період: ") + periodDescription();
    const QString optionAll = QStringLiteral("Весь час");
    const QString optionCustom = QStringLiteral("Свій діапазон дат…");

    QStringList choices = titles;
    if (m_periodIndex != 0) choices << optionCurrent;
    choices << optionAll << optionCustom;

    QInputDialog chooser(this);
    chooser.setWindowTitle("Звіт у PDF");
    chooser.setLabelText("За який період створити звіт?");
    chooser.setComboBoxItems(choices);
    chooser.setOkButtonText("Далі");
    chooser.setCancelButtonText("Скасувати");
    if (chooser.exec() != QDialog::Accepted) return;

    const QString choice = chooser.textValue();
    Finance::Range range;
    QString fileSuffix;

    const int monthIndex = titles.indexOf(choice);
    if (monthIndex >= 0) {
        range = Finance::monthRange(sorted[monthIndex].left(4).toInt(), sorted[monthIndex].mid(5).toInt());
        fileSuffix = sorted[monthIndex];
    } else if (choice == optionCurrent) {
        range = currentRange();
        // Межі, які не задано (наприклад, «Весь час»), беремо з даних
        if (!range.from.isValid()) range.from = firstDate;
        if (!range.to.isValid()) range.to = lastDate;
    } else if (choice == optionAll) {
        range = {firstDate, qMax(lastDate, QDate::currentDate())};
    } else if (choice == optionCustom) {
        PeriodDialog dialog(m_customFrom, m_customTo, this);
        if (dialog.exec() != QDialog::Accepted) return;
        range = {dialog.from(), dialog.to()};
    } else {
        return;
    }

    if (fileSuffix.isEmpty()) {
        fileSuffix = QStringLiteral("%1_%2").arg(range.from.toString("yyyy-MM-dd"), range.to.toString("yyyy-MM-dd"));
    }

    const QString defaultName = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                                    .filePath(QStringLiteral("CashControl_звіт_%1.pdf").arg(fileSuffix));
    QString path = QFileDialog::getSaveFileName(this, "Зберегти звіт у PDF", defaultName, "PDF (*.pdf)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".pdf", Qt::CaseInsensitive)) path += ".pdf";

    QString error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = ReportGenerator::generateReport(path, manager, currentUser.getUsername(), range, &error);
    QApplication::restoreOverrideCursor();

    if (!ok) {
        QMessageBox::warning(this, "Помилка створення звіту", error);
        return;
    }

    QMessageBox box(QMessageBox::Information, "Звіт створено",
                    "Звіт збережено:\n" + QDir::toNativeSeparators(path), QMessageBox::NoButton, this);
    box.addButton("Закрити", QMessageBox::RejectRole);
    QPushButton* open = box.addButton("Відкрити файл", QMessageBox::AcceptRole);
    box.setDefaultButton(open);
    box.exec();

    if (box.clickedButton() == open) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// ------------------------------------------------------------------ Excel

void MainWindow::exportToExcel()
{
    if (manager.getTransactions().empty()) {
        QMessageBox::information(this, "Експорт в Excel", "Поки що немає операцій для експорту.");
        return;
    }

    const QString defaultName = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                                    .filePath(QStringLiteral("CashControl_%1.xlsx")
                                                  .arg(QDate::currentDate().toString("yyyy-MM-dd")));

    QString path = QFileDialog::getSaveFileName(this, "Експорт виписки в Excel", defaultName,
                                                "Книга Excel (*.xlsx)");
    if (path.isEmpty()) return;

    if (!path.endsWith(".xlsx", Qt::CaseInsensitive)) path += ".xlsx";

    QString error;
    if (!ExcelExporter::exportTransactions(path, manager, currentUser.getUsername(), &error)) {
        QMessageBox::warning(this, "Помилка експорту", error);
        return;
    }

    QMessageBox box(QMessageBox::Information, "Експорт завершено",
                    "Виписку збережено:\n" + QDir::toNativeSeparators(path), QMessageBox::NoButton, this);
    box.addButton("Закрити", QMessageBox::RejectRole);
    QPushButton* open = box.addButton("Відкрити файл", QMessageBox::AcceptRole);
    box.setDefaultButton(open);
    box.exec();

    if (box.clickedButton() == open) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// ------------------------------------------------------------------ Імпорт з Excel / CSV

void MainWindow::importFromFile()
{
    const QString startDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);

    const QString path = QFileDialog::getOpenFileName(
        this, "Імпорт операцій з Excel / CSV", startDir,
        "Таблиці (*.xlsx *.csv *.tsv *.txt);;Книга Excel (*.xlsx);;CSV (*.csv *.tsv *.txt);;Усі файли (*)");

    if (path.isEmpty()) return;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const ImportResult result = TransactionImporter::importFile(path);
    QApplication::restoreOverrideCursor();

    if (!result.ok()) {
        QMessageBox::warning(this, "Імпорт не вдався", result.error);
        return;
    }

    importRows(result.rows, result.format, result.skipped, 0);
}

// Спільна частина імпорту (файл і monobank): пропуск дублікатів, підтвердження, додавання
void MainWindow::importRows(const QVector<ImportedRow>& rows, const QString& source, int skippedInvalid, int skippedPending)
{
    // Операції, які вже є в програмі, пропускаємо - так імпорт можна безпечно повторювати
    QSet<QString> known;
    for (const auto& t : manager.getTransactions()) {
        known.insert(TransactionImporter::duplicateKey(Finance::isIncome(*t), t->getDateTime(), t->getAmount(),
                                                       t->getCategory(), t->getDescription(), t->getPlace()));
    }

    QVector<ImportedRow> fresh;
    int duplicates = 0;
    double incomeSum = 0.0, expenseSum = 0.0;
    int incomeCount = 0, expenseCount = 0;

    for (const ImportedRow& row : rows) {
        const QString key = TransactionImporter::duplicateKey(row.income, row.date, row.amount,
                                                              row.category, row.description, row.place);
        if (known.contains(key)) {
            ++duplicates;
            continue;
        }

        fresh.append(row);
        if (row.income) { incomeSum += row.amount; ++incomeCount; }
        else            { expenseSum += row.amount; ++expenseCount; }
    }

    QString notes;
    if (duplicates > 0) notes += QStringLiteral("\nУже є в програмі (пропущено): %1").arg(duplicates);
    if (skippedInvalid > 0) notes += QStringLiteral("\nНекоректних рядків (пропущено): %1").arg(skippedInvalid);
    if (skippedPending > 0) notes += QStringLiteral("\nЩе не проведених операцій (пропущено): %1").arg(skippedPending);

    if (fresh.isEmpty()) {
        QMessageBox::information(this, "Імпорт",
                                 "Нових операцій для імпорту не знайдено." + notes);
        return;
    }

    // Підтвердження зі зведенням і прикладом перших рядків
    QStringList preview;
    for (int i = 0; i < fresh.size() && i < 10; ++i) {
        const ImportedRow& row = fresh.at(i);
        const QString what = row.place.isEmpty() ? row.description
                                                 : (row.description.isEmpty() ? row.place : row.place + " · " + row.description);
        preview << QStringLiteral("%1   %2 %3   %4%5")
                       .arg(row.date.toString("dd.MM.yyyy HH:mm"),
                            row.income ? QStringLiteral("+") : QStringLiteral("−"),
                            Finance::formatMoney(row.amount), row.category,
                            what.isEmpty() ? QString() : QStringLiteral(" — ") + what);
    }
    if (fresh.size() > 10) preview << QStringLiteral("… і ще %1").arg(fresh.size() - 10);

    QMessageBox box(QMessageBox::Question, "Імпорт операцій",
                    QStringLiteral("Знайдено нових операцій: %1\n\n"
                                   "Доходи:   %2  (%3)\nВитрати:  %4  (%5)")
                            .arg(fresh.size())
                            .arg(Finance::formatMoney(incomeSum)).arg(incomeCount)
                            .arg(Finance::formatMoney(expenseSum)).arg(expenseCount)
                        + (notes.isEmpty() ? QString() : "\n" + notes),
                    QMessageBox::NoButton, this);
    box.setInformativeText(QStringLiteral("Джерело: %1\nДодати ці операції до вашого списку?").arg(source));
    box.setDetailedText(preview.join('\n'));
    QPushButton* cancel = box.addButton("Скасувати", QMessageBox::RejectRole);
    QPushButton* confirm = box.addButton("Імпортувати", QMessageBox::AcceptRole);
    box.setDefaultButton(confirm);
    box.setEscapeButton(cancel);
    box.exec();

    if (box.clickedButton() != confirm) return;

    try {
        for (const ImportedRow& row : fresh) {
            manager.addTransaction(Finance::makeTransaction(row.income, row.amount, row.category,
                                                            row.date.toString("dd.MM.yyyy HH:mm:ss"),
                                                            row.description, row.place, row.currency,
                                                            row.originalAmount, row.rate));
        }
    } catch (const std::exception& error) {
        QMessageBox::warning(this, "Помилка імпорту", QString::fromUtf8(error.what()));
        refreshAll();
        return;
    }

    saveTransactions();
    refreshAll();
    showPage(PageTransactions);

    QMessageBox::information(this, "Імпорт завершено",
                             QStringLiteral("Додано операцій: %1").arg(fresh.size()));
}

// ------------------------------------------------------------------ monobank

namespace {
QString tokenKey(int userId) { return QStringLiteral("monobank/token_%1").arg(userId); }
}

void MainWindow::loadMonobankToken()
{
    // Токен зберігається в QSettings (на Windows - реєстр поточного користувача).
    // Для більшого захисту можна використати сховище облікових даних ОС (QtKeychain).
    QSettings settings("CashControl", "CashControl");
    const QString token = settings.value(tokenKey(currentUser.getID())).toString();

    ui->editMonoToken->setText(token);
    ui->lblMonoStatus->setText(token.isEmpty()
                                   ? QStringLiteral("Ключ не вказано")
                                   : QStringLiteral("Ключ збережено. Можна імпортувати операції."));
}

void MainWindow::saveMonobankToken()
{
    const QString token = ui->editMonoToken->text().trimmed();

    QSettings settings("CashControl", "CashControl");

    if (token.isEmpty()) {
        settings.remove(tokenKey(currentUser.getID()));
        ui->lblMonoStatus->setText(QStringLiteral("Ключ видалено"));
        return;
    }

    settings.setValue(tokenKey(currentUser.getID()), token);
    ui->lblMonoStatus->setText(QStringLiteral("Ключ збережено. Можна імпортувати операції."));
}

void MainWindow::importFromMonobank()
{
    const QString token = ui->editMonoToken->text().trimmed();

    if (token.isEmpty()) {
        QMessageBox::information(this, "monobank", "Спочатку додайте API-ключ і збережіть його.");
        ui->editMonoToken->setFocus();
        return;
    }

    // Використаний токен запам'ятовуємо, щоб не вводити його повторно
    saveMonobankToken();

    MonobankImportDialog dialog(token, this);
    if (dialog.exec() != QDialog::Accepted) return;

    if (dialog.rows().isEmpty()) {
        QMessageBox::information(this, "monobank",
                                 "За вибраний період операцій не знайдено.");
        return;
    }

    importRows(dialog.rows(), QStringLiteral("monobank, ") + dialog.accountTitle(), 0, dialog.skippedHold());
}

// ------------------------------------------------------------------ Про програму

void MainWindow::showAbout()
{
    QMessageBox::about(this, "Про програму CashControl",
                       "<h3>CashControl</h3>"
                       "<p>Персональний облік доходів і витрат.</p>"
                       "<p>Версія 1.1<br>Побудовано на Qt " + QString::fromLatin1(qVersion()) + "</p>"
                       "<p style=\"color:#667085\">Діаграми, експорт у Excel та інтеграція з monobank — "
                       "у розділах «Головна», «Статистика» і «Налаштування».</p>");
}
