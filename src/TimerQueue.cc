#include <unistd.h>
#include <iostream>
#include <cstring>
#include <sys/timerfd.h>
#include "TimerQueue.h"
#include "EventLoop.h"
#include "Channel.h"

/// 构造函数：初始化定时器队列
/// 使用 Linux timerfd 机制实现高效的定时器管理
/// @param loop 所属的事件循环，定时器队列必须与一个 EventLoop 关联
TimerQueue::TimerQueue(EventLoop *loop)
    : loop_(loop),
      // CLOCK_MONOTONIC: 单调时钟，不受系统时间调整影响，适合定时
      // TFD_NONBLOCK: 非阻塞模式，避免读取时阻塞
      // TFD_CLOEXEC: 进程 exec 时自动关闭该 fd，防止泄漏
      timerfd_(timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC)),
      timerfdChannel_(std::make_unique<Channel>(loop, timerfd_))
{
    if (timerfd_ < 0)
    {
        std::cerr << "timerfd_create 失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    // 设置读回调，当 timerfd 可读时触发 handleRead
    timerfdChannel_->setReadCallback([this]()
                                     { handleRead(); });
    // 启用读事件监听
    timerfdChannel_->enableReading();
}

/// 析构函数：清理资源
/// 禁用 Channel 所有事件，关闭 timerfd 文件描述符
TimerQueue::~TimerQueue()
{
    // 禁用 Channel 上的所有事件监听
    timerfdChannel_->disableAll();
    // 关闭 timerfd，释放系统资源
    close(timerfd_);
}

/// 添加定时器到队列（线程安全）
/// 支持跨线程调用，通过 isInLoopThread 判断当前线程是否为事件循环线程
/// @param timer 待添加的定时器智能指针，所有权转移给 TimerQueue
uint64_t TimerQueue::addTimer(std::shared_ptr<Timer> timer)
{
    // 如果当前线程是事件循环线程，直接添加
    if (loop_->isInLoopThread())
    {
        addTimerInLoop(timer);
    }
    // 否则通过 runInLoop 将任务调度到事件循环线程执行
    else
    {
        // 使用 shared_ptr 拷贝，避免 unique_ptr 的移动问题
        loop_->runInLoop([this, timer]()
                         { addTimerInLoop(timer); });
    }

    return timer->getSequence();
}

// 根据定时器序列号删除指定定时器
bool TimerQueue::removeTimerById(uint64_t id)
{
    auto map_it = idMap_.find(id);
    if (map_it == idMap_.end())
    {
        return false;
    }

    timers_.erase(map_it->second);
    idMap_.erase(map_it);
    return true;
}

/// 在事件循环线程中添加定时器（非线程安全）
/// 必须在事件循环线程中调用，否则行为未定义
/// @param timer 待添加的定时器智能指针
void TimerQueue::addTimerInLoop(std::shared_ptr<Timer> timer)
{
    // 断言：确保在事件循环线程中调用
    loop_->assertInLoopThread();

    TimeUtils::Timestamp expiration = timer->getExpiration();
    // 在插入前检查队列是否为空
    bool isFirstTimer = timers_.empty();

    // 将定时器插入有序集合（按到期时间排序）
    timers_.insert(timer);
    idMap_[timer->getSequence()] = timer;
    // 判断新定时器是否比当前最早到期的定时器更早
    // 队列为空或新定时器到期时间更早时，需要更新 timerfd
    if (isFirstTimer || expiration < timers_.begin()->get()->getExpiration())
    {
        // 如果最早到期时间发生变化，更新 timerfd 的触发时间
        resetTimerfd(timerfd_, expiration);
    }
}

/// 处理 timerfd 可读事件
/// timerfd 可读表示至少有一个定时器到期，需要处理所有过期的定时器
void TimerQueue::handleRead()
{
    // 断言：确保在事件循环线程中调用
    loop_->assertInLoopThread();

    // 获取当前时间戳，作为判断定时器是否过期的基准
    TimeUtils::Timestamp nowTime = TimeUtils::now();

    // 读取 timerfd 中的值，表示有多少个定时器到期
    // timerfd 会累计到期次数，即使多次到期也只会触发一次可读事件
    uint64_t howmany{};
    ssize_t n = read(timerfd_, &howmany, sizeof(howmany));
    if (n != sizeof(howmany))
    {
        std::cerr << "timefd读取失败:" << std::strerror(errno) << std::endl;
    }

    // 获取所有已过期的定时器
    std::vector<std::shared_ptr<Timer>> expired = getExpired(nowTime);

    // 执行所有过期定时器的回调函数
    for (const auto &timer : expired)
    {
        timer->run();
    }

    // 重置定时器队列：处理重复定时器，更新下一个到期时间
    reset(expired, nowTime);
}

/// 获取所有已过期的定时器
/// 使用哨兵对象进行二分查找，高效定位所有到期时间 <= now 的定时器
/// @param now 当前时间戳，用于判断定时器是否过期
/// @return 已过期定时器的向量，所有权转移给调用者
std::vector<std::shared_ptr<Timer>> TimerQueue::getExpired(TimeUtils::Timestamp now)
{
    std::vector<std::shared_ptr<Timer>> expired;

    auto iter = timers_.begin();
    while (iter != timers_.end())
    {
        if ((*iter)->getExpiration() <= now)
        {
            expired.push_back(*iter);
            idMap_.erase((*iter)->getSequence());
            iter = timers_.erase(iter);
            continue;
        }
        break;
    }

    // 遍历所有到期时间 <= now 的定时器
    return expired;
}

/// 重置定时器队列
/// 处理过期的重复定时器，更新 timerfd 的下一个触发时间
/// @param expired 已过期的定时器列表（所有权仍属于调用者）
/// @param now 当前时间戳，用于计算重复定时器的下次到期时间
void TimerQueue::reset(const std::vector<std::shared_ptr<Timer>> &expired,
                       TimeUtils::Timestamp now)
{
    TimeUtils::Timestamp nextExpire;

    // 遍历所有过期定时器，处理重复定时器
    for (const auto &timer : expired)
    {
        // 如果定时器是重复的，重新计算下次到期时间并重新插入队列
        if (timer->getRepeat())
        {
            // restart 更新定时器的到期时间（now + interval）
            timer->restart(now);
            // 将定时器重新插入有序集合
            timers_.insert(timer);
        }
        // 非重复定时器会被自动销毁（shared_ptr 引用计数为 0）
    }

    // 如果队列不为空，更新 timerfd 的下次触发时间
    if (!timers_.empty())
    {
        // 获取最早到期的定时器时间
        nextExpire = timers_.begin()->get()->getExpiration();
        // 更新 timerfd
        resetTimerfd(timerfd_, nextExpire);
    }
}

/// 更新 timerfd 的到期时间
/// 设置 timerfd 在指定时间点触发，精度可达纳秒级
/// @param timerfd timerfd 文件描述符
/// @param expiration 下一个到期时间点
void TimerQueue::resetTimerfd(int timerfd, TimeUtils::Timestamp expiration)
{
    // itimerspec 结构体用于设置 timerfd 的到期时间
    // it_value: 首次到期时间
    // it_interval: 周期性触发间隔（此处设为 0，仅触发一次）
    struct itimerspec newValue{};

    // 计算从当前时间到到期时间的时间差
    auto duration = expiration - TimeUtils::now();

    // 将时间差分解为秒和纳秒两部分
    auto seconds = std::chrono::duration_cast<std::chrono::seconds>(duration);
    auto nanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(duration - seconds);

    // 设置到期时间
    newValue.it_value.tv_sec = seconds.count();
    newValue.it_value.tv_nsec = nanoseconds.count();

    // 更新 timerfd 的到期时间
    // flags=0: 使用相对时间（相对于调用时刻）
    // old_value=nullptr: 不需要获取旧的定时器设置
    if (timerfd_settime(timerfd, 0, &newValue, nullptr) < 0)
    {
        std::cerr << "timerfd_settime创建失败" << std::strerror(errno) << std::endl;
    }
}