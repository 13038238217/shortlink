#include <iostream>
#include <chrono>
#include "EventLoop.h"
#include "InetAddress.h"
#include "EchoServer.h"

/// @brief 主函数，启动工业级主从Reactor多线程Echo服务器
/// @param argc 命令行参数数量
/// @param argv 命令行参数数组
/// @return 程序退出码
int main(int argc, char const *argv[])
{
    /// 创建主事件循环（主Reactor）
    EventLoop mainLoop;

    /// 设置定时任务：每隔1秒输出服务器运行状态和当前时间
    mainLoop.runEvery(1000, []()
                      { auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
                        std::cout<<"[定时任务] 服务器运行中，当前时间："<<ctime(&now); });

    /// 创建监听地址，监听8888端口
    InetAddress listenAddr(8888);

    /// 创建EchoServer实例，使用3个Sub Reactor线程
    EchoServer server(&mainLoop, listenAddr, 3);

    /// 启动Echo服务器
    server.start();

    /// 输出服务器启动信息
    std::cout << "=== 最终版工业级主从Reactor多线程Echo服务启动 ===" << std::endl;
    std::cout << "监听端口: 8888" << std::endl;
    std::cout << "主Reactor线程ID: " << std::this_thread::get_id() << std::endl;
    std::cout << "Sub Reactor数量: 3" << std::endl;
    std::cout << "心跳超时时间: 30秒" << std::endl;
    std::cout << "================================================" << std::endl
              << std::endl;

    /// 启动主事件循环，阻塞等待事件
    mainLoop.loop();
    return 0;
}