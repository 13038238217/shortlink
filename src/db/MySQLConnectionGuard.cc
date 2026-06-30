#include "MySQLConnectionGuard.h"
#include "MySQLPool.h"

MySQLConnectionGuard::MySQLConnectionGuard(std::unique_ptr<sql::Connection> conn)
    : conn_(std::move(conn)) {}

MySQLConnectionGuard::~MySQLConnectionGuard()
{
    if (conn_)
    {
        MySQLPool::instance().releaseConnection(std::move(conn_));
    }
}

sql::Connection *MySQLConnectionGuard::get()
{
    return conn_.get();
}

sql::Connection *MySQLConnectionGuard::operator->()
{
    return conn_.get();
}

MySQLConnectionGuard::operator bool() const
{
    return conn_ != nullptr;
}
