#pragma once

#include <QtSql/QSqlDatabase>

struct DbUser {
    quint64 id{};
    QString nik;
    int value{};
    QByteArray passwd;
    int coefficient;
    QString createdAt;
};

struct TopUserRow {
    QString nik;
    int value{};
    int coefficient;
};
