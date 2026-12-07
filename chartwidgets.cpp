#include "chartwidgets.h"
#include "finance.h"
#include "theme.h"

#include <QEvent>
#include <QFontMetrics>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

QString compactNumber(double value)
{
    const double a = std::fabs(value);

    if (a >= 1000000.0) return QString::number(value / 1000000.0, 'f', 1) + "M";
    if (a >= 100000.0)  return QString::number(std::round(value / 1000.0)) + "k";
    if (a >= 1000.0) {
        const double k = value / 1000.0;
        const bool whole = std::fabs(k - std::round(k)) < 0.05;
        return QString::number(k, 'f', whole ? 0 : 1) + "k";
    }

    return QString::number(std::round(value));
}

double niceCeil(double v)
{
    if (v <= 0.0) return 1.0;

    const double exponent = std::pow(10.0, std::floor(std::log10(v)));
    const double f = v / exponent;
    double nf = 10.0;

    if (f <= 1.0) nf = 1.0;
    else if (f <= 2.0) nf = 2.0;
    else if (f <= 2.5) nf = 2.5;
    else if (f <= 5.0) nf = 5.0;

    return nf * exponent;
}

void drawEmptyState(QPainter &p, const QRect &r)
{
    p.setPen(Theme::muted());
    p.drawText(r, Qt::AlignCenter, QStringLiteral("Поки немає даних"));
}

} // namespace

// ------------------------------------------------------------------ DonutChart

DonutChart::DonutChart(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(true);
    m_caption = QStringLiteral("грн");
}

void DonutChart::setCenterCaption(const QString &caption)
{
    m_caption = caption;
    update();
}

void DonutChart::setData(const QVector<QPair<QString, double>> &items, int maxSlices)
{
    m_items.clear();
    m_total = 0.0;
    m_hoveredIndex = -1;

    double others = 0.0;
    int count = 0;

    for (const auto &item : items) {
        if (item.second <= 0.0) continue;

        if (count < maxSlices) {
            m_items.append(item);
        } else {
            others += item.second;
        }

        ++count;
    }

    if (others > 0.0) {
        m_items.append({QStringLiteral("Інші"), others});
    }

    for (const auto &item : m_items) m_total += item.second;

    update();
}

QSize DonutChart::sizeHint() const { return QSize(380, 220); }
QSize DonutChart::minimumSizeHint() const { return QSize(260, 170); }

int DonutChart::hitTest(const QPointF &pos) const
{
    if (m_total <= 0.0 || m_items.isEmpty()) return -1;

    const double side = std::min<double>(height() - 8.0, width() * 0.46);
    if (side < 60.0) return -1;

    const QRectF box(4.0, (height() - side) / 2.0, side, side);
    const double thickness = side * 0.16;

    // Чи курсор на самому кільці
    const QPointF center = box.center();
    const double dx = pos.x() - center.x();
    const double dy = pos.y() - center.y();
    const double dist = std::hypot(dx, dy);
    const double outerR = side / 2.0 + 4.0;
    const double innerR = side / 2.0 - thickness - 4.0;

    if (dist >= innerR && dist <= outerR) {
        double cwDeg = std::atan2(dx, -dy) * 180.0 / kPi;
        if (cwDeg < 0.0) cwDeg += 360.0;

        double acc = 0.0;
        for (int i = 0; i < m_items.size(); ++i) {
            acc += m_items[i].second / m_total * 360.0;
            if (cwDeg <= acc || i == m_items.size() - 1) return i;
        }
    }

    // Чи курсор на рядку легенди
    const double lx = box.right() + 28.0;
    const double lw = width() - lx - 6.0;
    if (lw >= 70.0) {
        const double rowH = 30.0;
        const double startY = (height() - rowH * m_items.size()) / 2.0;

        for (int i = 0; i < m_items.size(); ++i) {
            const QRectF rowRect(lx - 6.0, startY + i * rowH, lw + 6.0, rowH);
            if (rowRect.contains(pos)) return i;
        }
    }

    return -1;
}

void DonutChart::mouseMoveEvent(QMouseEvent *event)
{
    const int idx = hitTest(event->position());
    if (idx != m_hoveredIndex) {
        m_hoveredIndex = idx;
        update();
    }

    if (idx >= 0 && idx < m_items.size()) {
        const QString &name = m_items[idx].first;
        const double amount = m_items[idx].second;
        const double share = m_total > 0.0 ? amount / m_total * 100.0 : 0.0;
        const bool clickable = name != QLatin1String("Інші");

        setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);

        QString tip = QStringLiteral("%1\n%2 (%3%)")
                          .arg(name, Finance::formatMoney(amount),
                               QString::number(share, 'f', share < 10.0 ? 1 : 0));
        if (clickable) tip += QStringLiteral("\nНатисніть, щоб відкрити операції");

        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    } else {
        setCursor(Qt::ArrowCursor);
        QToolTip::hideText();
    }

    QWidget::mouseMoveEvent(event);
}

void DonutChart::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        const int idx = hitTest(event->position());
        if (idx >= 0 && idx < m_items.size() && m_items[idx].first != QLatin1String("Інші")) {
            emit categoryClicked(m_items[idx].first);
            return;
        }
    }

    QWidget::mousePressEvent(event);
}

void DonutChart::leaveEvent(QEvent *event)
{
    if (m_hoveredIndex != -1) {
        m_hoveredIndex = -1;
        update();
    }
    setCursor(Qt::ArrowCursor);
    QToolTip::hideText();
    QWidget::leaveEvent(event);
}

void DonutChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    if (m_total <= 0.0) {
        drawEmptyState(p, rect());
        return;
    }

    const double side = std::min<double>(height() - 8.0, width() * 0.46);
    if (side < 60.0) return;

    const QRectF box(4.0, (height() - side) / 2.0, side, side);
    const double thickness = side * 0.16;
    const QRectF arcRect = box.adjusted(thickness / 2, thickness / 2, -thickness / 2, -thickness / 2);

    const bool hasHover = m_hoveredIndex >= 0 && m_hoveredIndex < m_items.size();

    // Сегменти кільця. 0° - це 3 година, тому стартуємо з 90° і йдемо за годинниковою.
    double angle = 90.0;
    const double gap = m_items.size() > 1 ? 1.4 : 0.0;

    for (int i = 0; i < m_items.size(); ++i) {
        const double span = m_items[i].second / m_total * 360.0;
        const double drawSpan = std::max(0.2, span - gap);

        QColor sliceColor = Theme::categoryColor(m_items[i].first);
        double penWidth = thickness;
        if (hasHover) {
            if (i == m_hoveredIndex) penWidth = thickness + 4.0;
            else sliceColor.setAlpha(135);
        }

        p.setPen(QPen(sliceColor, penWidth, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(arcRect, int((angle - gap / 2.0) * 16.0), int(-drawSpan * 16.0));

        angle -= span;
    }

    // Текст у центрі
    QFont valueFont = font();
    valueFont.setBold(true);
    valueFont.setPointSizeF(font().pointSizeF() * 1.7);
    QFont capFont = font();
    capFont.setPointSizeF(font().pointSizeF() * 0.9);

    const QFontMetrics vfm(valueFont);
    const QFontMetrics cfm(capFont);
    const double blockH = vfm.height() + cfm.height();
    const QRectF center = arcRect.adjusted(thickness, thickness, -thickness, -thickness);
    const double top = center.center().y() - blockH / 2.0;

    const double centerVal = hasHover ? m_items[m_hoveredIndex].second : m_total;
    const QString centerCap = hasHover
                                  ? cfm.elidedText(m_items[m_hoveredIndex].first, Qt::ElideRight, int(center.width()))
                                  : m_caption;

    p.setFont(valueFont);
    p.setPen(Theme::text());
    p.drawText(QRectF(center.left(), top, center.width(), vfm.height()),
               Qt::AlignHCenter | Qt::AlignVCenter, compactNumber(centerVal));

    p.setFont(capFont);
    p.setPen(Theme::muted());
    p.drawText(QRectF(center.left(), top + vfm.height(), center.width(), cfm.height()),
               Qt::AlignHCenter | Qt::AlignVCenter, centerCap);

    // Легенда праворуч
    const double lx = box.right() + 28.0;
    const double lw = width() - lx - 6.0;
    if (lw < 70.0) return;

    const double rowH = 30.0;
    double y = (height() - rowH * m_items.size()) / 2.0;

    p.setFont(font());
    const QFontMetrics fm(font());

    for (int i = 0; i < m_items.size(); ++i) {
        const bool hovered = i == m_hoveredIndex;
        const double share = m_items[i].second / m_total;

        if (hovered) {
            QColor bg = Theme::text();
            bg.setAlpha(Theme::isDark() ? 24 : 14);
            p.setPen(Qt::NoPen);
            p.setBrush(bg);
            p.drawRoundedRect(QRectF(lx - 6.0, y + 1.0, lw + 6.0, rowH - 2.0), 7.0, 7.0);
        }

        QColor dotColor = Theme::categoryColor(m_items[i].first);
        if (hasHover && !hovered) dotColor.setAlpha(150);

        p.setPen(Qt::NoPen);
        p.setBrush(dotColor);
        p.drawEllipse(QPointF(lx + 5.0, y + rowH / 2.0), hovered ? 6.0 : 5.0, hovered ? 6.0 : 5.0);

        const QString pct = QString::number(share * 100.0, 'f', share < 0.1 ? 1 : 0) + "%";
        const double pctW = 46.0;

        QFont rowFont = font();
        rowFont.setBold(hovered);
        p.setFont(rowFont);
        const QFontMetrics rfm(rowFont);

        p.setPen(Theme::text());
        const QString name = rfm.elidedText(m_items[i].first, Qt::ElideRight, int(lw - 18.0 - pctW));
        p.drawText(QRectF(lx + 18.0, y, lw - 18.0 - pctW, rowH), Qt::AlignVCenter | Qt::AlignLeft, name);

        p.setPen(hovered ? Theme::text() : Theme::muted());
        p.drawText(QRectF(lx + lw - pctW, y, pctW, rowH), Qt::AlignVCenter | Qt::AlignRight, pct);

        y += rowH;
    }
}

// -------------------------------------------------------------------- BarChart

BarChart::BarChart(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(true);
}

void BarChart::setData(const QStringList &labels,
                       const QVector<double> &income,
                       const QVector<double> &expense)
{
    m_labels = labels;
    m_income = income;
    m_expense = expense;
    m_hoveredGroup = -1;
    update();
}

QSize BarChart::sizeHint() const { return QSize(460, 220); }
QSize BarChart::minimumSizeHint() const { return QSize(300, 170); }

int BarChart::hitTestGroup(const QPointF &pos) const
{
    const int n = m_labels.size();
    double maxValue = 0.0;
    for (int i = 0; i < n; ++i) {
        if (i < m_income.size()) maxValue = std::max(maxValue, m_income[i]);
        if (i < m_expense.size()) maxValue = std::max(maxValue, m_expense[i]);
    }
    if (n == 0 || maxValue <= 0.0) return -1;

    const double left = 46.0, right = 6.0, top = 30.0, bottom = 26.0;
    const QRectF plot(left, top, width() - left - right, height() - top - bottom);
    if (plot.width() < 60.0 || plot.height() < 40.0) return -1;

    if (!plot.adjusted(0.0, 0.0, 0.0, bottom).contains(pos)) return -1;

    const int idx = int((pos.x() - plot.left()) / (plot.width() / n));
    return (idx >= 0 && idx < n) ? idx : -1;
}

void BarChart::mouseMoveEvent(QMouseEvent *event)
{
    const int group = hitTestGroup(event->position());
    if (group != m_hoveredGroup) {
        m_hoveredGroup = group;
        update();
    }

    if (group >= 0 && group < m_labels.size()) {
        const double inc = group < m_income.size() ? m_income[group] : 0.0;
        const double exp = group < m_expense.size() ? m_expense[group] : 0.0;
        const double bal = inc - exp;

        const QString tip = QStringLiteral("%1\nДоходи: +%2\nВитрати: −%3\nБаланс: %4")
                                .arg(m_labels[group], Finance::formatMoney(inc),
                                     Finance::formatMoney(exp), Finance::formatMoney(bal));
        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    } else {
        QToolTip::hideText();
    }

    QWidget::mouseMoveEvent(event);
}

void BarChart::leaveEvent(QEvent *event)
{
    if (m_hoveredGroup != -1) {
        m_hoveredGroup = -1;
        update();
    }
    QToolTip::hideText();
    QWidget::leaveEvent(event);
}

void BarChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const int n = m_labels.size();
    double maxValue = 0.0;

    for (int i = 0; i < n; ++i) {
        if (i < m_income.size()) maxValue = std::max(maxValue, m_income[i]);
        if (i < m_expense.size()) maxValue = std::max(maxValue, m_expense[i]);
    }

    if (n == 0 || maxValue <= 0.0) {
        drawEmptyState(p, rect());
        return;
    }

    QFont small = font();
    small.setPointSizeF(font().pointSizeF() * 0.9);
    p.setFont(small);
    const QFontMetrics fm(small);

    const double axisMax = niceCeil(maxValue);
    const int gridLines = 4;

    const double left = 46.0, right = 6.0, top = 30.0, bottom = 26.0;
    const QRectF plot(left, top, width() - left - right, height() - top - bottom);
    if (plot.width() < 60.0 || plot.height() < 40.0) return;

    // М'яка підсвітка колонки під курсором
    const double groupW = plot.width() / n;
    if (m_hoveredGroup >= 0 && m_hoveredGroup < n) {
        QColor bandColor = Theme::text();
        bandColor.setAlpha(Theme::isDark() ? 20 : 12);
        p.setPen(Qt::NoPen);
        p.setBrush(bandColor);
        p.drawRoundedRect(QRectF(plot.left() + groupW * m_hoveredGroup + 3.0, plot.top(),
                                 std::max(8.0, groupW - 6.0), plot.height()),
                          6.0, 6.0);
    }

    // Легенда у правому верхньому куті
    {
        const QString inc = QStringLiteral("Доходи");
        const QString exp = QStringLiteral("Витрати");
        const double expW = fm.horizontalAdvance(exp);
        const double incW = fm.horizontalAdvance(inc);
        double x = width() - right - expW - 16.0;

        p.setPen(Qt::NoPen);
        p.setBrush(Theme::expense());
        p.drawEllipse(QPointF(x, 10.0), 4.5, 4.5);
        p.setPen(Theme::muted());
        p.drawText(QPointF(x + 10.0, 10.0 + fm.ascent() / 2.0 - 1.0), exp);

        x -= incW + 30.0;

        p.setPen(Qt::NoPen);
        p.setBrush(Theme::income());
        p.drawEllipse(QPointF(x, 10.0), 4.5, 4.5);
        p.setPen(Theme::muted());
        p.drawText(QPointF(x + 10.0, 10.0 + fm.ascent() / 2.0 - 1.0), inc);
    }

    // Сітка та підписи осі Y
    for (int i = 0; i <= gridLines; ++i) {
        const double v = axisMax * i / gridLines;
        const double y = plot.bottom() - plot.height() * i / gridLines;

        p.setPen(QPen(Theme::grid(), 1.0, i == 0 ? Qt::SolidLine : Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));

        p.setPen(Theme::muted());
        p.drawText(QRectF(0.0, y - 9.0, left - 8.0, 18.0),
                   Qt::AlignVCenter | Qt::AlignRight, compactNumber(v));
    }

    // Стовпчики
    const double barW = std::min(groupW * 0.28, 28.0);
    const double gapBetween = 4.0;

    auto drawBar = [&](double x, double value, const QColor &color) {
        if (value <= 0.0) return;

        const double h = std::max(3.0, plot.height() * value / axisMax);
        QPainterPath path;
        path.addRoundedRect(QRectF(x, plot.bottom() - h, barW, h), 4.0, 4.0);

        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(path);
    };

    for (int i = 0; i < n; ++i) {
        const double cx = plot.left() + groupW * (i + 0.5);
        const bool hovered = i == m_hoveredGroup;

        drawBar(cx - barW - gapBetween / 2.0, i < m_income.size() ? m_income[i] : 0.0, Theme::income());
        drawBar(cx + gapBetween / 2.0, i < m_expense.size() ? m_expense[i] : 0.0, Theme::expense());

        QFont labelFont = small;
        labelFont.setBold(hovered);
        p.setFont(labelFont);
        p.setPen(hovered ? Theme::text() : Theme::muted());
        p.drawText(QRectF(cx - groupW / 2.0, plot.bottom() + 6.0, groupW, 18.0),
                   Qt::AlignHCenter | Qt::AlignTop, m_labels[i]);
    }
}
