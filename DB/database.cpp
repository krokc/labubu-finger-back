#pragma once

#include <QString>
#include "user.cpp"

class Database final : public UserDatabase {
public:
    explicit Database(QString connectionName = "main_sqlite")
        : UserDatabase(std::move(connectionName)) {
    }
};
