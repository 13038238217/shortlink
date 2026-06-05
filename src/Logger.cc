/**
 * @file Logger.cc
 * @brief Logger 类的实现文件
 */

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/async.h>
#include <filesystem>
#include "Logger.h"

/// 静态成员变量初始化
std::shared_ptr<spdlog::logger> Logger::logger_ = nullptr;

/**
 * @brief 初始化日志系统
 * 
 * 创建控制台 sink 和滚动文件 sink，并根据配置创建同步或异步日志器。
 * 如果目录不存在，会自动创建。
 * 
 * @param log_file 日志文件路径
 * @param level 控制台输出级别
 * @param async 是否启用异步模式
 */
void Logger::init(const std::string &log_file, spdlog::level::level_enum level, bool async)
{
    // 防止重复初始化
    if (logger_) {
        spdlog::warn("Logger has already been initialized, ignoring...");
        return;
    }

    // 自动创建日志目录
    auto log_path = std::filesystem::path(log_file);
    if (!log_path.parent_path().empty()) {
        std::filesystem::create_directories(log_path.parent_path());
    }

    // 创建控制台 sink（带颜色输出）
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_level(level);
    console_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");

    // 创建滚动文件 sink（10MB/文件，最多保留5个）
    auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
        log_file,
        10 * 1024 * 1024,  // 10MB
        5);                 // 最多5个文件
    file_sink->set_level(spdlog::level::trace);
    file_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%t] [%s:%#] %v");

    // 组合多个 sink
    std::vector<spdlog::sink_ptr> sinks = {console_sink, file_sink};

    if (async)
    {
        // 初始化异步线程池（仅初始化一次）
        static bool thread_pool_initialized = false;
        if (!thread_pool_initialized) {
            spdlog::init_thread_pool(8192, 1);
            thread_pool_initialized = true;
        }

        // 创建异步日志器
        logger_ = std::make_shared<spdlog::async_logger>(
            "TcpServer",
            sinks.begin(),
            sinks.end(),
            spdlog::thread_pool(),
            spdlog::async_overflow_policy::overrun_oldest);
    }
    else
    {
        // 创建同步日志器
        logger_ = std::make_shared<spdlog::logger>(
            "TcpServer",
            sinks.begin(),
            sinks.end());
    }

    // 设置全局日志级别为 trace（最详细）
    logger_->set_level(spdlog::level::trace);
    // critical 级别日志立即刷新
    logger_->flush_on(spdlog::level::critical);

    // 设置为默认日志器
    spdlog::set_default_logger(logger_);
}

/**
 * @brief 获取日志器实例
 * 
 * 如果日志器未初始化，创建一个默认的控制台日志器作为兜底，
 * 确保程序在未调用 init() 的情况下也能正常输出日志。
 * 
 * @return 日志器智能指针引用
 */
std::shared_ptr<spdlog::logger> &Logger::getLogger()
{
    if (!logger_) {
        logger_ = spdlog::stdout_color_mt("TcpServer");
    }
    return logger_;
}

/**
 * @brief 关闭日志系统
 * 
 * 刷新所有缓冲区，释放日志器资源。
 */
void Logger::shutdown()
{
    if (logger_) {
        logger_->flush();
        logger_.reset();
        spdlog::drop_all();
    }
}