#pragma once

#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QVariant>
#include <QByteArray>
#include <QString>
#include <optional>
#include <QDateTime>
#include <iostream>
#include "../models.cpp"
#include "base.cpp"

using namespace std;

class UserDatabase : public DatabaseBase {
public:
    explicit UserDatabase(QString connectionName = "main_sqlite")
        : DatabaseBase(std::move(connectionName)) {
    }

    std::optional<DbUser> userFindByNik(const QString &nik, QString *err = nullptr) const {
        QSqlQuery q(m_db);
        q.prepare("SELECT * FROM users WHERE nik = ?");
        q.addBindValue(nik);

        if (!q.exec()) {
            setErr(err, q.lastError().text());
            return std::nullopt;
        }
        if (!q.next())
            return std::nullopt;

        return rowToUser(q);
    }

    std::optional<DbUser> userFindById(quint64 id, QString *err = nullptr) const {
        QSqlQuery q(m_db);
        q.prepare("SELECT * FROM users WHERE id = ?");
        q.addBindValue(id);

        if (!q.exec()) {
            setErr(err, q.lastError().text());
            return std::nullopt;
        }
        if (!q.next())
            return std::nullopt;

        return rowToUser(q);
    }

    int userCreate(const QString &nik, const QByteArray &passHash, QString *err = nullptr) {
        QSqlQuery q(m_db);
        q.prepare("INSERT INTO users(nik, value, passwd) VALUES(?, 0, ?)");
        q.addBindValue(nik);
        q.addBindValue(passHash);

        if (!q.exec()) {
            setErr(err, q.lastError().text());
            return -1;
        }

        const QVariant idVar = q.lastInsertId();
        if (!idVar.isValid() || idVar.isNull()) {
            setErr(err, "Failed to get lastInsertId");
            return -1;
        }

        bool ok = false;
        const quint64 id = idVar.toULongLong(&ok);
        if (!ok || id == 0) {
            setErr(err, "Invalid lastInsertId");
            return -1;
        }

        return id;
    }

    bool userUpdateValue(quint64 userId, int value, QString *err = nullptr) {
        QSqlQuery q(m_db);
        q.prepare("UPDATE users SET value = ? WHERE id = ?");
        q.addBindValue(value);
        q.addBindValue(userId);

        if (!q.exec()) {
            setErr(err, q.lastError().text());
            return false;
        }

        if (q.numRowsAffected() == 0) {
            setErr(err, "User not found");
            return false;
        }

        return true;
    }

    bool usersTopPage(int page, int pageSize, QVector<TopUserRow> &out, QString *err = nullptr) {
        QSqlQuery q(m_db);
        q.prepare(R"SQL(
        SELECT nik, value
        FROM users
        ORDER BY value DESC, id ASC
        LIMIT ? OFFSET ?
        )SQL");
        q.addBindValue(pageSize);
        q.addBindValue(page * pageSize);

        if (!q.exec()) {
            setErr(err, q.lastError().text());
            return false;
        }

        out.clear();
        out.reserve(pageSize);

        while (q.next()) {
            TopUserRow r;
            r.nik = q.value(0).toString();
            r.value = q.value(1).toInt();
            r.coefficient = q.value(2).toInt();
            out.push_back(std::move(r));
        }

        return true;
    }

    bool usersCount(int &total, QString *err = nullptr) {
        QSqlQuery q(m_db);
        if (!q.exec("SELECT COUNT(*) FROM users")) {
            setErr(err, q.lastError().text());
            return false;
        }
        if (!q.next()) {
            setErr(err, "Failed to read COUNT(*)");
            return false;
        }
        total = q.value(0).toInt();
        return true;
    }

    int userRankById(quint64 userId, QString *err = nullptr) {
        QSqlQuery q1(m_db);
        q1.prepare("SELECT value FROM users WHERE id = ?");
        q1.addBindValue(userId);

        if (!q1.exec()) {
            setErr(err, q1.lastError().text());
            return -1;
        }
        if (!q1.next()) {
            setErr(err, "User not found");
            return -1;
        }

        const int myValue = q1.value(0).toInt();

        QSqlQuery q2(m_db);
        q2.prepare(R"SQL(
        SELECT 1 + COUNT(*)
        FROM users
        WHERE (value > ?)
           OR (value = ? AND id < ?)
    )SQL");
        q2.addBindValue(myValue);
        q2.addBindValue(myValue);
        q2.addBindValue(userId);

        if (!q2.exec()) {
            setErr(err, q2.lastError().text());
            return -1;
        }
        if (!q2.next()) {
            setErr(err, "Failed to read rank");
            return -1;
        }

        return q2.value(0).toInt();
    }

    static constexpr int kCooldownMinutes = 60;

    bool userMinutesToActivation(quint64 userId, int &outMinutesLeft, QString *err = nullptr) {
        QSqlQuery q(m_db);
        q.prepare("SELECT last_activation_ts FROM users WHERE id = ?");
        q.addBindValue(userId);

        if (!q.exec()) {
            setErr(err, q.lastError().text());
            return false;
        }
        if (!q.next()) {
            setErr(err, "User not found");
            return false;
        }

        const qint64 lastTs = q.value(0).toLongLong();
        const qint64 nowTs = QDateTime::currentSecsSinceEpoch();

        if (lastTs <= 0) {
            outMinutesLeft = 0;
            return true;
        }

        const qint64 diffSec = nowTs - lastTs;
        const int passedMin = int(diffSec / 60);

        outMinutesLeft = (passedMin >= kCooldownMinutes)
                             ? 0
                             : (kCooldownMinutes - passedMin);

        return true;
    }

    bool userTryActivate(quint64 userId, int &outMinutesLeft, QString *err = nullptr) {
        if (!userMinutesToActivation(userId, outMinutesLeft, err))
            return false;

        if (outMinutesLeft > 0)
            return true;

        QSqlQuery q(m_db);
        q.prepare("UPDATE users SET last_activation_ts = ? WHERE id = ?");
        q.addBindValue(QDateTime::currentSecsSinceEpoch());
        q.addBindValue(userId);

        if (!q.exec()) {
            setErr(err, q.lastError().text());
            return false;
        }

        outMinutesLeft = 0;
        return true;
    }

    bool userUpdateCoefficient(quint64 userId, int coefficient, QString *err = nullptr) {
        if (coefficient < 1) {
            setErr(err, "x must be >= 1");
            return false;
        }

        QSqlQuery q(m_db);
        q.prepare("UPDATE users SET coefficient = ? WHERE id = ?");
        q.addBindValue(coefficient);
        q.addBindValue(userId);

        if (!q.exec()) {
            setErr(err, q.lastError().text());
            return false;
        }

        if (q.numRowsAffected() == 0) {
            setErr(err, "User not found");
            return false;
        }

        return true;
    }

protected:
    static DbUser rowToUser(const QSqlQuery &q) {
        DbUser u;
        u.id = q.value(0).toULongLong();
        u.nik = q.value(1).toString();
        u.value = q.value(2).toInt();
        u.passwd = q.value(3).toByteArray();
        u.coefficient = q.value(5).toInt();
        u.createdAt = q.value(6).toString();
        return u;
    }
};
