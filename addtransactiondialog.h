#ifndef ADDTRANSACTIONDIALOG_H
#define ADDTRANSACTIONDIALOG_H

#include <QDialog>
#include <QHash>
#include <QStringList>
#include <memory>

#include "transaction.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QWidget;
class NbuRates;
class TransactionManager;

namespace Ui {
class AddTransactionDialog;
}

class AddTransactionDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AddTransactionDialog(QWidget *parent = nullptr);
    ~AddTransactionDialog();

    std::unique_ptr<Transaction> createTransaction() const;

    // Режим редагування: поля заповнюються даними наявної операції
    void setTransaction(const Transaction& transaction);
    bool isEditMode() const { return m_editMode; }

    // Автопідказки категорій, місць і описів з історії операцій
    void setSuggestions(const TransactionManager& manager);

private:
    Ui::AddTransactionDialog *ui;
    bool m_editMode = false;

    // Додаткові поля (будуються в коді)
    QComboBox* m_currency = nullptr;
    QWidget* m_foreignBox = nullptr;
    QDoubleSpinBox* m_rate = nullptr;
    QPushButton* m_refreshRate = nullptr;
    QLabel* m_convertedLabel = nullptr;
    QLineEdit* m_place = nullptr;
    NbuRates* m_nbu = nullptr;

    bool m_loading = false;           // true, поки поля заповнюються програмно
    bool m_fetching = false;          // чекаємо відповіді НБУ
    bool m_rateManual = false;        // курс введено вручну
    bool m_categoryAutofilled = false;
    QString m_rateNote;               // звідки взято курс

    QHash<QString, QString> m_placeCategory;   // місце (нижній регістр) -> найчастіша категорія

    void buildExtraFields();
    void refreshAddButton();
    void onCurrencyChanged(bool fetchRate = true);
    void requestRate();
    void updateConverted();
    void applyPlaceSuggestion(const QString& place);
    bool isForeign() const;
    double amountInUah() const;
};

#endif // ADDTRANSACTIONDIALOG_H
