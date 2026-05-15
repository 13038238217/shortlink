#include <cassert>

#include "EventLoopThread.h"
#include "EventLoop.h"

/**
 * @brief 构造函数：初始化成员变量
 * 
 * @param cb 线程初始化回调函数，在 EventLoop 创建后调用
 */
EventLoopThread::EventLoopThread(const ThreadInitCallback &cb)
    : loop_(nullptr), exiting_(false), thread_(), mutex_(), cond_(), initCallback_(cb)
{
}

/**
 * @brief 析构函数：停止线程并等待其退出
 * 
 * 设置退出标志，通知 EventLoop 退出事件循环，然后等待线程结束。
 */
EventLoopThread::~EventLoopThread()
{
    exiting_ = true;
    if (loop_ != nullptr)
    {
        loop_->quit();      // 通知 EventLoop 退出事件循环
        thread_.join();     // 等待线程完全退出
    }
}

/**
 * @brief 启动线程并返回 EventLoop 指针
 * 
 * 创建新线程执行 threadFunc()，然后阻塞等待直到 EventLoop 创建完成。
 * 
 * @return 返回新线程中创建的 EventLoop 对象指针
 */
EventLoop *EventLoopThread::startLoop()
{
    assert(!thread_.joinable());  // 确保线程尚未启动
    thread_ = std::thread(&EventLoopThread::threadFunc, this);  // 创建并启动线程

    EventLoop *loop = nullptr;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        // 等待 threadFunc 中创建好 EventLoop
        cond_.wait(lock, [this]
                   { return loop_ != nullptr; });
        loop = loop_;
    }
    return loop;
}

/**
 * @brief 线程主函数
 * 
 * 在新线程中创建 EventLoop 对象，调用初始化回调，通知主线程 EventLoop 已就绪，
 * 然后进入事件循环。循环退出后清理 loop_ 指针。
 */
void EventLoopThread::threadFunc()
{
    EventLoop loop;  // 在子线程的在栈上创建 EventLoop 对象

    // 如果设置了初始化回调，则调用它
    if (initCallback_)
        initCallback_(&loop);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        loop_ = &loop;           // 将 loop_ 指向栈上的 EventLoop
    }                           // 先释放锁，再通知，减少上下文切换
    cond_.notify_one();          // 通知主线程 EventLoop 已就绪

    loop.loop();  // 进入事件循环，直到收到 quit 信号

    // 事件循环退出后，重置 loop_ 指针
    std::lock_guard<std::mutex> lock(mutex_);
    loop_ = nullptr;
}