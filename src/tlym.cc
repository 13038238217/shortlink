#include <iostream>
#include <thread>
#include "EventLoop.h"
#include "EventLoopThreadPool.h"

// 全局指针保存主线程EventLoop（实际项目中应使用更安全的方式）
EventLoop* g_mainLoop = nullptr;

// 工作线程执行函数
void workerThreadFunction(int task_id) {
    std::cout << "[Worker] 线程ID: " << std::this_thread::get_id() 
              << " 开始处理任务 " << task_id << std::endl;
    
    // 模拟耗时计算
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    
    // 关键操作：通过主线程EventLoop提交UI更新任务
    g_mainLoop->runInLoop([task_id]() {
        // ✅ 此回调将在主线程EventLoop中执行
        std::cout << "[MainLoop] 收到任务结果: 任务" << task_id 
                  << " 完成! 执行线程ID: " << std::this_thread::get_id() 
                  << " (应与主线程一致)" << std::endl;
    });
    
    std::cout << "[Worker] 任务" << task_id << " 结果已提交至主线程" << std::endl;
}

int main() {
    EventLoop mainLoop;
    g_mainLoop = &mainLoop; // 保存主线程EventLoop指针
    
    std::cout << "[Main] 主线程ID: " << std::this_thread::get_id() << std::endl;
    
    // 创建3个工作线程
    std::vector<std::thread> workers;
    for (int i = 0; i < 3; ++i) {
        workers.emplace_back(workerThreadFunction, i);
    }
    
    // 启动事件循环（主线程阻塞在此）
    mainLoop.loop();
    
    // 清理工作线程
    for (auto& t : workers) {
        t.join();
    }
    
    return 0;
}