#include "transactionimporter.h"

#include <QFile>
#include <QHash>
#include <QSet>
#include <QStringConverter>
#include <QXmlStreamReader>

#include <array>
#include <cmath>

namespace {

using Row = QVector<QVariant>;
using Table = QVector<Row>;

constexpr qint64 kMaxFileSize = 64LL * 1024 * 1024;      // обмеження на розмір файлу
constexpr qint64 kMaxPartSize = 256LL * 1024 * 1024;     // обмеження на розпакований XML
constexpr int kMaxRows = 200000;

// =====================================================================
//  inflate (розпакування deflate) - компактна реалізація за мотивами puff.c
// =====================================================================

struct InflateError {};

struct Huffman
{
    short count[16];
    short symbol[288];
};

class Inflater
{
public:
    Inflater(const uchar* in, qsizetype len, QByteArray& out, qsizetype maxOut)
        : m_in(in), m_len(len), m_out(out), m_max(maxOut) {}

    bool run()
    {
        try {
            int last;
            do {
                last = bits(1);
                switch (bits(2)) {
                case 0: stored(); break;
                case 1: fixedBlock(); break;
                case 2: dynamicBlock(); break;
                default: throw InflateError();
                }
            } while (!last);
            return true;
        } catch (const InflateError&) {
            return false;
        }
    }

private:
    const uchar* m_in;
    qsizetype m_len;
    qsizetype m_pos = 0;
    quint32 m_bitbuf = 0;
    int m_bitcnt = 0;
    QByteArray& m_out;
    qsizetype m_max;

    int bits(int need)
    {
        quint32 val = m_bitbuf;
        while (m_bitcnt < need) {
            if (m_pos >= m_len) throw InflateError();
            val |= quint32(m_in[m_pos++]) << m_bitcnt;
            m_bitcnt += 8;
        }
        m_bitbuf = val >> need;
        m_bitcnt -= need;
        return int(val & ((1u << need) - 1));
    }

    void stored()
    {
        m_bitbuf = 0;
        m_bitcnt = 0;

        if (m_pos + 4 > m_len) throw InflateError();
        const int len = m_in[m_pos] | (m_in[m_pos + 1] << 8);
        const int nlen = m_in[m_pos + 2] | (m_in[m_pos + 3] << 8);
        if (len != (~nlen & 0xFFFF)) throw InflateError();
        m_pos += 4;

        if (m_pos + len > m_len) throw InflateError();
        if (m_out.size() + len > m_max) throw InflateError();
        m_out.append(reinterpret_cast<const char*>(m_in + m_pos), len);
        m_pos += len;
    }

    static int construct(Huffman& h, const short* length, int n)
    {
        for (int len = 0; len <= 15; ++len) h.count[len] = 0;
        for (int s = 0; s < n; ++s) h.count[length[s]]++;
        if (h.count[0] == n) return 0;

        int left = 1;
        for (int len = 1; len <= 15; ++len) {
            left <<= 1;
            left -= h.count[len];
            if (left < 0) return left;
        }

        short offs[16];
        offs[1] = 0;
        for (int len = 1; len < 15; ++len) offs[len + 1] = short(offs[len] + h.count[len]);
        for (int s = 0; s < n; ++s) {
            if (length[s] != 0) h.symbol[offs[length[s]]++] = short(s);
        }
        return left;
    }

    int decode(const Huffman& h)
    {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 15; ++len) {
            code |= bits(1);
            const int count = h.count[len];
            if (code - count < first) return h.symbol[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        throw InflateError();
    }

    void codes(const Huffman& lencode, const Huffman& distcode)
    {
        static const short lens[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                       35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const short lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                       3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const short dists[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                        8193, 12289, 16385, 24577};
        static const short dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                       7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

        int symbol;
        do {
            symbol = decode(lencode);

            if (symbol < 256) {
                if (m_out.size() + 1 > m_max) throw InflateError();
                m_out.append(char(symbol));
            } else if (symbol > 256) {
                symbol -= 257;
                if (symbol >= 29) throw InflateError();

                const int len = lens[symbol] + bits(lext[symbol]);

                const int dsym = decode(distcode);
                if (dsym >= 30) throw InflateError();
                const int dist = dists[dsym] + bits(dext[dsym]);

                if (dist > m_out.size()) throw InflateError();
                if (m_out.size() + len > m_max) throw InflateError();

                qsizetype from = m_out.size() - dist;
                for (int i = 0; i < len; ++i) m_out.append(m_out.at(from + i));
            }
        } while (symbol != 256);
    }

    void fixedBlock()
    {
        static Huffman lencode, distcode;
        static bool ready = false;

        if (!ready) {
            short lengths[288];
            int s = 0;
            for (; s < 144; ++s) lengths[s] = 8;
            for (; s < 256; ++s) lengths[s] = 9;
            for (; s < 280; ++s) lengths[s] = 7;
            for (; s < 288; ++s) lengths[s] = 8;
            construct(lencode, lengths, 288);

            for (s = 0; s < 30; ++s) lengths[s] = 5;
            construct(distcode, lengths, 30);
            ready = true;
        }

        codes(lencode, distcode);
    }

    void dynamicBlock()
    {
        static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

        const int nlen = bits(5) + 257;
        const int ndist = bits(5) + 1;
        const int ncode = bits(4) + 4;
        if (nlen > 286 || ndist > 30) throw InflateError();

        short lengths[320];
        int index = 0;
        for (; index < ncode; ++index) lengths[order[index]] = short(bits(3));
        for (; index < 19; ++index) lengths[order[index]] = 0;

        Huffman lencode, distcode;
        if (construct(lencode, lengths, 19) != 0) throw InflateError();

        index = 0;
        while (index < nlen + ndist) {
            int symbol = decode(lencode);
            if (symbol < 16) {
                lengths[index++] = short(symbol);
            } else {
                int len = 0;
                if (symbol == 16) {
                    if (index == 0) throw InflateError();
                    len = lengths[index - 1];
                    symbol = 3 + bits(2);
                } else if (symbol == 17) {
                    symbol = 3 + bits(3);
                } else {
                    symbol = 11 + bits(7);
                }
                if (index + symbol > nlen + ndist) throw InflateError();
                while (symbol--) lengths[index++] = short(len);
            }
        }

        if (lengths[256] == 0) throw InflateError();

        int err = construct(lencode, lengths, nlen);
        if (err && (err < 0 || nlen != lencode.count[0] + lencode.count[1])) throw InflateError();

        err = construct(distcode, lengths + nlen, ndist);
        if (err && (err < 0 || ndist != distcode.count[0] + distcode.count[1])) throw InflateError();

        codes(lencode, distcode);
    }
};

// =====================================================================
//  ZIP
// =====================================================================

quint32 crc32(const QByteArray& data)
{
    static const std::array<quint32, 256> table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            t[i] = c;
        }
        return t;
    }();

    quint32 crc = 0xFFFFFFFFu;
    for (char byte : data) crc = table[(crc ^ static_cast<quint8>(byte)) & 0xFFu] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

quint16 rd16(const QByteArray& d, qsizetype pos)
{
    return quint16(quint8(d[pos]) | (quint8(d[pos + 1]) << 8));
}

quint32 rd32(const QByteArray& d, qsizetype pos)
{
    return quint32(quint8(d[pos])) | (quint32(quint8(d[pos + 1])) << 8)
           | (quint32(quint8(d[pos + 2])) << 16) | (quint32(quint8(d[pos + 3])) << 24);
}

struct ZipInfo
{
    quint16 method = 0;
    quint32 compSize = 0;
    quint32 size = 0;
    quint32 crc = 0;
    quint32 localOffset = 0;
};

class ZipArchive
{
public:
    explicit ZipArchive(const QByteArray& data) : m_data(data) { parseDirectory(); }

    bool valid() const { return m_valid; }
    bool contains(const QString& name) const { return m_entries.contains(name); }

    // Повертає порожній QByteArray і встановлює ok=false при помилці
    QByteArray read(const QString& name, bool* ok) const
    {
        *ok = false;

        const auto it = m_entries.constFind(name);
        if (it == m_entries.constEnd()) return {};

        const ZipInfo& e = it.value();
        if (e.size > kMaxPartSize) return {};
        if (qint64(e.localOffset) + 30 > m_data.size()) return {};
        if (rd32(m_data, e.localOffset) != 0x04034B50) return {};

        const qsizetype nameLen = rd16(m_data, e.localOffset + 26);
        const qsizetype extraLen = rd16(m_data, e.localOffset + 28);
        const qsizetype start = qsizetype(e.localOffset) + 30 + nameLen + extraLen;

        if (start + qsizetype(e.compSize) > m_data.size()) return {};

        QByteArray out;

        if (e.method == 0) {
            out = m_data.mid(start, e.compSize);
        } else if (e.method == 8) {
            out.reserve(qsizetype(e.size));
            Inflater inflater(reinterpret_cast<const uchar*>(m_data.constData()) + start,
                              qsizetype(e.compSize), out, qsizetype(e.size) + 16);
            if (!inflater.run()) return {};
        } else {
            return {};
        }

        if (quint32(out.size()) != e.size || crc32(out) != e.crc) return {};

        *ok = true;
        return out;
    }

private:
    const QByteArray& m_data;
    QHash<QString, ZipInfo> m_entries;
    bool m_valid = false;

    void parseDirectory()
    {
        const qsizetype n = m_data.size();
        if (n < 22) return;

        // Шукаємо запис "End of central directory" з кінця файлу
        qsizetype eocd = -1;
        for (qsizetype p = n - 22; p >= 0 && p >= n - 22 - 65535; --p) {
            if (rd32(m_data, p) == 0x06054B50) {
                eocd = p;
                break;
            }
        }
        if (eocd < 0) return;

        const int count = rd16(m_data, eocd + 10);
        qsizetype pos = qsizetype(rd32(m_data, eocd + 16));

        for (int i = 0; i < count; ++i) {
            if (pos + 46 > n || rd32(m_data, pos) != 0x02014B50) return;

            ZipInfo info;
            info.method = rd16(m_data, pos + 10);
            info.crc = rd32(m_data, pos + 16);
            info.compSize = rd32(m_data, pos + 20);
            info.size = rd32(m_data, pos + 24);
            info.localOffset = rd32(m_data, pos + 42);

            const qsizetype nameLen = rd16(m_data, pos + 28);
            const qsizetype extraLen = rd16(m_data, pos + 30);
            const qsizetype commentLen = rd16(m_data, pos + 32);

            if (pos + 46 + nameLen > n) return;
            // ZIP64 (0xFFFFFFFF) не підтримуємо - для виписки він не потрібен
            if (info.compSize == 0xFFFFFFFFu || info.size == 0xFFFFFFFFu) return;

            m_entries.insert(QString::fromUtf8(m_data.constData() + pos + 46, nameLen), info);
            pos += 46 + nameLen + extraLen + commentLen;
        }

        m_valid = true;
    }
};

// =====================================================================
//  Допоміжне: текст, числа, дати
// =====================================================================

QString cellText(const QVariant& v)
{
    if (v.metaType().id() == QMetaType::QString) return v.toString().trimmed();
    if (v.metaType().id() == QMetaType::QDateTime) return v.toDateTime().toString("dd.MM.yyyy HH:mm:ss");
    if (v.metaType().id() == QMetaType::Double) return QString::number(v.toDouble(), 'g', 15);
    return QString();
}

QDateTime serialToDateTime(double serial)
{
    if (serial < 1.0) return QDateTime();   // тільки час, без дати

    const qint64 days = qint64(std::floor(serial));
    const qint64 secs = qRound64((serial - double(days)) * 86400.0);

    return QDateTime(QDate(1899, 12, 30).addDays(days), QTime(0, 0)).addSecs(secs);
}

QDateTime parseDateText(QString text)
{
    text = text.trimmed();
    if (text.isEmpty()) return QDateTime();

    static const char* formats[] = {
        "d.M.yyyy H:mm:ss", "d.M.yyyy H:mm", "d.M.yyyy",
        "yyyy-M-d H:mm:ss", "yyyy-M-d H:mm", "yyyy-M-d",
        "d/M/yyyy H:mm:ss", "d/M/yyyy H:mm", "d/M/yyyy",
        "d-M-yyyy H:mm:ss", "d-M-yyyy H:mm", "d-M-yyyy",
        "yyyy/M/d H:mm:ss", "yyyy/M/d H:mm", "yyyy/M/d",
    };

    for (const char* format : formats) {
        const QDateTime dt = QDateTime::fromString(text, QString::fromLatin1(format));
        if (dt.isValid()) return dt;
    }

    QDateTime iso = QDateTime::fromString(text, Qt::ISODate);   // 2026-11-14T10:30:00
    if (iso.isValid()) return iso.toLocalTime();

    return QDateTime();
}

QDateTime toDateTime(const QVariant& v)
{
    if (v.metaType().id() == QMetaType::QDateTime) return v.toDateTime();
    if (v.metaType().id() == QMetaType::Double) return serialToDateTime(v.toDouble());
    return parseDateText(v.toString());
}

double parseAmountText(QString s, bool* ok)
{
    *ok = false;

    s = s.toLower();
    for (const QString& word : {QStringLiteral("гривень"), QStringLiteral("грн"), QStringLiteral("uah"),
                                QStringLiteral("usd"), QStringLiteral("eur"), QStringLiteral("₴"),
                                QStringLiteral("$"), QStringLiteral("€")}) {
        s.remove(word);
    }

    const bool parentheses = s.contains('(') && s.contains(')');   // (123.45) - від'ємне

    QString clean;
    for (QChar ch : s) {
        if (ch.isDigit() || ch == '.' || ch == ',') clean += ch;
        else if (ch == '-' || ch == '+' || ch == QChar(0x2212) || ch == QChar(0x2013) || ch == QChar(0x2014)) {
            if (clean.isEmpty()) clean += (ch == '+' ? '+' : '-');
        }
        // пробіли (звичайні, нерозривні, тонкі) та інші символи ігноруємо
    }

    const int lastDot = clean.lastIndexOf('.');
    const int lastComma = clean.lastIndexOf(',');

    if (lastDot >= 0 && lastComma >= 0) {
        // обидва роздільники: десятковий - той, що правіше
        if (lastComma > lastDot) {
            clean.remove('.');
            clean.replace(',', '.');
        } else {
            clean.remove(',');
        }
    } else if (lastComma >= 0) {
        if (clean.count(',') > 1) clean.remove(',');
        else clean.replace(',', '.');
    } else if (lastDot >= 0 && clean.count('.') > 1) {
        clean.remove('.');
    }

    bool parsed = false;
    double value = clean.toDouble(&parsed);
    if (!parsed) return 0.0;

    if (parentheses && value > 0) value = -value;

    *ok = true;
    return value;
}

double toAmount(const QVariant& v, bool* ok)
{
    if (v.metaType().id() == QMetaType::Double) {
        *ok = true;
        return v.toDouble();
    }
    if (v.metaType().id() == QMetaType::QString) return parseAmountText(v.toString(), ok);

    *ok = false;
    return 0.0;
}

// +1 дохід, -1 витрата, 0 невідомо
int parseType(const QString& text)
{
    const QString t = text.trimmed().toLower();
    if (t.isEmpty()) return 0;

    static const char* income[] = {"дох", "income", "надход", "зарах", "прих", "credit", "кредит"};
    static const char* expense[] = {"витр", "расход", "розх", "expense", "списан", "debit", "дебет"};

    for (const char* w : income) if (t.startsWith(QString::fromUtf8(w))) return 1;
    for (const char* w : expense) if (t.startsWith(QString::fromUtf8(w))) return -1;

    if (t == "+") return 1;
    if (t == "-" || t == QString(QChar(0x2212))) return -1;
    return 0;
}

// Найпоширеніші MCC-коди (для виписок monobank без колонки категорії)
QString categoryFromMcc(const QString& mccText)
{
    bool ok = false;
    const int mcc = mccText.trimmed().toInt(&ok);
    if (!ok) return QString();

    struct Group { const char* name; std::initializer_list<int> codes; };
    static const Group groups[] = {
        {"Продукти", {5411, 5422, 5441, 5451, 5462, 5499, 5300}},
        {"Кафе та ресторани", {5811, 5812, 5813, 5814}},
        {"Транспорт", {4011, 4111, 4112, 4121, 4131, 4789, 7523}},
        {"Паливо", {5541, 5542}},
        {"Зв'язок і комунальні", {4814, 4816, 4899, 4900}},
        {"Здоров'я", {5122, 5912, 8011, 8021, 8031, 8043, 8062, 8099}},
        {"Одяг і взуття", {5611, 5621, 5631, 5651, 5661, 5691, 5699, 5311, 5651}},
        {"Розваги", {5735, 7832, 7922, 7941, 7991, 7995, 7997, 7999}},
        {"Цифрові сервіси", {5815, 5816, 5817, 5818, 5968, 7372}},
        {"Освіта", {8211, 8220, 8299}},
        {"Перекази та готівка", {4829, 6010, 6011, 6012}},
    };

    for (const Group& g : groups) {
        for (int code : g.codes) {
            if (code == mcc) return QString::fromUtf8(g.name);
        }
    }

    return QStringLiteral("Інше");
}

// =====================================================================
//  CSV
// =====================================================================

QString decodeCp1251(const QByteArray& bytes)
{
    static const ushort upper[64] = {
        0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
        0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
        0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
        0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    };

    QString out;
    out.reserve(bytes.size());

    for (char c : bytes) {
        const uchar b = uchar(c);
        if (b < 0x80) out += QChar(b);
        else if (b < 0xC0) out += QChar(upper[b - 0x80]);
        else out += QChar(0x0410 + (b - 0xC0));   // А..я
    }

    return out;
}

QString decodeText(const QByteArray& bytes)
{
    QByteArray data = bytes;

    if (data.startsWith("\xEF\xBB\xBF")) data.remove(0, 3);   // UTF-8 BOM

    if (data.startsWith("\xFF\xFE") || data.startsWith("\xFE\xFF")) {   // UTF-16 (Excel "Юнікод-текст")
        QStringDecoder utf16(QStringConverter::Utf16);
        return utf16(data);
    }

    QStringDecoder utf8(QStringConverter::Utf8);
    const QString text = utf8(data);

    if (!utf8.hasError()) return text;

    return decodeCp1251(data);   // не UTF-8 - найімовірніше Windows-1251
}

QChar detectDelimiter(const QString& text, qsizetype* skip)
{
    *skip = 0;

    // Excel інколи пише першим рядком "sep=;"
    if (text.startsWith("sep=") && text.size() > 4) {
        const qsizetype eol = text.indexOf('\n');
        *skip = eol < 0 ? text.size() : eol + 1;
        return text.at(4);
    }

    int semicolon = 0, comma = 0, tab = 0;
    bool quoted = false;

    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch == '"') quoted = !quoted;
        else if (!quoted) {
            if (ch == '\n') break;
            else if (ch == ';') ++semicolon;
            else if (ch == ',') ++comma;
            else if (ch == '\t') ++tab;
        }
    }

    if (semicolon >= comma && semicolon >= tab && semicolon > 0) return ';';
    if (comma >= tab && comma > 0) return ',';
    if (tab > 0) return '\t';
    return ';';
}

Table parseCsv(const QString& text)
{
    qsizetype skip = 0;
    const QChar delimiter = detectDelimiter(text, &skip);

    Table table;
    Row row;
    QString field;
    bool quoted = false;
    bool fieldStarted = false;

    auto endField = [&]() {
        row.append(QVariant(field));
        field.clear();
        fieldStarted = false;
    };
    auto endRow = [&]() {
        endField();
        table.append(row);
        row.clear();
    };

    for (qsizetype i = skip; i < text.size(); ++i) {
        if (table.size() > kMaxRows) break;

        const QChar ch = text.at(i);

        if (quoted) {
            if (ch == '"') {
                if (i + 1 < text.size() && text.at(i + 1) == '"') { field += '"'; ++i; }
                else quoted = false;
            } else {
                field += ch;
            }
        } else if (ch == '"' && !fieldStarted) {
            quoted = true;
            fieldStarted = true;
        } else if (ch == delimiter) {
            endField();
        } else if (ch == '\r') {
            // обробляємо разом з \n
        } else if (ch == '\n') {
            endRow();
        } else {
            field += ch;
            fieldStarted = true;
        }
    }

    if (fieldStarted || !field.isEmpty() || !row.isEmpty()) endRow();

    return table;
}

// =====================================================================
//  XLSX
// =====================================================================

const QString kRelNs = QStringLiteral("http://schemas.openxmlformats.org/officeDocument/2006/relationships");

bool isDateFormat(int id, const QHash<int, QString>& custom)
{
    if ((id >= 14 && id <= 22) || (id >= 27 && id <= 36) || (id >= 45 && id <= 47) || (id >= 50 && id <= 58)) {
        return true;
    }

    const auto it = custom.constFind(id);
    if (it == custom.constEnd()) return false;

    // Прибираємо рядкові літерали та умови в дужках, щоб не плутати їх з кодами дат
    QString code;
    bool inQuotes = false, inBracket = false;
    for (QChar ch : it.value()) {
        if (ch == '"') inQuotes = !inQuotes;
        else if (ch == '[') inBracket = true;
        else if (ch == ']') inBracket = false;
        else if (!inQuotes && !inBracket) code += ch.toLower();
    }

    return code.contains('y') || code.contains('d') || code.contains('h') || code.contains('s');
}

QVector<bool> readDateStyles(const QByteArray& xmlData)
{
    QHash<int, QString> custom;
    QVector<bool> styles;

    QXmlStreamReader xml(xmlData);
    bool inCellXfs = false;

    while (!xml.atEnd()) {
        xml.readNext();

        if (xml.isStartElement()) {
            const QString name = xml.name().toString();

            if (name == "numFmt") {
                custom.insert(xml.attributes().value("numFmtId").toInt(),
                              xml.attributes().value("formatCode").toString());
            } else if (name == "cellXfs") {
                inCellXfs = true;
            } else if (name == "xf" && inCellXfs) {
                styles.append(isDateFormat(xml.attributes().value("numFmtId").toInt(), custom));
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("cellXfs")) {
            inCellXfs = false;
        }
    }

    return styles;
}

QStringList readSharedStrings(const QByteArray& xmlData)
{
    QStringList strings;

    QXmlStreamReader xml(xmlData);
    QString current;
    bool inItem = false;

    while (!xml.atEnd()) {
        xml.readNext();

        if (xml.isStartElement()) {
            const QString name = xml.name().toString();

            if (name == "si") {
                inItem = true;
                current.clear();
            } else if (name == "rPh") {
                xml.skipCurrentElement();                 // фонетична підказка - не частина тексту
            } else if (name == "t" && inItem) {
                current += xml.readElementText();
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("si")) {
            strings.append(current);
            inItem = false;
        }
    }

    return strings;
}

int columnIndex(const QString& ref)
{
    int col = 0;
    for (QChar ch : ref) {
        if (ch.isLetter()) col = col * 26 + (ch.toUpper().unicode() - 'A' + 1);
        else break;
    }
    return col - 1;
}

// Повертає шлях першого аркуша всередині архіву
QString firstSheetPath(const ZipArchive& zip)
{
    bool ok = false;
    const QByteArray workbook = zip.read("xl/workbook.xml", &ok);
    if (!ok) return QString();

    QString relId;
    QXmlStreamReader wb(workbook);
    while (!wb.atEnd()) {
        wb.readNext();
        if (wb.isStartElement() && wb.name() == QLatin1String("sheet")) {
            relId = wb.attributes().value(kRelNs, "id").toString();
            break;
        }
    }

    const QByteArray rels = zip.read("xl/_rels/workbook.xml.rels", &ok);
    if (ok && !relId.isEmpty()) {
        QXmlStreamReader r(rels);
        while (!r.atEnd()) {
            r.readNext();
            if (r.isStartElement() && r.name() == QLatin1String("Relationship")
                && r.attributes().value("Id") == relId) {
                QString target = r.attributes().value("Target").toString();
                return target.startsWith('/') ? target.mid(1) : QStringLiteral("xl/") + target;
            }
        }
    }

    return QStringLiteral("xl/worksheets/sheet1.xml");   // типове розташування
}

Table readSheet(const QByteArray& sheetXml, const QStringList& shared, const QVector<bool>& dateStyles)
{
    Table table;
    Row row;

    QXmlStreamReader xml(sheetXml);

    while (!xml.atEnd()) {
        xml.readNext();

        if (xml.isStartElement()) {
            const QString name = xml.name().toString();

            if (name == "row") {
                row.clear();
            } else if (name == "c") {
                const int col = columnIndex(xml.attributes().value("r").toString());
                const QString type = xml.attributes().value("t").toString();
                const int style = xml.attributes().value("s").toInt();

                QString value, inlineText;
                bool hasValue = false;

                // читаємо вміст комірки до її кінця
                while (!xml.atEnd()) {
                    xml.readNext();

                    if (xml.isEndElement() && xml.name() == QLatin1String("c")) break;
                    if (!xml.isStartElement()) continue;

                    const QString inner = xml.name().toString();
                    if (inner == "v") {
                        value = xml.readElementText();
                        hasValue = true;
                    } else if (inner == "t") {
                        inlineText += xml.readElementText();
                        hasValue = true;
                    } else if (inner == "rPh" || inner == "f") {
                        xml.skipCurrentElement();
                    }
                }

                QVariant cell;

                if (hasValue) {
                    if (type == "s") {
                        const int index = value.toInt();
                        cell = (index >= 0 && index < shared.size()) ? shared.at(index) : QString();
                    } else if (type == "inlineStr") {
                        cell = inlineText;
                    } else if (type == "str") {
                        cell = value;
                    } else if (type == "b") {
                        cell = value == "1" ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
                    } else if (type == "d") {
                        cell = QDateTime::fromString(value, Qt::ISODate);
                    } else if (type == "e") {
                        cell = QVariant();
                    } else {
                        bool ok = false;
                        const double number = value.toDouble(&ok);

                        if (!ok) cell = value;
                        else if (style >= 0 && style < dateStyles.size() && dateStyles.at(style))
                            cell = serialToDateTime(number);
                        else cell = number;
                    }
                }

                if (col >= 0 && col < 512) {
                    if (row.size() <= col) row.resize(col + 1);
                    row[col] = cell;
                }
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("row")) {
            table.append(row);
            if (table.size() > kMaxRows) break;
        }
    }

    return table;
}

// =====================================================================
//  Розпізнавання колонок і перетворення таблиці в операції
// =====================================================================

struct Columns
{
    int date = -1, type = -1, category = -1, amount = -1, description = -1, mcc = -1, place = -1;
    int amountScore = 0;
};

Columns detectColumns(const Row& header)
{
    Columns cols;

    for (int c = 0; c < header.size(); ++c) {
        QString h = cellText(header[c]).toLower();
        h.replace(QChar(0x00A0), ' ');
        if (h.isEmpty()) continue;

        // monobank пише "Дата i час" з латинською "i" - вирівнюємо до кирилиці
        QString ua = h;
        ua.replace(QLatin1Char('i'), QChar(0x0456));

        if (cols.mcc < 0 && h == "mcc") { cols.mcc = c; continue; }

        if (cols.place < 0 && (ua.contains(QStringLiteral("місце")) || ua.contains(QStringLiteral("магазин"))
                               || ua.contains(QStringLiteral("продавець")) || ua.contains(QStringLiteral("торгов"))
                               || h.contains("place") || h.contains("merchant") || h.contains("store")
                               || h.contains("shop"))) { cols.place = c; continue; }

        if (cols.date < 0 && (ua.contains(QStringLiteral("дата")) || h.contains("date") || h == "time"
                              || ua == QStringLiteral("час"))) { cols.date = c; continue; }

        if (cols.type < 0 && (ua.startsWith(QStringLiteral("тип")) || h == "type"
                              || ua.contains(QStringLiteral("вид операц")))) { cols.type = c; continue; }

        if (cols.category < 0 && (ua.contains(QStringLiteral("категор")) || h.contains("category"))) {
            cols.category = c;
            continue;
        }

        if (cols.description < 0
            && (ua.contains(QStringLiteral("опис")) || ua.contains(QStringLiteral("деталі"))
                || ua.contains(QStringLiteral("призначення")) || ua.contains(QStringLiteral("коментар"))
                || ua.contains(QStringLiteral("примітк")) || h.contains("description")
                || h.contains("details") || h.contains("comment"))) {
            cols.description = c;
            continue;
        }

        const bool amountLike = ua.contains(QStringLiteral("сума")) || ua.contains(QStringLiteral("сумма"))
                                || h.contains("amount") || h == "sum";
        const bool excluded = ua.contains(QStringLiteral("комісі")) || ua.contains(QStringLiteral("кешбек"))
                              || ua.contains(QStringLiteral("залишок")) || ua.contains(QStringLiteral("курс"))
                              || h.contains("cashback") || h.contains("fee") || h.contains("balance");

        if (amountLike && !excluded) {
            // у виписці monobank є дві суми: у валюті картки (потрібна) і у валюті операції
            const int score = (ua.contains(QStringLiteral("картк")) || h.contains("card")) ? 2 : 1;
            if (score > cols.amountScore) {
                cols.amount = c;
                cols.amountScore = score;
            }
        }
    }

    return cols;
}

ImportResult mapTable(const Table& table)
{
    ImportResult result;

    // 1. Рядок із заголовками шукаємо серед перших 30 рядків
    Columns cols;
    int headerRow = -1;

    for (int r = 0; r < table.size() && r < 30; ++r) {
        const Columns candidate = detectColumns(table[r]);
        if (candidate.date >= 0 && candidate.amount >= 0) {
            cols = candidate;
            headerRow = r;
            break;
        }
    }

    if (headerRow < 0) {
        result.error = QStringLiteral(
            "Не вдалося знайти колонки «Дата» та «Сума».\n\n"
            "Додайте у файл рядок із заголовками, наприклад:\n"
            "Дата | Тип | Категорія | Сума | Опис\n"
            "(обов'язкові лише «Дата» і «Сума»).");
        return result;
    }

    // 2. Рядки даних
    for (int r = headerRow + 1; r < table.size(); ++r) {
        const Row& row = table[r];
        auto cell = [&](int c) { return (c >= 0 && c < row.size()) ? row[c] : QVariant(); };

        const QVariant dateCell = cell(cols.date);
        const QVariant amountCell = cell(cols.amount);

        // Порожні рядки та рядки без дати (підсумки внизу виписки) просто ігноруємо
        if (cellText(dateCell).isEmpty() && !dateCell.isValid()) continue;
        if (cellText(dateCell).isEmpty()) continue;

        const QDateTime date = toDateTime(dateCell);
        bool amountOk = false;
        double amount = toAmount(amountCell, &amountOk);

        if (!date.isValid() || !amountOk || std::fabs(amount) < 0.005) {
            ++result.skipped;
            continue;
        }

        const int typeFromColumn = parseType(cellText(cell(cols.type)));
        const bool income = typeFromColumn != 0 ? typeFromColumn > 0 : amount > 0;

        ImportedRow imported;
        imported.income = income;
        imported.amount = std::fabs(amount);
        imported.date = date;
        imported.description = cellText(cell(cols.description));
        imported.place = cellText(cell(cols.place));

        QString category = cellText(cell(cols.category));
        if (category.isEmpty() && cols.mcc >= 0) category = categoryFromMcc(cellText(cell(cols.mcc)));
        if (category.isEmpty()) category = QStringLiteral("Імпорт");
        imported.category = category;

        result.rows.append(imported);
    }

    if (result.rows.isEmpty() && result.skipped == 0) {
        result.error = QStringLiteral("У файлі немає рядків з операціями під заголовком.");
    }

    return result;
}

} // namespace

// =====================================================================
//  Публічний інтерфейс
// =====================================================================

ImportResult TransactionImporter::importXlsxData(const QByteArray& data)
{
    ImportResult result;
    result.format = QStringLiteral("Excel (.xlsx)");

    ZipArchive zip(data);
    if (!zip.valid() || !zip.contains("xl/workbook.xml")) {
        result.error = QStringLiteral("Файл не схожий на книгу Excel (.xlsx) або пошкоджений.");
        return result;
    }

    bool ok = false;

    QStringList shared;
    if (zip.contains("xl/sharedStrings.xml")) {
        const QByteArray sst = zip.read("xl/sharedStrings.xml", &ok);
        if (!ok) {
            result.error = QStringLiteral("Не вдалося прочитати текст з книги Excel (файл пошкоджено).");
            return result;
        }
        shared = readSharedStrings(sst);
    }

    QVector<bool> dateStyles;
    if (zip.contains("xl/styles.xml")) {
        const QByteArray styles = zip.read("xl/styles.xml", &ok);
        if (ok) dateStyles = readDateStyles(styles);
    }

    const QString sheetPath = firstSheetPath(zip);
    const QByteArray sheet = zip.read(sheetPath, &ok);
    if (!ok) {
        result.error = QStringLiteral("Не вдалося прочитати перший аркуш книги (файл пошкоджено).");
        return result;
    }

    ImportResult mapped = mapTable(readSheet(sheet, shared, dateStyles));
    mapped.format = result.format;
    return mapped;
}

ImportResult TransactionImporter::importCsvData(const QByteArray& data)
{
    ImportResult result = mapTable(parseCsv(decodeText(data)));
    result.format = QStringLiteral("CSV");
    return result;
}

ImportResult TransactionImporter::importFile(const QString& path)
{
    ImportResult result;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Не вдалося відкрити файл:\n%1").arg(file.errorString());
        return result;
    }

    if (file.size() > kMaxFileSize) {
        result.error = QStringLiteral("Файл завеликий (понад 64 МБ).");
        return result;
    }

    const QByteArray data = file.readAll();

    if (path.endsWith(".xls", Qt::CaseInsensitive)) {
        result.error = QStringLiteral("Старий формат .xls не підтримується.\n"
                                      "Збережіть файл у Excel як «Книга Excel (.xlsx)» або «CSV» і спробуйте ще раз.");
        return result;
    }

    // Визначаємо формат за вмістом: .xlsx - це zip-архів, що починається з "PK"
    if (data.startsWith("PK")) return importXlsxData(data);

    return importCsvData(data);
}

QString TransactionImporter::duplicateKey(bool income, const QDateTime& date, double amount,
                                          const QString& category, const QString& description,
                                          const QString& place)
{
    return QStringLiteral("%1|%2|%3|%4|%5|%6")
        .arg(income ? "I" : "E",
             date.isValid() ? date.toString("yyyyMMddHHmm") : QString(),
             QString::number(qRound64(amount * 100.0)),
             category.trimmed().toLower(),
             description.trimmed().toLower(),
             place.trimmed().toLower());
}

QString TransactionImporter::categoryForMcc(int mcc)
{
    return categoryFromMcc(QString::number(mcc));
}
