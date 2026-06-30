#pragma once

#include <memory>
#include "mysql/jdbc.h"

class MySQLConnectionGuard
{
public:
    explicit MySQLConnectionGuard(std::unique_ptr<sql::Connection>);
    ~MySQLConnectionGuard();

    sql::Connection *get();

    sql::Connection *operator->();

    explicit operator bool() const;

private:
    std::unique_ptr<sql::Connection> conn_;
};