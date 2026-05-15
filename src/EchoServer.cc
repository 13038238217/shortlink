/**
 * @file EchoServer.cc
 * @brief Echo服务器实现，基于主从Reactor多线程模型
 * 
 * 采用经典的主从Reactor模式：
 * - 主Reactor（mainLoop）：负责监听新连接
 * - 从Reactor（subLoop）：负责处理已连接客户端的读写事件
 * - 线程池：管理多个subLoop，实现负载均衡
 */

#include <sys/socket.h>
#include <iostream>
#include <cstring>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "Channel.h"
#include "EventLoop.h"
#include "EchoServer.h"
#include "EventLoopThreadPool.h"

/**
 * @brief EchoServer构造函数
 * @param mainLoop 主事件循环，用于监听新连接
 * @param port 监听端口
 * @param threadNum 从Reactor线程数量
 */
EchoServer::EchoServer(EventLoop *mainLoop, int port, int threadNum)
    : mainLoop_(mainLoop), port_(port), listenFd_(socket(AF_INET, SOCK_STREAM, 0))
{
    // 创建线程池，管理多个subLoop
    threadPool_ = std::make_unique<EventLoopThreadPool>(mainLoop_);
    threadPool_->setThreadNum(threadNum);

    // 检查监听socket创建是否成功
    if (listenFd_ < 0)
    {
        std::cerr << "listenFd_创建失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    // 设置socket选项：允许端口复用
    int opt = 1;
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // 初始化socket地址结构
    struct sockaddr_in addr{};
    addr.sin_addr.s_addr = htonl(INADDR_ANY);  // 监听所有可用接口
    addr.sin_family = AF_INET;                  // IPv4协议
    addr.sin_port = htons(port_);               // 网络字节序端口号

    // 绑定地址到socket
    if (bind(listenFd_, (struct sockaddr *)&addr, sizeof(addr)) < 0)
    {
        std::cerr << "地址绑定失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    // 创建用于accept的Channel，注册到mainLoop
    acceptChannel_ = std::make_unique<Channel>(mainLoop_, listenFd_);
    acceptChannel_->setReadCallback(std::bind(&EchoServer::handleAccept, this));
}
/**
 * @brief EchoServer析构函数
 * 
 * 关闭监听socket，资源清理由智能指针自动处理
 */
EchoServer::~EchoServer()
{
    close(listenFd_);
}

/**
 * @brief 启动Echo服务器
 * 
 * 启动流程：
 * 1. 启动线程池，创建所有subLoop
 * 2. 开始监听socket
 * 3. 启用acceptChannel的读事件，等待新连接
 */
void EchoServer::start()
{
    // 启动线程池（创建subLoop线程）
    threadPool_->start();

    // 开始监听，backlog设置为1024
    if (listen(listenFd_, 1024) < 0)
    {
        std::cerr << "监听失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }

    // 启用读事件，开始接收新连接
    acceptChannel_->enableReading();

    // 输出启动信息
    std::cout << "=== 主从Reactor多线程Echo服务启动 ===" << std::endl;
    std::cout << "监听接口： " << port_ << std::endl;
    std::cout << "主Reactor线程ID：" << std::this_thread::get_id() << std::endl;
    std::cout << "Sub Reactor数量：" << threadPool_->getAllLoops().size() << std::endl;
    std::cout << "=================================" << std::endl
              << std::endl;
}

/**
 * @brief 处理新连接（主Reactor回调）
 * 
 * 使用accept4创建非阻塞socket，并将连接分配到subLoop处理
 */
void EchoServer::handleAccept()
{
    struct sockaddr_in clientAddr;
    socklen_t clientAddrLen = sizeof(clientAddr);

    // accept4创建非阻塞socket，并设置CLOEXEC标志
    int connFd = accept4(listenFd_, (struct sockaddr *)&clientAddr, &clientAddrLen,
                         SOCK_NONBLOCK | SOCK_CLOEXEC);

    if (connFd >= 0)
    {
        // 打印新连接信息
        std::cout << "[主Reactor]： 新连接：" << inet_ntoa(clientAddr.sin_addr)
                  << ":" << ntohs(clientAddr.sin_port) << ",fd=" << connFd << std::endl;

        // 通过轮询策略获取下一个subLoop
        EventLoop *subLoop = threadPool_->getNextLoop();
        std::cout << "[主Reactor]： 分配fd=" << connFd << " 到[Sub Reactor]: " << subLoop
                  << std::endl;

        // 在subLoop线程中注册新连接
        subLoop->runInLoop([this, connFd, subLoop]()
                           {
            // 创建连接Channel，绑定到subLoop
            std::shared_ptr<Channel> connChannel = std::make_shared<Channel>(subLoop, connFd);
            // 保存连接到map中
            connections_[connFd] = connChannel;

            // 设置回调函数
            connChannel->setReadCallback(std::bind(&EchoServer::handleRead, this, connChannel));
            connChannel->setCloseCallback(std::bind(&EchoServer::handleClose, this, connChannel));
            connChannel->setErrorCallback(std::bind(&EchoServer::handleError, this, connChannel));

            // 启用读事件监听
            connChannel->enableReading();
            std::cout << "[Sub Reactor]： 连接fd=" << connFd << "已注册到线程："
                      << std::this_thread::get_id() << std::endl;
        });
    }
    else
    {
        // EAGAIN/EWOULDBLOCK是正常的非阻塞accept返回，无需报错
        if (errno != EAGAIN && errno != EWOULDBLOCK)
        {
            std::cerr << "accept失败：" << std::strerror(errno);
        }
    }
}

/**
 * @brief 处理客户端数据读取（Sub Reactor回调）
 * 
 * 读取客户端数据并原样回显（Echo）
 * @param channel 连接对应的Channel
 */
void EchoServer::handleRead(std::shared_ptr<Channel> channel)
{
    std::string buf(1024, '0');  // 1KB缓冲区
    int fd = channel->fd();

    // 读取客户端数据
    ssize_t n = recv(fd, buf.data(), buf.capacity(), 0);

    if (n > 0)
    {
        // 打印收到的数据
        std::cout << "[Sub Reactor]线程： " << std::this_thread::get_id()
                  << " 收到fd= " << fd << " 的数据：" << buf.substr(0, n) << std::endl;

        // 原样回写（Echo）
        write(fd, buf.data(), n);
    }
    else if (n == 0)
    {
        // 客户端主动关闭连接
        handleClose(channel);
    }
    else
    {
        // 读取错误（非EAGAIN/EWOULDBLOCK）
        if (errno != EAGAIN && errno != EWOULDBLOCK)
        {
            std::cerr << "read失败：" << std::strerror(errno);
            handleError(channel);
        }
    }
}

/**
 * @brief 处理连接关闭（Sub Reactor回调）
 * 
 * 清理连接资源：禁用事件、从EventLoop移除、关闭socket、从map中删除
 * @param channel 连接对应的Channel
 */
void EchoServer::handleClose(std::shared_ptr<Channel> channel)
{
    int fd = channel->fd();
    std::cout << "[Sub Reactor]： 线程" << std::this_thread::get_id()
              << "关闭连接fd=" << fd << std::endl;

    // 获取所属的subLoop
    EventLoop *subLoop = channel->ownerLoop();
    // 断言确保在正确的线程中执行
    subLoop->assertInLoopThread();

    // 禁用所有事件
    channel->disableAll();
    // 从EventLoop中移除Channel
    subLoop->removeChannel(channel.get());
    // 关闭socket
    close(fd);
    // 从连接map中删除
    connections_.erase(fd);
}

/**
 * @brief 处理连接错误（Sub Reactor回调）
 * 
 * 记录错误信息并关闭连接
 * @param channel 连接对应的Channel
 */
void EchoServer::handleError(std::shared_ptr<Channel> channel)
{
    int fd = channel->fd();
    std::cerr << "[Sub Reactor]： 线程" << std::this_thread::get_id()
              << "连接fd=" << fd << "发生错误" << std::endl;

    // 错误处理：关闭连接
    handleClose(channel);
}