#include "AuthManager.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QtEndian>

namespace rct {

QByteArray AuthManager::pbkdf2Sha256(const QByteArray& password, const QByteArray& salt, int iterations, int dkLen) {
    if (iterations <= 0 || dkLen <= 0) return {};
    constexpr int hLen = 32; // SHA-256 digest length
    const int blocks = (dkLen + hLen - 1) / hLen;

    QByteArray derived;
    derived.reserve(blocks * hLen);

    for (int block = 1; block <= blocks; ++block) {
        QByteArray blockInput = salt;
        uchar be[4];
        qToBigEndian(static_cast<quint32>(block), be);
        blockInput.append(reinterpret_cast<const char*>(be), 4);

        QByteArray u = QMessageAuthenticationCode::hash(blockInput, password, QCryptographicHash::Sha256);
        QByteArray t = u;
        for (int i = 1; i < iterations; ++i) {
            u = QMessageAuthenticationCode::hash(u, password, QCryptographicHash::Sha256);
            for (int k = 0; k < hLen; ++k) {
                t[k] = static_cast<char>(t[k] ^ u[k]);
            }
        }
        derived.append(t);
    }

    derived.truncate(dkLen);
    return derived;
}

bool AuthManager::constantTimeEqual(const QByteArray& a, const QByteArray& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

QString AuthManager::authFilePath() const {
    return m_dataDir + QStringLiteral("/auth.json");
}

void AuthManager::init(const QString& dataDir,
                       const QString& envPassword,
                       bool authDisabled,
                       int envRequireAuthRead) {
    m_dataDir = dataDir;
    m_authDisabled = authDisabled;
    m_requireAuthRead = false;
    m_salt.clear();
    m_passwordHash.clear();
    m_iterations = kDefaultIterations;
    m_sessions.clear();

    QDir().mkpath(m_dataDir);

    if (m_authDisabled) {
        return;
    }

    loadFromDisk();

    if (envRequireAuthRead == 0) {
        m_requireAuthRead = false;
    } else if (envRequireAuthRead == 1) {
        m_requireAuthRead = true;
    }

    if (!envPassword.isEmpty()) {
        setPasswordHash(envPassword);
        saveToDisk();
    } else if (envRequireAuthRead >= 0 && hasPassword()) {
        saveToDisk();
    }
}

bool AuthManager::loadFromDisk() {
    QFile f(authFilePath());
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return false;

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return false;
    const QJsonObject o = doc.object();

    const QByteArray salt = QByteArray::fromHex(o.value(QStringLiteral("salt")).toString().toLatin1());
    const QByteArray hash = QByteArray::fromHex(o.value(QStringLiteral("hash")).toString().toLatin1());
    const int iterations = o.value(QStringLiteral("iterations")).toInt(kDefaultIterations);
    m_requireAuthRead = o.value(QStringLiteral("requireAuthRead")).toBool(false);

    if (salt.size() >= 8 && hash.size() == 32 && iterations >= 10000) {
        m_salt = salt;
        m_passwordHash = hash;
        m_iterations = iterations;
        return true;
    }
    return false;
}

bool AuthManager::saveToDisk(QString* errOut) const {
    QDir().mkpath(m_dataDir);
    QJsonObject o;
    o[QStringLiteral("salt")] = QString::fromLatin1(m_salt.toHex());
    o[QStringLiteral("hash")] = QString::fromLatin1(m_passwordHash.toHex());
    o[QStringLiteral("iterations")] = m_iterations;
    o[QStringLiteral("requireAuthRead")] = m_requireAuthRead;

    QFile f(authFilePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errOut) *errOut = QStringLiteral("auth.json konnte nicht geschrieben werden: %1").arg(f.errorString());
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    f.close();
    return true;
}

void AuthManager::setPasswordHash(const QString& password) {
    QByteArray salt(16, Qt::Uninitialized);
    auto* rng = QRandomGenerator::system();
    for (int i = 0; i < salt.size(); ++i) {
        salt[i] = static_cast<char>(rng->bounded(256));
    }
    m_salt = salt;
    m_iterations = kDefaultIterations;
    m_passwordHash = pbkdf2Sha256(password.toUtf8(), m_salt, m_iterations, 32);
}

bool AuthManager::verifyPassword(const QString& password) const {
    if (!hasPassword() || password.isEmpty()) return false;
    const QByteArray candidate = pbkdf2Sha256(password.toUtf8(), m_salt, m_iterations, 32);
    return constantTimeEqual(candidate, m_passwordHash);
}

void AuthManager::pruneExpiredSessions(qint64 nowSec) {
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (it->expiresAtSec <= nowSec) {
            it = m_sessions.erase(it);
        } else {
            ++it;
        }
    }
}

QString AuthManager::createSession() {
    const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
    pruneExpiredSessions(nowSec);

    QByteArray raw(32, Qt::Uninitialized);
    auto* rng = QRandomGenerator::system();
    for (int i = 0; i < raw.size(); ++i) {
        raw[i] = static_cast<char>(rng->bounded(256));
    }
    const QString token = QString::fromLatin1(raw.toHex());
    m_sessions.insert(token, Session{nowSec + kSessionTtlSec, AccessRole::User});
    return token;
}

QString AuthManager::setupInitialPassword(const QString& password, QString* errOut) {
    if (m_authDisabled) {
        if (errOut) *errOut = QStringLiteral("Authentifizierung ist per Konfiguration deaktiviert.");
        return {};
    }
    if (hasPassword()) {
        if (errOut) *errOut = QStringLiteral("Passwort wurde bereits eingerichtet.");
        return {};
    }
    if (password.size() < kMinPasswordLength) {
        if (errOut) *errOut = QStringLiteral("Passwort muss mindestens %1 Zeichen lang sein.").arg(kMinPasswordLength);
        return {};
    }
    setPasswordHash(password);
    if (!saveToDisk(errOut)) {
        m_salt.clear();
        m_passwordHash.clear();
        return {};
    }
    return createSession();
}

QString AuthManager::login(const QString& password, QString* errOut) {
    if (m_authDisabled) {
        return createSession();
    }
    if (!hasPassword()) {
        if (errOut) *errOut = QStringLiteral("Noch kein Passwort eingerichtet.");
        return {};
    }
    if (!verifyPassword(password)) {
        if (errOut) *errOut = QStringLiteral("Falsches Passwort.");
        return {};
    }
    return createSession();
}

void AuthManager::logout(const QString& token) {
    if (!token.isEmpty()) {
        m_sessions.remove(token);
    }
}

bool AuthManager::changePassword(const QString& oldPassword, const QString& newPassword, QString* errOut) {
    if (m_authDisabled) {
        if (errOut) *errOut = QStringLiteral("Authentifizierung ist deaktiviert.");
        return false;
    }
    if (!hasPassword()) {
        if (errOut) *errOut = QStringLiteral("Noch kein Passwort eingerichtet.");
        return false;
    }
    if (!verifyPassword(oldPassword)) {
        if (errOut) *errOut = QStringLiteral("Aktuelles Passwort ist falsch.");
        return false;
    }
    if (newPassword.size() < kMinPasswordLength) {
        if (errOut) *errOut = QStringLiteral("Neues Passwort muss mindestens %1 Zeichen lang sein.").arg(kMinPasswordLength);
        return false;
    }
    const QByteArray oldSalt = m_salt;
    const QByteArray oldHash = m_passwordHash;
    const int oldIter = m_iterations;
    setPasswordHash(newPassword);
    if (!saveToDisk(errOut)) {
        m_salt = oldSalt;
        m_passwordHash = oldHash;
        m_iterations = oldIter;
        return false;
    }
    m_sessions.clear();
    return true;
}

bool AuthManager::setRequireAuthRead(bool required, QString* errOut) {
    m_requireAuthRead = required;
    if (hasPassword()) {
        return saveToDisk(errOut);
    }
    return true;
}

bool AuthManager::validateSession(const QString& token) const {
    if (token.isEmpty()) return false;
    auto it = m_sessions.find(token);
    if (it == m_sessions.end()) return false;
    if (it->expiresAtSec <= QDateTime::currentSecsSinceEpoch()) {
        m_sessions.erase(it);
        return false;
    }
    return true;
}

AccessRole AuthManager::sessionRole(const QString& token) const {
    if (m_authDisabled) {
        if (!token.isEmpty() && validateSession(token)) {
            return m_sessions.value(token).role;
        }
        return AccessRole::User;
    }
    if (!validateSession(token)) return AccessRole::User;
    return m_sessions.value(token).role;
}

bool AuthManager::setSessionRole(const QString& token, AccessRole role) {
    if (m_authDisabled) {
        if (!token.isEmpty() && validateSession(token)) {
            m_sessions[token].role = role;
        }
        return true;
    }
    if (!validateSession(token)) return false;
    m_sessions[token].role = role;
    return true;
}

bool AuthManager::canRead(const QString& token) const {
    if (m_authDisabled || !m_requireAuthRead) return true;
    return validateSession(token);
}

bool AuthManager::canWrite(const QString& token) const {
    if (m_authDisabled) return true;
    return validateSession(token);
}

} // namespace rct
