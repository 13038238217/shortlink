// #include "TimeUtils.h"

// namespace TimeUtils
// {
//     /// 获取当前时间戳
//     /// @return 当前时刻基于 steady_clock 的时间戳
//     inline Timestamp now()
//     {
//         return std::chrono::steady_clock::now();
//     }

//     /// 计算两个时间戳之间的毫秒差值
//     /// @param a 后一个时间戳
//     /// @param b 前一个时间戳
//     /// @return a - b 的毫秒差值（int64_t）
//     inline int64_t TimeDiffMs(Timestamp a, Timestamp b)
//     {
//         return std::chrono::duration_cast<std::chrono::milliseconds>(a - b).count();
//     }
// }