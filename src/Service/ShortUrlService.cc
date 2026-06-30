#include "Service/ShortUrlService.h"
#include "db/RedisManager.h"
#include "db/ShortLinkManager.h"
#include "Logger.h"
#include "Utils/Base62.h"
#include "Utils/JsonConfig.h"
#include "http/HttpRouter.h"
#include "Service/ShortUrlService.h"

// ==================== HTTP 处理函数 ====================

bool ShortUrlService::handleCreate(const HttpRequest &req, HttpResponse &resp)
{
    // 1. 解析 JSON 请求体
    json body;
    try
    {
        body = json::parse(req.body());
    }
    catch (const json::parse_error &e)
    {
        LOG_ERROR("创建短链接失败：JSON 解析错误 - {}", e.what());
        resp.set400BadRequest(R"({
                "code":40001,
                "message":"请求体不是有效的 JSON",
                "data":null
            })");
        resp.setContentType("application/json");
        return false;
    }

    // 2. 校验必填参数 url
    if (!body.contains("url") || !body["url"].is_string())
    {
        resp.set400BadRequest(R"({
                "code":40001,
                "message":"缺少参数 url",
                "data":null
            })");
        resp.setContentType("application/json");
        return false;
    }

    std::string longUrl = body["url"].get<std::string>();
    if (longUrl.empty())
    {
        resp.set400BadRequest(R"({
                "code":40001,
                "message":"url 不能为空",
                "data":null
            })");
        resp.setContentType("application/json");
        return false;
    }

    // 3. 提取可选的 expire_sec 参数，负数视为 0（永不过期）
    int expireSec = 0;
    if (body.contains("expire_sec") && body["expire_sec"].is_number())
    {
        expireSec = body["expire_sec"].get<int>();
        if (expireSec < 0)
        {
            expireSec = 0;
        }
    }

    // 提取可选的自定义短码
    std::string customCode;
    if (body.contains("custom_code") && body["custom_code"].is_string())
    {
        customCode = body["custom_code"].get<std::string>();
    }

    // 4. 根据是否有自定义短码，走不同分支
    std::optional<std::string> shortCode;
    if (!customCode.empty())
    {
        shortCode = createShortUrlWithCustomCode(longUrl, customCode, expireSec);
        if (!shortCode.has_value())
        {
            // 自定义短码失败：格式不合法或已被占用
            resp.set400BadRequest(R"({
            "code":40003,
            "message":"自定义短码不合法或已被占用",
            "data":null
        })");
            resp.setContentType("application/json");
            return false;
        }
    }
    else
    {
        shortCode = createShortUrl(longUrl, expireSec);
        if (!shortCode.has_value())
        {
            resp.set500InternalServerError(R"({
                "code":50001,
                "message":"服务器内部错误，创建短链接失败",
                "data":null
            })");
            resp.setContentType("application/json");
            return false;
        }
    }

    // 5. 构造成功响应
    json respJson;
    respJson["code"] = 0;
    respJson["message"] = "ok";
    json data;
    data["short_code"] = shortCode.value();
    data["long_url"] = longUrl;
    respJson["data"] = data;

    resp.set200Ok("application/json");
    resp.setBody(respJson.dump());
    LOG_INFO("短链接创建成功：{} - >{}", longUrl, shortCode.value());
    return true;
}

bool ShortUrlService::handleRedirect(const HttpRequest &req, HttpResponse &resp)
{
    // 1. 从路径中提取短码（去掉开头的 "/"）
    std::string path = req.path();
    if (path.empty() || path == "/")
    {
        resp.set404NotFound();
        return false;
    }

    std::string shortCode = path.substr(1);

    // 2. 过滤非法字符（仅允许 Base62 字符集，防止注入攻击）
    for (char c : shortCode)
    {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
        {
            LOG_INFO("短链接跳转：非法短码 {}", shortCode);
            resp.set404NotFound();
            return false;
        }
    }

    // 3. 查询长链接（先查 Redis 缓存，未命中再查 MySQL）
    auto longUrl = getLongUrl(shortCode);
    if (!longUrl.has_value())
    {
        LOG_INFO("短链接跳转：短码 {} 不存在或已过期", shortCode);
        resp.set404NotFound();
        return false;
    }

    // 4. 递增点击计数（不阻塞响应，失败仅记日志）
    if (!ShortLinkManager::instance().incrementClickCount(shortCode))
    {
        LOG_ERROR("短链接跳转：点击计数失败，shortCode={}", shortCode);
    }

    // 5. 302 临时重定向（不用 301，避免浏览器缓存导致点击计数丢失）
    resp.setStatusCode(HttpResponse::k302Found);
    resp.setStatusMessage("Found");
    resp.addHeader("Location", longUrl.value());
    LOG_INFO("短链接跳转：{} -> {}", shortCode, longUrl.value());
    return true;
}

bool ShortUrlService::handleStats(const HttpRequest &req, HttpResponse &resp)
{
    // 1. 从路径中提取短码（路径格式：/api/stats/{shortCode}）
    std::string path = req.path();
    const std::string prefix = "/api/stats/";

    if (path.size() <= prefix.size())
    {
        resp.set400BadRequest(R"({
                "code":40002,
                "message":"缺少短码参数，格式：/api/stats/{shortCode}",
                "data":null
            })");
        resp.setContentType("application/json");
        return false;
    }

    std::string shortCode = path.substr(prefix.size());

    // 2. 校验短码非空
    if (shortCode.empty())
    {
        resp.set400BadRequest(R"({
                "code":40002,
                "message":"短码不能为空",
                "data":null
            })");
        resp.setContentType("application/json");
        return false;
    }

    // 3. 过滤非法字符
    for (char c : shortCode)
    {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
        {
            resp.set400BadRequest(R"({
                    "code":40002,
                    "message":"短码包含非法字符",
                    "data":null
                })");
            resp.setContentType("application/json");
            return false;
        }
    }

    // 4. 查询访问统计
    auto visitCount = getVisitCount(shortCode);
    if (!visitCount.has_value())
    {
        json errJson;
        errJson["code"] = 40401;
        errJson["message"] = "短链接不存在";
        errJson["data"] = nullptr;
        resp.set404NotFound();
        resp.setContentType("application/json");
        resp.setBody(errJson.dump());
        return false;
    }

    // 5. 构造成功响应
    json respJson;
    respJson["code"] = 0;
    respJson["message"] = "ok";
    json data;
    data["short_code"] = shortCode;
    data["visit_count"] = visitCount.value();
    respJson["data"] = data;

    resp.set200Ok("application/json");
    resp.setBody(respJson.dump());
    LOG_INFO("查询统计成功：shortCode={},visitCount={}", shortCode, visitCount.value());
    return true;
}

// ==================== 路由注册 ====================

void ShortUrlService::registerRoutes(HttpRouter &router)
{
    // POST /api/shorten：创建短链接
    router.addExactRoute("POST", "/api/shorten",
                         [this](const HttpRequest &req, HttpResponse &resp)
                         {
                             return this->handleCreate(req, resp);
                         });

    // GET /api/stats：访问统计（前缀匹配，路径格式 /api/stats/{shortCode}）
    router.addPrefixRoute("GET", "/api/stats",
                          [this](const HttpRequest &req, HttpResponse &resp)
                          {
                              return this->handleStats(req, resp);
                          });

    // 兜底处理器：短链接跳转（纯路径 GET 请求，无后缀）
    router.setFallbackHandler(
        [this](const HttpRequest &req, HttpResponse &resp)
        {
            return this->handleRedirect(req, resp);
        });
}

// ==================== 核心业务方法 ====================

std::optional<std::string> ShortUrlService::createShortUrl(const std::string &longUrl, int expireSec)
{
    // 1. 生成全局唯一ID（Redis 原子 INCR）
    auto id = generateId();
    if (!id.has_value())
    {
        return std::nullopt;
    }

    // 2. Base62 编码 + 补零至 6 位
    std::string rawCode = Base62::base62_encode(id.value());
    std::string shortCode = padShortCode(rawCode);

    // 3. 写入 MySQL
    ShortLink link;
    link.shortCode = shortCode;
    link.longUrl = longUrl;
    link.expireTime = (expireSec > 0) ? (time(nullptr) + expireSec) : 0;

    if (!ShortLinkManager::instance().insert(link))
    {
        LOG_ERROR("创建短链接失败：MySQL插入失败，shortCode={}", shortCode);
        return std::nullopt;
    }

    // 4. 写入 Redis 缓存
    cacheTempShortUrl(shortCode, longUrl, expireSec, 86400);

    return shortCode;
}

std::optional<std::string> ShortUrlService::createShortUrlWithCustomCode(
    const std::string &longUrl, const std::string &customCode, int expireSec)
{
    // 1. 校验格式
    if (!isValidShortCode(customCode))
    {
        LOG_ERROR("自定义短码格式不合法：{}", customCode);
        return std::nullopt;
    }

    // 2. 写入 MySQL（UNIQUE 约束自动处理冲突，INSERT 失败即返回）
    ShortLink link;
    link.shortCode = customCode;
    link.longUrl = longUrl;
    link.expireTime = (expireSec > 0) ? (time(nullptr) + expireSec) : 0;

    if (!ShortLinkManager::instance().insert(link))
    {
        LOG_ERROR("自定义短码创建失败：MySQL 插入失败（可能已被占用），shortCode={}", customCode);
        return std::nullopt;
    }

    // 3. 写入 Redis 缓存
    cacheHotShortUrl(customCode, longUrl, expireSec);

    return customCode;
}
std::optional<std::string> ShortUrlService::getLongUrl(const std::string &shortCode)
{
    // 1. 优先查 Redis 缓存
    std::string cacheKey = std::string(CACHE_KEY_PREFIX) + shortCode;
    auto &redis = RedisManager::instance();

    auto val = redis.get(cacheKey);
    if (val.has_value())
    {
        try
        {
            auto longUrl = json::parse(val.value())["data"].get<std::string>();

            if (longUrl == NULL_VALUE_MARKER)
            {
                LOG_INFO("命中空值缓存：shortCode={}", shortCode);
                return std::nullopt;
            }

            auto expireAt = json::parse(val.value())["expire_at"].get<time_t>();
            if (time(nullptr) > expireAt)
            {
                redis.del(cacheKey);
                return std::nullopt;
            }
            return longUrl;
        }
        catch (const json::parse_error &e)
        {
            LOG_ERROR("获取短链接失败：JSON 解析错误 - {}", e.what());
            return std::nullopt;
        }
    }

    // 2. 缓存未命中，查 MySQL
    auto longUrl = ShortLinkManager::instance().getLongUrl(shortCode);

    if (!longUrl.has_value())
    {
        cacheNullValue(shortCode);
        return std::nullopt;
    }

    auto ExpireAt = ShortLinkManager::instance().getExpireTime(shortCode);

    // 3. 回写 Redis 缓存（默认缓存 1 小时，避免缓存穿透）
    cacheTempShortUrl(cacheKey, longUrl.value(), ExpireAt.value(), 3600);

    return longUrl;
}

std::optional<uint64_t> ShortUrlService::getVisitCount(const std::string &shortCode)
{
    // 委托 ShortLinkManager 查询 MySQL 中的点击计数
    auto visit_count = ShortLinkManager::instance().getClickCount(shortCode);
    if (visit_count.has_value())
    {
        return visit_count;
    }
    return std::nullopt;
}

bool ShortUrlService::isValidShortCode(const std::string &code)
{
    // 长度必须 > 6，与系统自动生成的 6 位短码天然隔离
    if (code.size() <= static_cast<size_t>(SHORT_CODE_LENGTH))
        return false;

    // 仅允许 Base62 字符
    for (char c : code)
    {
        if (!((c >= '0' && c <= '9') ||
              (c >= 'a' && c <= 'z') ||
              (c >= 'A' && c <= 'Z')))
            return false;
    }
    return true;
}

// ==================== 内部工具方法 ====================

std::optional<uint64_t> ShortUrlService::generateId()
{
    // 使用 Redis 原子 INCR 生成全局唯一自增ID
    //
    // 为什么用 Redis 而不是 MySQL：
    //   - Redis INCR 是单条命令，服务端原子执行，纯内存操作，延迟 < 1ms
    //   - MySQL 方案需要 INSERT + SELECT LAST_INSERT_ID()，两次 SQL + 磁盘 I/O，延迟 5-10ms
    //   - 在高并发创建短链接场景下，Redis 方案吞吐量是 MySQL 的 10 倍以上
    //
    // 为什么 Redis INCR 比初版 Redis get+set 安全：
    //   - get+set 是两条命令，中间存在竞态窗口（两个线程可能读到相同值）
    //   - INCR 是单条命令，Redis 单线程执行，保证原子性，不会产生重复 ID

    auto val = RedisManager::instance().incr("counter:short_url");
    if (!val.has_value())
    {
        LOG_ERROR("ID 生成失败：Redis 失败");
        return std::nullopt;
    }

    return static_cast<uint64_t>(val.value());
}

std::string ShortUrlService::padShortCode(const std::string &code)
{
    // 短码不足 6 位时前面补 '0'，如 "1" → "000001"、"aB" → "0000aB"
    if (code.size() >= static_cast<size_t>(SHORT_CODE_LENGTH))
    {
        return code;
    }
    return std::string(SHORT_CODE_LENGTH - code.size(), '0') + code;
}

void ShortUrlService::cacheHotShortUrl(const std::string &shortCode, const std::string &longUrl, int expireSec)
{
    std::string cacheKey = std::string(CACHE_KEY_PREFIX) + shortCode;

    // Redis 缓存过期时间比 MySQL 过期时间稍长（+300秒），避免缓存穿透：
    // 如果缓存先于数据库过期，高并发下所有请求直接打到 MySQL
    int cacheExpire = (expireSec > 0) ? (expireSec + 1800) : 0;

    json val;
    val["data"] = longUrl;
    val["expire_at"] = time(nullptr) + expireSec;

    RedisManager::instance().set(cacheKey, val.dump(), cacheExpire);
}

void ShortUrlService::cacheTempShortUrl(const std::string &shortCode, const std::string &longUrl, int expireSec, int logical_time)
{
    std::string cacheKey = std::string(CACHE_KEY_PREFIX) + shortCode;

    json val;
    val["data"] = longUrl;
    val["expire_at"] = time(nullptr) + expireSec;

    RedisManager::instance().set(cacheKey, val.dump(), logical_time);
}
void ShortUrlService::cacheTempShortUrl(const std::string &shortCode, const std::string &longUrl, time_t expireAt, int logical_time)
{
    std::string cacheKey = std::string(CACHE_KEY_PREFIX) + shortCode;

    json val;
    val["data"] = longUrl;
    val["expire_at"] = static_cast<long>(expireAt);

    RedisManager::instance().set(cacheKey, val.dump(), logical_time);
}
void ShortUrlService::cacheNullValue(const std::string &shortCode)
{
    std::string cacheKey = std::string(CACHE_KEY_PREFIX) + shortCode;

    json val;
    val["data"] = NULL_VALUE_MARKER;
    val["expire_at"] = 0;

    RedisManager::instance().set(cacheKey, val.dump(), NULL_CACHE_EXPIRE);
    LOG_INFO("空值缓存写入：shortCode={}, expire={}s", shortCode, NULL_CACHE_EXPIRE);
}