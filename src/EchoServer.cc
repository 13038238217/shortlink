#include <iostream>
#include "EchoServer.h"

/// @brief EchoServer构造函数实现
/// 初始化TcpServer并设置回调函数
/// @param loop 事件循环指针
/// @param listenAddr 监听地址
/// @param threadNum 工作线程数
EchoServer::EchoServer(EventLoop *loop, const InetAddress &listenAddr, bool reusePort, int threadNum)
    : server_(loop, listenAddr, reusePort, "EchoServer")
{
    server_.setThreadNum(threadNum);
    server_.setConnectionCallback([this](const std::shared_ptr<TcpConnection> &conn)
                                  { onConnection(conn); });
    server_.setMessageCallback([this](const std::shared_ptr<TcpConnection> &conn, Buffer *buf)
                               { onMessage(conn, buf); });
    server_.setWriteCompleteCallback([this](const std::shared_ptr<TcpConnection> &conn)
                                     { onWriteComplete(conn); });
}

/// @brief 启动Echo服务器
/// 调用底层TcpServer的start方法开始监听
void EchoServer::start()
{
    server_.start();
}

/// @brief 连接状态变化回调处理函数
/// 当客户端连接建立或断开时被调用
/// @param conn TCP连接对象的智能指针
void EchoServer::onConnection(const std::shared_ptr<TcpConnection> &conn)
{
    // if (conn->connected())
    // {
    //     std::cout << "[EchoServer] 连接建立：" << conn->name() << "（"
    //               << conn->peerAddress().IpPort() << "）" << "分配到SubReactor:"
    //               << conn->getLoop()
    //               << std::endl;
    // }
    // else
    // {
    //     std::cout << "[EchoServer] 连接关闭：" << conn->name() << std::endl;
    // }
}

/// @brief 消息到达回调处理函数
/// 从缓冲区读取所有数据并回显给客户端
/// @param conn TCP连接对象的智能指针
/// @param buf 接收到的数据缓冲区
void EchoServer::onMessage(const std::shared_ptr<TcpConnection> &conn, Buffer *buf)
{
    std::string message = buf->retrieveAllAsString();
    std::cout << "[EchoServer] 收到 " << conn->name() << "数据：" << message;
    conn->send(message);
}

void EchoServer::onWriteComplete(const std::shared_ptr<TcpConnection> &conn)
{
    std::cout << "[EchoServer] 已回显给" << conn->name() << std::endl
              << std::endl;
}