/**
 * @file test_router.cc
 * @brief HTTP 路由分发单元测试
 *
 * 覆盖：
 *   1. 精确路由匹配
 *   2. 前缀路由匹配
 *   3. 静态文件处理器
 *   4. 兜底处理器
 *   5. 路由优先级（精确 > 前缀 > 静态文件 > 兜底）
 *   6. 无匹配返回 404
 *   7. 路由注册/查询接口
 */

#include "test/test_framework.h"
#include "http/HttpRouter.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include <string>

// 辅助函数：构造一个简单的 GET 请求
static HttpRequest makeGetRequest(const std::string &path)
{
    HttpRequest req;
    // 手动模拟一个已解析的 GET 请求
    // HttpRequest 的 setMethod/setPath 使用指针范围，这里用 c_str() 模拟
    std::string method = "GET";
    req.setMethod(method.c_str(), method.c_str() + method.size());
    req.setPath(path.c_str(), path.c_str() + path.size());
    return req;
}

static HttpRequest makePostRequest(const std::string &path)
{
    HttpRequest req;
    std::string method = "POST";
    req.setMethod(method.c_str(), method.c_str() + method.size());
    req.setPath(path.c_str(), path.c_str() + path.size());
    return req;
}

// ==================== 精确路由匹配 ====================

TEST_CASE(router_exact_match_get)
{
    HttpRouter router;
    bool called = false;
    router.addExactRoute("GET", "/api/hello",
                         [&](const HttpRequest &, HttpResponse &resp)
                         {
                             called = true;
                             resp.set200Ok("text/plain");
                             resp.setBody("hello");
                             return true;
                         });

    auto req = makeGetRequest("/api/hello");
    HttpResponse resp;
    bool result = router.dispatch(req, resp);
    CHECK(result);
    CHECK(called);
    return true;
}

TEST_CASE(router_exact_match_post)
{
    HttpRouter router;
    bool getCalled = false, postCalled = false;
    router.addExactRoute("GET", "/api/test",
                         [&](const HttpRequest &, HttpResponse &resp)
                         {
                             getCalled = true;
                             return true;
                         });
    router.addExactRoute("POST", "/api/test",
                         [&](const HttpRequest &, HttpResponse &resp)
                         {
                             postCalled = true;
                             return true;
                         });

    auto getReq = makeGetRequest("/api/test");
    HttpResponse resp1;
    router.dispatch(getReq, resp1);
    CHECK(getCalled);
    CHECK(!postCalled);

    auto postReq = makePostRequest("/api/test");
    HttpResponse resp2;
    router.dispatch(postReq, resp2);
    CHECK(postCalled);
    return true;
}

TEST_CASE(router_exact_match_different_paths)
{
    HttpRouter router;
    int count = 0;
    router.addExactRoute("GET", "/a",
                         [&](const HttpRequest &, HttpResponse &) -> bool
                         { count++; return true; });
    router.addExactRoute("GET", "/b",
                         [&](const HttpRequest &, HttpResponse &) -> bool
                         { count++; return true; });

    HttpResponse resp;
    router.dispatch(makeGetRequest("/a"), resp);
    CHECK_EQ(count, 1);
    router.dispatch(makeGetRequest("/b"), resp);
    CHECK_EQ(count, 2);
    return true;
}

// ==================== 前缀路由匹配 ====================

TEST_CASE(router_prefix_match)
{
    HttpRouter router;
    bool called = false;
    router.addPrefixRoute("GET", "/api/stats",
                          [&](const HttpRequest &, HttpResponse &resp)
                          {
                              called = true;
                              return true;
                          });

    auto req = makeGetRequest("/api/stats/abc123");
    HttpResponse resp;
    bool result = router.dispatch(req, resp);
    CHECK(result);
    CHECK(called);
    return true;
}

TEST_CASE(router_prefix_match_exact_prefix)
{
    HttpRouter router;
    bool called = false;
    router.addPrefixRoute("GET", "/api/",
                          [&](const HttpRequest &, HttpResponse &resp)
                          {
                              called = true;
                              return true;
                          });

    auto req = makeGetRequest("/api/");
    HttpResponse resp;
    bool result = router.dispatch(req, resp);
    CHECK(result);
    CHECK(called);
    return true;
}

TEST_CASE(router_prefix_no_match_wrong_method)
{
    HttpRouter router;
    bool called = false;
    router.addPrefixRoute("GET", "/api/stats",
                          [&](const HttpRequest &, HttpResponse &resp)
                          {
                              called = true;
                              return true;
                          });

    auto req = makePostRequest("/api/stats/abc123");
    HttpResponse resp;
    router.dispatch(req, resp);
    CHECK(!called);
    return true;
}

// ==================== 路由优先级测试 ====================

TEST_CASE(router_priority_exact_over_prefix)
{
    HttpRouter router;
    bool exactCalled = false, prefixCalled = false;

    router.addExactRoute("GET", "/api/stats",
                         [&](const HttpRequest &, HttpResponse &resp)
                         {
                             exactCalled = true;
                             return true;
                         });
    router.addPrefixRoute("GET", "/api/",
                          [&](const HttpRequest &, HttpResponse &resp)
                          {
                              prefixCalled = true;
                              return true;
                          });

    auto req = makeGetRequest("/api/stats");
    HttpResponse resp;
    router.dispatch(req, resp);
    CHECK(exactCalled);
    CHECK(!prefixCalled);
    return true;
}

TEST_CASE(router_priority_prefix_over_fallback)
{
    HttpRouter router;
    bool prefixCalled = false, fallbackCalled = false;

    router.addPrefixRoute("GET", "/api/",
                          [&](const HttpRequest &, HttpResponse &resp)
                          {
                              prefixCalled = true;
                              return true;
                          });
    router.setFallbackHandler(
        [&](const HttpRequest &, HttpResponse &resp)
        {
            fallbackCalled = true;
            return true;
        });

    auto req = makeGetRequest("/api/test");
    HttpResponse resp;
    router.dispatch(req, resp);
    CHECK(prefixCalled);
    CHECK(!fallbackCalled);
    return true;
}

// ==================== 静态文件处理器 ====================

TEST_CASE(router_static_handler_root)
{
    HttpRouter router;
    bool staticCalled = false;
    router.setStaticHandler(
        [&](const HttpRequest &, HttpResponse &resp)
        {
            staticCalled = true;
            return true;
        });

    auto req = makeGetRequest("/");
    HttpResponse resp;
    bool result = router.dispatch(req, resp);
    CHECK(result);
    CHECK(staticCalled);
    return true;
}

TEST_CASE(router_static_handler_with_dot)
{
    HttpRouter router;
    bool staticCalled = false;
    router.setStaticHandler(
        [&](const HttpRequest &, HttpResponse &resp)
        {
            staticCalled = true;
            return true;
        });

    auto req = makeGetRequest("/index.html");
    HttpResponse resp;
    bool result = router.dispatch(req, resp);
    CHECK(result);
    CHECK(staticCalled);
    return true;
}

TEST_CASE(router_static_handler_css)
{
    HttpRouter router;
    bool staticCalled = false;
    router.setStaticHandler(
        [&](const HttpRequest &, HttpResponse &resp)
        {
            staticCalled = true;
            return true;
        });

    auto req = makeGetRequest("/css/style.css");
    HttpResponse resp;
    bool result = router.dispatch(req, resp);
    CHECK(result);
    CHECK(staticCalled);
    return true;
}

// ==================== 兜底处理器 ====================

TEST_CASE(router_fallback_handler)
{
    HttpRouter router;
    bool fallbackCalled = false;
    router.setFallbackHandler(
        [&](const HttpRequest &, HttpResponse &resp)
        {
            fallbackCalled = true;
            return true;
        });

    auto req = makeGetRequest("/abc123");
    HttpResponse resp;
    bool result = router.dispatch(req, resp);
    CHECK(result);
    CHECK(fallbackCalled);
    return true;
}

TEST_CASE(router_fallback_not_called_for_post)
{
    HttpRouter router;
    bool fallbackCalled = false;
    router.setFallbackHandler(
        [&](const HttpRequest &, HttpResponse &resp)
        {
            fallbackCalled = true;
            return true;
        });

    auto req = makePostRequest("/abc123");
    HttpResponse resp;
    router.dispatch(req, resp);
    CHECK(!fallbackCalled);
    return true;
}

// ==================== 404 无匹配 ====================

TEST_CASE(router_no_match_returns_404)
{
    HttpRouter router;
    auto req = makeGetRequest("/nonexistent");
    HttpResponse resp(true);
    bool result = router.dispatch(req, resp);
    CHECK(!result);
    return true;
}

TEST_CASE(router_no_match_post_returns_404)
{
    HttpRouter router;
    auto req = makePostRequest("/nonexistent");
    HttpResponse resp(true);
    bool result = router.dispatch(req, resp);
    CHECK(!result);
    return true;
}

// ==================== 路由注册/查询接口 ====================

TEST_CASE(router_query_exact_count)
{
    HttpRouter router;
    CHECK_EQ(router.exactRouteCount(), 0ULL);
    router.addExactRoute("GET", "/a",
                         [](const HttpRequest &, HttpResponse &) -> bool
                         { return true; });
    CHECK_EQ(router.exactRouteCount(), 1ULL);
    router.addExactRoute("POST", "/b",
                         [](const HttpRequest &, HttpResponse &) -> bool
                         { return true; });
    CHECK_EQ(router.exactRouteCount(), 2ULL);
    return true;
}

TEST_CASE(router_query_prefix_count)
{
    HttpRouter router;
    CHECK_EQ(router.prefixRouteCount(), 0ULL);
    router.addPrefixRoute("GET", "/api/",
                          [](const HttpRequest &, HttpResponse &) -> bool
                          { return true; });
    CHECK_EQ(router.prefixRouteCount(), 1ULL);
    return true;
}

TEST_CASE(router_has_static_handler)
{
    HttpRouter router;
    CHECK(!router.hasStaticHandler());
    router.setStaticHandler(
        [](const HttpRequest &, HttpResponse &) -> bool
        { return true; });
    CHECK(router.hasStaticHandler());
    return true;
}

TEST_CASE(router_has_fallback_handler)
{
    HttpRouter router;
    CHECK(!router.hasFallbackHandler());
    router.setFallbackHandler(
        [](const HttpRequest &, HttpResponse &) -> bool
        { return true; });
    CHECK(router.hasFallbackHandler());
    return true;
}

// ==================== 异常隔离测试 ====================

TEST_CASE(router_handler_exception_isolation)
{
    HttpRouter router;
    router.addExactRoute("GET", "/crash",
                         [](const HttpRequest &, HttpResponse &) -> bool
                         {
                             throw std::runtime_error("模拟业务异常");
                         });

    router.addExactRoute("GET", "/ok",
                         [](const HttpRequest &, HttpResponse &resp) -> bool
                         {
                             resp.set200Ok("text/plain");
                             resp.setBody("ok");
                             return true;
                         });

    auto crashReq = makeGetRequest("/crash");
    HttpResponse resp1;
    bool result1 = router.dispatch(crashReq, resp1);
    CHECK(!result1);

    auto okReq = makeGetRequest("/ok");
    HttpResponse resp2;
    bool result2 = router.dispatch(okReq, resp2);
    CHECK(result2);

    return true;
}

// ==================== 注册函数 ====================

void register_router_tests()
{
    // 由 AutoRegister 自动完成
}