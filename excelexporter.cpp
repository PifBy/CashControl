#include "excelexporter.h"

#include "transaction.h"
#include "transactionmanager.h"

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QSaveFile>
#include <QTime>

#include <algorithm>
#include <array>
#include <vector>

namespace {

// ------------------------------------------------------------------ ZIP (stored)

struct ZipEntry
{
    QByteArray name;
    QByteArray data;
    quint32 crc = 0;
    quint32 offset = 0;
};

quint32 crc32(const QByteArray& data)
{
    static const std::array<quint32, 256> table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            t[i] = c;
        }
        return t;
    }();

    quint32 crc = 0xFFFFFFFFu;
    for (char byte : data) {
        crc = table[(crc ^ static_cast<quint8>(byte)) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

void put16(QByteArray& out, quint16 v)
{
    out.append(char(v & 0xFF));
    out.append(char((v >> 8) & 0xFF));
}

void put32(QByteArray& out, quint32 v)
{
    out.append(char(v & 0xFF));
    out.append(char((v >> 8) & 0xFF));
    out.append(char((v >> 16) & 0xFF));
    out.append(char((v >> 24) & 0xFF));
}

QByteArray buildZip(std::vector<ZipEntry>& entries)
{
    const QDateTime now = QDateTime::currentDateTime();
    const quint16 dosTime = quint16((now.time().hour() << 11)
                                    | (now.time().minute() << 5)
                                    | (now.time().second() / 2));
    const quint16 dosDate = quint16(((now.date().year() - 1980) << 9)
                                    | (now.date().month() << 5)
                                    | now.date().day());

    QByteArray out;

    for (auto& e : entries) {
        e.crc = crc32(e.data);
        e.offset = quint32(out.size());

        put32(out, 0x04034B50);          // local file header
        put16(out, 20);                  // version needed
        put16(out, 0x0800);              // flags: UTF-8 names
        put16(out, 0);                   // method: stored
        put16(out, dosTime);
        put16(out, dosDate);
        put32(out, e.crc);
        put32(out, quint32(e.data.size()));
        put32(out, quint32(e.data.size()));
        put16(out, quint16(e.name.size()));
        put16(out, 0);                   // extra length
        out.append(e.name);
        out.append(e.data);
    }

    const quint32 centralStart = quint32(out.size());

    for (const auto& e : entries) {
        put32(out, 0x02014B50);          // central directory header
        put16(out, 20);                  // version made by
        put16(out, 20);                  // version needed
        put16(out, 0x0800);
        put16(out, 0);
        put16(out, dosTime);
        put16(out, dosDate);
        put32(out, e.crc);
        put32(out, quint32(e.data.size()));
        put32(out, quint32(e.data.size()));
        put16(out, quint16(e.name.size()));
        put16(out, 0);                   // extra
        put16(out, 0);                   // comment
        put16(out, 0);                   // disk number
        put16(out, 0);                   // internal attrs
        put32(out, 0);                   // external attrs
        put32(out, e.offset);
        out.append(e.name);
    }

    const quint32 centralSize = quint32(out.size()) - centralStart;

    put32(out, 0x06054B50);              // end of central directory
    put16(out, 0);
    put16(out, 0);
    put16(out, quint16(entries.size()));
    put16(out, quint16(entries.size()));
    put32(out, centralSize);
    put32(out, centralStart);
    put16(out, 0);

    return out;
}

// ------------------------------------------------------------------ XML helpers

QString xmlText(const QString& text)
{
    // Прибираємо символи, недопустимі в XML 1.0, і екрануємо спецсимволи.
    QString clean;
    clean.reserve(text.size());

    for (QChar ch : text) {
        const ushort u = ch.unicode();
        if (u == 0x9 || u == 0xA || u == 0xD || u >= 0x20) clean += ch;
    }

    return clean.toHtmlEscaped();
}

QString strCell(const QString& ref, const QString& text, int style)
{
    return QStringLiteral("<c r=\"%1\" s=\"%2\" t=\"inlineStr\"><is><t xml:space=\"preserve\">%3</t></is></c>")
        .arg(ref).arg(style).arg(xmlText(text));
}

QString numCell(const QString& ref, double value, int style, int decimals = 2)
{
    return QStringLiteral("<c r=\"%1\" s=\"%2\"><v>%3</v></c>")
        .arg(ref).arg(style).arg(QString::number(value, 'f', decimals));
}

QString formulaCell(const QString& ref, const QString& formula, double cached, int style)
{
    return QStringLiteral("<c r=\"%1\" s=\"%2\"><f>%3</f><v>%4</v></c>")
        .arg(ref).arg(style).arg(xmlText(formula)).arg(QString::number(cached, 'f', 2));
}

QDateTime parseDate(const QString& text)
{
    static const char* formats[] = {"dd.MM.yyyy HH:mm:ss", "dd.MM.yyyy HH:mm", "dd.MM.yyyy"};

    for (const char* format : formats) {
        const QDateTime dt = QDateTime::fromString(text, QString::fromLatin1(format));
        if (dt.isValid()) return dt;
    }

    return QDateTime();
}

// Excel зберігає дату як кількість діб від 30.12.1899.
double excelSerial(const QDateTime& dt)
{
    return double(QDate(1899, 12, 30).daysTo(dt.date()))
           + double(dt.time().msecsSinceStartOfDay()) / 86400000.0;
}

// Індекси стилів (див. stylesXml)
enum Style {
    StDefault = 0, StHeader, StDate, StText, StIncomeAmount, StExpenseAmount,
    StTitle, StTotalLabel, StTotalValue, StSubtitle, StIncomeType, StExpenseType
};

struct Row
{
    QDateTime date;
    QString rawDate;
    bool income = false;
    QString category;
    QString description;
    double amount = 0.0;
    QString place;
    QString original;   // наприклад "25.00 USD (курс 41.5000)"
};

const char* kNs = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
const char* kRelNs = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";

QByteArray stylesXml()
{
    return QByteArray(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<numFmts count=\"1\"><numFmt numFmtId=\"164\" formatCode=\"dd.mm.yyyy\\ hh:mm\"/></numFmts>"
        "<fonts count=\"7\">"
        "<font><sz val=\"11\"/><color rgb=\"FF172033\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "<font><b/><sz val=\"11\"/><color rgb=\"FFFFFFFF\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "<font><b/><sz val=\"11\"/><color rgb=\"FF0E8B51\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "<font><b/><sz val=\"11\"/><color rgb=\"FFD63F39\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "<font><b/><sz val=\"16\"/><color rgb=\"FF0B3B2C\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "<font><b/><sz val=\"11\"/><color rgb=\"FF172033\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "<font><sz val=\"10\"/><color rgb=\"FF667085\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
        "</fonts>"
        "<fills count=\"4\">"
        "<fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF12A05E\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFE8F5EE\"/><bgColor indexed=\"64\"/></patternFill></fill>"
        "</fills>"
        "<borders count=\"2\">"
        "<border><left/><right/><top/><bottom/><diagonal/></border>"
        "<border><left/><right/><top/><bottom style=\"thin\"><color rgb=\"FFE4EBE7\"/></bottom><diagonal/></border>"
        "</borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"12\">"
        // 0 default
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
        // 1 header
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyAlignment=\"1\">"
        "<alignment horizontal=\"center\" vertical=\"center\"/></xf>"
        // 2 date
        "<xf numFmtId=\"164\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyBorder=\"1\" applyAlignment=\"1\">"
        "<alignment horizontal=\"left\"/></xf>"
        // 3 text
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyBorder=\"1\"/>"
        // 4 income amount
        "<xf numFmtId=\"4\" fontId=\"2\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyBorder=\"1\"/>"
        // 5 expense amount
        "<xf numFmtId=\"4\" fontId=\"3\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyBorder=\"1\"/>"
        // 6 title
        "<xf numFmtId=\"0\" fontId=\"4\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/>"
        // 7 total label
        "<xf numFmtId=\"0\" fontId=\"5\" fillId=\"3\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\" applyAlignment=\"1\">"
        "<alignment horizontal=\"right\"/></xf>"
        // 8 total value
        "<xf numFmtId=\"4\" fontId=\"5\" fillId=\"3\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyFill=\"1\"/>"
        // 9 subtitle
        "<xf numFmtId=\"0\" fontId=\"6\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/>"
        // 10 income type
        "<xf numFmtId=\"0\" fontId=\"2\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyFont=\"1\" applyBorder=\"1\"/>"
        // 11 expense type
        "<xf numFmtId=\"0\" fontId=\"3\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyFont=\"1\" applyBorder=\"1\"/>"
        "</cellXfs>"
        "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
        "</styleSheet>");
}

} // namespace

bool ExcelExporter::exportTransactions(const QString& filePath,
                                       const TransactionManager& manager,
                                       const QString& userName,
                                       QString* errorMessage)
{
    // ---- 1. Збираємо рядки й сортуємо від нових до старих
    std::vector<Row> rows;
    double totalIncome = 0.0;
    double totalExpense = 0.0;

    for (const auto& t : manager.getTransactions()) {
        Row r;
        r.rawDate = t->getDate();
        r.date = parseDate(r.rawDate);
        r.income = t->getType() == QLatin1String("Income");
        r.category = t->getCategory();
        r.description = t->getDescription();
        r.amount = t->getAmount();
        r.place = t->getPlace();
        if (t->isForeign()) {
            r.original = QStringLiteral("%1 %2 (курс %3)")
                             .arg(QString::number(t->getOriginalAmount(), 'f', 2), t->getCurrency(),
                                  QString::number(t->getRate(), 'f', 4));
        }

        (r.income ? totalIncome : totalExpense) += r.amount;
        rows.push_back(std::move(r));
    }

    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        if (a.date.isValid() != b.date.isValid()) return a.date.isValid();
        return a.date > b.date;
    });

    const int headerRow = 4;
    const int firstRow = headerRow + 1;
    const int lastRow = std::max(firstRow, headerRow + int(rows.size()));
    const int incomeRow = lastRow + 2;
    const int expenseRow = incomeRow + 1;
    const int balanceRow = expenseRow + 1;

    // ---- 2. Аркуш
    QString sheet;
    sheet += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n");
    sheet += QStringLiteral("<worksheet xmlns=\"%1\">").arg(kNs);
    sheet += QStringLiteral("<dimension ref=\"A1:G%1\"/>").arg(balanceRow);
    sheet += QStringLiteral("<sheetViews><sheetView workbookViewId=\"0\" showGridLines=\"0\">"
                            "<pane ySplit=\"%1\" topLeftCell=\"A%2\" activePane=\"bottomLeft\" state=\"frozen\"/>"
                            "<selection pane=\"bottomLeft\" activeCell=\"A%2\" sqref=\"A%2\"/>"
                            "</sheetView></sheetViews>").arg(headerRow).arg(firstRow);
    sheet += QStringLiteral("<sheetFormatPr defaultRowHeight=\"18\"/>");
    sheet += QStringLiteral("<cols>"
                            "<col min=\"1\" max=\"1\" width=\"20\" customWidth=\"1\"/>"
                            "<col min=\"2\" max=\"2\" width=\"13\" customWidth=\"1\"/>"
                            "<col min=\"3\" max=\"3\" width=\"26\" customWidth=\"1\"/>"
                            "<col min=\"4\" max=\"4\" width=\"17\" customWidth=\"1\"/>"
                            "<col min=\"5\" max=\"5\" width=\"45\" customWidth=\"1\"/>"
                            "<col min=\"6\" max=\"6\" width=\"26\" customWidth=\"1\"/>"
                            "<col min=\"7\" max=\"7\" width=\"28\" customWidth=\"1\"/>"
                            "</cols>");
    sheet += QStringLiteral("<sheetData>");

    // Заголовок і підзаголовок
    sheet += QStringLiteral("<row r=\"1\" ht=\"28\" customHeight=\"1\">%1</row>")
                 .arg(strCell("A1", "Виписка CashControl", StTitle));
    sheet += QStringLiteral("<row r=\"2\">%1</row>")
                 .arg(strCell("A2",
                              QStringLiteral("Користувач: %1   ·   Сформовано: %2")
                                  .arg(userName, QDateTime::currentDateTime().toString("dd.MM.yyyy HH:mm")),
                              StSubtitle));

    // Шапка таблиці
    sheet += QStringLiteral("<row r=\"%1\" ht=\"24\" customHeight=\"1\">").arg(headerRow);
    const char* headers[] = {"Дата", "Тип", "Категорія", "Сума, грн", "Опис", "Місце", "Оригінал"};
    for (int c = 0; c < 7; ++c) {
        sheet += strCell(QStringLiteral("%1%2").arg(QChar('A' + c)).arg(headerRow),
                         QString::fromUtf8(headers[c]), StHeader);
    }
    sheet += QStringLiteral("</row>");

    // Дані
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        const int n = firstRow + int(i);

        sheet += QStringLiteral("<row r=\"%1\">").arg(n);

        if (r.date.isValid()) sheet += numCell(QStringLiteral("A%1").arg(n), excelSerial(r.date), StDate, 8);
        else                  sheet += strCell(QStringLiteral("A%1").arg(n), r.rawDate, StText);

        sheet += strCell(QStringLiteral("B%1").arg(n), r.income ? "Дохід" : "Витрата",
                         r.income ? StIncomeType : StExpenseType);
        sheet += strCell(QStringLiteral("C%1").arg(n), r.category, StText);
        sheet += numCell(QStringLiteral("D%1").arg(n), r.amount, r.income ? StIncomeAmount : StExpenseAmount);
        sheet += strCell(QStringLiteral("E%1").arg(n), r.description, StText);
        sheet += strCell(QStringLiteral("F%1").arg(n), r.place, StText);
        sheet += strCell(QStringLiteral("G%1").arg(n), r.original, StText);

        sheet += QStringLiteral("</row>");
    }

    // Підсумки з формулами (перераховуються в Excel, у <v> - кешоване значення)
    const QString typeRange = QStringLiteral("$B$%1:$B$%2").arg(firstRow).arg(lastRow);
    const QString sumRange = QStringLiteral("$D$%1:$D$%2").arg(firstRow).arg(lastRow);

    auto totalRow = [&](int rowNo, const QString& caption, const QString& formula, double value) {
        sheet += QStringLiteral("<row r=\"%1\">").arg(rowNo);
        sheet += strCell(QStringLiteral("C%1").arg(rowNo), caption, StTotalLabel);
        sheet += formulaCell(QStringLiteral("D%1").arg(rowNo), formula, value, StTotalValue);
        sheet += QStringLiteral("</row>");
    };

    totalRow(incomeRow, "Доходи",
             QStringLiteral("SUMIF(%1,\"Дохід\",%2)").arg(typeRange, sumRange), totalIncome);
    totalRow(expenseRow, "Витрати",
             QStringLiteral("SUMIF(%1,\"Витрата\",%2)").arg(typeRange, sumRange), totalExpense);
    totalRow(balanceRow, "Баланс",
             QStringLiteral("D%1-D%2").arg(incomeRow).arg(expenseRow), totalIncome - totalExpense);

    sheet += QStringLiteral("</sheetData>");
    sheet += QStringLiteral("<autoFilter ref=\"A%1:G%2\"/>").arg(headerRow).arg(lastRow);
    sheet += QStringLiteral("<mergeCells count=\"2\"><mergeCell ref=\"A1:E1\"/><mergeCell ref=\"A2:E2\"/></mergeCells>");
    sheet += QStringLiteral("<pageMargins left=\"0.7\" right=\"0.7\" top=\"0.75\" bottom=\"0.75\" header=\"0.3\" footer=\"0.3\"/>");
    sheet += QStringLiteral("</worksheet>");

    // ---- 3. Решта частин пакета
    const QString workbook = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<workbook xmlns=\"%1\" xmlns:r=\"%2\">"
        "<bookViews><workbookView/></bookViews>"
        "<sheets><sheet name=\"Виписка\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
        "<definedNames><definedName name=\"_xlnm._FilterDatabase\" localSheetId=\"0\" hidden=\"1\">"
        "'Виписка'!$A$%3:$G$%4</definedName></definedNames>"
        "</workbook>").arg(kNs, kRelNs).arg(headerRow).arg(lastRow);

    const QByteArray contentTypes =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
        "</Types>";

    const QByteArray rootRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "</Relationships>";

    const QByteArray workbookRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "</Relationships>";

    std::vector<ZipEntry> entries;
    auto add = [&entries](const char* name, const QByteArray& data) {
        ZipEntry e;
        e.name = name;
        e.data = data;
        entries.push_back(std::move(e));
    };

    add("[Content_Types].xml", contentTypes);
    add("_rels/.rels", rootRels);
    add("xl/workbook.xml", workbook.toUtf8());
    add("xl/_rels/workbook.xml.rels", workbookRels);
    add("xl/styles.xml", stylesXml());
    add("xl/worksheets/sheet1.xml", sheet.toUtf8());

    const QByteArray zip = buildZip(entries);

    // ---- 4. Атомарний запис на диск
    QSaveFile file(filePath);

    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage) *errorMessage = QStringLiteral("Не вдалося створити файл:\n%1").arg(file.errorString());
        return false;
    }

    if (file.write(zip) != zip.size() || !file.commit()) {
        if (errorMessage) *errorMessage = QStringLiteral("Не вдалося записати файл:\n%1").arg(file.errorString());
        return false;
    }

    return true;
}
