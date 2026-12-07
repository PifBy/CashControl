#include "mainwindow.h"

#include "authmanager.h"
#include "logindialog.h"

#include <QApplication>
#include <QDialog>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    AuthManager authManager;

    LoginDialog loginDialog(&authManager);

    if (loginDialog.exec() != QDialog::Accepted) {
        return 0;
    }

    User currentUser = authManager.getCurrentUser();

    MainWindow w(currentUser);
    w.show();
    return QApplication::exec();
}
