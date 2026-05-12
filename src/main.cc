#include <iostream>
#include <chrono>

#include "EventLoop.h"
#include "EventLoopThreadPool.h"

/**
 * @brief 主函数入口
 * 
 * 创建主线程EventLoop，初始化线程池，并演示任务分发机制
 * @param argc 命令行参数数量
 * @param argv 命令行参数数组
 * @return 程序退出码
 */
int main(int argc, char const *argv[])
{
    // 创建主线程的事件循环对象
    EventLoop mainLoop;
    
    // 打印主线程ID和主EventLoop地址
    std::cout << "主线程id:" << std::this_thread::get_id() << std::endl;
    std::cout << "master loop address:" << &mainLoop << "\n"
              << std::endl;
    
    // 创建事件循环线程池，传入主EventLoop作为父循环
    EventLoopThreadPool pool(&mainLoop);
    
    // 设置线程池工作线程数量为3
    pool.setThreadNum(3);
    
    // 启动线程池，创建并运行所有工作线程
    pool.start();

    for (int i = 0; i < 10; i++)
    {
        EventLoop *nextLoop = pool.getNextLoop();
        nextLoop->runInLoop([i, nextLoop]
                            { std::cout << "任务" << i << "正在线程（id："
                                        << std::this_thread::get_id() << "）运行,loop 地址为："
                                        << nextLoop << std::endl;
                                    std::this_thread::sleep_for(std::chrono::seconds(1)); });
    }
    mainLoop.runInLoop([]()
                       { std::cout << "主线程运行的线程id："
                                   << std::this_thread::get_id() << std::endl; });
    std::this_thread::sleep_for(std::chrono::seconds(2));
    mainLoop.quit();
    return 0;
}