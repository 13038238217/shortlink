#pragma once

#include <functional>
#include <thread>
#include <mutex>
#include <vector>
#include <memory>
#include "TimeUtils.h"

// 前置声明，解决循环依赖
class TimerQueue;
class Channel;
class Poller;

/**
 * @class EventLoop
 * @brief 事件循环核心类，实现Reactor模式的事件驱动机制
 *
 * EventLoop是Reactor框架的核心组件，负责：
 * 1. 运行事件循环，等待IO事件
 * 2. 分发处理就绪事件
 * 3. 执行异步回调任务
 *
 * 遵循"One Loop Per Thread"原则：每个线程最多拥有一个EventLoop实例。
 */
class EventLoop
{
public:
    /// 异步回调函数类型，用于跨线程任务调度
    using Functor = std::function<void()>;
    using TimerCallback = std::function<void()>;

    /**
     * @brief 构造函数
     *
     * 初始化步骤：
     * 1. 绑定到当前线程
     * 2. 创建Poller实例（默认使用epoll）
     * 3. 创建eventfd用于线程间唤醒
     *
     * @note 一个线程只能创建一个EventLoop实例
     */
    EventLoop();

    /**
     * @brief 析构函数
     *
     * 清理资源：禁用wakeupChannel、关闭wakeupFd
     */
    ~EventLoop();

    /**
     * @brief 启动事件循环（核心方法）
     *
     * 事件循环三阶段：
     * 1. Poll阶段：等待IO事件就绪
     * 2. Dispatch阶段：分发处理就绪事件
     * 3. Callback阶段：执行异步回调
     *
     * @note 必须在EventLoop所属线程调用
     */
    void loop();

    /**
     * @brief 退出事件循环
     *
     * 设置quit标志，如果调用者不在Loop线程，则唤醒Loop线程
     */
    void quit();

    /**
     * @brief 更新Channel的事件监听
     *
     * 将Channel的事件变更同步到Poller
     *
     * @param channel 要更新的Channel指针
     * @note 必须在EventLoop所属线程调用
     */
    void updateChannel(Channel *channel);

    /**
     * @brief 移除Channel
     *
     * 从Poller中移除Channel，停止监听其事件
     *
     * @param channel 要移除的Channel指针
     * @note 必须在EventLoop所属线程调用
     */
    void removeChannel(Channel *channel);

    /**
     * @brief 判断当前线程是否是EventLoop所属线程
     *
     * @return true表示在Loop线程，false表示不在
     */
    bool isInLoopThread() const;

    /**
     * @brief 断言当前线程是EventLoop所属线程
     *
     * 如果不在Loop线程，打印错误并退出程序
     */
    void assertInLoopThread();

    /**
     * @brief 在EventLoop线程执行回调
     *
     * 如果当前在Loop线程，立即执行；否则放入队列并唤醒Loop线程
     *
     * @param cb 要执行的回调函数
     */
    void runInLoop(Functor cb);

    /**
     * @brief 将回调放入队列，异步执行
     *
     * 无论当前是否在Loop线程，都将回调加入pending队列
     * 如果不在Loop线程或正在执行pending回调，会唤醒Loop线程
     *
     * @param cb 要异步执行的回调函数
     */
    void queueInLoop(Functor cb);

    /**
     * @brief 唤醒EventLoop线程
     *
     * 通过向eventfd写入数据，触发读事件，唤醒阻塞在poll的Loop线程
     */
    void wakeup();

    /**
     * @brief 获取当前线程的EventLoop实例
     *
     * 通过线程局部变量实现"One Loop Per Thread"
     *
     * @return 当前线程的EventLoop指针，不存在则返回nullptr
     */
    static EventLoop *getEventLoopOfCurrentThread();

    /**
     * @brief 在指定时间点执行定时器回调
     *
     * @param timestamp 执行时间戳
     * @param cb 定时器回调函数
     */
    uint64_t runAt(TimeUtils::Timestamp, TimerCallback);

    /**
     * @brief 在指定延迟后执行定时器回调（单次）
     *
     * @param delay 延迟时间（秒）
     * @param cb 定时器回调函数
     */
    uint64_t runAfter(double, TimerCallback);

    /**
     * @brief 以固定间隔重复执行定时器回调
     *
     * @param interval 时间间隔（秒）
     * @param cb 定时器回调函数
     */
    uint64_t runEvery(double, TimerCallback);

    bool cancelTimerById(uint64_t);

private:
    /**
     * @brief 处理wakeup事件
     *
     * 读取eventfd中的数据，清除唤醒信号
     */
    void handleWakeup();

    /**
     * @brief 执行pending队列中的回调
     *
     * 使用swap减少锁的持有时间，提高并发性能
     */
    void doPendingFunctors();

    /// 线程局部变量，存储当前线程的EventLoop实例（实现One Loop Per Thread）
    static thread_local EventLoop *t_loopInThisThread;

    /// Channel列表类型定义
    using ChannelList = std::vector<Channel *>;

    bool looping_;                           ///< 循环是否正在运行
    bool quit_;                              ///< 是否退出循环
    bool callingPendingFunctors_;            ///< 是否正在执行pending回调
    const std::thread::id threadId_;         ///< 绑定的线程ID
    std::unique_ptr<Poller> poller_;         ///< IO多路复用器（默认epoll）
    int wakeupFd_;                           ///< 唤醒用的eventfd
    std::unique_ptr<Channel> wakeupChannel_; ///< 管理wakeupFd的Channel
    ChannelList activeChannels_;             ///< 本次循环就绪的Channel列表
    std::mutex mutex_;                       ///< 保护pendingFunctors_的线程安全
    std::vector<Functor> pendingFunctors_;   ///< 待执行的异步回调队列
    std::unique_ptr<TimerQueue> timerQueue_; ///< 定时器队列，管理定时任务
};