#pragma once

#include <string>
#include <memory>
#include <mutex>
#include <map>
#include <netinet/in.h>
#include "TcpConnection.h"
#include "Acceptor.h"

class EventLoop;
class EventLoopThreadPool;

/// TcpServer 类实现了一个高性能的 TCP 服务器
///
/// 采用主从 Reactor 模式（Main-Sub Reactor Pattern）：
/// - Main Reactor：运行在主线程，负责监听和接受新连接
/// - Sub Reactor：运行在工作线程池，负责处理已建立连接的 I/O
///
/// 主要职责：
/// 1. 管理 Acceptor 监听端口
/// 2. 管理 EventLoopThreadPool 线程池
/// 3. 维护活跃连接列表
/// 4. 转发连接/消息/写完成事件到业务层
/// 5. 给Acceptor，TcpConnection设置回调
class TcpServer
{
public:
    /// 构造函数
    ///
    /// 创建 TcpServer 对象，初始化主 EventLoop 和 Acceptor。
    ///
    /// @param loop 主 EventLoop（运行在主线程）
    /// @param listenAddr 监听地址（包含 IP 和端口）
    /// @param name 服务器名称（用于标识和日志）
    TcpServer(EventLoop *loop, const InetAddress &listenAddr, const std::string &name = "TcpServer", bool reusePort = true);

    /// 析构函数
    ~TcpServer();

    /// 设置工作线程数量
    ///
    /// @param numThreads 工作线程数，0 表示所有 I/O 都在主线程处理
    void setThreadNum(int numThreads);

    /// 设置新连接回调（传递已创建的 TcpConnection）
    /// @param cb 回调函数，参数为已创建的 TcpConnection 智能指针
    using NewConnectionCallback = std::function<void(const std::shared_ptr<TcpConnection>&)>;
    void setNewConnection(NewConnectionCallback cb);

    /// 启动服务器
    ///
    /// 启动 Acceptor 监听端口，并初始化线程池。
    void start();

    /// 停止服务器
    ///
    /// 停止监听并关闭所有连接。
    void stop();

    /// 设置连接建立/断开回调
    /// @param cb 回调函数
    void setConnectionCallback(TcpConnection::ConnectionCallback cb);

    /// 设置消息到达回调
    /// @param cb 回调函数
    void setMessageCallback(TcpConnection::MessageCallback cb);

    /// 设置写完成回调
    /// @param cb 回调函数
    void setWriteCompleteCallback(TcpConnection::WriteCompleteCallback cb);

    /// 获取服务器名称
    /// @return 服务器名称的引用
    const std::string &name() const;

    /// 获取主 EventLoop
    /// @return 主 EventLoop 指针
    EventLoop *getMainLoop() const;

private:
    /// 处理新连接（由 Acceptor 回调）
    ///
    /// 当有新连接到达时，从线程池选择一个 EventLoop 创建 TcpConnection。
    ///
    /// @param sockfd 新连接的 socket 文件描述符
    /// @param peerAddr 客户端地址
    void defauleNewConnection(int sockfd, const InetAddress &peerAddr);

    /// 移除连接（线程安全）
    ///
    /// 将移除操作调度到主 EventLoop 线程执行。
    ///
    /// @param conn 要移除的连接
    void removeConnection(const std::shared_ptr<TcpConnection> &conn);

    /// 在主 EventLoop 线程中移除连接
    ///
    /// 实际执行连接清理和从连接列表中移除的操作。
    ///
    /// @param conn 要移除的连接
    void removeConnectionInLoop(const std::shared_ptr<TcpConnection> &conn);

    EventLoop *mainLoop_;                             ///< 主 EventLoop（主线程）
    std::string name_;                                ///< 服务器名称
    std::unique_ptr<Acceptor> acceptor_;              ///< 用于监听新连接
    std::unique_ptr<EventLoopThreadPool> threadPool_; ///< 工作线程池
    bool started_;                                    ///< 服务器是否已启动
    int nextConnId_;                                  ///< 下一个连接 ID（用于生成唯一连接名）
    int port_;                                        ///< 监听端口

    std::mutex mutex_;                                                  ///< 保护 connections_ 的互斥锁
    std::map<std::string, std::shared_ptr<TcpConnection>> connections_; ///< 活跃连接列表

    TcpConnection::ConnectionCallback connectionCallback_;       ///< 连接建立/断开回调
    TcpConnection::MessageCallback messageCallback_;             ///< 消息到达回调
    TcpConnection::WriteCompleteCallback writeCompleteCallback_; ///< 写完成回调
    NewConnectionCallback newConnectionCallback_;                ///< 新连接回调（传递已创建的连接）
};