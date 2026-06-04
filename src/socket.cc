#include <unistd.h>
#include <iostream>
#include <cstring>
#include "socket.h"
#include "InetAddress.h"

///
/// 构造函数：通过文件描述符创建 Socket 对象
/// @param fd 已创建的 socket 文件描述符
///
Socket::Socket(int fd) : fd_(fd)
{
}

///
/// 析构函数：关闭 socket 文件描述符
///
Socket::~Socket()
{
    close(fd_);
}

///
/// 移动构造函数：转移 socket 文件描述符所有权
/// @param other 源 Socket 对象，移动后其 fd_ 变为 -1
///
Socket::Socket(Socket &&other) noexcept : fd_(other.fd_)
{
    other.fd_ = -1; // 防止源对象析构时关闭 fd
}

///
/// 移动赋值运算符：转移 socket 文件描述符所有权
/// @param other 源 Socket 对象，移动后其 fd_ 变为 -1
/// @return 移动后的当前对象引用
///
Socket &Socket::operator=(Socket &&other) noexcept
{
    if (this != &other)
    {
        close(fd_);      // 关闭当前 fd
        fd_ = other.fd_; // 转移所有权
        other.fd_ = -1;  // 防止源对象析构时关闭 fd
    }
    return *this;
}

///
/// 获取 socket 文件描述符
/// @return 文件描述符
///
int Socket::fd() const
{
    return fd_;
}

///
/// 绑定地址到 socket
/// @param addr 要绑定的网络地址
/// @throw 绑定失败时输出错误信息并退出程序
///
void Socket::bindAddress(const InetAddress &addr)
{
    // 调用系统 bind 函数，将地址绑定到 socket
    if (::bind(fd_, (const struct sockaddr *)addr.getSockAddr(), sizeof(sockaddr_in)) < 0)
    {
        std::cerr << "bind失败:" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }
}

///
/// 开始监听连接
/// 设置监听队列长度为 SOMAXCONN（系统允许的最大值）
/// @throw 监听失败时输出错误信息并退出程序
///
void Socket::listen()
{
    if (::listen(fd_, SOMAXCONN) < 0)
    {
        std::cerr << "listen失败:" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }
}

///
/// 接受新连接（非阻塞模式）
/// 使用 accept4 同时设置 SOCK_NONBLOCK 和 SOCK_CLOEXEC 标志
/// @param peerAddr 输出参数，用于存储客户端地址
/// @return 新连接的文件描述符，失败（EAGAIN/EWOULDBLOCK）返回 -1
///
int Socket::accept(InetAddress &peerAddr)
{
    sockaddr_in addr{}; // 客户端地址结构体
    socklen_t addrLen = sizeof(addr);

    // 使用 accept4 创建非阻塞且带 CLOEXEC 标志的 socket
    int connFd = ::accept4(fd_, (sockaddr *)&addr, &addrLen, SOCK_NONBLOCK | SOCK_CLOEXEC);

    if (connFd < 0)
    {
        // 非阻塞模式下的正常返回（没有连接可接受）
        if (errno != EAGAIN && errno != EWOULDBLOCK)
        {
            std::cerr << "accept失败:" << std::strerror(errno) << std::endl;
            exit(EXIT_FAILURE);
        }
        else
        {
            return -1;
        }
    }

    // 将客户端地址填入输出参数
    peerAddr = InetAddress(addr);
    return connFd;
}

///
/// 设置 SO_REUSEADDR 选项
/// 允许绑定到已在使用中的地址（TIME_WAIT 状态）
/// @param on true 启用，false 禁用
///
void Socket::setReuseAddr(bool on)
{
    int opt = on ? 1 : 0;
    setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
}

///
/// 设置 SO_REUSEPORT 选项
/// 允许多个进程绑定到同一端口（需要内核支持）
/// @param on true 启用，false 禁用
///
void Socket::setReusePort(bool on)
{
    int opt = on ? 1 : 0;
    setsockopt(fd_, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt));
}

///
/// 关闭写端（半关闭）
/// 发送 TCP FIN 包，通知对方不再发送数据
///
void Socket::shutdownWrite()
{
    ::shutdown(fd_, SHUT_WR);
}

///
/// 静态工厂方法：创建非阻塞 socket
/// 创建时同时设置 SOCK_NONBLOCK 和 SOCK_CLOEXEC 标志
/// @return 非阻塞的 Socket 对象
/// @throw 创建失败时输出错误信息并退出程序
///
Socket Socket::createNonBlocking()
{
    // 创建 IPv4 TCP socket，非阻塞模式，带 CLOEXEC 标志
    int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
    {
        std::cerr << "socket创建失败:" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }
    return Socket(fd);
}