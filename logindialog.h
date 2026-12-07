#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H

#include <QDialog>

#include "authmanager.h"

namespace Ui {
class LoginDialog;
}

class LoginDialog : public QDialog
{
    Q_OBJECT

private:
    Ui::LoginDialog *ui;
    AuthManager* authManager;

public:
    explicit LoginDialog(AuthManager* authManager, QWidget *parent = nullptr);
    ~LoginDialog();

private:
    void login();
    void openRegisterDialog();
};

#endif // LOGINDIALOG_H
