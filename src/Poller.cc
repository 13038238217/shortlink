/**
 * @file Poller.cc
 * @brief Poller抽象基类的实现
 *
 * 包含Poller的构造函数、hasChannel方法和工厂方法newDefaultPoller
 */

#include "Poller.h"
#include "Channel.h"
#include "EPollPoller.h"

/**
 * @brief Poller构造函数
 *
 * 初始化ownerLoop_成员变量，将Poller绑定到指定的EventLoop
 *
 * @param loop 所属的EventLoop指针
 */
Poller::Poller(EventLoop *loop) : ownerLoop_(loop) {}

/**
 * @brief 判断Channel是否已注册到Poller中
 *
 * 查找逻辑：
 * 1. 通过Channel的fd在channels_映射中查找
 * 2. 如果找到，还要验证映射值是否指向同一个Channel对象
 *
 * @param channel 要检查的Channel指针
 * @return true表示已注册，false表示未注册
 */
bool Poller::hasChannel(Channel *channel) const
{
    auto it = channels_.find(channel->fd());
    return it != channels_.end() && it->second == channel;
}

/**
 * @brief 工厂方法：创建默认的Poller实例
 *
 * 当前实现默认使用EPollPoller，因为epoll是Linux下最高效的IO多路复用机制
 * 如需支持其他平台（如kqueue for BSD），可在此处根据系统类型选择不同实现
 *
 * @param loop 所属的EventLoop指针
 * @return EPollPoller实例的智能指针
 */
std::unique_ptr<Poller> Poller::newDefaultPoller(EventLoop *loop)
{
    return std::make_unique<EPollPoller>(loop);
}