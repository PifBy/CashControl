#include "authmanager.h"

#include <QFile>
#include <QSaveFile>
#include <QTextStream>
#include <QDir>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QDateTime>
#include <QDebug>
#include <QStringList>

AuthManager::AuthManager() {}

QString AuthManager::generateSalt() {
    return QString::number(QRandomGenerator::global()->generate64(), 16);
}

QString AuthManager::hashPassword(const QString& password, const QString& salt) {
    QByteArray data = (password + salt).toUtf8();

    QByteArray hash = QCryptographicHash::hash(data, QCryptographicHash::Sha256);

    return QString(hash.toHex());
}

bool AuthManager::registerUser(const QString& username, const QString& password) {
    if (username.isEmpty() || password.isEmpty()) {
        return false;
    }

    QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir directory;

    if (!directory.mkpath(dataPath))
    {
        qDebug() << "Не вдалося створити папку даних";
        return false;
    }

    QString filePath = dataPath + "/users.txt";
    QFile file(filePath);

    int nextID = 1;

    if(file.exists()) {
        if(!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return false;
        }

        QTextStream in(&file);

        while(!in.atEnd()) {
            QString line = in.readLine();
            if (line.trimmed().isEmpty()) {
                continue;
            }
            QStringList parts = line.split("|");

            if (parts.size() != 5) {
                file.close();
                return false;
            }

            bool ok = false;
            int id = parts[0].toInt(&ok);

            if (!ok || id <= 0) {
                file.close();
                return false;
            }

            // check login

            if (parts[1] == username) {
                qDebug() << "Логін уже існує";
                file.close();
                return false;
            }

            if (id >= nextID)
            {
                nextID = id + 1;
            }
        }

        file.close();
    }

    QString salt = generateSalt();
    QString passwordHash = hashPassword(password, salt);

    QString date = QDateTime::currentDateTime().toString(Qt::ISODate);
    QString userFolder = dataPath + "/users/" + QString::number(nextID);

    if (QDir(userFolder).exists()) {
        return false;
    }

    QString oldContent;

    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return false;
        }

        oldContent = QString::fromUtf8(file.readAll());
        file.close();
    }


    QSaveFile output(filePath);

    if (!output.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream out(&output);

    out << oldContent;

    if (!oldContent.isEmpty() && !oldContent.endsWith('\n')) {
        out << "\n";
    }

    out << nextID << "|" << username << "|" << passwordHash << "|" << salt << "|" << date << "\n";

    out.flush();

    if (!output.commit()) {
        qDebug() << "Помилка запису користувача";
        return false;
    }

    qDebug() << "Користувача зареєстровано:" << username << "ID:" << nextID;

    return true;
}

bool AuthManager::login(const QString& username, const QString& password) {
    logout();

    if (username.isEmpty() || password.isEmpty())
    {
        qDebug() << "Логін або пароль порожній";
        return false;
    }

    QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

    QFile file(dataPath + "/users.txt");

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qDebug() << "Файл користувачів не знайдено";
        return false;
    }

    QTextStream in(&file);

    while (!in.atEnd()) {
        QString line = in.readLine();
        QStringList parts = line.split("|");

        if (parts.size() != 5) {
            continue;
        }

        int id = parts[0].toInt();
        QString savedUsername = parts[1];
        QString savedHash = parts[2];
        QString salt = parts[3];

        if (savedUsername == username) {
            QString enteredHash = hashPassword(password, salt);

            if (enteredHash == savedHash) {
                currentUser = User(id, savedUsername);

                file.close();

                qDebug() << "Вхід виконано:" << savedUsername;

                return true;
            }

            break;
        }
    }

    file.close();

    qDebug() << "Невірний логін або пароль";
    return false;
}

void AuthManager::logout() {
    currentUser = User();
}

bool AuthManager::isLoggedIn() const{
    return currentUser.getID() != -1;
}

User AuthManager::getCurrentUser() const {
    return currentUser;
}