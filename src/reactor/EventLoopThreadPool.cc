#include <cassert>
#include "EventLoopThreadPool.h"
#include "EventLoop.h"
#include "EventLoopThread.h"

/**
 * @brief 构造函数
 *
 * 初始化线程池，将 baseLoop 设置为主线程的 EventLoop，
 * 其他成员变量初始化为默认值。
 *
 * @param baseLoop 主线程的 EventLoop，用于 Accept 新连接
 */
EventLoopThreadPool::EventLoopThreadPool(EventLoop *baseLoop)
    : baseLoop_(baseLoop), started_(false), numThreads_(0), next_(0)
{
}

EventLoopThreadPool::~EventLoopThreadPool() = default;

/**
 * @brief 设置线程池大小
 *
 * 设置工作线程的数量。此方法必须在 start() 之前调用。
 *
 * @param numThreads 工作线程数量，建议设置为 CPU 核心数
 */
void EventLoopThreadPool::setThreadNum(int numThreads)
{
    numThreads_ = numThreads;
}

/**
 * @brief 启动线程池
 *
 * 创建并启动 numThreads_ 个 EventLoopThread，每个线程内部创建一个 EventLoop，
 * 并将这些 EventLoop 的指针收集到 loops_ 向量中。
 * 开始后子线程就已经开始loop里epollwait了
 *
 * @note 必须在主线程调用，且只能调用一次
 */
void EventLoopThreadPool::start()
{
    assert(!started_);               // 确保线程池尚未启动
    baseLoop_->assertInLoopThread(); // 确保在主线程调用

    started_ = true;
    for (int i = 0; i < numThreads_; i++)
    {
        // 创建一个 EventLoopThread 对象
        auto thread = std::make_unique<EventLoopThread>();
        // 启动线程并获取其 EventLoop 指针
        loops_.push_back(thread->startLoop());
        // 将线程对象转移到 threads_ 容器中
        threads_.push_back(std::move(thread));
    }
}

/**
 * @brief 获取下一个可用的 EventLoop（Round-Robin 轮询）
 *
 * 使用 Round-Robin 算法从 loops_ 中选择下一个 EventLoop，
 * 实现简单的负载均衡。如果没有工作线程，返回 baseLoop_。
 *
 * @return 下一个可用的 EventLoop 指针
 * @note 必须在主线程调用
 */
EventLoop *EventLoopThreadPool::getNextLoop()
{
    baseLoop_->assertInLoopThread(); // 确保在主线程调用
    assert(started_);                // 确保线程池已启动

    EventLoop *loop = baseLoop_; // 默认返回主线程的 EventLoop

    if (!loops_.empty())
    {
        // Round-Robin 算法：按顺序选择下一个 EventLoop
        loop = loops_[next_];
        ++next_;
        // 到达末尾时重置索引，实现循环
        if (static_cast<size_t>(next_) >= loops_.size())
        {
            next_ = 0;
        }
    }
    return loop;
}

/**
 * @brief 获取所有工作线程的 EventLoop
 *
 * 返回所有工作线程的 EventLoop 指针列表。如果没有工作线程，
 * 返回只包含 baseLoop_ 的列表。
 *
 * @return 包含所有 EventLoop 指针的向量
 * @note 必须在主线程调用
 */
std::vector<EventLoop *> EventLoopThreadPool::getAllLoops()
{
    baseLoop_->assertInLoopThread(); // 确保在主线程调用
    assert(started_);                // 确保线程池已启动

    if (loops_.empty())
    {
        // 如果没有工作线程，返回只包含 baseLoop_ 的列表
        return {baseLoop_};
    }
    return loops_;
}