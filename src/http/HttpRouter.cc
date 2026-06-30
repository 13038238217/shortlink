#include "http/HttpRouter.h"

void HttpRouter::addExactRoute(const std::string &method, const std::string &path, RouteHandler handler)
{
    // 以 "METHOD PATH" 作为哈希键存入精确路由表，O(1) 查找
    std::string key = method + " " + path;
    exactRoutes_[key] = std::move(handler);
}

void HttpRouter::addPrefixRoute(const std::string &method, const std::string &prefix, RouteHandler handler)
{
    // 前缀路由按注册顺序存入 vector，匹配时按序遍历，先注册的优先级更高
    std::string key = method + " " + prefix;
    prefixRoutes_.emplace_back(key, std::move(handler));
}

bool HttpRouter::dispatch(const HttpRequest &req, HttpResponse &resp)
{
    std::string method = req.methodString();
    std::string path = req.path();

    // ===== 第1优先级：精确匹配，O(1) 哈希查找 =====
    std::string exactKey = method + " " + path;
    auto it = exactRoutes_.find(exactKey);
    if (it != exactRoutes_.end())
    {
        return callHandler(it->second, req, resp);
    }

    // ===== 第2优先级：前缀匹配，按注册顺序遍历 =====
    for (const auto &item : prefixRoutes_)
    {
        const std::string &prefixKey = item.first;
        // compare(0, n, str) 检查 exactKey 是否以 prefixKey 开头
        if (exactKey.compare(0, prefixKey.size(), prefixKey) == 0)
        {
            return callHandler(item.second, req, resp);
        }
    }

    // ===== 第3、4优先级：仅处理 GET 请求 =====
    if (method == "GET")
    {
        // 根路径或包含 "." → 静态文件请求
        if (path == "/" || path.find('.') != std::string::npos)
        {
            if (staticHandler_)
            {
                return callHandler(staticHandler_, req, resp);
            }
        }
        // 纯路径（无后缀）→ 兜底处理（如短链接跳转）
        else
        {
            if (fallbackHandler_)
            {
                return callHandler(fallbackHandler_, req, resp);
            }
        }
    }

    // ===== 全部未命中，返回 404 =====
    resp.set404NotFound();
    return false;
}

bool HttpRouter::callHandler(const RouteHandler &handler, const HttpRequest &req, HttpResponse &resp)
{
    try
    {
        return handler(req, resp);
    }
    catch (const std::exception &e)
    {
        // 业务代码抛出的标准异常，将异常信息返回给客户端便于调试
        resp.setStatusCode(HttpResponse::k500InternalServerError);
        resp.setStatusMessage("Internal Server Error");
        resp.setBody("<html><body><h1>500 Internal Server Error</h1><p>" +
                     std::string(e.what()) +
                     "</p></body></html>");
        return false;
    }
    catch (...)
    {
        // 兜底捕获所有非标准异常，确保不会因为一次请求异常导致整个服务崩溃
        resp.setStatusCode(HttpResponse::k500InternalServerError);
        resp.setStatusMessage("Internal Server Error");
        resp.setBody("<html><body><h1>500 Internal Server Error</h1></body></html>");
        return false;
    }
}