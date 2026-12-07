#include "recurringdialog.h"

#include "theme.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

RecurringDialog::RecurringDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle("Регулярний платіж — CashControl");
    setModal(true);
    setMinimumWidth(440);
    setStyleSheet(Theme::styled(Theme::dialogQss()));

    auto* title = new QLabel("Регулярний платіж");
    title->setProperty("role", "title");
    auto* hint = new QLabel("Операція створюватиметься автоматично щомісяця у вибраний день");
    hint->setProperty("role", "hint");
    hint->setWordWrap(true);

    m_type = new QComboBox;
    m_type->addItems({"Витрата", "Дохід"});

    m_amount = new QDoubleSpinBox;
    m_amount->setRange(0.01, 100000000.0);
    m_amount->setDecimals(2);
    m_amount->setValue(100.0);
    m_amount->setSuffix(" грн");

    m_category = new QLineEdit;
    m_category->setPlaceholderText("Наприклад: Підписки, Оренда, Стипендія");

    m_description = new QLineEdit;
    m_description->setPlaceholderText("Наприклад: Netflix");

    m_day = new QSpinBox;
    m_day->setRange(1, 31);
    m_day->setValue(QDate::currentDate().day());
    m_day->setSuffix("-го числа");

    m_start = new QDateEdit(QDate::currentDate());
    m_start->setCalendarPopup(true);
    m_start->setDisplayFormat("dd.MM.yyyy");

    auto* form = new QFormLayout;
    form->setSpacing(10);
    form->addRow("Тип", m_type);
    form->addRow("Сума", m_amount);
    form->addRow("Категорія", m_category);
    form->addRow("Опис", m_description);
    form->addRow("День місяця", m_day);
    form->addRow("Діє з", m_start);

    auto* cancel = new QPushButton("Скасувати");
    cancel->setProperty("ghost", true);
    cancel->setCursor(Qt::PointingHandCursor);
    cancel->setAutoDefault(false);

    m_save = new QPushButton("Зберегти");
    m_save->setProperty("accent", true);
    m_save->setCursor(Qt::PointingHandCursor);
    m_save->setDefault(true);
    m_save->setEnabled(false);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(m_save);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(26, 22, 26, 22);
    root->setSpacing(12);
    root->addWidget(title);
    root->addWidget(hint);
    root->addLayout(form);
    root->addSpacing(6);
    root->addLayout(buttons);

    connect(m_category, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_save->setEnabled(!text.trimmed().isEmpty());
    });
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_save, &QPushButton::clicked, this, &QDialog::accept);
}

void RecurringDialog::setRule(const RecurringRule& r)
{
    m_type->setCurrentIndex(r.income ? 1 : 0);
    m_amount->setValue(r.amount);
    m_category->setText(r.category);
    m_description->setText(r.description);
    m_day->setValue(r.day);
    m_start->setDate(r.start);
    m_lastGenerated = r.lastGenerated;
    setWindowTitle("Редагування платежу — CashControl");
}

RecurringRule RecurringDialog::rule() const
{
    RecurringRule r;
    r.income = m_type->currentIndex() == 1;
    r.amount = m_amount->value();
    r.category = m_category->text().trimmed();
    r.description = m_description->text().trimmed();
    r.day = m_day->value();
    r.start = m_start->date();
    r.lastGenerated = m_lastGenerated;
    return r;
}
