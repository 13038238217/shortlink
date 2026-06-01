#include <cassert>
#include "Timer.h"

/// 静态成员初始化：定时器全局序列号计数器，原子操作保证线程安全
std::atomic<int64_t> Timer::s_numCreated_{0};

/**
 * @brief Timer 构造函数实现
 * 
 * @param cb 定时任务回调函数，通过 std::move 转移所有权避免拷贝
 * @param when 首次到期时间戳（绝对时间）
 * @param intervalMs 重复执行间隔（毫秒），0 表示一次性任务
 */
Timer::Timer(TimerCallback cb, TimeUtils::Timestamp when, double intervalMs)
    : callback_(std::move(cb)),      // 移动语义获取回调函数
      expiration_(when),             // 设置首次到期时间
      intervalMs_(intervalMs),       // 设置重复间隔
      repeat_(intervalMs > 0.0),     // 间隔大于0则为重复任务
      sequence_(s_numCreated_++)     // 原子递增获取全局唯一序列号
{
}

/**
 * @brief 执行定时任务回调
 * 
 * 检查回调函数是否有效，若有效则执行用户注册的定时任务。
 * 此方法为 const，保证不会修改定时器状态，可安全地在多线程环境下调用。
 */
void Timer::run() const
{
    if (callback_)
        callback_();
}

/**
 * @brief 获取定时器到期时间
 * @return 返回定时器的到期时间戳（绝对时间）
 */
TimeUtils::Timestamp Timer::getExpiration() const
{
    return expiration_;
}

/**
 * @brief 判断定时器是否为重复任务
 * @return true 表示周期性重复执行，false 表示一次性执行
 */
bool Timer::getRepeat() const
{
    return repeat_;
}

/**
 * @brief 获取定时器序列号
 * 
 * 序列号是全局唯一的递增整数，用于在定时器队列中对相同到期时间的定时器进行排序。
 * @return 定时器的全局唯一序列号
 */
int64_t Timer::getSequence() const
{
    return sequence_;
}

/**
 * @brief 重启重复定时器
 * 
 * 将到期时间更新为当前时间加上重复间隔，使定时器在下一个周期继续生效。
 * 此方法仅对重复定时器有效（intervalMs_ > 0），否则断言失败。
 * 
 * @param now 当前时间戳，作为计算下一次到期时间的基准
 */
void Timer::restart(TimeUtils::Timestamp now)
{
    assert(repeat_);  // 断言：仅重复定时器可调用此方法
    expiration_ = now + std::chrono::milliseconds(static_cast<int64_t>(intervalMs_));
}