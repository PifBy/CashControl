#ifndef CHARTWIDGETS_H
#define CHARTWIDGETS_H

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QEvent;
class QMouseEvent;

// Кільцева діаграма (наприклад, витрати за категоріями).
// Малюється через QPainter, тому модуль Qt Charts не потрібен.
class DonutChart : public QWidget
{
    Q_OBJECT

public:
    explicit DonutChart(QWidget *parent = nullptr);

    // items: пари "назва - сума", бажано відсортовані за спаданням.
    // Усе після maxSlices категорій об'єднується в "Інші".
    void setData(const QVector<QPair<QString, double>> &items, int maxSlices = 5);
    void setCenterCaption(const QString &caption);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void categoryClicked(const QString &category);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QVector<QPair<QString, double>> m_items;
    QString m_caption;
    double m_total = 0.0;
    int m_hoveredIndex = -1;

    int hitTest(const QPointF &pos) const;
};

// Стовпчаста діаграма "доходи / витрати" по періодах (місяцях).
class BarChart : public QWidget
{
    Q_OBJECT

public:
    explicit BarChart(QWidget *parent = nullptr);

    void setData(const QStringList &labels, const QVector<double> &income, const QVector<double> &expense);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QStringList m_labels;
    QVector<double> m_income;
    QVector<double> m_expense;
    int m_hoveredGroup = -1;

    int hitTestGroup(const QPointF &pos) const;
};

#endif // CHARTWIDGETS_H
