#ifndef REPORTGENERATOR_H
#define REPORTGENERATOR_H

#include <QString>

#include "finance.h"

// Звіт за місяць у форматі PDF (для друку або показу)
namespace ReportGenerator {

bool generateMonthlyReport(const QString& path, const TransactionManager& manager,
                           const QString& userName, int year, int month, QString* error = nullptr);

// Звіт за довільний період (обидві межі обов'язкові)
bool generateReport(const QString& path, const TransactionManager& manager,
                    const QString& userName, const Finance::Range& range, QString* error = nullptr);

} // namespace ReportGenerator

#endif // REPORTGENERATOR_H
