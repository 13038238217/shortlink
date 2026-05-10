#pragma once

#include <sys/epoll.h>
#include <vector>
#include <map>
#include <memory>

// 前置声明
class Channel;
class EventLoop;

/**
 * @brief Poller类：IO多路复用抽象基类
 *
 * Poller是Reactor模式中IO多路复用的抽象层，定义了统一的接口，
 * 具体实现由子类（如EPollPoller）提供。
 *
 * 核心职责：
 * 1. 管理Channel与文件描述符的映射关系
 * 2. 等待IO事件就绪
 * 3. 返回就绪的Channel列表
 *
 * 设计模式：策略模式，通过抽象接口屏蔽不同IO多路复用实现的差异
 */
class Poller
{
public:
    /// Channel列表类型，用于存储就绪的Channel
    using ChannelList = std::vector<Channel *>;

    /**
     * @brief 构造函数
     * @param loop 所属的EventLoop指针
     */
    Poller(EventLoop *loop);

    /// 析构函数（虚函数，支持多态删除）
    virtual ~Poller() = default;

    /**
     * @brief 核心接口：等待IO事件就绪
     *
     * 阻塞等待直到有事件就绪或超时，将就绪的Channel填充到activeChannels中
     *
     * @param timeoutMs 超时时间（毫秒），-1表示无限等待
     * @param activeChannels 输出参数，用于存储就绪的Channel
     */
    virtual void poll(int timeoutMs, ChannelList *activeChannels) = 0;

    /**
     * @brief 核心接口：更新Channel的事件监听
     *
     * 根据Channel的events_状态，添加/修改其在IO多路复用器中的监听
     *
     * @param channel 要更新的Channel指针
     */
    virtual void updateChannel(Channel *channel) = 0;

    /**
     * @brief 核心接口：移除Channel
     *
     * 停止监听该Channel的所有事件，并从内部映射中移除
     *
     * @param channel 要移除的Channel指针
     */
    virtual void removeChannel(Channel *channel) = 0;

    /**
     * @brief 判断Channel是否已注册到Poller中
     *
     * 通过检查fd是否存在于channels_映射中来判断
     *
     * @param channel 要检查的Channel指针
     * @return true表示已注册，false表示未注册
     */
    virtual bool hasChannel(Channel *channel) const;

    /**
     * @brief 工厂方法：创建默认的Poller实例
     *
     * 根据系统环境选择最优的IO多路复用实现，当前默认使用epoll
     *
     * @param loop 所属的EventLoop指针
     * @return Poller实例的智能指针
     */
    static std::unique_ptr<Poller> newDefaultPoller(EventLoop *loop);

protected:
    /// fd到Channel的映射类型
    using ChannelMap = std::map<int, Channel *>;

    ChannelMap channels_;  ///< 管理所有注册的Channel（fd -> Channel*）
    EventLoop *ownerLoop_; ///< 所属的EventLoop
};