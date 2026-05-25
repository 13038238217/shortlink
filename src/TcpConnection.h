#pragma once
#include <memory>
#include <functional>
#include <string>

#include "Buffer.h"

class EventLoop;
class Channel;

/// TCP连接封装类
///
/// 封装一个TCP连接，管理连接的生命周期和数据收发。
/// 采用非阻塞IO模型，配合EventLoop实现Reactor模式。
/// 继承 enable_shared_from_this 用于安全的对象生命周期管理。
class TcpConnection : public std::enable_shared_from_this<TcpConnection>
{
public:
    /// 连接建立回调类型
    /// @param shared_from_this() 指向当前连接的智能指针
    using ConnectionCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;

    /// 消息到达回调类型
    /// @param shared_from_this() 指向当前连接的智能指针
    /// @param Buffer* 包含接收到数据的输入缓冲区
    using MessageCallback = std::function<void(const std::shared_ptr<TcpConnection> &, Buffer *)>;

    /// 写完成回调类型
    /// @param shared_from_this() 指向当前连接的智能指针
    using WriteCompleteCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;

    /// 连接关闭回调类型
    /// @param shared_from_this() 指向当前连接的智能指针
    using CloseCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;

    /// 构造函数
    /// @param loop 所属的EventLoop
    /// @param fd socket文件描述符
    /// @param name 连接名称（用于日志和调试）
    TcpConnection(EventLoop *, int, const std::string &);

    /// 析构函数，关闭socket
    ~TcpConnection();

    /// 连接建立完成时调用，注册到EventLoop
    void connectionEstablished();

    /// 连接销毁时调用，从EventLoop移除
    void connnectDestroyed();

    /// 发送数据（线程安全）
    /// @param message 要发送的字符串
    void send(const std::string &);

    /// 发送数据（线程安全）
    /// @param data 数据指针
    /// @param len 数据长度
    void send(const char *, size_t);

    /// 关闭连接（线程安全）
    void shutdown();

    /// 设置连接建立回调
    void setConnectionCallback(ConnectionCallback);

    /// 设置消息到达回调
    void setMessageCallback(MessageCallback);

    /// 设置写完成回调
    void setWriteCompleteCallback(WriteCompleteCallback);

    /// 设置连接关闭回调
    void setCloseCallback(CloseCallback);

    /// 获取所属的EventLoop
    EventLoop *getLoop();

    /// 获取连接名称
    const std::string &name();

    /// 检查连接是否已建立
    bool connected() const;

private:
    /// 连接状态枚举
    enum ConnectionState
    {
        kConnecting,    ///< 正在连接中
        kConnected,     ///< 连接已建立
        kDisconnecting, ///< 正在断开连接
        kDisconnected   ///< 连接已断开
    };

    EventLoop *loop_;                  ///< 所属的EventLoop
    int fd_;                           ///< socket文件描述符
    std::string name_;                 ///< 连接名称
    ConnectionState state_;            ///< 当前连接状态
    std::unique_ptr<Channel> channel_; ///< 管理socket事件的Channel

    Buffer inputBuffer_;  ///< 输入缓冲区（接收数据）
    Buffer outputBuffer_; ///< 输出缓冲区（待发送数据）

    ConnectionCallback connectionCallback_;       ///< 连接建立回调
    MessageCallback messageCallback_;             ///< 消息到达回调
    WriteCompleteCallback writeCompleteCallback_; ///< 写完成回调
    CloseCallback closeCallback_;                 ///< 连接关闭回调

    /// 在EventLoop线程中发送数据（内部使用）
    void sendInLoop(const std::string &);
    void sendInLoop(const char *, size_t);

    /// 在EventLoop线程中执行关闭操作（内部使用）
    void shutdownInLoop();

    /// 处理读事件（非阻塞读）
    void handleRead();

    /// 处理写事件（非阻塞写）
    void handleWrite();

    /// 处理连接关闭
    void handleClose();

    /// 处理错误
    void handleError();

    /// 设置连接状态
    void setState(ConnectionState);
};