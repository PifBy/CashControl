#include "transactionmanager.h"

#include <utility>

#include <algorithm>
#include <stdexcept>

TransactionManager::TransactionManager() {}

void TransactionManager::addTransaction(
    std::unique_ptr<Transaction> transaction)
{
    if (transaction == nullptr)
    {
        throw std::invalid_argument("Transaction can`t be null");
    }

    transactions.push_back(std::move(transaction));
}

void TransactionManager::removeTransaction(size_t index)
{
    if (index >= transactions.size())
    {
        throw std::out_of_range("Transaction index is out of range");
    }

    transactions.erase(transactions.begin() + index);
}

void TransactionManager::clearTransactions()
{
    transactions.clear();
}

const std::vector<std::unique_ptr<Transaction>>& TransactionManager::getTransactions() const {
    return transactions;
}

std::vector<const Transaction*>TransactionManager::searchTransactions(const QString& text) const {
    std::vector<const Transaction*> result;

    for (const auto& transaction : transactions) {
        if (transaction -> getCategory().contains(text, Qt::CaseInsensitive)
            || transaction->getDescription().contains(text,Qt::CaseInsensitive)) {
            result.push_back(transaction.get());
        }
    }

    return result;
}

std::vector<const Transaction*>TransactionManager::filterByType(const QString& type) const {
    std::vector<const Transaction*> result;

    for (const auto& transaction : transactions) {
        if (transaction -> getType().compare(type, Qt::CaseInsensitive) == 0) {
            result.push_back(transaction.get());
        }
    }

    return result;
}

std::vector<const Transaction*>TransactionManager::filterByCategory(const QString& category) const {
    std::vector<const Transaction*> result;

    for (const auto& transaction : transactions) {
        if (transaction -> getCategory().compare(category, Qt::CaseInsensitive) == 0) {
            result.push_back(transaction.get());
        }
    }

    return result;
}

void TransactionManager::sortByAmount(bool ascending) {
    std::sort(
        transactions.begin(),
        transactions.end(),

        [ascending](
        const std::unique_ptr<Transaction>& first,
        const std::unique_ptr<Transaction>& second) {

        if (ascending) {
            return *first < *second;
        }

        return *second < *first;

        }
    );
}

double TransactionManager::getTotalIncome() const {
    return sumMatching([](const Transaction& transaction) {
        return transaction.getType() == QLatin1String("Income");
    });
}

double TransactionManager::getTotalExpense() const {
    return sumMatching([](const Transaction& transaction) {
        return transaction.getType() == QLatin1String("Expense");
    });
}

double TransactionManager::getBalance() const {
    double total = 0.0;

    for (const auto& transaction : transactions) {
        total += transaction->signedAmount();
    }

    return total;
}