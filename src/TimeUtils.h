#pragma once

#include <chrono>

/// 时间工具命名空间，提供时间戳相关的便捷操作
namespace TimeUtils
{
    /// 时间戳类型，基于 std::chrono::steady_clock
    /// steady_clock 是单调时钟，适用于测量时间间隔
    using Timestamp = std::chrono::steady_clock::time_point;

    /// 获取当前时间戳
    /// @return 当前时刻的时间戳
    inline Timestamp now()
    {
        return std::chrono::steady_clock::now();
    }

    /// 计算两个时间戳之间的毫秒差值
    /// @param a 后一个时间戳
    /// @param b 前一个时间戳
    /// @return a - b 的毫秒差值
    inline int64_t TimeDiffMs(Timestamp a, Timestamp b)
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(a - b).count();
    }
}