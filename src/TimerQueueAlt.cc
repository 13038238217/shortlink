#include <unistd.h>
#include <iostream>
#include <cstring>
#include <sys/timerfd.h>
#include <sys/eventfd.h>
#include "TimerQueueAlt.h"
#include "EventLoop.h"
#include "Channel.h"

TimerQueueAlt::TimerQueueAlt(EventLoop *loop)
    : loop_(loop),
      timerfd_(timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC)),
      timerfdChannel_(std::make_unique<Channel>(loop, timerfd_)),
      // 创建用于唤醒的eventfd
      wakeupFd_(eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)),
      wakeupChannel_(std::make_unique<Channel>(loop, wakeupFd_))
{
    if (timerfd_ < 0)
    {
        std::cerr << "timerfd_create 失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    if (wakeupFd_ < 0)
    {
        std::cerr << "eventfd_create 失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    // 设置 timerfd 读回调
    timerfdChannel_->setReadCallback([this]() { handleRead(); });
    timerfdChannel_->enableReading();

    // 设置 wakeupfd 读回调，用于处理跨线程添加的定时器
    wakeupChannel_->setReadCallback([this]() { handlePendingTimers(); });
    wakeupChannel_->enableReading();
}

TimerQueueAlt::~TimerQueueAlt()
{
    timerfdChannel_->disableAll();
    close(timerfd_);
    
    wakeupChannel_->disableAll();
    close(wakeupFd_);
}

/// 添加定时器到队列（线程安全）
/// 核心技巧：不直接在lambda中捕获unique_ptr，而是通过临时队列传递
void TimerQueueAlt::addTimer(std::unique_ptr<Timer> timer)
{
    if (loop_->isInLoopThread())
    {
        // 在EventLoop线程，直接处理
        TimeUtils::Timestamp expiration = timer->getExpiration();
        timers_.insert(std::move(timer));
        
        if (timers_.empty() || expiration < timers_.begin()->get()->getExpiration())
        {
            resetTimerfd(timerfd_, expiration);
        }
    }
    else
    {
        // 跨线程调用：
        // 1. 将timer放入线程安全的临时队列
        // 2. 通过eventfd唤醒EventLoop线程
        // 3. EventLoop线程在handlePendingTimers中处理队列
        
        {
            std::lock_guard<std::mutex> lock(pendingMutex_);
            pendingTimers_.push(std::move(timer));  // 移动语义，不拷贝
        }
        
        // 唤醒EventLoop线程处理pending队列
        uint64_t one = 1;
        write(wakeupFd_, &one, sizeof(one));
    }
}

/// 在EventLoop线程中处理待添加的定时器
void TimerQueueAlt::handlePendingTimers()
{
    loop_->assertInLoopThread();
    
    // 读取eventfd数据，清除唤醒信号
    uint64_t one = 0;
    read(wakeupFd_, &one, sizeof(one));
    
    // 批量处理pending队列中的所有定时器
    std::queue<std::unique_ptr<Timer>> pending;
    
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        // 交换队列，减少锁持有时间
        pending.swap(pendingTimers_);
    }
    
    // 处理所有待添加的定时器
    while (!pending.empty())
    {
        auto timer = std::move(pending.front());
        pending.pop();
        
        TimeUtils::Timestamp expiration = timer->getExpiration();
        timers_.insert(std::move(timer));
        
        if (expiration < timers_.begin()->get()->getExpiration())
        {
            resetTimerfd(timerfd_, expiration);
        }
    }
}

void TimerQueueAlt::handleRead()
{
    loop_->assertInLoopThread();
    
    TimeUtils::Timestamp nowTime = TimeUtils::now();
    
    uint64_t howmany{};
    ssize_t n = read(timerfd_, &howmany, sizeof(howmany));
    if (n != sizeof(howmany))
    {
        std::cerr << "timefd读取失败:" << std::strerror(errno) << std::endl;
    }
    
    std::vector<std::unique_ptr<Timer>> expired = getExpired(nowTime);
    
    for (const auto &timer : expired)
    {
        timer->run();
    }
    
    reset(expired, nowTime);
}

std::vector<std::unique_ptr<Timer>> TimerQueueAlt::getExpired(TimeUtils::Timestamp now)
{
    std::vector<std::unique_ptr<Timer>> expired;
    
    auto iter = timers_.begin();
    while (iter != timers_.end())
    {
        if ((*iter)->getExpiration() <= now)
        {
            expired.push_back(std::move(const_cast<std::unique_ptr<Timer> &>(*iter)));
            iter = timers_.erase(iter);
            continue;
        }
        break;
    }
    
    return expired;
}

void TimerQueueAlt::reset(const std::vector<std::unique_ptr<Timer>> &expired,
                          TimeUtils::Timestamp now)
{
    TimeUtils::Timestamp nextExpire;
    
    for (const auto &timer : expired)
    {
        if (timer->getRepeat())
        {
            timer->restart(now);
            timers_.insert(std::move(const_cast<std::unique_ptr<Timer> &>(timer)));
        }
    }
    
    if (!timers_.empty())
    {
        nextExpire = timers_.begin()->get()->getExpiration();
        resetTimerfd(timerfd_, nextExpire);
    }
}

void TimerQueueAlt::resetTimerfd(int timerfd, TimeUtils::Timestamp expiration)
{
    struct itimerspec newValue{};
    auto duration = expiration - TimeUtils::now();
    
    auto seconds = std::chrono::duration_cast<std::chrono::seconds>(duration);
    auto nanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(duration - seconds);
    
    newValue.it_value.tv_sec = seconds.count();
    newValue.it_value.tv_nsec = nanoseconds.count();
    
    if (timerfd_settime(timerfd, 0, &newValue, nullptr) < 0)
    {
        std::cerr << "timerfd_settime失败:" << std::strerror(errno) << std::endl;
    }
}