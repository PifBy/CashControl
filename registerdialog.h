#ifndef REGISTERDIALOG_H
#define REGISTERDIALOG_H

#include <QDialog>

#include "authmanager.h"

namespace Ui {
class RegisterDialog;
}

class RegisterDialog : public QDialog
{
    Q_OBJECT

private:
    Ui::RegisterDialog *ui;
    AuthManager* authManager;


public:
    explicit RegisterDialog(AuthManager* authManager, QWidget *parent = nullptr);
    ~RegisterDialog();

private:
    void registerUser();
};

#endif // REGISTERDIALOG_H
