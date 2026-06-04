#pragma once
#include <memory>
#include <set>
#include <vector>
#include <unordered_map>
#include "Timer.h"
#include "TimeUtils.h"

class EventLoop;
class Channel;

/// TimerQueue 类：基于 timerfd 的定时器队列管理
/// 负责管理多个定时器，按过期时间排序，使用 timerfd 实现高效的定时器触发
class TimerQueue
{
public:
    /// 构造函数
    /// @param loop 所属的事件循环
    explicit TimerQueue(EventLoop *loop);

    /// 析构函数
    ~TimerQueue();

    /// 添加定时器到队列（线程安全）
    /// @param timer 待添加的定时器智能指针
    uint64_t addTimer(std::shared_ptr<Timer> timer);

    bool removeTimerById(uint64_t);

private:
    /// 在事件循环线程中添加定时器（非线程安全，需在 loop 线程调用）
    /// @param timer 待添加的定时器智能指针
    void addTimerInLoop(std::shared_ptr<Timer> timer);

    /// 处理 timerfd 可读事件，触发过期定时器
    void handleRead();

    /// 获取所有已过期的定时器
    /// @param now 当前时间戳
    /// @return 过期定时器的向量
    std::vector<std::shared_ptr<Timer>> getExpired(TimeUtils::Timestamp now);

    /// 重置定时器队列，处理重复定时器并更新 timerfd
    /// @param expired 已过期的定时器列表
    /// @param now 当前时间戳
    void reset(const std::vector<std::shared_ptr<Timer>> &expired, TimeUtils::Timestamp now);

    /// 更新 timerfd 的到期时间
    /// @param timerfd timerfd 文件描述符
    /// @param expiration 下一个到期时间
    void resetTimerfd(int timerfd, TimeUtils::Timestamp expiration);

    /// 定时器比较器：先按过期时间排序，时间相同时按序列号排序
    struct TimerComparator
    {
        bool operator()(const std::shared_ptr<Timer> &a, const std::shared_ptr<Timer> &b) const
        {
            if (a->getExpiration() != b->getExpiration())
            {
                return a->getExpiration() < b->getExpiration();
            }
            return a->getSequence() < b->getSequence();
        }
    };

    /// 定时器集合类型，使用自定义比较器保持有序
    using TimerSet = std::set<std::shared_ptr<Timer>, TimerComparator>;
    using IdTimerMap = std::unordered_map<uint64_t, std::shared_ptr<Timer>>;

    EventLoop *loop_;                         ///< 所属的事件循环
    int timerfd_;                             ///< timerfd 文件描述符
    std::unique_ptr<Channel> timerfdChannel_; ///< timerfd 对应的 Channel
    TimerSet timers_;                         ///< 定时器集合，按过期时间有序排列
    IdTimerMap idMap_;
};