/**
 * @file main.cc
 * @brief Echo服务器主入口文件
 *
 * 演示主从Reactor多线程模型的Echo服务器启动流程：
 * 1. 创建主事件循环（mainLoop）
 * 2. 创建EchoServer实例，绑定到mainLoop
 * 3. 启动服务器（启动线程池、开始监听）
 * 4. 进入主事件循环，等待事件触发
 */
#include <iostream>
#include "EventLoop.h"
#include "EchoServer.h"

/**
 * @brief 主函数，程序入口
 * @param argc 命令行参数数量
 * @param argv 命令行参数数组
 * @return 程序退出码
 */
int main(int argc, char const *argv[])
{
    // 创建主事件循环（主Reactor）
    EventLoop mainLoop;
    mainLoop.runEvery(100000, []()
                      { auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
                        std::cout<<"[定时任务] 服务器运行中，当前时间："<<ctime(&now)<<std::endl; });

    // 创建EchoServer实例：绑定到mainLoop，监听8888端口，启动3个Sub Reactor线程
    EchoServer server(&mainLoop, 8888, 3);

    // 启动服务器：启动线程池、开始监听新连接
    server.start();

    // 进入主事件循环，阻塞等待事件
    mainLoop.loop();

    return 0;
}