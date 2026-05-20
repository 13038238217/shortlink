
/**
 * @file EPollPoller.cc
 * @brief EPollPoller类的实现文件
 *
 * 基于Linux epoll机制实现IO多路复用，提供高效的事件监听和分发能力
 */

#include <iostream>
#include <cstring>
#include <unistd.h>
#include "EPollPoller.h"
#include "Channel.h"

/**
 * @brief EPollPoller构造函数
 *
 * 创建epoll实例并初始化事件数组
 * @param loop 所属的EventLoop指针
 */
EPollPoller::EPollPoller(EventLoop *loop)
    : Poller(loop),
      epollfd_(epoll_create1(EPOLL_CLOEXEC)),
      events_(kInitEventListSize)
{
    if (epollfd_ < 0)
    {
        std::cerr << "epoll_create1 failed" << strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }
}

/**
 * @brief EPollPoller析构函数
 *
 * 关闭epoll文件描述符，释放系统资源
 */
EPollPoller::~EPollPoller()
{
    close(epollfd_);
}

/**
 * @brief 等待IO事件就绪
 *
 * @param timeoutMs 超时时间（毫秒）
 * @param activeChannels 输出参数，存储就绪的Channel
 */
void EPollPoller::poll(int timeoutMs, ChannelList *activeChannels)
{
    int numEvents = epoll_wait(epollfd_, &*events_.begin(), static_cast<int>(events_.size()), timeoutMs);
    int savedErrno = errno;

    if (numEvents > 0)
    {
        fillActiveChannels(numEvents, activeChannels);
        // 事件数组满时自动扩容
        if (static_cast<size_t>(numEvents) == events_.size())
        {
            events_.resize(events_.size() * 2);
        }
    }
    else if (numEvents == 0)
    {
        // 超时，无事件
    }
    else
    {
        if (savedErrno != EINTR)
        {
            errno = savedErrno;
            std::cerr << "epoll_wait failed" << strerror(errno) << std::endl;
        }
    }
}

/**
 * @brief 更新Channel的事件监听
 *
 * 根据Channel状态选择EPOLL_CTL_ADD/MOD/DEL操作
 * @param channel 要更新的Channel指针
 */
void EPollPoller::updateChannel(Channel *channel)
{
    const int fd = channel->fd();

    if (!channel->addedToLoop())
    {
        // 新增Channel
        update(EPOLL_CTL_ADD, channel);
        channel->setAddedToLoop(true);
        channels_[fd] = channel;
    }
    else
    {
        if (channel->isNoneEvent())
        {
            // 无事件，删除监听
            update(EPOLL_CTL_DEL, channel);
            channel->setAddedToLoop(false);
            channels_.erase(fd);
        }
        else
        {
            // 修改已有事件
            update(EPOLL_CTL_MOD, channel);
        }
    }
}

/**
 * @brief 移除Channel的事件监听
 *
 * @param channel 要移除的Channel指针
 */
void EPollPoller::removeChannel(Channel *channel)
{
    int fd = channel->fd();
    update(EPOLL_CTL_DEL, channel);
    channel->setAddedToLoop(false);
    channels_.erase(fd);
}

/**
 * @brief 执行epoll_ctl操作
 *
 * @param operation EPOLL_CTL_ADD/MOD/DEL
 * @param channel 目标Channel
 */
void EPollPoller::update(int operation, Channel *channel)
{
    epoll_event event{};
    event.events = channel->events() | EPOLLET;
    event.data.ptr = channel;
    int fd = channel->fd();

    if (epoll_ctl(epollfd_, operation, fd, &event) < 0)
    {
        std::cerr << "epoll_ctl " << operation << "failed:" << strerror(errno) << std::endl;
    }
}

/**
 * @brief 填充就绪的Channel列表
 *
 * @param numEvents 就绪事件数量
 * @param activeChannels 输出参数
 */
void EPollPoller::fillActiveChannels(int numEvents, ChannelList *activeChannels) const
{
    for (int i = 0; i < numEvents; i++)
    {
        Channel *channel = static_cast<Channel *>(events_[i].data.ptr);
        channel->set_revents(events_[i].events);
        activeChannels->push_back(channel);
    }
}