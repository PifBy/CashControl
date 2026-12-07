#include "logindialog.h"
#include "ui_logindialog.h"

#include "registerdialog.h"

#include <QMessageBox>

LoginDialog::LoginDialog(AuthManager* authManager, QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::LoginDialog),
    authManager(authManager)
{
    ui->setupUi(this);
    setFixedSize(size());
    ui->editUsername->setFocus();

    ui->lblError->clear();

    connect(ui->btnLogin, &QPushButton::clicked, this, &LoginDialog::login);
    connect(ui->btnRegister, &QPushButton::clicked, this, &LoginDialog::openRegisterDialog);
    connect(ui->editPassword, &QLineEdit::returnPressed, this, &LoginDialog::login);
}

LoginDialog::~LoginDialog()
{
    delete ui;
}

void LoginDialog::login() {
    QString username = ui->editUsername->text().trimmed();
    QString password = ui->editPassword->text();

    if (username.isEmpty() || password.isEmpty()) {
        ui->lblError->setText("Заповніть логін і пароль");

        return;
    }

    if (authManager->login(username, password)) {
        accept();
    } else {
        ui->lblError->setText("Неправильний логін або пароль");
    }
}

void LoginDialog::openRegisterDialog() {
    RegisterDialog dialog(authManager, this );

    dialog.exec();
}