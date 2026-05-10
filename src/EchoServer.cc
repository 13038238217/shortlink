/**
 * @file EchoServer.cc
 * @brief EchoServer类的实现文件
 *
 * EchoServer是一个基于Reactor模式的单线程回显服务器，负责：
 * 1. 创建并管理监听socket
 * 2. 接受新连接
 * 3. 处理客户端数据（回显）
 * 4. 管理连接生命周期
 */

#include <sys/socket.h>
#include <iostream>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <string>

#include "EchoServer.h"
#include "Channel.h"
#include "EventLoop.h"

/**
 * @brief EchoServer构造函数
 *
 * 初始化步骤：
 * 1. 创建监听socket
 * 2. 设置非阻塞和CLOEXEC标志
 * 3. 设置地址复用选项
 * 4. 绑定地址和端口
 * 5. 创建监听Channel并设置回调
 *
 * @param loop 所属的EventLoop指针
 * @param port 监听端口
 * @exception 如果socket创建或bind失败，打印错误并退出
 */
EchoServer::EchoServer(EventLoop *loop, int port)
    : loop_(loop), port_(port),
      listenFd_(socket(AF_INET, SOCK_STREAM, 0))
{
    // 检查socket创建是否成功
    if (listenFd_ < 0)
    {
        std::cerr << "socket creat failed" << strerror(errno);
        exit(EXIT_FAILURE);
    }

    // 设置非阻塞模式和CLOEXEC标志
    setNonBlockAndCloseOnExec(listenFd_);

    // 地址复用：允许端口快速重用
    int opt = 1;
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // 设置地址结构
    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY); // 监听所有接口
    addr.sin_port = htons(port_);             // 转换为网络字节序

    // 绑定地址
    if (bind(listenFd_, (struct sockaddr *)&addr, sizeof(addr)) < 0)
    {
        std::cerr << "bind failed" << std::endl;
        exit(EXIT_FAILURE);
    }

    // 创建监听Channel，用于处理新连接
    acceptChannel_ = std::make_unique<Channel>(loop_, listenFd_);
    acceptChannel_->setReadCallback(std::move(std::bind(&EchoServer::handleAccept, this)));
}

/**
 * @brief EchoServer析构函数
 *
 * 关闭监听socket，释放资源
 */
EchoServer::~EchoServer()
{
    close(listenFd_);
}

/**
 * @brief 启动服务器
 *
 * 开始监听socket，并启用读事件监听
 *
 * @exception 如果listen失败，打印错误并退出
 */
void EchoServer::start()
{
    // 开始监听，backlog设为1024
    if (listen(listenFd_, 1024) < 0)
    {
        std::cerr << "listen failed" << std::endl;
        exit(EXIT_FAILURE);
    }

    // 启用监听socket的读事件
    acceptChannel_->enableReading();
    std::cout << "EchoServer start, listen on port" << port_ << std::endl;
}

/**
 * @brief 设置socket为非阻塞模式并添加CLOEXEC标志
 *
 * @param fd 要设置的文件描述符
 * @return 返回设置后的fd
 */
int EchoServer::setNonBlockAndCloseOnExec(int fd)
{
    // 获取当前flags
    int flags = fcntl(fd, F_GETFL, 0);
    // 设置非阻塞和CLOEXEC标志
    fcntl(fd, F_SETFL, flags | O_NONBLOCK | O_CLOEXEC);
    return fd;
}

/**
 * @brief 处理新连接
 *
 * 使用accept4接受新连接，设置非阻塞和CLOEXEC标志，
 * 创建对应的Channel并注册回调函数。
 */
void EchoServer::handleAccept()
{
    struct sockaddr_in clientAddr{};
    socklen_t clientAddrLen = sizeof(clientAddr);

    // accept4直接设置非阻塞和CLOEXEC标志
    int connFd = accept4(listenFd_, (struct sockaddr *)&clientAddr,
                         &clientAddrLen, SOCK_NONBLOCK | SOCK_CLOEXEC);

    if (connFd >= 0)
    {
        // 打印新连接信息
        std::cout << "New connection from " << inet_ntoa(clientAddr.sin_addr)
                  << ":" << ntohs(clientAddr.sin_port) << ", fd=" << connFd << std::endl;

        // 创建连接Channel
        std::shared_ptr<Channel> connChannel = std::make_shared<Channel>(loop_, connFd);
        connections_[connFd] = connChannel;

        // 设置回调函数
        connChannel->setReadCallback(std::bind(&EchoServer::handleRead, this, connChannel));
        connChannel->setCloseCallback(std::bind(&EchoServer::handleClose, this, connChannel));
        connChannel->setErrorCallback(std::bind(&EchoServer::handleError, this, connChannel));

        // 启用读事件监听
        connChannel->enableReading();
    }
    else
    {
        // 非阻塞accept无新连接是正常情况
        if (errno != EAGAIN && errno != EWOULDBLOCK)
        {
            std::cerr << "accept failed" << std::endl;
        }
    }
}

/**
 * @brief 处理客户端数据读取
 *
 * 读取客户端发送的数据，并回显回去。
 *
 * @param channel 连接对应的Channel
 */
void EchoServer::handleRead(std::shared_ptr<Channel> channel)
{
    std::string buf(1024, '\0'); // 预分配1024字节缓冲区
    int fd = channel->fd();
    ssize_t n = read(fd, buf.data(), buf.capacity());

    if (n > 0)
    {
        // 成功读取数据，打印并回显
        std::cout << "Recv from fd " << fd << ": " << buf << std::endl;
        write(fd, buf.data(), n);
    }
    else if (n == 0)
    {
        // 对端关闭连接
        handleClose(channel);
    }
    else
    {
        // 读取失败
        if (errno != EAGAIN && errno != EWOULDBLOCK)
        {
            std::cerr << "read failed" << std::endl;
            handleError(channel);
        }
        // EAGAIN/EWOULDBLOCK是非阻塞读无数据，正常情况
    }
}

/**
 * @brief 处理连接关闭
 *
 * 关闭连接的完整流程：
 * 1. 禁用所有事件
 * 2. 从EventLoop移除Channel
 * 3. 关闭socket
 * 4. 从连接map中移除
 *
 * @param channel 要关闭的连接Channel
 */
void EchoServer::handleClose(std::shared_ptr<Channel> channel)
{
    int fd = channel->fd();
    std::cout << "Connection closed, fd = " << fd << std::endl;

    // 禁用所有事件监听
    channel->disableAll();
    // 从EventLoop移除
    // loop_->removeChannel(channel.get());
    // 关闭socket
    close(fd);
    // 从连接map中移除
    connections_.erase(fd);
}

/**
 * @brief 处理连接错误
 *
 * 打印错误信息并关闭连接
 *
 * @param channel 发生错误的连接Channel
 */
void EchoServer::handleError(std::shared_ptr<Channel> channel)
{
    int fd = channel->fd();
    std::cerr << "Error occurred on fd = " << fd << std::endl;
    handleClose(channel);
}