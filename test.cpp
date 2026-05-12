/***************************************************************************
 * Reactor模式网络编程框架 - 阶段二：多线程Reactor（主从Reactor模式）
 * 
 * 架构说明：
 *   - mainLoop（主Reactor）：负责监听新连接，使用Acceptor接受连接后分发给Sub Reactor
 *   - Sub Reactor线程池：处理已连接socket的读写事件，实现负载均衡
 *   - one loop per thread：每个线程绑定一个EventLoop，避免锁竞争
 * 
 * 核心组件：
 *   1. Channel：事件处理器，封装fd和事件回调
 *   2. Poller：IO多路复用抽象层（epoll实现）
 *   3. EventLoop：事件循环核心
 *   4. EventLoopThread：封装线程和对应的EventLoop
 *   5. EventLoopThreadPool：Sub Reactor线程池管理
 ***************************************************************************/
#include <iostream>
#include <vector>
#include <map>
#include <functional>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <cassert>
#include <cstring>
#include <unistd.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <errno.h>
#include <chrono>

// 前置声明，解决EventLoop和Poller之间的循环依赖
class EventLoop;
class Poller;

/************************* 工具函数 *************************/

/**
 * @brief 将文件描述符设置为非阻塞模式并启用CLOEXEC标志
 * 
 * @param fd 要设置的文件描述符
 * @return int 返回传入的fd（便于链式调用）
 * 
 * 设置两个关键标志：
 *   - O_NONBLOCK：非阻塞IO，read/write不会阻塞等待
 *   - O_CLOEXEC：exec时自动关闭fd，防止子进程继承
 */
int setNonBlockAndCloseOnExec(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);          // 获取当前文件状态标志
    fcntl(fd, F_SETFL, flags | O_NONBLOCK | O_CLOEXEC); // 设置非阻塞和CLOEXEC
    return fd;
}

/************************* Channel类：事件处理器（完全复用阶段一） *************************/

/**
 * @class Channel
 * @brief 事件处理器，封装文件描述符和事件回调
 * 
 * Channel是Reactor模式中的核心组件，负责管理一个文件描述符上的所有事件。
 * 它不拥有fd，只是对fd进行封装，提供事件注册、事件处理等接口。
 * 
 * 核心设计：
 *   - 每个Channel属于一个EventLoop（通过ownerLoop_关联）
 *   - 支持读、写、关闭、错误四种事件回调
 *   - 通过update()方法将自身注册到Poller中
 */
class Channel
{
public:
    using EventCallback = std::function<void()>;  // 事件回调类型

    // 事件类型常量
    static const int kNoneEvent = 0;              // 无事件
    static const int kReadEvent = EPOLLIN | EPOLLPRI;  // 读事件（普通数据 + 紧急数据）
    static const int kWriteEvent = EPOLLOUT;      // 写事件

    /**
     * @brief 构造函数
     * @param loop 所属的EventLoop
     * @param fd 封装的文件描述符
     */
    Channel(EventLoop* loop, int fd);
    ~Channel() = default;

    /**
     * @brief 处理poll返回的活跃事件
     * 根据revents_的值调用相应的回调函数
     */
    void handleEvent();

    // 设置各类事件回调
    void setReadCallback(EventCallback cb) { readCallback_ = std::move(cb); }
    void setWriteCallback(EventCallback cb) { writeCallback_ = std::move(cb); }
    void setCloseCallback(EventCallback cb) { closeCallback_ = std::move(cb); }
    void setErrorCallback(EventCallback cb) { errorCallback_ = std::move(cb); }

    // 事件控制接口：启用/禁用各类事件
    void enableReading() { events_ |= kReadEvent; update(); }
    void enableWriting() { events_ |= kWriteEvent; update(); }
    void disableReading() { events_ &= ~kReadEvent; update(); }
    void disableWriting() { events_ &= ~kWriteEvent; update(); }
    void disableAll() { events_ = kNoneEvent; update(); }

    // 获取状态信息
    int fd() const { return fd_; }              // 获取封装的fd
    int events() const { return events_; }      // 获取关注的事件
    void set_revents(int revt) { revents_ = revt; }  // 设置poll返回的活跃事件
    bool isNoneEvent() const { return events_ == kNoneEvent; }  // 是否无事件
    bool isWriting() const { return events_ & kWriteEvent; }    // 是否关注写事件
    bool isReading() const { return events_ & kReadEvent; }     // 是否关注读事件
    EventLoop* ownerLoop() { return loop_; }    // 获取所属EventLoop
    bool addedToLoop() const { return addedToLoop_; }  // 是否已添加到Poller
    void setAddedToLoop(bool added) { addedToLoop_ = added; }  // 设置添加状态

private:
    /**
     * @brief 将Channel的事件变更通知给Poller
     * 调用所属EventLoop的updateChannel方法
     */
    void update();

    EventLoop* loop_;              // 所属的EventLoop
    const int fd_;                 // 封装的文件描述符（const表示不允许修改）
    int events_;                   // 用户关注的事件（待注册到epoll）
    int revents_;                  // poll返回的活跃事件
    bool addedToLoop_;             // 是否已添加到Poller

    // 各类事件的回调函数
    EventCallback readCallback_;
    EventCallback writeCallback_;
    EventCallback closeCallback_;
    EventCallback errorCallback_;
};

/************************* Poller抽象基类：IO多路复用抽象（完全复用阶段一） *************************/

/**
 * @class Poller
 * @brief IO多路复用抽象基类
 * 
 * Poller是IO多路复用的抽象层，定义了Poller应该提供的接口。
 * 具体实现可以是epoll、poll、select等，通过多态实现替换。
 * 
 * 核心职责：
 *   - 管理Channel和fd的映射关系
 *   - 执行IO多路复用等待
 *   - 更新/删除Channel的事件注册
 */
class Poller
{
public:
    using ChannelList = std::vector<Channel*>;  // Channel列表类型

    /**
     * @brief 构造函数
     * @param loop 所属的EventLoop
     */
    Poller(EventLoop* loop) : ownerLoop_(loop) {}
    virtual ~Poller() = default;

    /**
     * @brief 等待IO事件
     * @param timeoutMs 超时时间（毫秒）
     * @param activeChannels 输出参数，存放活跃的Channel
     */
    virtual void poll(int timeoutMs, ChannelList* activeChannels) = 0;

    /**
     * @brief 更新Channel的事件注册
     * @param channel 要更新的Channel
     */
    virtual void updateChannel(Channel* channel) = 0;

    /**
     * @brief 移除Channel的事件注册
     * @param channel 要移除的Channel
     */
    virtual void removeChannel(Channel* channel) = 0;

    /**
     * @brief 检查Channel是否已注册
     * @param channel 要检查的Channel
     * @return 是否存在于Poller中
     */
    virtual bool hasChannel(Channel* channel) const
    {
        auto it = channels_.find(channel->fd());
        return it != channels_.end() && it->second == channel;
    }

    /**
     * @brief 创建默认的Poller实例
     * @param loop 所属的EventLoop
     * @return Poller的智能指针
     */
    static std::unique_ptr<Poller> newDefaultPoller(EventLoop* loop);

protected:
    using ChannelMap = std::map<int, Channel*>;  // fd到Channel的映射
    ChannelMap channels_;                        // 管理所有注册的Channel
    EventLoop* ownerLoop_;                       // 所属的EventLoop
};

/************************* EPollPoller类：epoll具体实现（完全复用阶段一） *************************/

/**
 * @class EPollPoller
 * @brief epoll的具体实现
 * 
 * EPollPoller是Poller的epoll实现，封装了epoll的核心操作：
 *   - epoll_create1: 创建epoll实例
 *   - epoll_ctl: 注册/修改/删除fd事件
 *   - epoll_wait: 等待IO事件
 * 
 * 关键设计：
 *   - 使用EPOLL_CLOEXEC标志，防止子进程继承epollfd
 *   - 动态扩展events_数组大小，避免频繁内存分配
 *   - 通过event.data.ptr直接存储Channel指针，避免fd查找
 */
class EPollPoller : public Poller
{
public:
    /**
     * @brief 构造函数
     * @param loop 所属的EventLoop
     */
    EPollPoller(EventLoop* loop);
    ~EPollPoller() override;

    /**
     * @brief 等待IO事件
     * @param timeoutMs 超时时间（毫秒）
     * @param activeChannels 输出参数，存放活跃的Channel
     */
    void poll(int timeoutMs, ChannelList* activeChannels) override;

    /**
     * @brief 更新Channel的事件注册
     * @param channel 要更新的Channel
     */
    void updateChannel(Channel* channel) override;

    /**
     * @brief 移除Channel的事件注册
     * @param channel 要移除的Channel
     */
    void removeChannel(Channel* channel) override;

private:
    static const int kInitEventListSize = 16;  // 初始事件列表大小

    /**
     * @brief 封装epoll_ctl调用
     * @param operation EPOLL_CTL_ADD/DEL/MOD
     * @param channel 目标Channel
     */
    void update(int operation, Channel* channel);

    /**
     * @brief 将活跃事件填充到activeChannels
     * @param numEvents 活跃事件数量
     * @param activeChannels 输出列表
     */
    void fillActiveChannels(int numEvents, ChannelList* activeChannels) const;

    int epollfd_;                           // epoll实例的fd
    using EventList = std::vector<struct epoll_event>;
    EventList events_;                      // 存放epoll_wait返回的事件
};

EPollPoller::EPollPoller(EventLoop* loop)
    : Poller(loop), epollfd_(epoll_create1(EPOLL_CLOEXEC)), events_(kInitEventListSize)
{
    if (epollfd_ < 0) { perror("epoll_create1 failed"); exit(EXIT_FAILURE); }
}

EPollPoller::~EPollPoller() { close(epollfd_); }

void EPollPoller::poll(int timeoutMs, ChannelList* activeChannels)
{
    // 等待epoll事件，最多返回events_.size()个事件
    int numEvents = epoll_wait(epollfd_, &*events_.begin(), static_cast<int>(events_.size()), timeoutMs);
    int savedErrno = errno;

    if (numEvents > 0)
    {
        // 将活跃事件填充到输出列表
        fillActiveChannels(numEvents, activeChannels);
        // 动态扩展事件列表容量（翻倍策略）
        if (static_cast<size_t>(numEvents) == events_.size()) events_.resize(events_.size() * 2);
    }
    else if (numEvents == 0) {}  // 超时，无事件
    else
    {
        // 错误处理：忽略EINTR（被信号中断）
        if (savedErrno != EINTR) { errno = savedErrno; perror("epoll_wait failed"); }
    }
}

void EPollPoller::updateChannel(Channel* channel)
{
    const int fd = channel->fd();
    if (!channel->addedToLoop())
    {
        // 新Channel：添加到epoll
        update(EPOLL_CTL_ADD, channel);
        channel->setAddedToLoop(true);
        channels_[fd] = channel;
    }
    else
    {
        if (channel->isNoneEvent())
        {
            // 无事件：从epoll删除
            update(EPOLL_CTL_DEL, channel);
            channel->setAddedToLoop(false);
            channels_.erase(fd);
        }
        else { update(EPOLL_CTL_MOD, channel); }  // 修改已有事件
    }
}

void EPollPoller::removeChannel(Channel* channel)
{
    int fd = channel->fd();
    update(EPOLL_CTL_DEL, channel);
    channel->setAddedToLoop(false);
    channels_.erase(fd);
}

void EPollPoller::update(int operation, Channel* channel)
{
    struct epoll_event event;
    memset(&event, 0, sizeof(event));
    event.events = channel->events();      // 设置关注的事件
    event.data.ptr = channel;              // 关键：直接存储Channel指针
    int fd = channel->fd();

    if (epoll_ctl(epollfd_, operation, fd, &event) < 0) perror("epoll_ctl failed");
}

void EPollPoller::fillActiveChannels(int numEvents, ChannelList* activeChannels) const
{
    for (int i = 0; i < numEvents; ++i)
    {
        // 从event.data.ptr获取Channel指针
        Channel* channel = static_cast<Channel*>(events_[i].data.ptr);
        // 设置poll返回的活跃事件
        channel->set_revents(events_[i].events);
        activeChannels->push_back(channel);
    }
}

std::unique_ptr<Poller> Poller::newDefaultPoller(EventLoop* loop) { return std::make_unique<EPollPoller>(loop); }

/************************* EventLoop类：事件循环核心（完全复用阶段一） *************************/

/**
 * @class EventLoop
 * @brief 事件循环核心类
 * 
 * EventLoop是Reactor模式的核心，每个线程最多有一个EventLoop。
 * 它负责：
 *   - 执行poll等待IO事件
 *   - 处理活跃的Channel事件
 *   - 执行跨线程任务（通过pendingFunctors_）
 *   - 提供线程间唤醒机制（通过eventfd）
 * 
 * 核心设计：
 *   - one loop per thread：每个线程绑定一个EventLoop
 *   - 通过eventfd实现跨线程唤醒
 *   - 线程安全的任务队列（pendingFunctors_）
 */
class EventLoop
{
public:
    using Functor = std::function<void()>;  // 任务回调类型

    /**
     * @brief 构造函数
     * 在当前线程创建EventLoop，每个线程只能有一个EventLoop
     */
    EventLoop();
    ~EventLoop();

    /**
     * @brief 启动事件循环（阻塞调用）
     * 循环执行：poll等待事件 -> 处理活跃事件 -> 执行待处理任务
     */
    void loop();

    /**
     * @brief 退出事件循环
     * 可以跨线程调用，通过wakeup唤醒EventLoop
     */
    void quit();

    /**
     * @brief 更新Channel的事件注册
     * @param channel 要更新的Channel
     * 必须在EventLoop所属线程调用
     */
    void updateChannel(Channel* channel);

    /**
     * @brief 移除Channel的事件注册
     * @param channel 要移除的Channel
     * 必须在EventLoop所属线程调用
     */
    void removeChannel(Channel* channel);

    /**
     * @brief 检查当前线程是否是EventLoop所属线程
     * @return 当前线程是否是loop线程
     */
    bool isInLoopThread() const { return threadId_ == std::this_thread::get_id(); }

    /**
     * @brief 断言当前线程是EventLoop所属线程
     * 用于调试，确保线程安全
     */
    void assertInLoopThread() { if (!isInLoopThread()) { perror("EventLoop: not in loop thread"); exit(EXIT_FAILURE); } }

    /**
     * @brief 在EventLoop线程中执行回调
     * 如果当前是loop线程，立即执行；否则加入队列
     * @param cb 要执行的回调函数
     */
    void runInLoop(Functor cb);

    /**
     * @brief 将回调加入待执行队列
     * @param cb 要执行的回调函数
     */
    void queueInLoop(Functor cb);

    /**
     * @brief 唤醒EventLoop线程
     * 向eventfd写入数据，触发读事件
     */
    void wakeup();

    /**
     * @brief 获取当前线程的EventLoop
     * @return 当前线程的EventLoop指针（可能为nullptr）
     */
    static EventLoop* getEventLoopOfCurrentThread();

private:
    /**
     * @brief 处理wakeup事件
     * 读取eventfd的数据，清空唤醒信号
     */
    void handleWakeup();

    /**
     * @brief 执行待处理的任务队列
     * 采用swap技巧减少锁持有时间
     */
    void doPendingFunctors();

    using ChannelList = std::vector<Channel*>;

    bool looping_;                           // 是否正在运行事件循环
    bool quit_;                              // 是否退出循环
    bool callingPendingFunctors_;            // 是否正在执行待处理任务
    const std::thread::id threadId_;         // 所属线程ID
    std::unique_ptr<Poller> poller_;         // IO多路复用器
    int wakeupFd_;                           // eventfd，用于跨线程唤醒
    std::unique_ptr<Channel> wakeupChannel_; // wakeupFd_对应的Channel
    ChannelList activeChannels_;             // 活跃事件列表
    std::mutex mutex_;                       // 保护pendingFunctors_的互斥锁
    std::vector<Functor> pendingFunctors_;   // 待执行的任务队列
};

__thread EventLoop* t_loopInThisThread = nullptr;  // 线程局部变量，存储当前线程的EventLoop

EventLoop::EventLoop()
    : looping_(false), quit_(false), callingPendingFunctors_(false),
      threadId_(std::this_thread::get_id()), poller_(Poller::newDefaultPoller(this)),
      wakeupFd_(eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)),
      wakeupChannel_(std::make_unique<Channel>(this, wakeupFd_))
{
    // 确保每个线程只有一个EventLoop
    if (t_loopInThisThread) { perror("Another EventLoop exists in this thread"); exit(EXIT_FAILURE); }
    else t_loopInThisThread = this;

    // 设置wakeupChannel的读回调，用于处理跨线程唤醒
    wakeupChannel_->setReadCallback(std::bind(&EventLoop::handleWakeup, this));
    wakeupChannel_->enableReading();
}

EventLoop::~EventLoop()
{
    wakeupChannel_->disableAll();
    close(wakeupFd_);
    t_loopInThisThread = nullptr;
}

EventLoop* EventLoop::getEventLoopOfCurrentThread() { return t_loopInThisThread; }

void EventLoop::loop()
{
    assert(!looping_);
    assertInLoopThread();  // 必须在所属线程调用
    looping_ = true;
    quit_ = false;

    // 事件循环主逻辑
    while (!quit_)
    {
        activeChannels_.clear();
        // poll等待IO事件，超时10ms
        poller_->poll(10, &activeChannels_);
        // 处理所有活跃事件
        for (Channel* channel : activeChannels_) channel->handleEvent();
        // 执行待处理的任务（跨线程提交的任务）
        doPendingFunctors();
    }

    looping_ = false;
}

void EventLoop::quit()
{
    quit_ = true;
    // 如果在其他线程调用，需要唤醒EventLoop线程
    if (!isInLoopThread()) wakeup();
}

void EventLoop::updateChannel(Channel* channel)
{
    assert(channel->ownerLoop() == this);  // 确保Channel属于当前EventLoop
    assertInLoopThread();                  // 必须在所属线程调用
    poller_->updateChannel(channel);       // 委托给Poller处理
}

void EventLoop::removeChannel(Channel* channel)
{
    assert(channel->ownerLoop() == this);
    assertInLoopThread();
    poller_->removeChannel(channel);
}

void EventLoop::wakeup()
{
    uint64_t one = 1;
    // 向eventfd写入8字节数据，触发读事件
    ssize_t n = write(wakeupFd_, &one, sizeof(one));
    if (n != sizeof(one)) perror("wakeup write failed");
}

void EventLoop::handleWakeup()
{
    uint64_t one = 0;
    // 读取eventfd的数据，清空唤醒信号
    ssize_t n = read(wakeupFd_, &one, sizeof(one));
    if (n != sizeof(one)) perror("wakeup read failed");
}

void EventLoop::runInLoop(Functor cb)
{
    // 如果在loop线程，立即执行
    if (isInLoopThread()) cb();
    // 否则加入队列，由loop线程执行
    else queueInLoop(std::move(cb));
}

void EventLoop::queueInLoop(Functor cb)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingFunctors_.push_back(std::move(cb));
    }
    // 如果不在loop线程，或者正在执行pendingFunctors，需要唤醒
    if (!isInLoopThread() || callingPendingFunctors_) wakeup();
}

void EventLoop::doPendingFunctors()
{
    std::vector<Functor> functors;
    callingPendingFunctors_ = true;

    // 采用swap技巧，减少锁持有时间
    {
        std::lock_guard<std::mutex> lock(mutex_);
        functors.swap(pendingFunctors_);
    }

    // 执行所有待处理任务
    for (const Functor& functor : functors) functor();

    callingPendingFunctors_ = false;
}

// Channel实现

/**
 * @brief Channel构造函数
 * @param loop 所属的EventLoop
 * @param fd 封装的文件描述符
 */
Channel::Channel(EventLoop* loop, int fd) 
    : loop_(loop), fd_(fd), events_(kNoneEvent), revents_(kNoneEvent), addedToLoop_(false) {}

/**
 * @brief 处理poll返回的活跃事件
 * 
 * 事件处理顺序：
 *   1. EPOLLHUP（挂起）且无EPOLLIN：触发关闭回调
 *   2. EPOLLERR（错误）：触发错误回调
 *   3. EPOLLIN/EPOLLPRI（读事件）：触发读回调
 *   4. EPOLLOUT（写事件）：触发写回调
 */
void Channel::handleEvent()
{
    // 处理连接关闭（EPOLLHUP表示对方关闭或挂起）
    if ((revents_ & EPOLLHUP) && !(revents_ & EPOLLIN)) { if (closeCallback_) closeCallback_(); }
    // 处理错误事件
    if (revents_ & EPOLLERR) { if (errorCallback_) errorCallback_(); }
    // 处理读事件（普通数据 + 紧急数据）
    if (revents_ & (EPOLLIN | EPOLLPRI)) { if (readCallback_) readCallback_(); }
    // 处理写事件
    if (revents_ & EPOLLOUT) { if (writeCallback_) writeCallback_(); }
}

/**
 * @brief 将Channel的事件变更通知给Poller
 * 调用所属EventLoop的updateChannel方法
 */
void Channel::update() { loop_->updateChannel(this); }

// ==================== 以上为阶段一完全复用代码，以下为阶段二新增核心类 ====================

/************************* EventLoopThread类：one loop per thread 具体实现 *************************/

/**
 * @class EventLoopThread
 * @brief 封装线程和对应的EventLoop
 * 
 * 实现"one loop per thread"模式：每个线程绑定一个EventLoop。
 * EventLoopThread负责创建线程，并在新线程中创建EventLoop并启动事件循环。
 * 
 * 核心设计：
 *   - RAII管理线程生命周期
 *   - 通过条件变量同步EventLoop的创建
 *   - 支持线程初始化回调
 */
class EventLoopThread
{
public:
    using ThreadInitCallback = std::function<void(EventLoop*)>;  // 线程初始化回调类型

    /**
     * @brief 构造函数
     * @param cb 线程初始化回调（可选），在EventLoop创建后、循环启动前调用
     */
    EventLoopThread(const ThreadInitCallback& cb = ThreadInitCallback())
        : loop_(nullptr), exiting_(false), thread_(), mutex_(), cond_(), initCallback_(cb)
    {}

    /**
     * @brief 析构函数：RAII管理线程生命周期
     * 确保子线程的EventLoop正确退出
     */
    ~EventLoopThread()
    {
        exiting_ = true;
        if (loop_ != nullptr)
        {
            loop_->quit();   // 通知子线程退出EventLoop
            thread_.join();  // 等待子线程完全退出
        }
    }

    /**
     * @brief 启动线程，返回子线程的EventLoop指针（线程安全）
     * 
     * @return 子线程中创建的EventLoop指针
     * 
     * 同步机制：使用条件变量等待子线程完成EventLoop的创建
     */
    EventLoop* startLoop()
    {
        assert(!thread_.joinable());  // 确保线程未启动
        // 启动子线程，执行threadFunc
        thread_ = std::thread(&EventLoopThread::threadFunc, this);

        // 【关键同步】等待子线程创建好EventLoop
        EventLoop* loop = nullptr;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            // 条件变量等待：直到loop_不为空才继续
            while (loop_ == nullptr) cond_.wait(lock);
            loop = loop_;
        }
        return loop;
    }

private:
    /**
     * @brief 线程入口函数：在子线程中创建EventLoop并运行
     * 
     * 执行流程：
     *   1. 创建EventLoop（栈上对象，生命周期与线程绑定）
     *   2. 执行初始化回调（如果有）
     *   3. 通知主线程EventLoop已创建完成
     *   4. 启动事件循环（阻塞直到quit）
     *   5. 循环退出后清理指针
     */
    void threadFunc()
    {
        EventLoop loop;  // 子线程的EventLoop（栈上对象，one loop per thread）

        // 执行线程初始化回调（如果有）
        if (initCallback_) initCallback_(&loop);

        // 【关键同步】通知主线程EventLoop已创建完成
        {
            std::lock_guard<std::mutex> lock(mutex_);
            loop_ = &loop;
            cond_.notify_one();  // 唤醒等待的主线程
        }

        // 启动子线程的事件循环（阻塞，直到quit被调用）
        loop.loop();

        // loop退出后，清理指针
        std::lock_guard<std::mutex> lock(mutex_);
        loop_ = nullptr;
    }

    EventLoop* loop_;                // 子线程的EventLoop指针
    bool exiting_;                   // 线程是否正在退出
    std::thread thread_;             // 线程对象
    std::mutex mutex_;               // 保护loop_的互斥锁
    std::condition_variable cond_;   // 同步EventLoop创建的条件变量
    ThreadInitCallback initCallback_;// 线程初始化回调（可选）
};

/************************* EventLoopThreadPool类：Sub Reactor线程池 *************************/

/**
 * @class EventLoopThreadPool
 * @brief Sub Reactor线程池管理类
 * 
 * 实现主从Reactor模式中的Sub Reactor线程池：
 *   - mainLoop（主Reactor）：负责监听新连接
 *   - Sub Reactor线程池：负责处理已连接socket的读写事件
 * 
 * 核心设计：
 *   - 使用round-robin轮询算法实现负载均衡
 *   - 线程池启动后不可修改线程数
 *   - 线程安全的EventLoop分配
 */
class EventLoopThreadPool
{
public:
    /**
     * @brief 构造函数
     * @param baseLoop 主Reactor（mainLoop），由主线程运行
     */
    EventLoopThreadPool(EventLoop* baseLoop)
        : baseLoop_(baseLoop), started_(false), numThreads_(0), next_(0)
    {}

    ~EventLoopThreadPool() = default;

    /**
     * @brief 设置线程池的线程数
     * @param numThreads 线程数量
     * 
     * 注意：必须在start()之前调用
     */
    void setThreadNum(int numThreads) { numThreads_ = numThreads; }

    /**
     * @brief 启动线程池
     * 
     * 创建numThreads_个EventLoopThread，并启动它们的事件循环
     * 必须在mainLoop线程调用
     */
    void start()
    {
        assert(!started_);
        baseLoop_->assertInLoopThread();  // 确保在mainLoop线程启动

        started_ = true;
        // 创建numThreads_个EventLoopThread
        for (int i = 0; i < numThreads_; ++i)
        {
            auto thread = std::make_unique<EventLoopThread>();
            // 启动线程，获取子Loop指针
            loops_.push_back(thread->startLoop());
            threads_.push_back(std::move(thread));
        }
    }

    /**
     * @brief 轮询获取下一个Sub Reactor（负载均衡）
     * 
     * @return 下一个Sub Reactor的EventLoop指针
     * 
     * 使用round-robin算法分配EventLoop，实现简单的负载均衡。
     * 如果线程池未启动或线程数为0，返回mainLoop。
     */
    EventLoop* getNextLoop()
    {
        baseLoop_->assertInLoopThread();
        assert(started_);

        EventLoop* loop = baseLoop_;  // 默认返回mainLoop（线程数为0时）

        if (!loops_.empty())
        {
            // 轮询算法：round-robin
            loop = loops_[next_];
            ++next_;
            if (static_cast<size_t>(next_) >= loops_.size()) next_ = 0;
        }
        return loop;
    }

    /**
     * @brief 获取所有Sub Reactor的指针列表
     * 
     * @return 所有EventLoop的指针列表
     */
    std::vector<EventLoop*> getAllLoops()
    {
        baseLoop_->assertInLoopThread();
        assert(started_);
        if (loops_.empty()) return {baseLoop_};
        return loops_;
    }

private:
    EventLoop* baseLoop_;                  // 主Reactor（mainLoop）
    bool started_;                          // 线程池是否已启动
    int numThreads_;                        // 线程池的线程数
    int next_;                              // 轮询索引（用于round-robin）
    std::vector<std::unique_ptr<EventLoopThread>> threads_; // 管理所有EventLoopThread
    std::vector<EventLoop*> loops_;        // 所有Sub Reactor的指针列表
};

/************************* 阶段二测试程序：验证one loop per thread + 线程池 *************************/

/**
 * @brief 测试程序：验证多线程Reactor模式
 * 
 * 测试目标：
 *   1. 验证mainLoop运行在主线程
 *   2. 验证Sub Reactor线程池的创建和启动
 *   3. 验证round-robin负载均衡算法
 *   4. 验证跨线程任务提交机制
 */
int main()
{
    // 1. 创建mainLoop（主Reactor，运行在主线程）
    EventLoop mainLoop;
    std::cout << "[Main] Main thread id: " << std::this_thread::get_id() << std::endl;
    std::cout << "[Main] Main loop pointer: " << &mainLoop << std::endl << std::endl;

    // 2. 创建Sub Reactor线程池
    EventLoopThreadPool pool(&mainLoop);
    pool.setThreadNum(3);  // 设置3个子线程（3个Sub Reactor）
    pool.start();          // 启动线程池

    // 3. 往线程池提交10个任务，验证轮询分发和one loop per thread
    // 预期：10个任务会被轮询分配到3个Sub Reactor中
    for (int i = 0; i < 10; ++i)
    {
        // 轮询获取下一个Sub Reactor（round-robin）
        EventLoop* nextLoop = pool.getNextLoop();
        // 跨线程提交任务到Sub Reactor
        // runInLoop会将任务加入目标loop的待执行队列
        nextLoop->runInLoop([nextLoop, i]() {
            std::cout << "[Task " << i << "] Runs in thread id: " << std::this_thread::get_id() 
                      << ", Loop pointer: " << nextLoop << std::endl;
        });
    }

    // 4. 也可以往mainLoop提交任务
    mainLoop.runInLoop([]() {
        std::cout << std::endl << "[Main Task] Runs in main thread id: " << std::this_thread::get_id() << std::endl;
    });

    // 5. 运行2秒后退出
    // 等待所有任务完成执行
    std::this_thread::sleep_for(std::chrono::seconds(2));
    mainLoop.quit();  // 退出主线程的EventLoop

    return 0;
}