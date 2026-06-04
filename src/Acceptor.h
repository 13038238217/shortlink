#pragma once

#include <memory>
#include <functional>
#include "socket.h"

class Channel;
class EventLoop;
class InetAddress;

/// Acceptor 类负责监听 TCP 端口并接受新连接
///
/// 在 Reactor 模式中，Acceptor 是主 Reactor 的核心组件之一，
/// 负责监听指定端口，当有新连接到达时调用回调函数通知上层（如 TcpServer）。
/// 给listenChannel设置读回调
/// 
/// @note Acceptor 通常运行在主 EventLoop 线程中
class Acceptor
{
public:
    /// 新连接回调函数类型
    ///
    /// 当有新连接到达时，Acceptor 会调用此回调，参数为：
    /// @param sockfd 新连接的 socket 文件描述符
    /// @param peerAddr 客户端的地址信息
    using NewConnectionCallback = std::function<void(int, const InetAddress &)>;

    /// 构造函数
    ///
    /// 创建 Acceptor 对象，初始化监听 socket 并绑定到指定地址。
    ///
    /// @param loop 所属的 EventLoop
    /// @param listenAddr 监听地址（包含 IP 和端口）
    /// @param reuseport 是否启用 SO_REUSEPORT 选项（允许多个进程/线程绑定同一端口）
    Acceptor(EventLoop *, const InetAddress &, bool reuseport = true);

    /// 析构函数
    ~Acceptor();

    /// 开始监听端口
    ///
    /// 将 listenSocket_ 置于监听状态，并注册读事件到 EventLoop，
    /// 当有新连接到达时触发 handleRead()。
    void listen();

    /// 设置新连接回调函数
    ///
    /// @param cb 回调函数，用于处理新连接
    void setNewConnectionCallback(NewConnectionCallback);

    /// 获取监听状态
    ///
    /// @return 如果正在监听返回 true，否则返回 false
    bool listening() const;

private:
    /// 处理读事件（新连接到达时被 Channel 调用）
    ///
    /// 调用 accept() 接受新连接，并通过 newConnectionCallback_ 通知上层。
    void handleRead();

    EventLoop *loop_;                             ///< 所属的 EventLoop
    Socket listenSocket_;                         ///< 监听 socket
    std::unique_ptr<Channel> listenChannel_;      ///< 监听 socket 对应的 Channel
    NewConnectionCallback newConnectionCallback_; ///< 新连接回调函数
    bool listening_;                              ///< 是否正在监听
};