#pragma once

#include <atomic>
#include <functional>
#include "TimeUtils.h"

/**
 * @brief 定时器类，封装定时任务的执行逻辑
 *
 * Timer 类表示一个定时任务，支持一次性执行和周期性重复执行两种模式。
 * 定时器的到期时间使用单调时钟，避免系统时间调整带来的问题。
 */
class Timer
{
public:
    /// 定时器回调函数类型
    using TimerCallback = std::function<void()>;

    /**
     * @brief 构造定时器
     * @param cb 定时任务的回调函数
     * @param when 首次到期时间（绝对时间戳）
     * @param intervalMs 重复执行间隔（毫秒），0 表示一次性任务
     */
    Timer(TimerCallback, TimeUtils::Timestamp, double);

    /**
     * @brief 执行定时任务回调
     *
     * 调用存储的回调函数，执行用户注册的定时任务。
     * 此方法为 const，保证不会修改定时器状态。
     */
    void run() const;

    /**
     * @brief 获取定时器到期时间
     * @return 定时器的到期时间戳
     */
    TimeUtils::Timestamp getExpiration() const;

    /**
     * @brief 判断定时器是否为重复任务
     * @return true 表示周期性重复执行，false 表示一次性执行
     */
    bool getRepeat() const;

    /**
     * @brief 获取定时器序列号
     *
     * 序列号用于区分相同到期时间的定时器，保证排序的稳定性。
     * @return 定时器的全局唯一序列号
     */
    uint64_t getSequence() const;

    /**
     * @brief 重启重复定时器
     *
     * 重新计算下一次到期时间，将当前时间加上间隔时间作为新的到期时间。
     * 仅对重复定时器有效（intervalMs_ > 0）。
     * @param now 当前时间戳
     */
    void restart(TimeUtils::Timestamp);

private:
    TimerCallback callback_;          ///< 定时任务的回调函数
    TimeUtils::Timestamp expiration_; ///< 到期时间戳（绝对时间）
    double intervalMs_;               ///< 重复执行间隔（毫秒），0 表示一次性任务
    bool repeat_;                     ///< 是否为重复任务
    uint64_t sequence_;               ///< 全局唯一序列号，用于相同时间的定时器排序

    static std::atomic<u_int64_t> s_numCreated_; ///< 静态计数器，生成唯一序列号
};