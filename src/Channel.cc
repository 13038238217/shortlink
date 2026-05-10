/**
 * @file Channel.cc
 * @brief Channel类的实现文件
 * 
 * Channel是Reactor模式中的事件处理器，负责管理单个文件描述符的IO事件
 */

#include <sys/epoll.h>
#include "Channel.h"
#include "EventLoop.h"

/**
 * @brief Channel构造函数
 * 
 * 初始化Channel的基本状态：
 * - 设置所属的EventLoop
 * - 保存文件描述符
 * - 初始化事件掩码为无事件
 * 
 * @param loop 所属的EventLoop指针
 * @param fd 管理的文件描述符
 */
Channel::Channel(EventLoop *loop, int fd) 
    : loop_(loop), fd_(fd), events_(kNoneEvent), revents_(kNoneEvent)
{
}

/**
 * @brief 核心方法：处理就绪事件
 * 
 * 根据epoll返回的就绪事件(revents_)，分发执行对应的回调函数。
 * 处理顺序：关闭事件 -> 错误事件 -> 读事件 -> 写事件
 * 
 * @note 此方法由EventLoop在事件循环中调用
 */
void Channel::handleEvent()
{
    // 对端关闭连接（EPOLLHUP且无EPOLLIN，表示连接被对方关闭）
    if ((revents_ & EPOLLHUP) && !(revents_ & EPOLLIN))
    {
        if (closeCallback_)
            closeCallback_();
    }
    
    // 错误事件（EPOLLERR表示fd发生错误）
    if (revents_ & EPOLLERR)
    {
        if (errorCallback_)
            errorCallback_();
    }
    
    // 读事件（EPOLLIN普通数据 | EPOLLPRI紧急数据）
    if (revents_ & (EPOLLIN | EPOLLPRI))
    {
        if (readCallback_)
            readCallback_();
    }
    
    // 写事件（EPOLLOUT表示写缓冲区可写）
    if (revents_ & EPOLLOUT)
    {
        if (writeCallback_)
            writeCallback_();
    }
}

/**
 * @brief 设置读事件回调函数
 * @param cb 回调函数，当读事件就绪时执行
 */
void Channel::setReadCallback(EventCallback cb)
{
    readCallback_ = std::move(cb);
}

/**
 * @brief 设置写事件回调函数
 * @param cb 回调函数，当写事件就绪时执行
 */
void Channel::setWriteCallback(EventCallback cb)
{
    writeCallback_ = std::move(cb);
}

/**
 * @brief 设置连接关闭回调函数
 * @param cb 回调函数，当连接关闭时执行
 */
void Channel::setCloseCallback(EventCallback cb)
{
    closeCallback_ = std::move(cb);
}

/**
 * @brief 设置错误事件回调函数
 * @param cb 回调函数，当错误发生时执行
 */
void Channel::setErrorCallback(EventCallback cb)
{
    errorCallback_ = std::move(cb);
}

/**
 * @brief 使能读事件
 * 
 * 将读事件添加到events_中，并通过updata()通知EventLoop更新Poller
 */
void Channel::enableReading()
{
    events_ |= kReadEvent;
    updata();
}

/**
 * @brief 使能写事件
 * 
 * 将写事件添加到events_中，并通过updata()通知EventLoop更新Poller
 */
void Channel::enableWriteing()
{
    events_ |= kWriteEvent;
    updata();
}

/**
 * @brief 禁用读事件
 * 
 * 从events_中移除读事件，并通过updata()通知EventLoop更新Poller
 */
void Channel::disableReading()
{
    events_ &= ~kReadEvent;
    updata();
}

/**
 * @brief 禁用写事件
 * 
 * 从events_中移除写事件，并通过updata()通知EventLoop更新Poller
 */
void Channel::disableWriting()
{
    events_ &= ~kWriteEvent;
    updata();
}

/**
 * @brief 禁用所有事件
 * 
 * 清空events_，并通过updata()通知EventLoop更新Poller（会从Poller中移除）
 */
void Channel::disableAll()
{
    events_ = kNoneEvent;
    updata();
}

/**
 * @brief 获取管理的文件描述符
 * @return 文件描述符
 */
int Channel::fd() const
{
    return fd_;
}

/**
 * @brief 获取当前感兴趣的事件掩码
 * @return 事件掩码
 */
int Channel::events() const
{
    return events_;
}

/**
 * @brief 设置就绪事件（由Poller调用）
 * @param revt epoll_wait返回的就绪事件掩码
 */
void Channel::set_revents(int revt)
{
    revents_ = revt;
}

/**
 * @brief 判断是否没有感兴趣的事件
 * @return true表示无事件，false表示有感兴趣的事件
 */
bool Channel::isNoneEvent() const
{
    return events_ == kNoneEvent;
}

/**
 * @brief 判断是否关注写事件
 * @return true表示关注写事件，false表示不关注
 */
bool Channel::isWriting() const
{
    return events_ & kWriteEvent;
}

/**
 * @brief 判断是否关注读事件
 * @return true表示关注读事件，false表示不关注
 */
bool Channel::isReading() const
{
    return events_ & kReadEvent;
}

/**
 * @brief 获取所属的EventLoop指针
 * @return EventLoop指针
 */
EventLoop *Channel::ownerLoop()
{
    return loop_;
}

/**
 * @brief 判断是否已注册到EventLoop中
 * @return true表示已注册，false表示未注册
 */
bool Channel::addedToLoop() const
{
    return addedToLoop_;
}

/**
 * @brief 设置注册状态（由Poller调用）
 * @param added 是否已注册
 */
void Channel::setAddedToLoop(bool added)
{
    addedToLoop_ = added;
}

/**
 * @brief 更新Channel到Poller
 * 
 * 当events_发生变化时调用，通知EventLoop更新Poller的事件监听。
 * 这是Channel与EventLoop之间的桥梁方法。
 */
void Channel::updata()
{
    loop_->updateChannel(this);
}