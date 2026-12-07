#include "reportgenerator.h"

#include "chartwidgets.h"
#include "finance.h"
#include "theme.h"

#include <QBuffer>
#include <QDate>
#include <QFile>
#include <QFont>
#include <QImage>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPixmap>
#include <QRegion>
#include <QTextDocument>
#include <QUrl>

#include <algorithm>
#include <cmath>

using namespace Finance;

namespace {

QString esc(const QString& text) { return text.toHtmlEscaped(); }

QString placeAndDescription(const QString& place, const QString& description)
{
    if (place.isEmpty()) return description;
    return description.isEmpty() ? place : place + QStringLiteral(" · ") + description;
}

QString num(double v) { return esc(formatMoney(v)); }

QImage renderDonut(const QVector<QPair<QString, double>>& items)
{
    Theme::ScopedMode light(false); // у звіті завжди світла гама

    DonutChart chart;
    chart.setData(items, 6);

    const QSize logical(520, 240);
    chart.resize(logical);

    const qreal scale = 3.0;
    QImage image(logical * scale, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);

    QPainter painter(&image);
    painter.scale(scale, scale);
    chart.render(&painter, QPoint(), QRegion(), QWidget::RenderFlags()); // без фону вікна
    painter.end();

    return image;
}

QString statCell(const QString& caption, const QString& value, const QString& color)
{
    return QStringLiteral(
               "<td width=\"25%\" style=\"background-color:#F3F7F5; padding:10px 12px;\">"
               "<span style=\"color:#667085; font-size:8pt;\">%1</span><br>"
               "<span style=\"color:%3; font-size:13pt; font-weight:bold;\">%2</span></td>")
        .arg(esc(caption), value, color);
}

} // namespace

namespace ReportGenerator {

bool generateMonthlyReport(const QString& path, const TransactionManager& manager,
                           const QString& userName, int year, int month, QString* error)
{
    return generateReport(path, manager, userName, monthRange(year, month), error);
}

bool generateReport(const QString& path, const TransactionManager& manager,
                    const QString& userName, const Range& range, QString* error)
{
    if (!range.from.isValid() || !range.to.isValid() || range.to < range.from) {
        if (error) *error = QStringLiteral("Некоректний період звіту.");
        return false;
    }

    // Повний календарний місяць порівнюємо з попереднім місяцем, інакше - з періодом такої ж довжини
    const bool wholeMonth = range.from.day() == 1 && range.to == range.from.addMonths(1).addDays(-1);
    Range prevRange;
    if (wholeMonth) {
        const QDate prevFirst = range.from.addMonths(-1);
        prevRange = monthRange(prevFirst.year(), prevFirst.month());
    } else {
        const int days = int(range.from.daysTo(range.to)) + 1;
        prevRange = {range.from.addDays(-days), range.from.addDays(-1)};
    }

    const Totals cur = totals(manager, range);
    const Totals prev = totals(manager, prevRange);

    const auto expenseCats = categoryTotals(manager, false, range);
    const auto incomeCats = categoryTotals(manager, true, range);
    const auto stats = expenseStats(manager, range);
    const auto top = topExpenses(manager, range, 5);
    const auto changes = categoryChanges(manager, range, prevRange);

    const QString period = wholeMonth
        ? QStringLiteral("%1 %2").arg(monthName(range.from.month())).arg(range.from.year())
        : QStringLiteral("%1 – %2").arg(range.from.toString("dd.MM.yyyy"), range.to.toString("dd.MM.yyyy"));
    const QString unit = wholeMonth ? QStringLiteral("місяця") : QStringLiteral("періоду");

    QString h;
    h += R"(<html><body style="font-family:'Segoe UI','Helvetica','DejaVu Sans',sans-serif; font-size:9.5pt; color:#172033;">)";

    // --- Шапка
    h += QStringLiteral(
             "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>"
             "<td style=\"background-color:#0F5A3C; padding:18px 22px;\">"
             "<span style=\"color:#8FD3B0; font-size:9pt;\">CashControl · фінансовий звіт</span><br>"
             "<span style=\"color:#FFFFFF; font-size:22pt; font-weight:bold;\">%1</span><br>"
             "<span style=\"color:#CFE8DC; font-size:9pt;\">Користувач: %2 &nbsp;·&nbsp; сформовано %3</span>"
             "</td></tr></table><p></p>")
             .arg(esc(period), esc(userName.isEmpty() ? QStringLiteral("—") : userName),
                  QDate::currentDate().toString("dd.MM.yyyy"));

    // --- Підсумки
    const double rate = cur.income > 0.0 ? (cur.income - cur.expense) / cur.income * 100.0 : 0.0;
    h += "<table width=\"100%\" cellspacing=\"6\" cellpadding=\"0\"><tr>";
    h += statCell("Доходи", num(cur.income), "#0E8B51");
    h += statCell("Витрати", num(cur.expense), "#D63F39");
    h += statCell(wholeMonth ? "Результат місяця" : "Результат періоду", num(cur.balance()), cur.balance() >= 0 ? "#0E8B51" : "#D63F39");
    h += statCell("Операцій", QString::number(cur.count), "#172033");
    h += "</tr></table>";

    if (cur.income > 0.0) {
        h += QStringLiteral("<p style=\"color:#475467;\">%1</p>")
                 .arg(rate >= 0 ? (QStringLiteral("Відкладено <b>%1%</b> від доходів ")
                                       + unit + QStringLiteral(".")).arg(QString::number(rate, 'f', 0))
                                : QStringLiteral("Витрати перевищили доходи на <b>%1%</b>.")
                                      .arg(QString::number(-rate, 'f', 0)));
    }

    if (cur.count == 0) {
        h += "<p style=\"color:#667085;\">За цей період операцій немає.</p></body></html>";
    } else {
        // --- Структура витрат
        if (!expenseCats.isEmpty()) {
            h += "<h3 style=\"color:#0F2A1F;\">Структура витрат</h3>";
            h += "<p align=\"center\"><img src=\"donut\" width=\"520\" height=\"240\"></p>";

            h += "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"6\">"
                 "<tr style=\"background-color:#F3F7F5; color:#667085; font-size:8pt;\">"
                 "<td><b>Категорія</b></td><td align=\"right\"><b>Сума</b></td><td align=\"right\"><b>Частка</b></td></tr>";
            for (const auto& item : expenseCats) {
                h += QStringLiteral("<tr><td><span style=\"color:%1;\">●</span>&nbsp; %2</td>"
                                    "<td align=\"right\">%3</td><td align=\"right\" style=\"color:#667085;\">%4%</td></tr>")
                         .arg(Theme::categoryColor(item.first).name(), esc(item.first), num(item.second),
                              QString::number(item.second / cur.expense * 100.0, 'f', 1));
            }
            h += "</table>";
        }

        // --- Порівняння з минулим місяцем
        h += QStringLiteral("<h3 style=\"color:#0F2A1F;\">Порівняння з попереднім %1 (%2)</h3>")
                 .arg(wholeMonth ? QStringLiteral("місяцем") : QStringLiteral("періодом"),
                      wholeMonth ? esc(monthName(prevRange.from.month()).toLower() + QStringLiteral(" ")
                                       + QString::number(prevRange.from.year()))
                                 : esc(prevRange.from.toString("dd.MM.yyyy") + QStringLiteral(" – ")
                                       + prevRange.to.toString("dd.MM.yyyy")));

        if (prev.count == 0) {
            h += "<p style=\"color:#667085;\">За попередній період даних немає.</p>";
        } else {
            h += QStringLiteral("<p>Витрати: <b>%1</b> — %2 (було %3).<br>Доходи: <b>%4</b> — %5 (було %6).</p>")
                     .arg(num(cur.expense), esc(changeText(cur.expense, prev.expense)), num(prev.expense),
                          num(cur.income), esc(changeText(cur.income, prev.income).replace("нова стаття витрат", "нове надходження")),
                          num(prev.income));

            int shown = 0;
            h += "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"5\">";
            for (const CategoryChange& c : changes) {
                if (shown >= 5 || std::fabs(c.delta()) < 0.005) break;

                const bool more = c.delta() > 0;
                h += QStringLiteral("<tr><td>%1</td><td>%2</td><td align=\"right\" style=\"color:%3;\"><b>%4%5</b></td></tr>")
                         .arg(esc(c.name), esc(changeText(c.current, c.previous)), more ? "#D63F39" : "#0E8B51",
                              more ? "+" : "−", num(std::fabs(c.delta())));
                ++shown;
            }
            h += "</table>";
        }

        // --- Найбільші витрати
        if (!top.isEmpty()) {
            h += "<h3 style=\"color:#0F2A1F;\">Топ-5 найбільших витрат</h3>"
                 "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"6\">"
                 "<tr style=\"background-color:#F3F7F5; color:#667085; font-size:8pt;\">"
                 "<td><b>Дата</b></td><td><b>Категорія</b></td><td><b>Місце / опис</b></td><td align=\"right\"><b>Сума</b></td></tr>";
            for (const TopItem& item : top) {
                h += QStringLiteral("<tr><td>%1</td><td><span style=\"color:%2;\">●</span>&nbsp;%3</td><td>%4</td>"
                                    "<td align=\"right\" style=\"color:#D63F39;\"><b>%5</b></td></tr>")
                         .arg(item.date.toString("dd.MM.yy"), Theme::categoryColor(item.category).name(),
                              esc(item.category), esc(placeAndDescription(item.place, item.description)), num(item.amount));
            }
            h += "</table>";
        }

        // --- Середній чек
        if (!stats.isEmpty()) {
            h += "<h3 style=\"color:#0F2A1F;\">Середній чек за категоріями</h3>"
                 "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"6\">"
                 "<tr style=\"background-color:#F3F7F5; color:#667085; font-size:8pt;\">"
                 "<td><b>Категорія</b></td><td align=\"right\"><b>Операцій</b></td>"
                 "<td align=\"right\"><b>Середній чек</b></td><td align=\"right\"><b>Усього</b></td></tr>";
            for (const CategoryStat& s : stats) {
                h += QStringLiteral("<tr><td>%1</td><td align=\"right\">%2</td><td align=\"right\">%3</td><td align=\"right\">%4</td></tr>")
                         .arg(esc(s.name)).arg(s.count).arg(num(s.average()), num(s.sum));
            }
            h += "</table>";
        }

        // --- Усі операції 
        struct Row { QDateTime date; bool income; QString category, description, place; double amount; };
        QVector<Row> rows;
        for (const auto& t : manager.getTransactions()) {
            const QDateTime dt = parseDate(t->getDate());
            if (range.contains(dt.date())) rows.append({dt, isIncome(*t), t->getCategory(), t->getDescription(), t->getPlace(), t->getAmount()});
        }
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.date < b.date; });

        h += "<h3 style=\"color:#0F2A1F;\">Усі операції періоду</h3>"
             "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"5\">"
             "<tr style=\"background-color:#F3F7F5; color:#667085; font-size:8pt;\">"
             "<td><b>Дата</b></td><td><b>Категорія</b></td><td><b>Місце / опис</b></td><td align=\"right\"><b>Сума</b></td></tr>";
        int i = 0;
        for (const Row& r : rows) {
            h += QStringLiteral("<tr%1><td>%2</td><td>%3</td><td>%4</td><td align=\"right\" style=\"color:%5;\">%6%7</td></tr>")
                     .arg(i++ % 2 ? QStringLiteral(" style=\"background-color:#F8FBF9;\"") : QString(),
                          r.date.toString("dd.MM.yy HH:mm"), esc(r.category), esc(placeAndDescription(r.place, r.description)),
                          r.income ? "#0E8B51" : "#D63F39", r.income ? "+ " : "− ", num(r.amount));
        }
        h += "</table>";
        h += "<p style=\"color:#98A2B3; font-size:8pt;\">Звіт сформовано програмою CashControl.</p></body></html>";
    }

    {
        QFile probe(path);
        if (!probe.open(QIODevice::WriteOnly)) {
            if (error) *error = QStringLiteral("Не вдалося записати файл: ") + probe.errorString();
            return false;
        }
    }

    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(14, 12, 14, 14), QPageLayout::Millimeter);
    writer.setResolution(96);
    writer.setTitle("CashControl — " + period);
    writer.setCreator("CashControl");

    QTextDocument doc;
    QFont font("Segoe UI", 10);
    font.setStyleHint(QFont::SansSerif);
    doc.setDefaultFont(font);
    doc.addResource(QTextDocument::ImageResource, QUrl("donut"), renderDonut(expenseCats));
    doc.setHtml(h);
    doc.setPageSize(QSizeF(writer.width(), writer.height()));

    if (!writer.pageLayout().isValid()) {
        if (error) *error = QStringLiteral("Не вдалося створити PDF-файл.");
        return false;
    }

    doc.print(&writer);
    return true;
}

} // namespace ReportGenerator
