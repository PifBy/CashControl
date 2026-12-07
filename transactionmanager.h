#ifndef TRANSACTIONMANAGER_H
#define TRANSACTIONMANAGER_H

#include <algorithm>
#include <memory>
#include <vector>

#include <QString>

#include "transaction.h"

class TransactionManager
{
private:
    std::vector<std::unique_ptr<Transaction>> transactions;
public:
    TransactionManager();

    void addTransaction(std::unique_ptr<Transaction> transaction);
    void removeTransaction(size_t index);
    void clearTransactions();

    const std::vector<std::unique_ptr<Transaction>>& getTransactions() const;

    std::vector<const Transaction*> searchTransactions(const QString& text) const;
    std::vector<const Transaction*> filterByType(const QString& type) const;
    std::vector<const Transaction*> filterByCategory(const QString& category) const;

    void sortByAmount(bool ascending = true);

    // Універсальні фільтрація, підсумок і сортування за довільною умовою
    template <typename Predicate>
    std::vector<int> filterIndices(Predicate predicate) const
    {
        std::vector<int> result;
        result.reserve(transactions.size());
        for (size_t i = 0; i < transactions.size(); ++i) {
            if (predicate(*transactions[i])) {
                result.push_back(int(i));
            }
        }
        return result;
    }

    template <typename Predicate>
    double sumMatching(Predicate predicate) const
    {
        double total = 0.0;
        for (const auto& transaction : transactions) {
            if (predicate(*transaction)) {
                total += transaction->getAmount();
            }
        }
        return total;
    }

    template <typename Comparator>
    void sortIndices(std::vector<int>& indices, Comparator lessThan) const
    {
        std::stable_sort(indices.begin(), indices.end(), [this, &lessThan](int a, int b) {
            return lessThan(*transactions[size_t(a)], *transactions[size_t(b)]);
        });
    }

    double getTotalIncome() const;
    double getTotalExpense() const;
    double getBalance() const;
};

#endif // TRANSACTIONMANAGER_H
