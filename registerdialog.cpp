#include "registerdialog.h"
#include "ui_registerdialog.h"

#include <QMessageBox>

RegisterDialog::RegisterDialog(AuthManager* authManager, QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::RegisterDialog)
    , authManager(authManager)
{
    ui->setupUi(this);
    setFixedSize(size());

    ui->lblError->clear();

    connect(ui->btnRegister, &QPushButton::clicked, this, &RegisterDialog::registerUser);
    connect(ui->btnBack, &QPushButton::clicked, this, &RegisterDialog::reject);
}

RegisterDialog::~RegisterDialog()
{
    delete ui;
}

void RegisterDialog::registerUser() {
    QString username = ui->editUsername->text().trimmed();
    QString password = ui->editPassword->text();
    QString repeatPassword = ui->editRepeatPassword->text();

    if (username.isEmpty() || password.isEmpty() || repeatPassword.isEmpty()) {
        ui->lblError->setText("Заповніть усі поля");
        return;
    }

    if (password != repeatPassword) {
        ui->lblError->setText("Паролі не співпадають");
        return;
    }

    if (password.length() < 6) {
        ui->lblError->setText("Пароль має містити мінімум 6 символів");
        return;
    }

    if (authManager->registerUser(username, password)) {
        QMessageBox::information(this, "Реєстрація", "Акаунт успішно створено");
        accept();
    } else {
        ui->lblError->setText("Не вдалося створити акаунт");
    }
}
