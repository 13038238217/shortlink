#include "MySQLPool.h"
#include <chrono>

/**
 * @brief 初始化连接池
 * @details 从配置文件读取数据库连接参数，创建初始连接并填充连接池
 * @return 初始化成功返回true，失败返回false
 */
bool MySQLPool::init()
{
    if (initialized_)
        return true;
    try
    {
        auto &config = JsonConfig::instance();
        // 连接参数：config key → props_ key
        props_["hostName"] = config.getString("mysql.host", "127.0.0.1");
        props_["port"] = config.getInt("mysql.port", 3306);
        props_["userName"] = config.getString("mysql.username", "root");
        props_["password"] = config.getString("mysql.password", "");
        props_["schema"] = config.getString("mysql.database", "short_link_db");
        // 连接池参数：从 props_ 中通过 get<int>() 读取，避免额外成员变量
        props_["maxConn"] = config.getInt("mysql.pool_max_size", 10);
        props_["initConn"] = config.getInt("mysql.init_conn", 5);
        props_["useSSL"] = config.getBool("mysql.useSSL", false);
        props_["characterEncoding"] = config.getString("mysql.characterEncoding", "utf8mb4");
        props_["serverTimezone"] = config.getString("mysql.serverTimezone", "UTC");
        props_["OPT_CONNECT_TIMEOUT"] = config.getInt("mysql.connectTimeout", 3000);
        props_["OPT_READ_TIMEOUT"] = config.getInt("mysql.socketTimeout", 10000);

        driver_ = sql::mysql::get_mysql_driver_instance();

        std::lock_guard<std::mutex> lock(mutex_);
        // 从 props_ 读取 initConn，控制初始连接数
        for (int i = 0; i < *props_["initConn"].get<int>(); ++i)
        {
            auto conn = createConnection();
            if (conn)
            {
                connQueue_.push(std::move(conn));
            }
        }

        initialized_ = true;
        return !connQueue_.empty();
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("线程池初始化失败：{}", e.what());
        return false;
    }
}

/**
 * @brief 获取数据库连接
 * @details 从连接池获取空闲连接，支持超时等待机制
 * @param timeoutMs 超时时间（毫秒），0表示无限等待
 * @return 智能指针包装的数据库连接，超时返回nullptr
 */
std::unique_ptr<sql::Connection> MySQLPool::getConnection(int timeoutMs)
{
    std::unique_lock<std::mutex> lock(mutex_);

    if (timeoutMs == 0)
    {
        cond_.wait(lock, [this]()
                   { return !connQueue_.empty() || !initialized_; });
    }
    else
    {
        auto status = cond_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                                     [this]()
                                     { return !connQueue_.empty() || !initialized_; });
        if (!status)
        {
            LOG_ERROR("获取连接超时");
            return nullptr;
        }
    }

    if (!initialized_)
    {
        return nullptr;
    }

    auto conn = std::move(connQueue_.front());
    connQueue_.pop();

    if (!isConnectionValid(conn.get()))
    {
        conn = createConnection();
    }

    return conn;
}

/**
 * @brief 释放连接，放回连接池
 * @details 将连接放回空闲队列，通知等待中的线程
 * @param conn 要释放的连接（智能指针转移所有权）
 */
void MySQLPool::releaseConnection(std::unique_ptr<sql::Connection> conn)
{
    if (!conn)
    {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);

        // 丢弃无效连接，用新连接补充，保持池中连接数稳定
        if (!isConnectionValid(conn.get()))
        {
            conn = createConnection();
        }

        if (conn && connQueue_.size() < static_cast<size_t>(*props_["maxConn"].get<int>()))
        {
            connQueue_.push(std::move(conn));
        }
    }
    cond_.notify_one();
}

/**
 * @brief 销毁连接池
 * @details 关闭所有空闲连接，重置初始化标志
 */
void MySQLPool::destroy()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);

        while (!connQueue_.empty())
        {
            auto conn = std::move(connQueue_.front());
            connQueue_.pop();
            if (conn)
            {
                conn->close();
            }
        }

        initialized_ = false;
    }
    cond_.notify_all();
}

/**
 * @brief 创建新的数据库连接
 * @details 根据配置参数创建MySQL连接，失败时返回nullptr
 * @return 智能指针包装的数据库连接，失败返回nullptr
 */
std::unique_ptr<sql::Connection> MySQLPool::createConnection()
{
    try
    {
        std::unique_ptr<sql::Connection> conn(driver_->connect(props_));
        if (!isConnectionValid(conn.get()))
        {
            LOG_ERROR("创建连接成功但验证无效");
            return nullptr;
        }
        return conn;
    }
    catch (const sql::SQLException &e)
    {
        LOG_ERROR("创建连接失败：{}", e.what());
        return nullptr;
    }
}

/**
 * @brief 检查连接是否有效
 * @details 通过执行简单SQL查询验证连接状态
 * @param conn 连接指针
 * @return 连接有效返回true，无效返回false
 */
bool MySQLPool::isConnectionValid(sql::Connection *conn)
{
    if (!conn || conn->isClosed())
    {
        return false;
    }

    try
    {
        std::unique_ptr<sql::Statement> stmt(conn->createStatement());
        std::unique_ptr<sql::ResultSet> res(stmt->executeQuery("SELECT 1"));
        return true;
    }
    catch (...)
    {
        return false;
    }
}