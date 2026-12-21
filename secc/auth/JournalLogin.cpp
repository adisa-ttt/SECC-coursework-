#include "JournalLogin.h"
#include "../storage/JournalDirectory.h"

#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QSaveFile>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

namespace {
const QString credentialsFile = QStringLiteral("journal.auth");
const QByteArray formatTag("SEC1");
constexpr int saltSize = 16;
constexpr int hashSize = 32;
constexpr int iterations = 600000;

QByteArray passwordHash(const QString &password, const QByteArray &salt) {
    const QByteArray bytes = password.toUtf8();
    QByteArray hash(hashSize, '\0');
    const int ok = PKCS5_PBKDF2_HMAC( bytes.constData(), bytes.size(), reinterpret_cast<const unsigned char *>(salt.constData()), salt.size()
                                     , iterations, EVP_sha256(), hash.size(), reinterpret_cast<unsigned char *>(hash.data()));
    return ok == 1 ? hash : QByteArray();
}

QString askPassword(const QString &prompt, bool &accepted) {
    return QInputDialog::getText(nullptr, "Вход в SECC", prompt, QLineEdit::Password, QString(), &accepted);
}

bool reportError(const QString &message) {
    QMessageBox::warning(nullptr, "Вход в SECC", message);
    return false;
}

bool createPassword() {
    while (true) {
        bool ok = false;
        const QString password = askPassword("Задайте пароль журнала", ok);
        if (!ok)
            return false;
        if (password.isEmpty()) {
            QMessageBox::information(nullptr, "SECC", "Введите непустой пароль.");
            continue;
        }
        const QString confirmation = askPassword("Повторите пароль", ok);
        if (!ok)
            return false;
        if (password != confirmation) {
            QMessageBox::information(nullptr, "SECC", "Пароли не совпадают.");
            continue;
        }

        QByteArray salt(saltSize, '\0');
        if (RAND_bytes(reinterpret_cast<unsigned char *>(salt.data()), salt.size()) != 1) {
            return reportError("Не удалось создать соль для пароля.");
        }
        const QByteArray hash = passwordHash(password, salt);
        if (hash.isEmpty()) {
            return reportError("Не удалось обработать пароль.");
        }
        QSaveFile file(credentialsFile);
        const QByteArray record = formatTag + salt + hash;
        if (!file.open(QIODevice::WriteOnly | QIODevice::Unbuffered)
            || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
            || file.write(record) != record.size() || !file.commit()) {
            return reportError("Не удалось сохранить файл пароля: " + file.errorString());
        }
        return true;
    }
}
}

bool authorizeJournal() {
    const QFileInfo info(credentialsFile);

    if (!info.exists() && !info.isSymLink()) {
        if (hasJournalArtifacts())
            return reportError("Файл пароля отсутствует. Вход закрыт. Восстановите journal.auth из доверенной резервной копии.");
        return createPassword();
    }
    return verifyJournalPassword();
}

static QByteArray readCredentials() {
    const QFileInfo info(credentialsFile);
    QFile file(credentialsFile);
    if (info.isSymLink() || !info.isFile() || !file.open(QIODevice::ReadOnly))
        return {};
    const auto expectedSize = formatTag.size() + saltSize + hashSize;
    const QByteArray record = file.read(expectedSize + 1);
    if (file.error() != QFileDevice::NoError || record.size() != expectedSize
        || !record.startsWith(formatTag))
        return {};
    return record;
}

bool credentialsFileValid() {
    return !readCredentials().isEmpty();
}

bool verifyJournalPassword() {
    const QByteArray record = readCredentials();
    if (record.isEmpty()) {
        return reportError("Неверный формат или ошибка чтения journal.auth. Вход закрыт.");
    }
    const QByteArray salt = record.mid(formatTag.size(), saltSize);
    const QByteArray savedHash = record.right(hashSize);
    while (true) {
        bool ok = false;
        const QString password = askPassword("Введите пароль журнала", ok);
        if (!ok) {
            return false;
        }
        const QByteArray hash = passwordHash(password, salt);
        if (hash.isEmpty()) {
            return reportError("Не удалось проверить пароль.");
        }
        if (CRYPTO_memcmp(hash.constData(), savedHash.constData(), hashSize) == 0) {
            return true;
        }
        QMessageBox::warning(nullptr, "Вход в SECC", "Неверный пароль");
    }
}

bool changeJournalPassword() {
    return verifyJournalPassword() && createPassword();
}


