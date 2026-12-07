#include "theme.h"

#include "cache.h"

#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>

namespace {

bool g_dark = false;

using ColorMap = QHash<QString, QString>;

// Фони
const ColorMap& backgroundMap()
{
    static const ColorMap map = {
        {"#F3F7F5", "#0E1814"}, {"#F5F7FB", "#0E1814"},
        {"#FFFFFF", "#16241E"},
        {"#F8FBF9", "#1A2A23"}, {"#F8FAF9", "#1A2A23"},
        {"#E3F5EB", "#1F3D31"}, {"#E8F5EE", "#1F3D31"}, {"#E8EEFF", "#1F3D31"},
        {"#EAECF0", "#22332B"}, {"#E4E7EC", "#22332B"},
        {"#F2F7F4", "#1F2E27"},
        {"#E4EBE7", "#26382F"}, {"#D0D5DD", "#2A3F35"},
        {"#FEF3F2", "#3A1F1E"}, {"#FDE4E2", "#4A2523"},
        {"#CDEBDA", "#2A5A45"},
        {"#172033", "#2A3F35"},                       // підказка (tooltip)
        {"#C9D6CF", "#35574A"}, {"#A9BDB2", "#4C7A68"}, // скролбар
        {"#0B3B2C", "#06241A"}, {"#0F5A3C", "#0A3A27"}, // бічна панель
    };
    return map;
}

// Текст
const ColorMap& textMap()
{
    static const ColorMap map = {
        {"#172033", "#E7F1EC"}, {"#0F2A1F", "#EAF6F0"},
        {"#344054", "#C5D6CD"}, {"#475467", "#A9BDB2"},
        {"#667085", "#8FA79B"}, {"#98A2B3", "#6F867B"},
        {"#0B6B3F", "#6EE0A5"}, {"#0E8B51", "#3DCB8B"},
        {"#D63F39", "#FF7A73"},
    };
    return map;
}

// Рамки
const ColorMap& borderMap()
{
    static const ColorMap map = {
        {"#E4E9E6", "#243A31"}, {"#E4EBE7", "#243A31"},
        {"#D0D5DD", "#2D463B"}, {"#D9E2DD", "#2D463B"},
        {"#98A2B3", "#4C6A5C"}, {"#F3C3C0", "#6B2E2B"},
        {"#E4E7EC", "#26382F"}, {"#A9BDF7", "#3A7A5E"},
    };
    return map;
}

QString mapColors(const QString& value, const ColorMap& map)
{
    static const QRegularExpression hex(QStringLiteral("#[0-9A-Fa-f]{6}\\b"));

    QString out;
    qsizetype last = 0;

    auto it = hex.globalMatch(value);
    while (it.hasNext()) {
        const auto match = it.next();
        out += value.mid(last, match.capturedStart() - last);
        out += map.value(match.captured().toUpper(), match.captured());
        last = match.capturedEnd();
    }

    out += value.mid(last);
    return out;
}

quint32 fnv1a(const QString& text)
{
    quint32 hash = 2166136261u;
    for (QChar ch : text) {
        hash ^= quint32(ch.unicode());
        hash *= 16777619u;
    }
    return hash;
}

} // namespace

namespace Theme {

bool isDark() { return g_dark; }
void setDark(bool dark) { g_dark = dark; }

QString toDark(const QString& qss)
{
    static const QRegularExpression property(QStringLiteral(
        "(?<![-\\w])(background-color|background|alternate-background-color|selection-background-color|"
        "color|selection-color|gridline-color|placeholder-text-color|border(?:-[a-z]+)*)(\\s*:\\s*)([^;}]+)"));

    QString out;
    qsizetype last = 0;

    auto it = property.globalMatch(qss);
    while (it.hasNext()) {
        const auto match = it.next();
        const QString name = match.captured(1);

        const ColorMap& map = name.startsWith(QLatin1String("border")) ? borderMap()
                              : name.contains(QLatin1String("background")) ? backgroundMap()
                                                                           : textMap();

        out += qss.mid(last, match.capturedStart(3) - last);
        out += mapColors(match.captured(3), map);
        last = match.capturedEnd(3);
    }

    out += qss.mid(last);
    return out;
}

QString styled(const QString& lightQss)
{
    return g_dark ? toDark(lightQss) : lightQss;
}

QString dialogQss()
{
    return QStringLiteral(R"(
QDialog { background-color: #F3F7F5; color: #172033; font-family: "Segoe UI"; font-size: 10pt; }
QLabel { color: #344054; background: transparent; }
QLabel[role="title"] { color: #172033; font-size: 17pt; font-weight: 800; }
QLabel[role="hint"] { color: #667085; font-size: 9pt; }
QLineEdit, QComboBox, QDoubleSpinBox, QSpinBox, QDateEdit {
    color: #172033;
    background-color: #FFFFFF;
    border: 1px solid #D0D5DD;
    border-radius: 10px;
    padding: 8px 12px;
    min-height: 24px;
    selection-background-color: #16A765;
    selection-color: #FFFFFF;
}
QLineEdit:hover, QComboBox:hover, QDoubleSpinBox:hover, QSpinBox:hover, QDateEdit:hover { border: 1px solid #98A2B3; }
QLineEdit:focus, QComboBox:focus, QDoubleSpinBox:focus, QSpinBox:focus, QDateEdit:focus { border: 1px solid #16A765; }
QComboBox::drop-down, QDateEdit::drop-down {
    subcontrol-origin: padding; subcontrol-position: center right;
    width: 30px; border: none; background: transparent;
}
QComboBox::down-arrow, QDateEdit::down-arrow { image: url(:/icons/chevron-down.png); width: 12px; height: 12px; }
QDoubleSpinBox::up-button, QDoubleSpinBox::down-button, QSpinBox::up-button, QSpinBox::down-button {
    width: 0px; height: 0px; border: none; margin: 0; padding: 0;
}
QComboBox QAbstractItemView {
    color: #172033; background-color: #FFFFFF; border: 1px solid #D0D5DD; border-radius: 9px;
    padding: 4px; outline: 0; selection-background-color: #E3F5EB; selection-color: #0B6B3F;
}
QCheckBox { color: #344054; spacing: 8px; background: transparent; }
QCalendarWidget QWidget { color: #172033; background-color: #FFFFFF; }
QCalendarWidget QToolButton { color: #172033; background: transparent; border: none; border-radius: 6px; padding: 4px 8px; font-weight: 600; }
QCalendarWidget QToolButton:hover { background-color: #EAECF0; }
QCalendarWidget QAbstractItemView:enabled { color: #172033; background-color: #FFFFFF; selection-background-color: #16A765; selection-color: #FFFFFF; outline: 0; }
QCalendarWidget QAbstractItemView:disabled { color: #98A2B3; }
QPushButton[accent="true"] {
    color: #FFFFFF; border: none; border-radius: 11px; padding: 0 20px; min-height: 42px; font-weight: 700;
    background-color: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #1FB872, stop:1 #12A05E);
}
QPushButton[accent="true"]:hover { background-color: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #19A965, stop:1 #0E8B51); }
QPushButton[accent="true"]:pressed { background-color: #0B7444; }
QPushButton[accent="true"]:disabled { background-color: #E4E7EC; color: #98A2B3; }
QPushButton[ghost="true"] {
    color: #344054; background-color: #FFFFFF; border: 1px solid #D0D5DD; border-radius: 11px;
    padding: 0 18px; min-height: 42px; font-weight: 600;
}
QPushButton[ghost="true"]:hover { background-color: #F2F7F4; border: 1px solid #98A2B3; }
QPushButton[ghost="true"]:pressed { background-color: #E4EBE7; }
QMessageBox QPushButton { color: #344054; background-color: #FFFFFF; border: 1px solid #D0D5DD; border-radius: 9px; padding: 7px 18px; min-width: 84px; font-weight: 600; }
)");
}

QColor text()    { return g_dark ? QColor("#E7F1EC") : QColor("#172033"); }
QColor muted()   { return g_dark ? QColor("#8FA79B") : QColor("#667085"); }
QColor grid()    { return g_dark ? QColor("#26382F") : QColor("#E4E9E6"); }
QColor income()  { return g_dark ? QColor("#22C27A") : QColor("#12A05E"); }
QColor expense() { return g_dark ? QColor("#F0605A") : QColor("#E5484D"); }

QColor incomeText()  { return g_dark ? QColor("#3DCB8B") : QColor("#0E8B51"); }
QColor expenseText() { return g_dark ? QColor("#FF7A73") : QColor("#D63F39"); }

QColor categoryColor(const QString& category)
{
    // Відомі категорії мають закріплені кольори, решта - стабільний колір за хешем назви
    static const QHash<QString, QString> known = {
        {"продукти", "#22C55E"}, {"їжа", "#22C55E"}, {"кафе та ресторани", "#F59E0B"},
        {"транспорт", "#3B82F6"}, {"паливо", "#0EA5E9"}, {"житло", "#8B5CF6"},
        {"комунальні", "#A78BFA"}, {"розваги", "#EC4899"}, {"здоров'я", "#EF4444"},
        {"одяг і взуття", "#F97316"}, {"навчання", "#06B6D4"}, {"підписки", "#6366F1"},
        {"спорт", "#14B8A6"}, {"зв'язок", "#38BDF8"}, {"подорожі", "#EAB308"},
        {"подарунки", "#F43F5E"}, {"техніка", "#64748B"},
        {"зарплата", "#10B981"}, {"стипендія", "#84CC16"}, {"допомога від батьків", "#22D3EE"},
        {"підробіток", "#2DD4BF"}, {"фріланс", "#A3E635"}, {"кешбек", "#FBBF24"},
        {"інше", "#94A3B8"}, {"інші", "#94A3B8"}, {"імпорт", "#94A3B8"},
    };

    static const char* fallback[] = {
        "#12A05E", "#3B82F6", "#F59E0B", "#8B5CF6", "#EF4444", "#14B8A6", "#EC4899", "#84CC16",
        "#F97316", "#06B6D4", "#A855F7", "#EAB308", "#6366F1", "#F43F5E", "#10B981", "#0EA5E9",
    };

    const QString key = category.trimmed().toLower();

    const auto it = known.constFind(key);
    if (it != known.constEnd()) return QColor(it.value());

    return QColor(QLatin1String(fallback[fnv1a(key) % (sizeof(fallback) / sizeof(fallback[0]))]));
}

QIcon categoryDot(const QString& category, int size)
{
    const QColor color = categoryColor(category);
    const QString key = QStringLiteral("%1|%2").arg(color.name()).arg(size);

    static ValueCache<QString, QIcon> iconCache(256);
    return iconCache.getOrCompute(key, [&]() {
        const qreal ratio = 2.0;

        QPixmap pixmap(int(size * ratio), int(size * ratio));
        pixmap.setDevicePixelRatio(ratio);
        pixmap.fill(Qt::transparent);

        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(1.5, 1.5, size - 3.0, size - 3.0));
        painter.end();

        return QIcon(pixmap);
    });
}

ScopedMode::ScopedMode(bool dark) : m_previous(g_dark) { g_dark = dark; }
ScopedMode::~ScopedMode() { g_dark = m_previous; }

} // namespace Theme
