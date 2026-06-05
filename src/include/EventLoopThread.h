#pragma once

#include <functional>
#include <thread>
#include <mutex>
#include <condition_variable>

// 前向声明 EventLoop 类
class EventLoop;

/**
 * @brief EventLoopThread 类用于在独立线程中运行 EventLoop
 *
 * 该类封装了一个线程，在线程中创建并运行一个 EventLoop 对象。
 * 提供了线程安全的方式来获取 EventLoop 对象指针。
 */
class EventLoopThread
{
public:
    /**
     * @brief 线程初始化回调函数类型
     *
     * 在 EventLoop 创建完成后、进入事件循环之前调用此回调。
     * 可用于在线程中进行一些初始化工作。
     */
    using ThreadInitCallback = std::function<void(EventLoop *)>;

    /**
     * @brief 构造函数
     *
     * @param cb 线程初始化回调函数，默认为空
     */
    EventLoopThread(const ThreadInitCallback &cb = ThreadInitCallback());

    /**
     * @brief 析构函数
     *
     * 会停止线程并等待其退出。
     */
    ~EventLoopThread();

    /**
     * @brief 启动线程并返回 EventLoop 指针
     *
     * 此函数会创建一个新线程，在新线程中创建 EventLoop 对象并运行事件循环。
     * 该函数会阻塞直到 EventLoop 创建完成。
     *
     * @return 返回新线程中创建的 EventLoop 对象指针
     */
    EventLoop *startLoop();

private:
    /**
     * @brief 线程主函数
     *
     * 在新线程中执行，创建 EventLoop 对象，调用初始化回调，然后进入事件循环。
     */
    void threadFunc();

    EventLoop *loop_;                 ///< 线程中运行的 EventLoop 对象指针
    bool exiting_;                    ///< 线程退出标志
    std::thread thread_;              ///< 封装的线程对象
    std::mutex mutex_;                ///< 保护 loop_ 的互斥锁
    std::condition_variable cond_;    ///< 用于等待 EventLoop 创建完成的条件变量
    ThreadInitCallback initCallback_; ///< 线程初始化回调函数
};