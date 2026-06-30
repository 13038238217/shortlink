#include <string>
#include <fstream>
#include <ostream>
#include <sstream>
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include "Logger.h"
#include "EventLoop.h"
#include "InetAddress.h"
#include "http/HttpServer.h"
#include "Utils/JsonConfig.h"
#include "Service/ShortUrlService.h"
#include "http/StaticFileHandler.h"
#include "http/HttpRouter.h"
#include "db/RedisManager.h"
#include "db/MySQLPool.h"
#include "db/ShortLinkManager.h"

/**
 * @brief 主函数，启动HTTP服务器
 * @param argc 命令行参数数量
 * @param argv 命令行参数数组
 * @return 程序退出码
 */
int main(int argc, char const *argv[])
{
    // 初始化日志系统
    Logger::init();

    // 加载配置文件
    JsonConfig::instance().load(std::string(CONFIG_PATH));

    // 初始化 Redis 连接池
    RedisManager::instance().init(std::string(CONFIG_PATH));

    MySQLPool::instance().init();

    // 创建主事件循环
    EventLoop mainLoop;

    // 定时删除过期短链接记录
    mainLoop.runEvery(3600, []()
                      {
    int deleted = ShortLinkManager::instance().deleteExpired();
    if (deleted > 0) {
        LOG_INFO("定时清理：删除 {} 条过期短链接记录", deleted);
    } });

    // 创建监听地址（端口8080）
    InetAddress listen(8080);

    // 创建HTTP服务器实例
    HttpServer server(&mainLoop, listen, "SimepleHttpServer");

    // 设置工作线程数为3
    server.setThreadNum(3);

    HttpRouter router;

    StaticFileHandler staticFileHandler(std::string(STATIC_DIR));

    router.setStaticHandler([&staticFileHandler](const HttpRequest &req, HttpResponse &resp)
                            { return staticFileHandler.handle(req, resp); });

    ShortUrlService::instance().registerRoutes(router);

    server.setHttpCallback([&router](const HttpRequest &req, HttpResponse &resp)
                           { router.dispatch(req, resp); });

    // 启动服务器
    server.start();

    // 输出启动信息
    LOG_INFO("=== 简单HTTP服务器启动 ===");
    LOG_INFO("监听端口: 8080");
    LOG_INFO("访问地址: http://127.0.0.1:8080");
    LOG_INFO("==========================");

    // 启动事件循环
    mainLoop.loop();

    return 0;
}