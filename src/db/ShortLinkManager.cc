/**
 * @file ShortLinkManager.cc
 * @brief 短链接业务管理类实现
 */

#include "ShortLinkManager.h"
#include "MySQLPool.h"
#include "MySQLConnectionGuard.h"
#include "Logger.h"

/**
 * @brief 插入短链接记录
 */
bool ShortLinkManager::insert(const ShortLink &link)
{
    MySQLConnectionGuard conn(MySQLPool::instance().getConnection());
    if (!conn)
    {
        return false;
    }

    try
    {
        std::unique_ptr<sql::PreparedStatement> stmt(
            conn->prepareStatement(
                "INSERT INTO short_links (short_code, long_url, expire_time) VALUES(?, ?, FROM_UNIXTIME(?))"));
        stmt->setString(1, link.shortCode);
        stmt->setString(2, link.longUrl);
        if (link.expireTime > 0)
        {
            stmt->setInt64(3, link.expireTime);
        }
        else
        {
            stmt->setNull(3, sql::DataType::TIMESTAMP);
        }

        return stmt->executeUpdate() > 0;
    }
    catch (const sql::SQLException &e)
    {
        LOG_ERROR("插入短链接失败：{}", e.what());
        return false;
    }
}

/**
 * @brief 根据短码获取长链接（仅未过期）
 */
std::optional<std::string> ShortLinkManager::getLongUrl(const std::string &shortCode)
{
    MySQLConnectionGuard conn(MySQLPool::instance().getConnection());
    if (!conn)
        return std::nullopt;

    try
    {
        std::unique_ptr<sql::PreparedStatement> stmt(
            conn->prepareStatement(
                "SELECT long_url FROM short_links WHERE short_code = ? "
                "AND (expire_time IS NULL OR expire_time > NOW())"));

        stmt->setString(1, shortCode);

        std::unique_ptr<sql::ResultSet> res(stmt->executeQuery());

        if (res->next())
        {
            return res->getString("long_url");
        }

        return std::nullopt;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("查询长链接失败：{}", e.what());
        return std::nullopt;
    }
}

std::optional<time_t> ShortLinkManager::getExpireTime(const std::string &shortCode)
{
    MySQLConnectionGuard conn(MySQLPool::instance().getConnection());
    if (!conn)
    {
        return std::nullopt;
    }

    try
    {
        std::unique_ptr<sql::PreparedStatement> stmt(
            conn->prepareStatement(
                "SELECT expire_time FROM short_links WHERE short_code = ? "
                "AND (expire_time IS NULL OR expire_time > NOW())"));
        stmt->setString(1, shortCode);

        std::unique_ptr<sql::ResultSet> res(stmt->executeQuery());

        if (res->next())
        {
            auto expireTime = res->getInt64("expire_time");
            return std::make_optional<time_t>(expireTime);
        }

        return std::nullopt;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("获取过期时间失败：{}", e.what());
        return std::nullopt;
    }
}

std::optional<uint64_t> ShortLinkManager::getClickCount(const std::string &shortCode)
{
    MySQLConnectionGuard conn(MySQLPool::instance().getConnection());
    if (!conn)
    {
        LOG_ERROR("查询统计失败：无法获取数据库连接，shortCode={}", shortCode);
        return std::nullopt;
    }

    try
    {
        std::unique_ptr<sql::PreparedStatement> stmt(
            conn->prepareStatement("SELECT click_count,expire_time FROM short_links WHERE short_code=?"
                                   " AND (expire_time IS NULL OR expire_time > NOW())"));
        stmt->setString(1, shortCode);
        std::unique_ptr<sql::ResultSet> res(stmt->executeQuery());

        if (!res->next())
        {
            return std::nullopt;
        }

        return res->getUInt64("click_count");
    }
    catch (const sql::SQLException &e)
    {
        LOG_ERROR("查询统计失败：{}，shortCode={}", e.what(), shortCode);
        return std::nullopt;
    }
}

/**
 * @brief 增加点击次数（原子 UPDATE）
 */
bool ShortLinkManager::incrementClickCount(const std::string &shortCode)
{
    MySQLConnectionGuard conn(MySQLPool::instance().getConnection());
    if (!conn)
        return false;

    try
    {
        std::unique_ptr<sql::PreparedStatement> stmt(
            conn->prepareStatement(
                "UPDATE short_links SET click_count = click_count + 1 WHERE short_code = ?"));

        stmt->setString(1, shortCode);

        return stmt->executeUpdate() > 0;
    }
    catch (const sql::SQLException &e)
    {
        LOG_ERROR("更新点击数失败：{}", e.what());
        return false;
    }
}

/**
 * @brief 删除已过期的短链接记录
 */
int ShortLinkManager::deleteExpired()
{
    MySQLConnectionGuard conn(MySQLPool::instance().getConnection());
    if (!conn)
        return -1;
    try
    {
        std::unique_ptr<sql::PreparedStatement> stmt(
            conn->prepareStatement("DELETE FROM short_links WHERE expire_time IS NOT NULL AND expire_time < NOW()"));
        return stmt->executeUpdate();
    }
    catch (const sql::SQLException &e)
    {
        LOG_ERROR("删除过期链接失败：{}", e.what());
        return -1;
    }
}