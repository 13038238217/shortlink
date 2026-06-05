#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/async.h>
#include <iostream>

int main(int argc, char const *argv[])
{
    // auto mylogger = spdlog::stdout_color_mt("my_logger");
    // // mylogger->set_level(spdlog::level::warn);
    // mylogger->set_level(spdlog::level::trace);
    // mylogger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [线程号：%t] [文件（%s）:行号（%#）] %v");

    // SPDLOG_LOGGER_INFO(mylogger, "我是{}，今年{}岁了，Hello,spdlog!", "张三", 20);

    // mylogger->info("我是{}，今年{}岁了，Hello,spdlog!", "张三", 20);

    // mylogger->debug("this debug log");

    // mylogger->warn("this warn log");

    // mylogger->error("this error log");

    // mylogger->trace("this trace log");

    // // spdlog::set_level(spdlog::level::trace);

    // auto level = mylogger->level();

    // if (level = spdlog::level::warn)
    // {
    //     std::cout << "yes" << std::endl;
    // }

    //
    //
    //
    //
    //
    //

    // auto console_sink=std::make_shared<spdlog::sinks::stdout_color_sink_mt>();

    // auto file_sink=std::make_shared<spdlog::sinks::basic_file_sink_mt>("src/spdlogfile.log");

    // auto file_sink_truncate=std::make_shared<spdlog::sinks::basic_file_sink_mt>("spdlogfiletruncate.txt",true);

    // auto rotating_sink=std::make_shared<spdlog::sinks::rotating_file_sink_mt>("spdlogfile.log",10*1024,10);

    // auto mylog=std::make_shared<spdlog::logger>("myLog",rotating_sink);

    // while (true)
    // {
    //     mylog->info("我是{}，今年{}岁了，Hello,spdlog!,我是你爸爸真伟大哈哈哈哈哈哈哈哈哈哈哈哈哈哈哈哈哈哈哈", "张三", 20);
    // }

    // mylog->info("我是{}，今年{}岁了，Hello,spdlog!", "张三", 20);

    //
    //
    //
    //
    //
    //
    //

    // auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    // console_sink->set_level(spdlog::level::info);
    // console_sink->set_pattern("[%^%l%$] %v");

    // auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>("log/spdlogfile.log", 10 * 1024 * 1024, 10);
    // file_sink->set_level(spdlog::level::trace);
    // file_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%t] [%s:%#] %v");

    // std::vector<spdlog::sink_ptr> sinks;
    // sinks.push_back(console_sink);
    // sinks.push_back(file_sink);

    // auto myLog = std::make_shared<spdlog::logger>("myLogtest", sinks.begin(), sinks.end());

    // myLog->set_level(spdlog::level::trace);

    // // myLog->info("this info test");
    // // myLog->trace("this trace test");

    // SPDLOG_LOGGER_INFO(myLog,"this info test");
    // SPDLOG_LOGGER_TRACE(myLog,"this trace test");
    // spdlog::shutdown();

    //
    //
    //
    //
    //
    //
    //
    //
    //

    spdlog::init_thread_pool(8192, 1);

    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>("log/testlog.log", 5 * 1024 * 1024, 5);

    auto async_logger = std::make_shared<spdlog::async_logger>("my_async_logger",
                                                               spdlog::sinks_init_list({console_sink, file_sink}),
                                                               spdlog::thread_pool(),
                                                               spdlog::async_overflow_policy::overrun_oldest);

    async_logger->info("test");
    async_logger->warn("warn test");

    return 0;
}