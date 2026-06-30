/**
 * @file RedisManager.h
 * @brief Redis 管理类（单例 + 内置连接池）
 *
 * 基于 redis-plus-plus 封装，提供：
 *   - 单例模式，全局唯一实例
 *   - 内置连接池，多线程安全
 *   - 从 JsonConfig 读取全部连接与超时参数
 *   - 所有方法通过返回值表示成败，异常内部消化
 */

#pragma once
#include <string>
#include <memory>
#include <mutex>
#include <optional>
#include <sw/redis++/redis++.h>

/**
 * @class RedisManager
 * @brief Redis 客户端管理类，单例 + 内置连接池
 */
class RedisManager
{
public:
    /**
     * @brief 获取单例实例（C++11 局部静态，线程安全）
     */
    static RedisManager &instance();

    /// 禁止拷贝与赋值
    RedisManager(const RedisManager &) = delete;
    RedisManager &operator=(const RedisManager &) = delete;

    /**
     * @brief 从配置文件初始化 Redis 连接池
     *
     * 通过 JsonConfig 读取 redis.* 配置项，缺失时使用默认值。
     * 若 JsonConfig 已加载则直接复用，不重复解析。
     *
     * @param configPath 配置文件路径，默认 "config.json"
     * @return true 初始化成功；false 失败（已通过 LOG_ERROR 记录）
     */
    bool init(const std::string &configPath = "config.json");

    /**
     * @brief 写入键值对，可选过期时间
     * @param expireSec 过期秒数，0 表示永不过期
     * @return true 成功；false 异常或未初始化
     */
    bool set(const std::string &, const std::string &, int expireSec = 0);

    /**
     * @brief 读取键值
     * @return 键存在返回对应值，否则返回 std::nullopt
     */
    std::optional<std::string> get(const std::string &);

    /**
     * @brief 删除键
     * @return true 至少删除一个键；false 键不存在或异常
     */
    bool del(const std::string &);

    /**
     * @brief 判断键是否存在
     */
    bool exists(const std::string &);

    /**
     * @brief 为键设置过期时间（秒）
     */
    bool expire(const std::string &, int);

    /**
     * @brief 原子自增（Redis INCR）
     *
     * 对 key 的值执行原子自增。key 不存在时自动初始化为 0 再自增，返回自增后的值。
     * 适合生成全局唯一 ID、计数器等场景。
     *
     * @param key 键名
     * @return 自增后的值，失败返回 std::nullopt
     */
    std::optional<long long> incr(const std::string &key);

private:
    RedisManager() = default;
    ~RedisManager() = default;

    std::unique_ptr<sw::redis::Redis> redis_;  ///< redis++ 客户端，内置连接池
    std::mutex init_mutex_;                    ///< 保护 init() 的互斥锁
};