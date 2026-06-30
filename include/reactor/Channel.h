#pragma once

#include <functional>
#include <sys/epoll.h>

// 前置声明，解决循环依赖
class EventLoop;

/**
 * @class Channel
 * @brief 事件处理器，负责管理单个文件描述符的IO事件
 * 
 * Channel是Reactor模式中的核心组件，它封装了一个文件描述符(fd)及其感兴趣的事件，
 * 并提供事件回调机制。Channel不拥有fd的生命周期，只是负责事件的注册和分发。
 */
class Channel
{
public:
    /// 事件回调函数类型，使用std::function实现可调用对象的统一封装
    using EventCallback = std::function<void()>;
    
    /// 事件类型常量定义（与epoll事件完全对齐）
    static constexpr uint32_t kNoneEvent = 0;          ///< 无事件
    static constexpr uint32_t kReadEvent = EPOLLIN | EPOLLPRI;  ///< 读事件（普通数据+紧急数据）
    static constexpr uint32_t kWriteEvent = EPOLLOUT;  ///< 写事件

    /**
     * @brief 构造函数
     * @param loop 所属的EventLoop指针
     * @param fd 管理的文件描述符
     */
    Channel(EventLoop *loop, int fd);
    
    /// 析构函数（默认实现）
    ~Channel() = default;

    /**
     * @brief 核心方法：处理就绪事件
     * 
     * 根据revents_中就绪的事件类型，分发执行对应的回调函数
     * 处理顺序：关闭事件 -> 错误事件 -> 读事件 -> 写事件
     */
    void handleEvent();

    /**
     * @brief 设置读事件回调函数
     * @param cb 回调函数，当读事件就绪时执行
     */
    void setReadCallback(EventCallback cb);
    
    /**
     * @brief 设置写事件回调函数
     * @param cb 回调函数，当写事件就绪时执行
     */
    void setWriteCallback(EventCallback cb);
    
    /**
     * @brief 设置连接关闭回调函数
     * @param cb 回调函数，当连接关闭时执行
     */
    void setCloseCallback(EventCallback cb);
    
    /**
     * @brief 设置错误事件回调函数
     * @param cb 回调函数，当错误发生时执行
     */
    void setErrorCallback(EventCallback cb);

    /**
     * @brief 使能读事件
     * 
     * 将读事件添加到events_中，并通知EventLoop更新Poller
     */
    void enableReading();
    
    /**
     * @brief 使能写事件
     * 
     * 将写事件添加到events_中，并通知EventLoop更新Poller
     */
    void enableWriteing();
    
    /**
     * @brief 禁用读事件
     * 
     * 从events_中移除读事件，并通知EventLoop更新Poller
     */
    void disableReading();
    
    /**
     * @brief 禁用写事件
     * 
     * 从events_中移除写事件，并通知EventLoop更新Poller
     */
    void disableWriting();
    
    /**
     * @brief 禁用所有事件
     * 
     * 清空events_，并通知EventLoop更新Poller（会从Poller中移除）
     */
    void disableAll();

    /// 获取管理的文件描述符
    int fd() const;
    
    /// 获取当前感兴趣的事件掩码
    int events() const;
    
    /**
     * @brief 设置就绪事件（由Poller调用）
     * @param revt epoll_wait返回的就绪事件掩码
     */
    void set_revents(int revt);
    
    /// 判断是否没有感兴趣的事件
    bool isNoneEvent() const;
    
    /// 判断是否关注写事件
    bool isWriting() const;
    
    /// 判断是否关注读事件
    bool isReading() const;
    
    /// 获取所属的EventLoop指针
    EventLoop *ownerLoop();
    
    /// 判断是否已注册到EventLoop中
    bool addedToLoop() const;
    
    /**
     * @brief 设置注册状态（由Poller调用）
     * @param added 是否已注册
     */
    void setAddedToLoop(bool added);

private:
    /**
     * @brief 更新Channel到Poller
     * 
     * 当events_发生变化时调用，通知EventLoop更新Poller的事件监听
     */
    void updata();

    EventLoop *loop_;           ///< 所属的EventLoop
    const int fd_;              ///< 管理的文件描述符（不可修改）
    int events_;                ///< 感兴趣的事件掩码
    int revents_;               ///< epoll返回的就绪事件掩码
    bool addedToLoop_;          ///< 是否已注册到EventLoop的Poller中

    EventCallback readCallback_;   ///< 读事件回调
    EventCallback writeCallback_;  ///< 写事件回调
    EventCallback closeCallback_;  ///< 连接关闭回调
    EventCallback errorCallback_;  ///< 错误事件回调
};