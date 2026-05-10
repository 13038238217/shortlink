#pragma once

#include "Poller.h"

/**
 * @brief EPollPoller类：基于epoll的IO多路复用实现
 *
 * EPollPoller是Poller抽象基类的具体实现，使用Linux epoll机制实现高效的IO多路复用。
 *
 * epoll相比select/poll的优势：
 * 1. O(1)时间复杂度的事件就绪判断
 * 2. 支持水平触发(LT)和边缘触发(ET)模式
 * 3. 无需每次调用都重新传递fd集合
 *
 * 本实现使用水平触发模式，便于兼容更多场景。
 */
class EPollPoller : public Poller
{
public:
    /**
     * @brief 构造函数
     *
     * 创建epoll实例，初始化事件数组
     *
     * @param loop 所属的EventLoop指针
     * @exception 如果epoll_create1失败，会打印错误并退出
     */
    EPollPoller(EventLoop *loop);

    /**
     * @brief 析构函数
     *
     * 关闭epoll文件描述符
     */
    ~EPollPoller() override;

    /**
     * @brief 重写Poller接口：等待IO事件就绪
     *
     * 调用epoll_wait等待事件，将就绪事件填充到activeChannels
     * 事件数组满时自动扩容（2倍增长）
     *
     * @param timeoutMs 超时时间（毫秒）
     * @param activeChannels 输出参数，存储就绪的Channel
     */
    void poll(int timeoutMs, ChannelList *activeChannels) override;

    /**
     * @brief 重写Poller接口：更新Channel的事件监听
     *
     * 根据Channel的状态选择EPOLL_CTL_ADD/MOD/DEL操作
     *
     * @param channel 要更新的Channel指针
     */
    void updateChannel(Channel *channel) override;

    /**
     * @brief 重写Poller接口：移除Channel
     *
     * 从epoll中删除fd，并从channels_映射中移除
     *
     * @param channel 要移除的Channel指针
     */
    void removeChannel(Channel *channel) override;

private:
    /// epoll事件数组初始大小（动态扩容）
    static constexpr int kInitEventListSize = 16;

    /**
     * @brief 执行epoll_ctl操作
     *
     * 根据operation参数执行ADD/MOD/DEL操作，将Channel的事件注册到epoll
     *
     * @param operation EPOLL_CTL_ADD/EPOLL_CTL_MOD/EPOLL_CTL_DEL
     * @param channel 要操作的Channel指针
     */
    void update(int operation, Channel *channel);

    /**
     * @brief 填充就绪的Channel列表
     *
     * 遍历epoll_wait返回的就绪事件，将对应的Channel指针添加到activeChannels
     *
     * @param numEvents 就绪事件数量
     * @param activeChannels 输出参数，存储就绪的Channel
     */
    void fillActiveChannels(int numEvents, ChannelList *activeChannels) const;

    int epollfd_; ///< epoll实例的文件描述符
    using EventList = std::vector<epoll_event>;
    EventList events_; ///< 存储epoll_wait返回的就绪事件数组
};