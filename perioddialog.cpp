#include "perioddialog.h"

#include "theme.h"

#include <QDateEdit>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

PeriodDialog::PeriodDialog(const QDate& from, const QDate& to, QWidget* parent) : QDialog(parent)
{
    setWindowTitle("Свій період — CashControl");
    setModal(true);
    setMinimumWidth(360);
    setStyleSheet(Theme::styled(Theme::dialogQss()));

    auto* title = new QLabel("Свій період");
    title->setProperty("role", "title");
    auto* hint = new QLabel("Обраний діапазон застосується до таблиць, діаграм і статистики");
    hint->setProperty("role", "hint");
    hint->setWordWrap(true);

    const QDate today = QDate::currentDate();

    m_from = new QDateEdit(from.isValid() ? from : today.addMonths(-1));
    m_to = new QDateEdit(to.isValid() ? to : today);
    for (QDateEdit* edit : {m_from, m_to}) {
        edit->setCalendarPopup(true);
        edit->setDisplayFormat("dd.MM.yyyy");
    }

    auto* form = new QFormLayout;
    form->setSpacing(10);
    form->addRow("Від", m_from);
    form->addRow("До", m_to);

    auto* cancel = new QPushButton("Скасувати");
    cancel->setProperty("ghost", true);
    cancel->setCursor(Qt::PointingHandCursor);
    cancel->setAutoDefault(false);

    auto* apply = new QPushButton("Застосувати");
    apply->setProperty("accent", true);
    apply->setCursor(Qt::PointingHandCursor);
    apply->setDefault(true);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(apply);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(26, 22, 26, 22);
    root->setSpacing(12);
    root->addWidget(title);
    root->addWidget(hint);
    root->addLayout(form);
    root->addSpacing(6);
    root->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(apply, &QPushButton::clicked, this, &QDialog::accept);
}

QDate PeriodDialog::from() const { return qMin(m_from->date(), m_to->date()); }
QDate PeriodDialog::to() const { return qMax(m_from->date(), m_to->date()); }
