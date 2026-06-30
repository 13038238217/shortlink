#pragma once
#include <mysql/jdbc.h>
#include <memory>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <string>
#include "Utils/JsonConfig.h"
#include "Logger.h"

/**
 * @brief MySQL连接池类
 * @details 采用单例模式实现的线程安全连接池，用于管理MySQL数据库连接的获取和释放
 */
class MySQLPool
{
public:
    /**
     * @brief 获取连接池单例实例
     * @return 连接池引用
     */
    static MySQLPool &instance()
    {
        static MySQLPool pool;
        return pool;
    }

    MySQLPool(const MySQLPool &) = delete;
    MySQLPool &operator=(const MySQLPool &) = delete;
    MySQLPool(MySQLPool &&) = delete;
    MySQLPool &operator=(MySQLPool &&) = delete;

    /**
     * @brief 初始化连接池
     * @details 从配置文件读取数据库连接参数，创建初始连接
     * @return 初始化成功返回true，失败返回false
     */
    bool init();

    /**
     * @brief 获取数据库连接
     * @details 从连接池获取空闲连接，若无可用连接则等待指定时间
     * @param timeoutMs 超时时间（毫秒），默认3000ms
     * @return 智能指针包装的数据库连接，超时返回nullptr
     */
    std::unique_ptr<sql::Connection> getConnection(int timeoutMs = 3000);

    /**
     * @brief 释放连接，放回连接池
     * @details 将连接放回空闲队列，通知等待中的线程
     * @param conn 要释放的连接（智能指针转移所有权）
     */
    void releaseConnection(std::unique_ptr<sql::Connection> conn);

    /**
     * @brief 销毁连接池
     * @details 关闭所有连接，释放资源
     */
    void destroy();

private:
    /**
     * @brief 私有构造函数
     * @details 防止外部实例化，确保单例模式
     */
    MySQLPool() = default;

    /**
     * @brief 析构函数
     * @details 自动调用destroy()释放资源
     */
    ~MySQLPool()
    {
        destroy();
    }

    /**
     * @brief 创建新的数据库连接
     * @return 智能指针包装的数据库连接，失败返回nullptr
     */
    std::unique_ptr<sql::Connection> createConnection();

    /**
     * @brief 检查连接是否有效
     * @param conn 连接指针
     * @return 连接有效返回true，无效返回false
     */
    bool isConnectionValid(sql::Connection *conn);

    /**
     * @brief 数据库连接参数（包含连接池配置）
     * @details key 列表：
     *   hostName / port / userName / password / schema / useSSL          — 连接参数
     *   characterEncoding / serverTimezone / OPT_CONNECT_TIMEOUT / OPT_READ_TIMEOUT — 连接参数
     *   maxConn / initConn                                                — 连接池参数
     */
    sql::ConnectOptionsMap props_;

    std::queue<std::unique_ptr<sql::Connection>> connQueue_; ///< 空闲连接队列
    std::mutex mutex_;                                       ///< 互斥锁，保护队列操作
    std::condition_variable cond_;                           ///< 条件变量，用于线程同步

    sql::mysql::MySQL_Driver *driver_ = nullptr; ///< MySQL驱动指针
    bool initialized_ = false;                   ///< 初始化标志
};