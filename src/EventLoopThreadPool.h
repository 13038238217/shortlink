#pragma once

#include <memory>
#include <vector>

class EventLoop;
class EventLoopThread;

/**
 * @class EventLoopThreadPool
 * @brief EventLoop 线程池管理器
 *
 * 负责管理一组 EventLoop 线程，实现 Reactor 模式中的多线程模型。
 * 采用 Round-Robin 算法分配连接到不同的 EventLoop，实现负载均衡。
 */
class EventLoopThreadPool
{
public:
    /**
     * @brief 构造函数
     * @param baseLoop 主线程的 EventLoop，用于 Accept 新连接
     */
    EventLoopThreadPool(EventLoop *baseLoop);

    /**
     * @brief 析构函数（默认实现）
     *
     * 智能指针成员 threads_ 会自动释放资源
     */
    ~EventLoopThreadPool();

    /**
     * @brief 设置线程池大小
     * @param numThreads 工作线程数量，建议设置为 CPU 核心数
     */
    void setThreadNum(int numThreads);

    /**
     * @brief 启动线程池
     *
     * 创建 numThreads 个 EventLoopThread，并启动它们的事件循环
     */
    void start();

    /**
     * @brief 获取下一个可用的 EventLoop（Round-Robin 轮询）
     * @return 下一个 EventLoop 的指针
     */
    EventLoop *getNextLoop();

    /**
     * @brief 获取所有工作线程的 EventLoop
     * @return 包含所有 EventLoop 指针的向量
     */
    std::vector<EventLoop *> getAllLoops();

private:
    EventLoop *baseLoop_;                                   ///< 主线程的 EventLoop（Acceptor 所在）
    bool started_;                                          ///< 线程池是否已启动
    int numThreads_;                                        ///< 工作线程数量
    int next_;                                              ///< 轮询索引，用于 Round-Robin 分配
    std::vector<std::unique_ptr<EventLoopThread>> threads_; ///< 线程对象列表
    std::vector<EventLoop *> loops_;                        ///< 所有工作线程的 EventLoop 指针列表
};