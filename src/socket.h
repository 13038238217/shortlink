#pragma once

#include <sys/socket.h>
#include <netinet/in.h>
#include "SocketUtils.h"

class InetAddress;

///
/// Socket 文件描述符封装类
/// 封装 socket 系统调用，提供安全的资源管理和便捷的操作接口
///
class Socket
{
public:
    /// 构造函数：通过已有的文件描述符创建 Socket 对象
    /// @param fd 已创建的 socket 文件描述符
    explicit Socket(int);

    /// 析构函数：关闭 socket 文件描述符
    ~Socket();

    /// 拷贝构造函数：复制 socket 文件描述符（会增加引用计数）
    Socket(const Socket &) = delete;

    /// 拷贝赋值运算符
    Socket &operator=(const Socket &) = delete;

    /// 移动构造函数：转移 socket 文件描述符所有权
    Socket(Socket &&) noexcept;

    /// 移动赋值运算符
    Socket &operator=(Socket &&) noexcept;

    /// 获取 socket 文件描述符
    /// @return 文件描述符
    int fd() const;

    /// 绑定地址到 socket
    /// @param addr 要绑定的网络地址
    void bindAddress(const InetAddress &);

    /// 开始监听连接
    void listen();

    /// 接受新连接
    /// @param peerAddr 输出参数，用于存储客户端地址
    /// @return 新连接的文件描述符，失败返回 -1
    int accept(InetAddress &);

    /// 设置 SO_REUSEADDR 选项
    /// @param on true 启用，false 禁用
    void setReuseAddr(bool);

    /// 设置 SO_REUSEPORT 选项
    /// @param on true 启用，false 禁用
    void setReusePort(bool);

    /// 关闭写端（半关闭）
    void shutdownWrite();

    /// 静态工厂方法：创建非阻塞 socket
    /// @return 非阻塞的 Socket 对象
    static Socket createNonBlocking();

private:
    /// socket 文件描述符
    int fd_;
};