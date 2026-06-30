#pragma once

#include <memory>
#include "TcpServer.h"

class TcpConnection;
class Buffer;
class InetAddress;

/// @brief Echo服务器类，实现简单的TCP回显服务
/// 接收到客户端消息后直接将消息回显给客户端
/// 给TcpServer设置回调
class EchoServer
{
public:
    /// @brief 构造函数
    /// @param loop 事件循环指针
    /// @param listenAddr 监听地址
    /// @param threadNum 工作线程数，默认为0表示单线程模式
    EchoServer(EventLoop *, const InetAddress &, bool reusePort, int threadNum = 0);

    /// @brief 启动服务器，开始监听和处理连接
    void start();

private:
    /// @brief 连接建立/断开回调函数
    /// @param conn TCP连接对象的智能指针
    void onConnection(const std::shared_ptr<TcpConnection> &);

    /// @brief 消息到达回调函数
    /// @param conn TCP连接对象的智能指针
    /// @param buf 接收到的数据缓冲区
    void onMessage(const std::shared_ptr<TcpConnection> &, Buffer *);

    void onWriteComplete(const std::shared_ptr<TcpConnection> &);

    /// TCP服务器实例
    TcpServer tcpServer_;
};