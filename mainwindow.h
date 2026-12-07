#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDate>
#include <QMainWindow>
#include <QVector>

#include "finance.h"
#include "transactionimporter.h"
#include "recurring.h"
#include "transactionmanager.h"
#include "user.h"

class GlobalHotkey;
class QFrame;
class QLabel;
class QPushButton;
class QTableWidget;
class QTimer;

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(const User& user, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    Ui::MainWindow *ui;

    User currentUser;
    TransactionManager manager;

    // Сторінки стека (порядок як у mainwindow.ui)
    enum Page { PageDashboard = 0, PageTransactions, PageStatistics, PageRecurring, PageSettings };

    // Тема
    QString m_lightQss;
    QString m_darkQss;

    // Період
    int m_periodIndex = 0;
    QDate m_customFrom;
    QDate m_customTo;

    // Сортування та пошук
    QTimer* m_searchTimer = nullptr;
    bool m_sortAscending = false;
    bool m_dirty[5] = {true, true, true, true, false};

    // Регулярні платежі
    QVector<RecurringRule> m_rules;
    QString m_rulesPath;

    // Гаряча клавіша й стан діалогу
    GlobalHotkey* m_hotkey = nullptr;
    bool m_dialogOpen = false;

    // Скасування видалення
    struct DeletedTransaction
    {
        bool income = false;
        double amount = 0.0;
        QString category;
        QString date;
        QString description;
        QString place;
        QString currency = QStringLiteral("UAH");
        double originalAmount = 0.0;
        double rate = 1.0;
    };
    DeletedTransaction m_deleted;
    bool m_hasDeleted = false;
    QFrame* m_toast = nullptr;
    QLabel* m_toastLabel = nullptr;
    QPushButton* m_toastUndo = nullptr;
    QTimer* m_toastTimer = nullptr;
    int m_toastLeft = 0;

    void setupTable(QTableWidget* table);
    void setupToast();
    void setupConnections();
    void showPage(int index);

    // Тема
    void applyTheme(bool dark);

    // Період
    Finance::Range currentRange() const;
    QString periodDescription() const;
    void onPeriodChanged(int index);

    void refreshAll();
    void refreshCurrentPage();
    void updateDashboard();
    void updateTransactionsTable();
    void updateStatistics();
    void updateInsights();
    void updateRecurringTable();
    void updateCategoryFilter();
    void updateSortButtonUi();
    void onTableHeaderClicked(int logicalIndex);
    void openCategoryFromChart(const QString& category, int typeFilter);

    void addTransaction();
    void editTransaction(int managerIndex);
    void editFromTable(QTableWidget* table, int row);
    void editSelectedTransaction();
    void deleteSelectedTransaction();
    bool saveTransactions();

    // Undo і повідомлення
    void showToast(const QString& text, bool withUndo);
    void hideToast();
    void repositionToast();
    void undoDelete();

    // Регулярні платежі
    int processRecurring();
    bool saveRecurring();
    void addRecurring();
    void editRecurring();
    void deleteRecurring();

    void exportToExcel();
    void exportToPdf();
    void importFromFile();
    void importRows(const QVector<ImportedRow>& rows, const QString& source, int skippedInvalid, int skippedPending);
    void quickAdd();

    void loadMonobankToken();
    void saveMonobankToken();
    void importFromMonobank();

    void showAbout();
};
#endif // MAINWINDOW_H
