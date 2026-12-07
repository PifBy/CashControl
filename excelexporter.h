#ifndef EXCELEXPORTER_H
#define EXCELEXPORTER_H

#include <QString>

class TransactionManager;

// Записує виписку у справжній файл Excel (.xlsx) без сторонніх бібліотек:
// .xlsx - це zip-архів з XML, тому достатньо простого zip-writer'а (без стиснення).
class ExcelExporter
{
public:
    // Повертає true, якщо файл збережено. Інакше - false і текст помилки в errorMessage.
    static bool exportTransactions(const QString& filePath,
                                   const TransactionManager& manager,
                                   const QString& userName,
                                   QString* errorMessage = nullptr);
};

#endif // EXCELEXPORTER_H
