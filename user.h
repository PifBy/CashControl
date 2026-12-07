#ifndef USER_H
#define USER_H

#include <QString>

class User
{
private:
    int id;
    QString username;
public:
    User();
    User(int id, const QString& username);

    int getID() const;
    QString getUsername() const;

    void setID(int id);
    void setUsername(const QString& username);
};

#endif // USER_H
