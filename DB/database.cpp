#pragma once
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QVariant>
#include <QByteArray>
#include <QString>
#include <optional>
#include <QDateTime>
#include "../models.cpp"


class Database final {
public:
    explicit Database(QString connectionName = "main_sqlite")
        : m_connName(std::move(connectionName)) {
    }

    bool initSqlite(const QString &filePath, QString *err = nullptr) {
        if (m_db.isValid() && m_db.isOpen())
            return true;

        if (!QSqlDatabase::contains(m_connName)) {
            m_db = QSqlDatabase::addDatabase("QSQLITE", m_connName);
        } else {
            m_db = QSqlDatabase::database(m_connName);
        }

        m_db.setDatabaseName(filePath);

        if (!m_db.open()) {
            setErr(err, m_db.lastError().text());
            return false;
        }

        QSqlQuery q(m_db);
        q.exec("PRAGMA foreign_keys = ON;");
        q.exec("PRAGMA journal_mode = WAL;");
        q.exec("PRAGMA synchronous = NORMAL;");
        return true;
    }

    bool migrate(QString *err = nullptr) {
        if (!isOpen()) {
            setErr(err, "DB is not open");
            return false;
        }

        QSqlQuery q(m_db);

        if (!q.exec(R"SQL(
            CREATE TABLE IF NOT EXISTS users (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                nik TEXT UNIQUE NOT NULL,
                value INTEGER NOT NULL DEFAULT 0,
                passwd BLOB NOT NULL,
                last_activation_ts INTEGER NOT NULL DEFAULT 0,
                coefficient INTEGER NOT NULL DEFAULT 1,
                created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))
            );
        )SQL")) {
            setErr(err, q.lastError().text());
            return false;
        }

        return true;
    }

    bool isOpen() const { return m_db.isValid() && m_db.isOpen(); }
    QString lastError() const { return m_db.lastError().text(); }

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

    // ====== Transactions (manual) ======
    bool txBegin(QString *err = nullptr) {
        if (!m_db.transaction()) {
            setErr(err, m_db.lastError().text());
            return false;
        }
        return true;
    }

    bool txCommit(QString *err = nullptr) {
        if (!m_db.commit()) {
            setErr(err, m_db.lastError().text());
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

    void txRollback() { m_db.rollback(); }

    class Transaction final {
    public:
        explicit Transaction(Database &db, QString *err = nullptr)
            : m_db(db), m_active(db.txBegin(err)) {
        }

        Transaction(const Transaction &) = delete;

        Transaction &operator=(const Transaction &) = delete;

        ~Transaction() {
            if (m_active && !m_committed) {
                m_db.txRollback();
            }
        }

        bool ok() const { return m_active; }

        bool commit(QString *err = nullptr) {
            if (!m_active) return false;
            if (!m_db.txCommit(err)) return false;
            m_committed = true;
            return true;
        }

    private:
        Database &m_db;
        bool m_active{false};
        bool m_committed{false};
    };

private:
    static void setErr(QString *err, const QString &text) {
        if (err) *err = text;
    }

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

    QString m_connName;
    QSqlDatabase m_db;
};
