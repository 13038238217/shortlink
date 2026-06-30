/**
 * @file RedisManager.cc
 * @brief RedisManager 实现
 */

#include "RedisManager.h"
#include "Utils/JsonConfig.h"
#include "Logger.h"

/**
 * @brief 返回全局单例（C++11 局部静态，线程安全）
 */
RedisManager &RedisManager::instance()
{
    static RedisManager ins;
    return ins;
}

/**
 * @brief 从配置文件初始化 Redis 连接池
 *
 * 流程：
 *   1. 若 JsonConfig 未加载，则加载配置文件
 *   2. 读取 redis.* 下的各项配置（带默认值兜底）
 *   3. 构造 sw::redis::Redis 客户端（连接池模式）
 */
bool RedisManager::init(const std::string &configPath)
{
    std::lock_guard<std::mutex> lock(init_mutex_);
    auto &cfg = JsonConfig::instance();
    if (!cfg.isLoaded())
    {
        if (!cfg.load(configPath))
        {
            LOG_ERROR("RedisManager 加载配置文件失败：{}", cfg.getErrorMsg());
            return false;
        }
        LOG_INFO("RedisManager 已加载配置文件：{}", configPath);
    }

    // 逐项读取配置，缺失时使用默认值
    std::string host = cfg.getString("redis.host", "127.0.0.1");        // Redis 主机地址
    int port = cfg.getInt("redis.port", 6379);                         // Redis 端口号
    std::string password = cfg.getString("redis.password", "");         // 认证密码
    int db = cfg.getInt("redis.db", 0);                                // 数据库编号
    int maxConn = cfg.getInt("redis.pool_max_size", 10);               // 连接池最大连接数
    int socketTimeoutMs = cfg.getInt("redis.socket_timeout_ms", 1000);       // 单次命令超时（毫秒）
    int connectTimeoutMs = cfg.getInt("redis.connect_timeout_ms", 1000);     // 建连超时（毫秒）
    int poolWaitTimeoutMs = cfg.getInt("redis.pool_wait_timeout_ms", 500);   // 池满等待时间（毫秒）
    int poolIdleTimeoutSec = cfg.getInt("redis.pool_idle_timeout_sec", 60);  // 空闲连接回收时间（秒）

    LOG_INFO("RedisManager 正在初始化 - host={}:{}, db={}, maxConn={}, "
             "socketTimeout={}ms, connectTimeout={}ms, waitTimeout={}ms, idleTimeout={}s",
             host, port, db, maxConn, socketTimeoutMs,
             connectTimeoutMs, poolWaitTimeoutMs, poolIdleTimeoutSec);

    try
    {
        // 单连接参数
        sw::redis::ConnectionOptions opts;
        opts.host = host;
        opts.port = port;
        opts.password = password;
        opts.db = db;
        opts.socket_timeout = std::chrono::milliseconds(socketTimeoutMs);
        opts.connect_timeout = std::chrono::milliseconds(connectTimeoutMs);

        // 连接池参数
        sw::redis::ConnectionPoolOptions poolOpts;
        poolOpts.size = maxConn;
        poolOpts.wait_timeout = std::chrono::milliseconds(poolWaitTimeoutMs);
        poolOpts.connection_idle_time = std::chrono::seconds(poolIdleTimeoutSec);

        // 创建客户端（连接池模式）
        redis_ = std::make_unique<sw::redis::Redis>(opts, poolOpts);

        // 立即验证连接可用（ping 会触发真实的 TCP 连接）
        redis_->ping();

        LOG_INFO("RedisManager 初始化成功");
        return true;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("RedisManager 初始化失败：{}", e.what());
        return false;
    }
}

/**
 * @brief 写入键值对，expireSec > 0 时原子设置过期时间
 */
bool RedisManager::set(const std::string &key, const std::string &value, int expireSec)
{
    if (!redis_)
    {
        LOG_ERROR("Redis SET key={} 失败：未初始化", key);
        return false;
    }
    try
    {
        if (expireSec > 0)
        {
            redis_->set(key, value, std::chrono::seconds(expireSec));
        }
        else
        {
            redis_->set(key, value);
        }
        return true;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("Redis SET key={} 失败：{}", key, e.what());
        return false;
    }
}

/**
 * @brief 读取键值，键不存在或异常时返回 std::nullopt
 */
std::optional<std::string> RedisManager::get(const std::string &key)
{
    if (!redis_)
    {
        LOG_ERROR("Redis GET key={} 失败：未初始化", key);
        return std::nullopt;
    }
    try
    {
        auto res = redis_->get(key);
        if (res)
        {
            return *res;
        }
        return std::nullopt;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("Redis GET key={} 失败：{}", key, e.what());
        return std::nullopt;
    }
}

/**
 * @brief 删除键，返回是否成功删除了至少一个键
 */
bool RedisManager::del(const std::string &key)
{
    if (!redis_)
    {
        LOG_ERROR("Redis DEL key={} 失败：未初始化", key);
        return false;
    }
    try
    {
        long long removed = redis_->del(key);
        return removed > 0;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("Redis DEL key={} 失败：{}", key, e.what());
        return false;
    }
}

/**
 * @brief 判断键是否存在
 */
bool RedisManager::exists(const std::string &key)
{
    if (!redis_)
    {
        LOG_ERROR("Redis EXISTS key={} 失败：未初始化", key);
        return false;
    }
    try
    {
        bool ok = redis_->exists(key);
        return ok;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("Redis EXISTS key={} 失败：{}", key, e.what());
        return false;
    }
}

/**
 * @brief 为已有键设置过期时间（秒）
 */
bool RedisManager::expire(const std::string &key, int seconds)
{
    if (!redis_)
    {
        LOG_ERROR("Redis EXPIRE key={} 失败：未初始化", key);
        return false;
    }
    try
    {
        bool ok = redis_->expire(key, std::chrono::seconds(seconds));
        return ok;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("Redis EXPIRE key={} 失败：{}", key, e.what());
        return false;
    }
}

/**
 * @brief 原子自增，key 不存在时自动初始化为 0 再 +1
 */
std::optional<long long> RedisManager::incr(const std::string &key)
{
    if (!redis_)
    {
        LOG_ERROR("Redis INCR key={} 失败：未初始化", key);
        return std::nullopt;
    }
    try
    {
        long long val = redis_->incr(key);
        return val;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("Redis INCR key={} 失败：{}", key, e.what());
        return std::nullopt;
    }
}