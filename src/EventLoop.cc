/**
 * @file EventLoop.cc
 * @brief EventLoop类实现：Reactor模式事件循环核心
 *
 * 实现了事件循环的三个核心阶段：
 * 1. Poll阶段：等待IO事件就绪
 * 2. Dispatch阶段：分发处理就绪事件
 * 3. Callback阶段：执行异步回调任务
 */

#include <iostream>
#include <cstring>
#include <sys/eventfd.h>
#include <unistd.h>
#include <cassert>
#include "Channel.h"
#include "EventLoop.h"
#include "Poller.h"
#include "TimerQueue.h"

/**
 * @brief 线程局部变量：存储当前线程的EventLoop
 *
 * 实现"One Loop Per Thread"原则，每个线程最多一个EventLoop
 */
thread_local EventLoop *EventLoop::t_loopInThisThread = nullptr;

/**
 * @brief EventLoop构造函数
 *
 * 初始化步骤：
 * 1. 设置初始状态标志
 * 2. 绑定到当前线程
 * 3. 创建Poller实例
 * 4. 创建eventfd用于线程唤醒
 * 5. 注册到线程局部变量
 */
EventLoop::EventLoop() : looping_(false), quit_(false), callingPendingFunctors_(false),
                         threadId_(std::this_thread::get_id()), poller_(Poller::newDefaultPoller(this)),
                         wakeupFd_(eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)),
                         wakeupChannel_(std::make_unique<Channel>(this, wakeupFd_)),
                         timerQueue_(std::make_unique<TimerQueue>(this))
{
    // One Loop Per Thread校验
    if (t_loopInThisThread)
    {
        std::cerr << "Another EventLoop exists in this thread" << strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }
    else
    {
        t_loopInThisThread = this;
    }

    // 设置唤醒通道的回调
    wakeupChannel_->setReadCallback(std::bind(&EventLoop::handleWakeup, this));
    wakeupChannel_->enableReading();
}

/**
 * @brief EventLoop析构函数
 *
 * 清理资源：禁用唤醒通道、关闭eventfd、清空线程局部变量
 */
EventLoop::~EventLoop()
{
    wakeupChannel_->disableAll();
    close(wakeupFd_);
    t_loopInThisThread = nullptr;
}

/**
 * @brief 启动事件循环
 *
 * 三阶段循环：Poll -> Dispatch -> Callback
 */
void EventLoop::loop()
{
    assert(!looping_);
    assertInLoopThread();
    looping_ = true;
    quit_ = false;

    while (!quit_)
    {
        activeChannels_.clear();
        // 阶段1：等待事件就绪（超时10ms）
        poller_->poll(10, &activeChannels_);
        // 阶段2：分发处理就绪事件
        for (Channel *channel : activeChannels_)
        {
            channel->handleEvent();
        }
        // 阶段3：执行pending队列中的异步回调
        doPendingFunctors();
    }

    looping_ = false;
}

/**
 * @brief 退出事件循环
 *
 * 设置quit标志，如果不在Loop线程需唤醒
 */
void EventLoop::quit()
{
    quit_ = true;
    if (!isInLoopThread())
    {
        wakeup();
    }
}

/**
 * @brief 更新Channel事件监听
 *
 * @param channel 目标Channel
 */
void EventLoop::updateChannel(Channel *channel)
{
    assert(channel->ownerLoop() == this);
    assertInLoopThread();
    poller_->updateChannel(channel);
}

/**
 * @brief 移除Channel
 *
 * @param channel 目标Channel
 */
void EventLoop::removeChannel(Channel *channel)
{
    assert(channel->ownerLoop() == this);
    assertInLoopThread();
    poller_->removeChannel(channel);
}

/**
 * @brief 判断当前线程是否是Loop线程
 *
 * @return true表示在Loop线程
 */
bool EventLoop::isInLoopThread() const
{
    return threadId_ == std::this_thread::get_id();
}

/**
 * @brief 断言当前线程是Loop线程
 *
 * 不在Loop线程则打印错误并退出
 */
void EventLoop::assertInLoopThread()
{
    if (!isInLoopThread())
    {
        std::cerr << "Eventloop: not in loop thread" << strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }
}

/**
 * @brief 在Loop线程执行回调
 *
 * 当前线程是Loop线程则直接执行，否则放入队列
 */
void EventLoop::runInLoop(Functor cb)
{
    if (isInLoopThread())
    {
        cb();
    }
    else
    {
        queueInLoop(std::move(cb));
    }
}

/**
 * @brief 将回调放入队列异步执行
 *
 * 添加到pending队列，必要时唤醒Loop线程
 */
void EventLoop::queueInLoop(Functor cb)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingFunctors_.push_back(std::move(cb));
    }
    if (!isInLoopThread() || callingPendingFunctors_)
    {
        wakeup();
    }
}

/**
 * @brief 唤醒Loop线程
 *
 * 向eventfd写入数据触发读事件
 */
void EventLoop::wakeup()
{
    uint64_t one = 1;
    ssize_t n = write(wakeupFd_, &one, sizeof(one));
    if (n != sizeof(one))
    {
        perror("wakeup write failed");
    }
}

/**
 * @brief 获取当前线程的EventLoop
 *
 * @return 当前线程的EventLoop指针
 */
EventLoop *EventLoop::getEventLoopOfCurrentThread()
{
    return t_loopInThisThread;
}

/**
 * @brief 处理唤醒事件
 *
 * 读取eventfd数据，清除唤醒信号
 */
void EventLoop::handleWakeup()
{
    uint64_t one = 0;
    ssize_t n = read(wakeupFd_, &one, sizeof(one));
    if (n != sizeof(one))
    {
        perror("wakeup read failed");
    }
}

/**
 * @brief 执行pending队列中的回调
 *
 * 使用swap优化减少锁持有时间
 */
void EventLoop::doPendingFunctors()
{
    std::vector<Functor> functors;
    callingPendingFunctors_ = true;

    { // 临界区：用swap减少锁持有时间
        std::lock_guard<std::mutex> lock(mutex_);
        functors.swap(pendingFunctors_);
    }

    for (const Functor &functor : functors)
    {
        functor();
    }

    callingPendingFunctors_ = false;
}

/**
 * @brief 在指定时间点执行定时器回调
 *
 * 创建一个一次性定时器，在指定时间点触发回调
 *
 * @param when 执行时间戳
 * @param cb 定时器回调函数
 */
uint64_t EventLoop::runAt(TimeUtils::Timestamp when, TimerCallback cb)
{
    assertInLoopThread();
    return (timerQueue_->addTimer(std::make_shared<Timer>(std::move(cb), when, 0.0)));
}

/**
 * @brief 在指定延迟后执行定时器回调（单次）
 *
 * 创建一个一次性定时器，延迟指定毫秒数后触发
 *
 * @param delayMs 延迟时间（毫秒）
 * @param cb 定时器回调函数
 */
uint64_t EventLoop::runAfter(double delayMs, TimerCallback cb)
{
    assertInLoopThread();
    TimeUtils::Timestamp when = TimeUtils::now() +
                                std::chrono::milliseconds(static_cast<int64_t>(delayMs));
    return (runAt(when, std::move(cb)));
}

/**
 * @brief 以固定间隔重复执行定时器回调
 *
 * 创建一个周期性定时器，每隔指定毫秒数触发一次回调
 *
 * @param intervalMs 时间间隔（毫秒）
 * @param cb 定时器回调函数
 */
uint64_t EventLoop::runEvery(double intervalMs, TimerCallback cb)
{
    assertInLoopThread();
    TimeUtils::Timestamp when = TimeUtils::now() +
                                std::chrono::milliseconds(static_cast<int64_t>(intervalMs));
    return (timerQueue_->addTimer(std::make_shared<Timer>(std::move(cb), when, intervalMs)));
}

bool EventLoop::cancelTimerById(uint64_t id)
{
    assertInLoopThread();
    return (timerQueue_->removeTimerById(id));
}
