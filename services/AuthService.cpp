#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QMap>
#include <QUuid>
#include <QHttpServerRequest>
#include <optional>

class AuthService {
public:
    explicit AuthService(QByteArray secret)
        : secret_(std::move(secret)) {
    }

    QByteArray hashPassword(const QString &pass) const {
        return QCryptographicHash::hash(
            pass.toUtf8(),
            QCryptographicHash::Sha256
        );
    }

    QString generateToken(quint64 userId) {
        QByteArray raw =
                QByteArray::number(userId) +
                QUuid::createUuid().toByteArray() +
                secret_;

        QByteArray token =
                QCryptographicHash::hash(raw, QCryptographicHash::Sha256)
                .toHex();

        auto tokenStr = QString::fromLatin1(token);
        activeTokens()[tokenStr] = userId;
        return tokenStr;
    }

    std::optional<quint64> checkAuth(const QHttpServerRequest &req) const {
        const auto authHeader = req.value("Authorization");

        if (!authHeader.startsWith("Bearer "))
            return std::nullopt;

        const QString token = authHeader.mid(7);
        auto &map = activeTokens();

        auto it = map.find(token);
        if (it == map.end())
            return std::nullopt;

        return it.value();
    }

    void invalidateToken(const QString &token) {
        activeTokens().remove(token);
    }

private:
    QByteArray secret_;

    static QMap<QString, quint64> &activeTokens() {
        static QMap<QString, quint64> tokens;
        return tokens;
    }
};
