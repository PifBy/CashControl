#ifndef FILEMANAGER_H
#define FILEMANAGER_H

#include <QString>
#include "transactionmanager.h"

class FileManager
{
public:
    static QString userTransactionsFilePath(int userID);
    static void saveTransactions(const QString& fileName, const TransactionManager& manager);
    static void loadTransactions(const QString& fileName, TransactionManager& manager);
};

#endif // FILEMANAGER_H
