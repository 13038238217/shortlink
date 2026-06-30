/**
 * @file ShortUrlService.h
 * @brief 短链接业务服务层（头文件）
 *
 * 业务逻辑编排层，位于工具层（Base62）和数据访问层（ShortLinkManager/RedisManager）之上。
 * 负责：
 *   1. 创建短链接：Redis原子INCR生成ID → Base62编码 → 补零至6位 → 写入MySQL + 缓存Redis → 返回短码
 *   2. 短链接跳转：短码 → 查Redis缓存 → 未命中查MySQL → 302重定向到长URL
 *   3. 访问统计：查询短链接的点击次数
 *   4. 注册为 HTTP 路由处理器，供 HttpRouter 调用
 */

#pragma once

#include <string>
#include <optional>
#include <cstdint>

// 前置声明（避免循环依赖）
class HttpRequest;
class HttpResponse;
class HttpRouter;

/**
 * @class ShortUrlService
 * @brief 短链接业务服务类（单例模式）
 *
 * 与 ShortLinkManager、RedisManager 保持一致，采用单例模式。
 * 对外提供 HTTP 路由处理函数，供 main.cc 注册到 HttpRouter。
 */
class ShortUrlService
{
public:
    /**
     * @brief 获取单例实例（C++11 局部静态变量，线程安全）
     */
    static ShortUrlService &instance()
    {
        static ShortUrlService inst;
        return inst;
    }

    ShortUrlService(const ShortUrlService &) = delete;
    ShortUrlService &operator=(const ShortUrlService &) = delete;

    // ==================== HTTP 路由处理函数 ====================

    /**
     * @brief 创建短链接的 HTTP 处理函数
     *
     * 注册到 POST /api/shorten 路由。
     * 请求体 JSON：{"url": "长链接", "expire_sec": 过期秒数（可选）}
     * 成功响应：{"code":0,"message":"ok","data":{"short_code":"...","long_url":"..."}}
     * 失败响应：{"code":错误码,"message":"错误描述","data":null}
     */
    bool handleCreate(const HttpRequest &req, HttpResponse &resp);

    /**
     * @brief 短链接跳转的 HTTP 处理函数
     *
     * 注册为 HttpRouter 的 fallbackHandler（兜底处理器）。
     * 当 GET 请求的路径不含 "." 且无其他路由匹配时触发。
     * 提取路径中的短码 → 查询长URL → 302 临时重定向，同时递增点击计数。
     * 使用 302 而非 301，避免浏览器缓存导致后续请求不再到达服务器、点击计数丢失。
     */
    bool handleRedirect(const HttpRequest &req, HttpResponse &resp);

    /**
     * @brief 访问统计的 HTTP 处理函数
     *
     * 注册到 GET /api/stats 前缀路由。
     * 路径格式：GET /api/stats/{shortCode}
     * 成功响应：{"code":0,"message":"ok","data":{"short_code":"...","visit_count":123}}
     */
    bool handleStats(const HttpRequest &req, HttpResponse &resp);

    // ==================== 路由注册 ====================

    /**
     * @brief 将本服务的路由注册到指定的 HttpRouter
     *
     * 注册内容：
     *   - POST /api/shorten      → handleCreate
     *   - GET  /api/stats        → handleStats（前缀匹配）
     *   - fallbackHandler        → handleRedirect
     *
     * @param router HTTP 路由器引用
     */
    void registerRoutes(HttpRouter &router);

    // ==================== 业务核心方法 ====================

    /**
     * @brief 创建短链接
     * @param longUrl   原始长链接
     * @param expireSec 过期秒数，0 表示永不过期
     * @return 生成的短码（6位，不足前补零），失败返回 std::nullopt
     */
    std::optional<std::string> createShortUrl(const std::string &longUrl, int expireSec = 0);

    std::optional<std::string> createShortUrlWithCustomCode(
        const std::string &longUrl,
        const std::string &customCode,
        int expireSec = 86400);

    /**
     * @brief 根据短码获取长链接
     * @param shortCode 短链接编码
     * @return 长链接字符串，不存在或过期返回 std::nullopt
     */
    std::optional<std::string> getLongUrl(const std::string &shortCode);

    /**
     * @brief 查询短链接的访问统计
     * @param shortCode 短链接编码
     * @return 点击次数，不存在返回 std::nullopt
     */
    std::optional<uint64_t> getVisitCount(const std::string &shortCode);

private:
    ShortUrlService() = default;
    ~ShortUrlService() = default;

    bool isValidShortCode(const std::string &code);
    /**
     * @brief 生成全局唯一自增ID（通过 Redis 原子 INCR）
     *
     * 使用 Redis INCR 命令，单命令原子完成「读取→加1→写回」，
     * 无论多少并发客户端都不会产生重复 ID，性能远优于 MySQL 方案。
     *
     * @return 自增ID，失败返回 std::nullopt
     */
    std::optional<uint64_t> generateId();

    /**
     * @brief 将短码补齐到指定位数（前补 '0'）
     * @param code 原始短码，如 "1"、"aB"
     * @return 补齐后的短码，如 "000001"、"0000aB"
     */
    std::string padShortCode(const std::string &code);

    /**
     * @brief 将短码写入 Redis 缓存
     * @param shortCode 短码
     * @param longUrl   长链接
     * @param expireSec 过期秒数
     */
    void cacheHotShortUrl(const std::string &shortCode, const std::string &longUrl, int expireSec);

    void cacheTempShortUrl(const std::string &shortCode, const std::string &longUrl,
                           int expireSec, int logical_time);

    void cacheTempShortUrl(const std::string &shortCode, const std::string &longUrl,
                           time_t expireAt, int logical_time);

    void cacheNullValue(const std::string &shortCode);

    /// 短码统一长度
    static constexpr int SHORT_CODE_LENGTH = 6;
    /// Redis 缓存键名前缀
    static constexpr const char *CACHE_KEY_PREFIX = "short_url:";

    /// 空值缓存过期时间（秒）- 较短，防止缓存穿透但不会长期占用内存
    static constexpr int NULL_CACHE_EXPIRE = 60;

    /// 空值标识字符串
    static constexpr const char *NULL_VALUE_MARKER = "__NULL__";
};