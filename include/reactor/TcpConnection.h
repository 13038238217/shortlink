#pragma once
#include <memory>
#include <functional>
#include <string>
#include <random>
#include <netinet/in.h>
#include <any>

#include "Buffer.h"
#include "TimeUtils.h"
#include "InetAddress.h"

class EventLoop;
class Channel;
class HttpContext;

///
/// TCP连接封装类
///
/// 封装一个TCP连接，管理连接的生命周期和数据收发。
/// 采用非阻塞IO模型，配合EventLoop实现Reactor模式。
/// 继承 enable_shared_from_this 用于安全的对象生命周期管理。
/// 内置自适应心跳机制，支持被动检测（业务数据）和主动检测（Ping/Pong）混合模式。
///
class TcpConnection : public std::enable_shared_from_this<TcpConnection>
{
public:
    /// 心跳超时时间（毫秒），超过此时间未收到响应则判定连接异常
    static const int kHeartbeatTimeoutMs;

    /// 默认心跳间隔（毫秒），为超时时间的1/3（推荐值）
    static const int kHeartbeatIntervalMs;

    /// 最小心跳间隔（毫秒），防止心跳过于频繁导致网络风暴
    static const int kMinHeartbeatIntervalMs;

    /// 最大心跳间隔（毫秒），防止心跳间隔过长导致连接检测不及时
    static const int kMaxHeartbeatIntervalMs;

    /// 心跳间隔随机偏移量（毫秒），避免多个连接同时发送心跳
    static const int kRandomOffsetMs;

    /// Ping包标识字符串，用于心跳检测
    static const std::string kPingPacket;

    /// Pong包标识字符串，用于心跳响应
    static const std::string kPongPacket;

    /// 获取线程安全的随机数生成器（线程局部存储）
    /// @return 引用到mt19937随机数生成器
    static std::mt19937 &getRandomGenerator();

    /// 连接建立回调类型
    /// @param conn 指向当前连接的智能指针（shared_from_this）
    using ConnectionCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;

    /// 消息到达回调类型
    /// @param conn 指向当前连接的智能指针
    /// @param buffer 包含接收到数据的输入缓冲区
    using MessageCallback = std::function<void(const std::shared_ptr<TcpConnection> &, Buffer *)>;

    /// 写完成回调类型（所有数据已写入socket）
    /// @param conn 指向当前连接的智能指针
    using WriteCompleteCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;

    /// 连接关闭回调类型
    /// @param conn 指向当前连接的智能指针
    using CloseCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;

    /// 构造函数
    /// @param loop 所属的EventLoop（必须在该loop所在线程调用）
    /// @param fd socket文件描述符（非阻塞模式）
    /// @param name 连接名称（用于日志和调试，建议包含连接ID）
    /// @param localAddr 本地地址
    /// @param peerAddr 对端地址
    TcpConnection(EventLoop *, int, const std::string &, const InetAddress &, const InetAddress &);

    /// 析构函数，关闭socket文件描述符
    ~TcpConnection();

    /// 连接建立完成时调用
    /// 注册Channel到EventLoop，启动心跳检测，触发连接建立回调
    void connectionEstablished();

    /// 连接销毁时调用
    /// 从EventLoop移除Channel，触发连接断开回调
    void connectDestroyed();

    /// 发送数据（线程安全）
    /// 如果不在EventLoop线程，会将任务投递到EventLoop执行
    /// @param message 要发送的字符串
    void send(const std::string &);

    /// 发送数据（线程安全）
    /// 如果不在EventLoop线程，会将任务投递到EventLoop执行
    /// @param data 数据指针
    /// @param len 数据长度
    void send(const char *, size_t);

    /// 优雅关闭连接（线程安全）
    /// 发送TCP FIN包，等待对方关闭，不强制关闭
    void shutdown();

    /// 强制关闭连接（立即断开）
    void forceClose();

    /// 启用心跳检测（默认关闭，HTTP短连接无需心跳，长连接可显式开启）
    void enableHeartbeat() { enableHeartbeat_ = true; }

    /// 设置连接建立回调
    /// @param cb 回调函数
    void setConnectionCallback(ConnectionCallback);
    /// 设置消息到达回调
    /// @param cb 回调函数
    void setMessageCallback(MessageCallback);
    /// 设置写完成回调
    /// @param cb 回调函数
    void setWriteCompleteCallback(WriteCompleteCallback);
    /// 设置连接关闭回调
    /// @param cb 回调函数
    void setCloseCallback(CloseCallback);

    /// 获取所属的EventLoop
    /// @return EventLoop指针
    EventLoop *getLoop();

    /// 获取连接名称
    /// @return 连接名称字符串引用
    const std::string &name();

    /// 获取本地地址
    /// @return 本地地址常量引用
    const InetAddress &localAddress() const;

    /// 获取对端地址
    /// @return 对端地址常量引用
    const InetAddress &peerAddress() const;

    /// 检查连接是否已建立
    /// @return true表示已建立连接
    bool connected() const;

private:
    /// 连接状态枚举
    enum ConnectionState
    {
        kConnecting,    ///< 正在连接中（TCP三次握手进行中）
        kConnected,     ///< 连接已建立（可收发数据）
        kDisconnecting, ///< 正在断开连接（已发送FIN，等待确认）
        kDisconnected   ///< 连接已断开（完全关闭）
    };

    EventLoop *loop_;                  ///< 所属的EventLoop，所有操作必须在该loop线程执行
    int fd_;                           ///< socket文件描述符（非阻塞模式）
    std::string name_;                 ///< 连接名称（用于日志和调试）
    ConnectionState state_;            ///< 当前连接状态
    std::unique_ptr<Channel> channel_; ///< 管理socket事件的Channel
    InetAddress localAddr_;            ///< 本地地址
    InetAddress peerAddr_;             ///< 对端地址

    Buffer inputBuffer_;  ///< 输入缓冲区（存储接收到的数据）
    Buffer outputBuffer_; ///< 输出缓冲区（存储待发送的数据）

    ConnectionCallback connectionCallback_;       ///< 连接状态改变时触发
    MessageCallback messageCallback_;             ///< 收到消息时触发
    WriteCompleteCallback writeCompleteCallback_; ///< 数据写入完成时触发
    CloseCallback closeCallback_;                 ///< 连接关闭时触发

    // 心跳检测相关
    bool enableHeartbeat_ = false;               ///< 是否启用心跳检测，默认关闭（HTTP短连接无需心跳）
    TimeUtils::Timestamp lastMessageTime_;       ///< 最后一次收发消息的时间戳
    TimeUtils::Timestamp lastHeartbeatSendTime_; ///< 最后一次发送心跳的时间戳
    bool heartbeatSent_;                         ///< 是否已发送心跳等待响应
    uint64_t heartbeatTimerId = -1;              ///< 心跳定时器的ID

    // 自适应心跳相关
    int currentHeartbeatIntervalMs_; ///< 当前心跳间隔（毫秒），根据RTT动态调整
    double rttMs_;                   ///< 平滑往返时间（毫秒），用于动态调整心跳间隔
    int consecutiveFailures_;        ///< 连续心跳失败次数（超过阈值则断开）

    /// 在EventLoop线程中发送数据（内部使用）
    /// @param message 要发送的字符串
    void sendInLoop(const std::string &);

    /// 在EventLoop线程中发送数据（内部使用）
    /// @param data 数据指针
    /// @param len 数据长度
    void sendInLoop(const char *, size_t);

    /// 在EventLoop线程中执行关闭操作（内部使用）
    void shutdownInLoop();

    /// 处理读事件（非阻塞读）
    /// 从socket读取数据到inputBuffer_，触发消息回调或心跳处理
    void handleRead();

    /// 处理写事件（非阻塞写）
    /// 将outputBuffer_中的数据写入socket
    void handleWrite();

    /// 处理连接关闭
    /// 清理资源，触发关闭回调
    void handleClose();

    /// 处理错误
    /// 输出错误信息，关闭连接
    void handleError();

    /// 设置连接状态
    /// @param s 新的连接状态
    void setState(ConnectionState);

    /// 启动心跳机制
    /// 添加随机偏移后启动第一个检测周期，避免心跳风暴
    void startHeartbeat();

    void cancelHeartbeat();

    /// 调度下一次心跳检查
    /// @param delayMs 延迟毫秒数
    void scheduleHeartbeatCheck(int);

    /// 根据RTT调整心跳间隔
    /// @param success 上次心跳是否成功（false表示超时）
    void adjustHeartbeatInterval(bool);

    /// 发送Ping心跳包
    void sendPing();

    /// 处理心跳响应（Pong）
    /// 计算RTT，更新状态，调整心跳间隔
    void handleHeartbeatResponse();
};