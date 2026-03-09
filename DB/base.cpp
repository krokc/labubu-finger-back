#pragma once

#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QVariant>
#include <QString>

class DatabaseBase {
public:
    explicit DatabaseBase(QString connectionName = "main_sqlite")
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

    void txRollback() { m_db.rollback(); }

    class Transaction final {
    public:
        explicit Transaction(DatabaseBase &db, QString *err = nullptr)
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
        DatabaseBase &m_db;
        bool m_active{false};
        bool m_committed{false};
    };

protected:
    static void setErr(QString *err, const QString &text) {
        if (err) *err = text;
    }

    QString m_connName;
    QSqlDatabase m_db;
};
