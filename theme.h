#ifndef THEME_H
#define THEME_H

#include <QColor>
#include <QIcon>
#include <QString>

// Спільна тема програми: світла / темна, кольори діаграм і категорій.
// Світла таблиця стилів (QSS) залишається єдиним джерелом правди, а темна
// будується з неї автоматичною заміною кольорів (див. toDark).
namespace Theme {

bool isDark();
void setDark(bool dark);

// Перетворює світлий QSS на темний (кольори фону, тексту й рамок)
QString toDark(const QString& lightQss);

// Повертає QSS відповідно до поточної теми
QString styled(const QString& lightQss);

// Базовий (світлий) QSS для діалогів, створених у коді
QString dialogQss();

// Кольори для малювання діаграм
QColor text();
QColor muted();
QColor grid();
QColor income();
QColor expense();

// Кольори тексту сум у таблицях
QColor incomeText();
QColor expenseText();

// Один колір на категорію - однаковий у діаграмах, таблицях і звіті
QColor categoryColor(const QString& category);
QIcon categoryDot(const QString& category, int size = 12);

// Тимчасово перемикає тему (потрібно, наприклад, для світлої діаграми в PDF)
class ScopedMode
{
public:
    explicit ScopedMode(bool dark);
    ~ScopedMode();

private:
    bool m_previous;
};

} // namespace Theme

#endif // THEME_H
