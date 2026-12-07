#ifndef AUTHMANAGER_H
#define AUTHMANAGER_H

#include <QString>
#include "user.h"

class AuthManager
{
private:
    User currentUser;

    QString generateSalt();
    QString hashPassword(const QString& password, const QString& salt);
public:
    AuthManager();

    bool registerUser(const QString& username, const QString& password);
    bool login(const QString& username, const QString& password);

    void logout();

    bool isLoggedIn() const;
    User getCurrentUser() const;
};

#endif // AUTHMANAGER_H
