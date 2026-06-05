/**
 * @file Logger.h
 * @brief 日志封装类，基于 spdlog 实现
 * 
 * 提供控制台和文件双输出、异步日志、文件滚动等功能
 */

#pragma once

#include <spdlog/spdlog.h>
#include <spdlog/common.h>
#include <memory>
#include <string>

/**
 * @class Logger
 * @brief 日志管理类，提供全局日志服务
 * 
 * 采用静态成员实现单例效果，支持控制台输出和文件滚动输出，
 * 可配置同步/异步模式，提供便捷的宏定义接口
 */
class Logger
{
public:
    /**
     * @brief 初始化日志系统
     * @param log_file 日志文件路径，默认 "logs/TcpServer.log"
     * @param level 日志级别，默认 info
     * @param async 是否启用异步模式，默认 true
     * 
     * 初始化后会创建控制台 sink 和滚动文件 sink：
     * - 控制台：带颜色输出，显示时间、级别、日志内容
     * - 文件：滚动存储，每个文件最大 10MB，最多保留 5 个文件
     */
    static void init(const std::string &log_file = "logs/TcpServer.log",
                     spdlog::level::level_enum level = spdlog::level::info,
                     bool async = true);

    /**
     * @brief 获取日志器实例
     * @return 日志器智能指针引用
     * 
     * 如果日志器未初始化，会创建一个默认的控制台日志器作为兜底
     */
    static std::shared_ptr<spdlog::logger> &getLogger();

    /**
     * @brief 关闭日志系统
     * 
     * 刷新缓冲区，释放日志器资源
     */
    static void shutdown();

private:
    /// 静态日志器实例，全局唯一
    static std::shared_ptr<spdlog::logger> logger_;
};

/**
 * @def LOG_TRACE(...)
 * @brief 输出 TRACE 级别日志
 */
#define LOG_TRACE(...) SPDLOG_LOGGER_TRACE(Logger::getLogger(), __VA_ARGS__)

/**
 * @def LOG_DEBUG(...)
 * @brief 输出 DEBUG 级别日志
 */
#define LOG_DEBUG(...) SPDLOG_LOGGER_DEBUG(Logger::getLogger(), __VA_ARGS__)

/**
 * @def LOG_INFO(...)
 * @brief 输出 INFO 级别日志
 */
#define LOG_INFO(...) SPDLOG_LOGGER_INFO(Logger::getLogger(), __VA_ARGS__)

/**
 * @def LOG_WARN(...)
 * @brief 输出 WARN 级别日志
 */
#define LOG_WARN(...) SPDLOG_LOGGER_WARN(Logger::getLogger(), __VA_ARGS__)

/**
 * @def LOG_ERROR(...)
 * @brief 输出 ERROR 级别日志
 */
#define LOG_ERROR(...) SPDLOG_LOGGER_ERROR(Logger::getLogger(), __VA_ARGS__)

/**
 * @def LOG_CRITICAL(...)
 * @brief 输出 CRITICAL 级别日志
 */
#define LOG_CRITICAL(...) SPDLOG_LOGGER_CRITICAL(Logger::getLogger(), __VA_ARGS__)