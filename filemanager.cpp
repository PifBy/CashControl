#include "filemanager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>
#include <QStringList>

#include <memory>
#include <stdexcept>

#include "income.h"
#include "expense.h"

static QString escapeField(QString value) {
    value.replace("\\", "\\\\");
    value.replace("|", "\\|");
    value.replace("\n", "\\n");
    value.replace("\r", "\\r");

    return value;
}

static QStringList splitEscapedLine(const QString& line) {
    QStringList fields;
    QString field;

    bool escaped = false;

    for (QChar ch : line) {
        if (escaped) {
            if (ch == 'n') field += '\n';
            else if (ch == 'r') field += '\r';
            else field += ch;

            escaped = false;
        } else if (ch == '\\') {
            escaped = true;
        } else if (ch == '|') {
            fields.append(field);
            field.clear();
        } else {
            field += ch;
        }
    }

    if (escaped) field += '\\';

    fields.append(field);

    return fields;
}

QString FileManager::userTransactionsFilePath(int userID) {
    if (userID <= 0) {
        throw std::invalid_argument( "Некоректний ID користувача");
    }

    QString appDataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

    if (appDataPath.isEmpty()) {
        throw std::runtime_error( "Не вдалося визначити папку даних програми");
    }

    return QDir(appDataPath).filePath(QString("users/%1/transactions.txt").arg(userID));
}

void FileManager::saveTransactions(
    const QString& fileName,
    const TransactionManager& manager)
{
    QFileInfo fileInfo(fileName);
    QDir directory;

    if (!directory.mkpath(fileInfo.absolutePath())) {
        throw std::runtime_error("Не вдалося створити папку користувача");
    }

    QSaveFile file(fileName);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        throw std::runtime_error("Не вдалося відкрити файл для збереження");
    }

    QTextStream out(&file);

    for (const auto& transaction : manager.getTransactions()) {
        out << escapeField(transaction->getType()) << "|"
            << QString::number(transaction->getAmount(), 'f', 2) << "|"
            << escapeField(transaction->getCategory()) << "|"
            << escapeField(transaction->getDate()) << "|"
            << escapeField(transaction->getDescription()) << "|"
            << escapeField(transaction->getPlace()) << "|"
            << escapeField(transaction->getCurrency()) << "|"
            << QString::number(transaction->getOriginalAmount(), 'f', 2) << "|"
            << QString::number(transaction->getRate(), 'f', 6)
            << "\n";
    }

    out.flush();

    if (out.status() != QTextStream::Ok || !file.commit()) {
        throw std::runtime_error("Помилка запису транзакцій у файл");
    }
}

void FileManager::loadTransactions(
    const QString& fileName,
    TransactionManager& manager)
{
    manager.clearTransactions();
    QFile file(fileName);

    if (!file.exists()) return;

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        throw std::runtime_error("Не вдалося відкрити файл транзакцій");
    }

    QTextStream in(&file);

    while (!in.atEnd()) {
        QString line = in.readLine();

        if (line.isEmpty()) continue;

        QStringList parts = splitEscapedLine(line);

        // Старий формат мав 5 полів, новий - 9 (місце, валюта, сума у валюті, курс)
        if (parts.size() != 5 && parts.size() != 9) {
            throw std::runtime_error("Неправильний формат файлу транзакцій");
        }

        bool amountOk = false;
        double amount = parts[1].toDouble(&amountOk);

        if (!amountOk || amount < 0) {
            throw std::runtime_error("Некоректна сума транзакції");
        }

        QString type = parts[0];
        QString category = parts[2];
        QString date = parts[3];
        QString description = parts[4];

        std::unique_ptr<Transaction> transaction;

        if (type == "Income") {
            transaction = std::make_unique<Income>(amount, category, date, description);
        }
        else if (type == "Expense") {
            transaction = std::make_unique<Expense>(amount, category, date, description);
        }
        else {
            throw std::runtime_error("Невідомий тип транзакції");
        }

        if (parts.size() == 9) {
            transaction->setPlace(parts[5]);
            transaction->setForeign(parts[6], parts[7].toDouble(), parts[8].toDouble());
        }

        manager.addTransaction(std::move(transaction));
    }

    file.close();
}