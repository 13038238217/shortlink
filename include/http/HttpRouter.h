#pragma once

#include <unordered_map>
#include <string>
#include <functional>
#include <vector>
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"

class HttpRouter
{
public:
    /// @brief 路由处理函数类型
    /// @param HttpRequest  只读的 HTTP 请求对象
    /// @param HttpResponse 可写的 HTTP 响应对象
    /// @return true 表示处理成功，false 表示处理失败
    using RouteHandler = std::function<bool(const HttpRequest &, HttpResponse &)>;

    HttpRouter() = default;

    /// @brief 注册精确匹配路由（"METHOD PATH" 完全相等才命中）
    /// @param method  HTTP 方法，如 "GET"、"POST"
    /// @param path    请求路径，如 "/api/shorten"
    /// @param handler 路由处理函数
    void addExactRoute(const std::string &, const std::string &, RouteHandler);

    /// @brief 注册前缀匹配路由（"METHOD PREFIX" 开头即命中）
    /// @param method  HTTP 方法，如 "POST"
    /// @param prefix  路径前缀，如 "/api"
    /// @param handler 路由处理函数
    void addPrefixRoute(const std::string &, const std::string &, RouteHandler);

    /// @brief 设置静态文件处理器（根路径或含 "." 的 GET 请求命中）
    void setStaticHandler(RouteHandler handler) { staticHandler_ = std::move(handler); }

    /// @brief 设置兜底处理器（无后缀纯路径 GET 请求命中，如短链接跳转）
    void setFallbackHandler(RouteHandler handler) { fallbackHandler_ = std::move(handler); }

    /// @brief 路由分发入口，按优先级依次匹配并调用对应 handler
    /// @param req  HTTP 请求对象
    /// @param resp HTTP 响应对象
    /// @return true 有路由命中并处理，false 无匹配
    bool dispatch(const HttpRequest &, HttpResponse &);

    /// @brief 获取已注册的精确路由数量
    size_t exactRouteCount() const { return exactRoutes_.size(); }
    /// @brief 获取已注册的前缀路由数量
    size_t prefixRouteCount() const { return prefixRoutes_.size(); }

    /// @brief 是否已设置静态文件处理器
    bool hasStaticHandler() const { return staticHandler_ != nullptr; }
    /// @brief 是否已设置兜底处理器
    bool hasFallbackHandler() const { return fallbackHandler_ != nullptr; }

private:
    /// @brief 安全调用路由处理函数，异常隔离在请求级别，防止业务异常导致服务崩溃
    bool callHandler(const RouteHandler &, const HttpRequest &, HttpResponse &);

    /// @brief 精确路由表，key = "METHOD PATH"，O(1) 哈希查找
    std::unordered_map<std::string, RouteHandler> exactRoutes_;

    /// @brief 前缀路由表，按注册顺序存储，先注册的优先级更高
    std::vector<std::pair<std::string, RouteHandler>> prefixRoutes_;

    /// @brief 静态文件处理器（可选）
    RouteHandler staticHandler_;

    /// @brief 兜底处理器（可选，如短链接跳转）
    RouteHandler fallbackHandler_;
};