#include <cassert>
#include <spdlog/fmt/fmt.h>
#include "Logger.h"
#include "TcpServer.h"
#include "EventLoop.h"
#include "Acceptor.h"
#include "EventLoopThreadPool.h"

/// 构造函数
///
/// 创建 TcpServer 对象，完成以下初始化：
/// 1. 初始化主 EventLoop 和服务器名称
/// 2. 创建 Acceptor 用于监听新连接
/// 3. 创建 EventLoopThreadPool 用于管理工作线程
/// 4. 设置新连接回调，将 Acceptor 接收到的新连接转发给 newConnection()
///
/// @param mainLoop 主 EventLoop（运行在主线程）
/// @param listenAddr 监听地址（包含 IP 和端口）
/// @param name 服务器名称
TcpServer::TcpServer(EventLoop *mainLoop, const InetAddress &listenAddr, const std::string &name,
                     bool reusePort)
    : mainLoop_(mainLoop), name_(name),
      acceptor_(std::make_unique<Acceptor>(mainLoop, listenAddr, reusePort)),
      threadPool_(std::make_unique<EventLoopThreadPool>(mainLoop)),
      started_(false), nextConnId_(1)
{
    // 设置 Acceptor 的新连接回调，当有新连接到达时调用 newConnection
    acceptor_->setNewConnectionCallback([this](int connFd, const InetAddress &peerAddr)
                                        { defauleNewConnection(connFd, peerAddr); });
}

/// 析构函数
///
/// 如果服务器已启动，先调用 stop() 进行清理。
TcpServer::~TcpServer()
{
    if (started_)
    {
        stop();
    }
}

/// 设置工作线程数量
///
/// 必须在 start() 之前调用。
///
/// @param numThreads 工作线程数，0 表示所有 I/O 都在主线程处理
void TcpServer::setThreadNum(int numThreads)
{
    assert(!started_); // 确保在启动前设置
    threadPool_->setThreadNum(numThreads);
}

void TcpServer::setNewConnection(NewConnectionCallback cb)
{
    newConnectionCallback_ = std::move(cb);
}

/// 启动服务器
///
/// 执行以下操作：
/// 1. 设置 started_ 标志为 true
/// 2. 启动线程池
/// 3. 在主 EventLoop 中调度 Acceptor 开始监听
void TcpServer::start()
{
    if (!started_)
    {
        started_ = true;
        threadPool_->start(); // 启动工作线程池
        // 在主 EventLoop 线程中启动监听
        mainLoop_->runInLoop([this]()
                             { acceptor_->listen(); });
    }
}

/// 停止服务器
///
/// 执行以下操作：
/// 1. 设置 started_ 标志为 false
/// 2. 销毁 Acceptor（停止监听）
/// 3. 强制关闭所有活跃连接
/// 4. 销毁线程池
void TcpServer::stop()
{
    if (!started_)
    {
        return;
    }
    started_ = false;

    // 销毁 Acceptor，停止监听
    acceptor_.reset();

    // 强制关闭所有活跃连接
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto &item : connections_)
        {
            item.second->forceClose();
        }
    }

    // 销毁线程池
    threadPool_.reset();
}

/// 设置连接建立/断开回调
/// @param cb 回调函数
void TcpServer::setConnectionCallback(TcpConnection::ConnectionCallback cb)
{
    connectionCallback_ = std::move(cb);
}

/// 设置消息到达回调
/// @param cb 回调函数
void TcpServer::setMessageCallback(TcpConnection::MessageCallback cb)
{
    messageCallback_ = std::move(cb);
}

/// 设置写完成回调
/// @param cb 回调函数
void TcpServer::setWriteCompleteCallback(TcpConnection::WriteCompleteCallback cb)
{
    writeCompleteCallback_ = std::move(cb);
}

/// 获取服务器名称
/// @return 服务器名称的引用
const std::string &TcpServer::name() const
{
    return name_;
}

/// 获取主 EventLoop
/// @return 主 EventLoop 指针
EventLoop *TcpServer::getMainLoop() const
{
    return mainLoop_;
}

/// 处理新连接（由 Acceptor 回调）
///
/// 主从 Reactor 模式的核心逻辑：
/// 1. 从线程池获取一个 Sub Reactor（负载均衡）
/// 2. 生成唯一的连接名称
/// 3. 创建 TcpConnection 对象
/// 4. 注册各类回调函数
/// 5. 在 Sub Reactor 中完成连接建立
///
/// @param connFd 新连接的 socket 文件描述符
/// @param peerAddr 客户端地址
void TcpServer::defauleNewConnection(int connFd, const InetAddress &peerAddr)
{
    mainLoop_->assertInLoopThread(); // 确保在主 EventLoop 线程执行

    // 从线程池获取下一个 EventLoop（负载均衡策略）
    EventLoop *subLoop = threadPool_->getNextLoop();

    // 生成唯一的连接名称
    std::string connName = name_ + "-connection-" + std::to_string(nextConnId_++);

    // 获取本地地址（这里使用占位值，实际应该从 socket 获取）
    InetAddress localAddr(acceptor_->listening() ? InetAddress(0) : InetAddress(0));

    // 创建 TcpConnection 对象，绑定到 Sub Reactor
    std::shared_ptr<TcpConnection> conn = std::make_shared<TcpConnection>(subLoop, connFd, connName, localAddr, peerAddr);

    // 将连接添加到连接列表
    connections_[connName] = conn;

    // 设置各类回调函数
    conn->setConnectionCallback(connectionCallback_);
    conn->setMessageCallback(messageCallback_);
    conn->setWriteCompleteCallback(writeCompleteCallback_);

    // 设置连接关闭回调，当连接关闭时移除连接
    conn->setCloseCallback([this](const std::shared_ptr<TcpConnection> &conn)
                           { removeConnection(conn); });

    // 如果设置了新连接回调，调用它
    if (newConnectionCallback_)
    {
        newConnectionCallback_(conn);
    }

    // 在 Sub Reactor 线程中完成连接建立
    subLoop->runInLoop([conn]()
                       { conn->connectionEstablished(); });
    LOG_INFO("[{}] 连接建立：{}（{}）已分配到SubReactor:{}", name_, connName, peerAddr.IpPort(), fmt::ptr(subLoop));
}

/// 移除连接（线程安全）
///
/// 将移除操作调度到主 EventLoop 线程执行，确保线程安全。
///
/// @param conn 要移除的连接
void TcpServer::removeConnection(const std::shared_ptr<TcpConnection> &conn)
{
    mainLoop_->runInLoop([this, conn]()
                         { 
                            connections_.erase(conn->name());
                            removeConnectionInLoop(conn);
                            LOG_INFO("[{}] 连接关闭：{}", name_.c_str(), conn->name().c_str()); });
}

/// 在主 EventLoop 线程中移除连接
///
/// 执行实际的连接清理工作：
/// 1. 从连接列表中移除
/// 2. 在连接所属的 Sub Reactor 中执行连接销毁
///
/// @param conn 要移除的连接
void TcpServer::removeConnectionInLoop(const std::shared_ptr<TcpConnection> &conn)
{
    // 获取连接所属的 Sub Reactor
    EventLoop *subLoop = conn->getLoop();

    // 在 Sub Reactor 线程中执行连接销毁
    subLoop->runInLoop([conn]()
                       { conn->connectDestroyed(); });
}