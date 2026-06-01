#include <sys/socket.h>
#include <iostream>
#include <cstring>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include "EchoServer.h"
#include "Channel.h"
#include "EventLoopThreadPool.h"
#include "SocketUtils.h"
#include "Buffer.h"
#include "TcpConnection.h"
#include "EventLoop.h"

/**
 * @brief EchoServer构造函数
 *
 * 初始化监听socket，设置非阻塞模式和地址复用，绑定端口，创建accept channel
 *
 * @param mianLoop 主Reactor事件循环
 * @param port 监听端口号
 * @param threadNum Sub Reactor线程池大小，默认0表示单线程模式
 */
EchoServer::EchoServer(EventLoop *mianLoop, int port, int threadNum = 0)
    : mainLoop_(mianLoop), port_(port), listenFd_(socket(AF_INET, SOCK_STREAM, 0)),
      threadPool_(std::make_unique<EventLoopThreadPool>(mianLoop)), nextConnId_(1)
{
    // 创建监听socket失败则退出
    if (listenFd_ < 0)
    {
        std::cerr << "socket创建失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    // 设置socket为非阻塞模式并设置FD_CLOEXEC标志
    SocketUtils::setNonBlockAndCloseOnExec(listenFd_);
    // 开启地址复用，避免TIME_WAIT状态影响重启
    SocketUtils::setReuseAddr(listenFd_);

    // 配置线程池大小
    threadPool_->setThreadNum(threadNum);

    // 设置socket地址结构
    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    // 绑定地址到socket
    if (bind(listenFd_, (struct sockaddr *)&addr, sizeof(addr)) < 0)
    {
        std::cerr << "bind 失败:" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    // 创建用于处理accept事件的Channel，并注册可读回调
    acceptChannel_ = std::make_unique<Channel>(mainLoop_, listenFd_);
    acceptChannel_->setReadCallback([this]()
                                    { handleAccept(); });
}
/**
 * @brief EchoServer析构函数
 *
 * 关闭监听socket
 */
EchoServer::~EchoServer()
{
    close(listenFd_);
}

/**
 * @brief 启动服务器
 *
 * 启动线程池，开始监听端口，启用accept channel的可读事件
 */
void EchoServer::start()
{
    // 启动Sub Reactor线程池
    threadPool_->start();

    // 开始监听，backlog设置为1024
    if (listen(listenFd_, 1024) < 0)
    {
        std::cerr << "listen 失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    // 启用accept channel的可读事件，开始接收连接
    acceptChannel_->enableReading();

    // 输出服务器启动信息
    std::cout << "=== 混合模式心跳检测的主从Reactor多线程Echo服务启动 ===" << std::endl;
    std::cout << "监听端口: " << port_ << std::endl;
    std::cout << "主Reactor线程ID: " << std::this_thread::get_id() << std::endl;
    std::cout << "Sub Reactor数量: " << threadPool_->getAllLoops().size() << std::endl;
    std::cout << "心跳超时时间: " << TcpConnection::kHeartbeatTimeoutMs << "ms" << std::endl;
    std::cout << "基础心跳间隔: " << TcpConnection::kHeartbeatIntervalMs << "ms" << std::endl;
    std::cout << "心跳间隔范围: " << TcpConnection::kMinHeartbeatIntervalMs << "ms ~ " << TcpConnection::kMaxHeartbeatIntervalMs << "ms" << std::endl;
    std::cout << "随机偏移范围: " << TcpConnection::kRandomOffsetMs << "ms" << std::endl;
    std::cout << "心跳协议: PING/PONG" << std::endl;
    std::cout << "检测模式: 混合模式（被动检测+主动检测）" << std::endl;
    std::cout << "防风暴机制: 随机偏移 + 自适应RTT调整 + 连续失败退避 + 空闲检测" << std::endl;
    std::cout << "==============================================================" << std::endl
              << std::endl;
}

/**
 * @brief 处理新的客户端连接（主Reactor调用）
 *
 * 使用accept4接受非阻塞连接，采用轮询方式分配到Sub Reactor，
 * 创建TcpConnection并注册回调函数
 */
void EchoServer::handleAccept()
{
    struct sockaddr_in clientAddr;
    socklen_t clientAddrLen = sizeof(clientAddr);

    // 循环处理所有待接受的连接（边缘触发模式）
    while (true)
    {
        // 使用accept4一次性设置非阻塞和CLOEXEC标志
        int connFd = accept4(listenFd_, (struct sockaddr *)&clientAddr, &clientAddrLen,
                             SOCK_NONBLOCK | SOCK_CLOEXEC); // 使用accept4一次性设置非阻塞和CLOEXEC标志
        if (connFd >= 0)
        {

            // 轮询获取下一个Sub Reactor事件循环
            EventLoop *subLoop = threadPool_->getNextLoop();

            // 生成唯一连接名称
            std::string connName = "connection-" + std::to_string(nextConnId_++);

            // 打印连接信息
            std::cout << "[主Reactor]：新连接：" << inet_ntoa(clientAddr.sin_addr)
                      << "：" << ntohs(clientAddr.sin_port) << ",name= " << connName << std::endl;
            std::cout << "[主Reactor]：分配 " << connName << " 到[Sub Reactor]：" << subLoop << std::endl;

            // 创建TcpConnection对象
            std::shared_ptr<TcpConnection> conn = std::make_shared<TcpConnection>(subLoop, connFd, connName);

            // 将连接加入映射表
            connections_[connName] = conn;

            // 设置连接回调
            conn->setConnectionCallback([this](const std::shared_ptr<TcpConnection> &tcp)
                                        { onConnection(tcp); });

            // 设置消息回调
            conn->setMessageCallback([this](const std::shared_ptr<TcpConnection> &tcp, Buffer *buf)
                                     { onMessage(tcp, buf); });

            // 设置关闭回调
            conn->setCloseCallback([this](const std::shared_ptr<TcpConnection> &tcp)
                                   { onClose(tcp); });

            // 在Sub Reactor线程中执行连接建立
            subLoop->runInLoop([conn]()
                               { conn->connectionEstablished(); });
        }
        else
        {
            // 处理accept错误
            if (errno != EAGAIN && errno != EWOULDBLOCK)
            {
                std::cerr << "accept失败：" << std::strerror(errno) << std::endl;
            }
            else
            {
                // EAGAIN/EWOULDBLOCK表示没有更多连接可接受
                break;
            }
        }
    }
}

/**
 * @brief 连接状态变化回调（Sub Reactor调用）
 *
 * @param conn TCP连接对象
 */
void EchoServer::onConnection(const std::shared_ptr<TcpConnection> &conn)
{
    if (conn->connected())
    {
        std::cout << "[Sub Reactor]：连接" << conn->name() << "已建立，线程ID："
                  << std::this_thread::get_id() << std::endl;
    }
    else
    {
        std::cout << "[Sub Reactor]：连接" << conn->name() << "已关闭，线程ID："
                  << std::this_thread::get_id() << std::endl;
    }
}

/**
 * @brief 消息到达回调（Sub Reactor调用）
 *
 * 实现Echo逻辑：读取所有数据并打印，实际echo需要回写数据
 *
 * @param conn TCP连接对象
 * @param buf 接收缓冲区
 */
void EchoServer::onMessage(const std::shared_ptr<TcpConnection> &conn, Buffer *buf)
{
    // 从缓冲区读取所有数据
    std::string message = buf->retrieveAllAsString();

    // 打印收到的数据信息
    std::cout << "[Sub Reactor]：线程" << std::this_thread::get_id()
              << "收到" << conn->name() << "数据" << message << std::endl;
    conn->send(message);
}

/**
 * @brief 连接关闭回调（Sub Reactor调用）
 *
 * 将removeConnection任务投递到主Reactor线程执行
 *
 * @param conn 即将关闭的TCP连接
 */
void EchoServer::onClose(const std::shared_ptr<TcpConnection> &conn)
{
    // 将连接移除操作投递到主Reactor线程，确保线程安全
    mainLoop_->runInLoop([conn, this]()
                         { removeConnection(conn); });
}

/**
 * @brief 移除连接（主Reactor线程调用）
 *
 * 从连接映射表中删除连接，并在Sub Reactor中销毁连接对象
 *
 * @param conn 要移除的TCP连接
 */
void EchoServer::removeConnection(const std::shared_ptr<TcpConnection> &conn)
{
    // 确保在主Reactor线程中执行
    mainLoop_->assertInLoopThread();

    // 从连接映射表中删除
    connections_.erase(conn->name());

    // 获取连接所属的Sub Reactor
    EventLoop *subLoop = conn->getLoop();

    // 在Sub Reactor线程中执行连接销毁
    subLoop->runInLoop([conn]()
                       { conn->connnectDestroyed(); });
}