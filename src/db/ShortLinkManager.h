/**
 * @file ShortLinkManager.h
 * @brief 短链接业务管理类
 *
 * 负责短链接的增删查改操作，依赖 MySQLPool 获取数据库连接。
 * 与 RedisManager 的设计模式一致：Manager 专注业务逻辑，Pool 专注连接管理。
 */

#pragma once
#include <string>
#include <optional>
#include <cstdint>

/**
 * @brief 短链接数据结构
 * @details 存储短链接的核心信息，包括短码、原始长链接、点击次数和过期时间
 */
struct ShortLink
{
    std::string shortCode;   ///< 短链接编码
    std::string longUrl;     ///< 原始长链接地址
    uint64_t clickCount = 0; ///< 点击次数
    int64_t expireTime = 0;  ///< 过期时间戳（秒），0 表示永不过期
};

/**
 * @class ShortLinkManager
 * @brief 短链接业务管理类
 *
 * 提供短链接的 CRUD 操作，内部通过 MySQLPool 单例获取连接。
 * 所有方法通过返回值表示成败，异常内部消化为 LOG_ERROR。
 */
class ShortLinkManager
{
public:
    /**
     * @brief 获取单例实例
     */
    static ShortLinkManager &instance()
    {
        static ShortLinkManager inst;
        return inst;
    }

    ShortLinkManager(const ShortLinkManager &) = delete;
    ShortLinkManager &operator=(const ShortLinkManager &) = delete;

    /**
     * @brief 插入短链接记录
     * @param link 短链接数据
     * @return true 插入成功；false 失败
     */
    bool insert(const ShortLink &link);

    /**
     * @brief 根据短码获取长链接（仅返回未过期的）
     * @param shortCode 短链接编码
     * @return 长链接字符串，不存在或过期返回 std::nullopt
     */
    std::optional<std::string> getLongUrl(const std::string &shortCode);

    std::optional<time_t> getExpireTime(const std::string &shortCode);

    std::optional<uint64_t> getClickCount(const std::string &);

    /**
     * @brief 增加点击次数（原子操作）
     * @param shortCode 短链接编码
     * @return true 更新成功；false 失败
     */
    bool incrementClickCount(const std::string &shortCode);

    /**
     * @brief 删除过期的短链接
     * @return 删除的记录条数，失败返回 -1
     */
    int deleteExpired();

private:
    ShortLinkManager() = default;
    ~ShortLinkManager() = default;
};