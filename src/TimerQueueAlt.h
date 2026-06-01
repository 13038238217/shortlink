#pragma once
#include <memory>
#include <set>
#include <vector>
#include <mutex>
#include <queue>
#include "Timer.h"
#include "TimeUtils.h"

class EventLoop;
class Channel;

/// TimerQueueAlt 类：使用临时队列方式的定时器队列管理
/// 这种实现避免在 lambda 中捕获 unique_ptr，通过临时队列传递定时器
class TimerQueueAlt
{
public:
    explicit TimerQueueAlt(EventLoop *loop);
    ~TimerQueueAlt();

    /// 添加定时器到队列（线程安全）
    void addTimer(std::unique_ptr<Timer> timer);

private:
    /// 在事件循环线程中处理待添加的定时器
    void handlePendingTimers();

    /// 处理 timerfd 可读事件
    void handleRead();

    /// 获取所有已过期的定时器
    std::vector<std::unique_ptr<Timer>> getExpired(TimeUtils::Timestamp now);

    /// 重置定时器队列
    void reset(const std::vector<std::unique_ptr<Timer>> &expired, TimeUtils::Timestamp now);

    /// 更新 timerfd 的到期时间
    void resetTimerfd(int timerfd, TimeUtils::Timestamp expiration);

    /// 定时器比较器
    struct TimerComparator
    {
        bool operator()(const std::unique_ptr<Timer> &a, const std::unique_ptr<Timer> &b) const
        {
            if (a->getExpiration() != b->getExpiration())
            {
                return a->getExpiration() < b->getExpiration();
            }
            return a->getSequence() < b->getSequence();
        }
    };

    using TimerSet = std::set<std::unique_ptr<Timer>, TimerComparator>;

    EventLoop *loop_;
    int timerfd_;
    std::unique_ptr<Channel> timerfdChannel_;
    TimerSet timers_;

    // 跨线程传递定时器的临时队列（线程安全）
    std::mutex pendingMutex_;
    std::queue<std::unique_ptr<Timer>> pendingTimers_;
    
    // 用于唤醒EventLoop处理pending定时器的eventfd
    int wakeupFd_;
    std::unique_ptr<Channel> wakeupChannel_;
};