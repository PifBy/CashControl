#include "user.h"

User::User() {
    id = -1;
    username = "";
}

User::User(int id, const QString& username) : id(id), username(username) {}

int User::getID() const {
    return id;
}

QString User::getUsername() const {
    return username;
}

void User::setID(int id) {
    this->id = id;
}

void User::setUsername(const QString& username) {
    this->username = username;
}