#include <cstring>
#include <cassert>
#include <unistd.h>
#include <sys/socket.h>

#include "Logger.h"
#include "TcpConnection.h"
#include "Channel.h"
#include "SocketUtils.h"
#include "EventLoop.h"
#include "http/HttpContext.h"
/// 心跳超时时间（毫秒），超过此时间未收到响应则判定连接异常
const int TcpConnection::kHeartbeatTimeoutMs = 30000;

/// 默认心跳间隔（毫秒），为超时时间的1/3
const int TcpConnection::kHeartbeatIntervalMs = kHeartbeatTimeoutMs / 3;

/// 最小心跳间隔（毫秒），防止心跳过于频繁
const int TcpConnection::kMinHeartbeatIntervalMs = 5000;

/// 最大心跳间隔（毫秒），防止心跳间隔过长
const int TcpConnection::kMaxHeartbeatIntervalMs = 60000;

/// 心跳间隔随机偏移量（毫秒），避免多个连接同时发送心跳
const int TcpConnection::kRandomOffsetMs = 5000;

/// Ping包标识常量定义
const std::string TcpConnection::kPingPacket = "PING";

/// Pong包标识常量定义
const std::string TcpConnection::kPongPacket = "PONG";

/// 获取线程局部的随机数生成器
///
/// 使用静态局部变量确保线程安全的单例模式，
/// 每个线程拥有独立的随机数生成器实例。
///
/// @return 引用到mt19937随机数生成器
std::mt19937 &TcpConnection::getRandomGenerator()
{
    static std::random_device rd;
    static std::mt19937 gen(rd());
    return gen;
}

/// 构造函数
///
/// 初始化 TCP 连接对象，设置事件回调并配置 socket 为非阻塞模式。
///
/// @param loop 所属的 EventLoop
/// @param fd socket 文件描述符
/// @param name 连接名称（用于日志和调试）
TcpConnection::TcpConnection(EventLoop *loop, int fd, const std::string &name,
                             const InetAddress &localAddr, const InetAddress &peerAddr)
    : loop_(loop), fd_(fd), name_(name), state_(kConnecting),
      channel_(std::make_unique<Channel>(loop, fd)),
      localAddr_(localAddr),
      peerAddr_(peerAddr),
      lastMessageTime_(TimeUtils::now()),
      heartbeatSent_(false),
      heartbeatTimerId(-1),
      currentHeartbeatIntervalMs_(kHeartbeatIntervalMs),
      rttMs_(0),
      consecutiveFailures_(0)
{
    // 设置 Channel 的读事件回调
    channel_->setReadCallback([this]()
                              { handleRead(); });

    // 设置 Channel 的写事件回调
    channel_->setWriteCallback([this]()
                               { handleWrite(); });

    // 设置 Channel 的连接关闭回调
    channel_->setCloseCallback([this]()
                               { handleClose(); });

    // 设置 Channel 的错误事件回调
    channel_->setErrorCallback([this]()
                               { handleError(); });

    // 将 socket 设置为非阻塞模式，并设置 FD_CLOEXEC 标志
    SocketUtils::setNonBlockAndCloseOnExec(fd_);
}

/// 析构函数
///
/// 关闭 socket 文件描述符，释放资源。
TcpConnection::~TcpConnection()
{
    close(fd_);
}

/// 连接建立完成时调用
///
/// 由 TcpServer 在 accept 新连接后调用，完成连接的初始化工作：
/// 1. 确保在 EventLoop 线程中执行
/// 2. 验证状态为 kConnecting
/// 3. 将状态改为 kConnected
/// 4. 启用读事件监听
/// 5. 触发连接建立回调，通知上层应用
void TcpConnection::connectionEstablished()
{
    loop_->assertInLoopThread();
    assert(state_ == kConnecting);
    setState(kConnected);
    channel_->enableReading(); // 开启读事件

    // 启动心跳检测（仅当显式调用 enableHeartbeat() 后才开启）
    if (enableHeartbeat_)
    {
        startHeartbeat();
    }

    // 触发连接建立回调
    if (connectionCallback_)
        connectionCallback_(shared_from_this());
}

/// 连接销毁时调用
///
/// 由 TcpServer 在移除连接时调用，执行连接的清理工作：
/// 1. 确保在 EventLoop 线程中执行
/// 2. 如果状态为 kConnected，改为 kDisconnected
/// 3. 禁用所有事件监听
/// 4. 触发连接回调（可用于清理资源）
void TcpConnection::connectDestroyed()
{
    loop_->assertInLoopThread();
    if (state_ != kDisconnected)
    {
        setState(kDisconnected);
        channel_->disableAll();
    }
    if (connectionCallback_)
        connectionCallback_(shared_from_this());
}

/// 发送数据（线程安全）
///
/// 将字符串消息发送到对端，内部转发到 send(const char*, size_t)。
///
/// @param message 要发送的字符串
void TcpConnection::send(const std::string &message)
{
    send(message.data(), message.size());
}

/// 发送数据（线程安全）
///
/// 在连接已建立的前提下，将数据发送到对端。
/// 如果当前在 EventLoop 线程，直接调用 sendInLoop；
/// 否则将任务调度到 EventLoop 线程执行。
///
/// @param data 数据指针
/// @param len 数据长度
void TcpConnection::send(const char *data, size_t len)
{
    if (state_ != kConnected)
        return;

    if (loop_->isInLoopThread())
    {
        sendInLoop(data, len);
    }
    else
    {
        auto self = shared_from_this();
        loop_->runInLoop([self, data, len]()
                         { self->sendInLoop(std::string(data, len)); });
    }
}

/// 优雅关闭连接（线程安全）
///
/// 将连接状态改为 kDisconnecting，并调度实际的关闭操作到 EventLoop 线程。
/// 如果输出缓冲区还有数据，会等待数据发送完毕后再关闭。
void TcpConnection::shutdown()
{
    if (state_ != kConnected)
    {
        return;
    }
    setState(kDisconnecting);
    auto self = shared_from_this();
    loop_->runInLoop([self]()
                     { self->shutdownInLoop(); });
}
/// 强制关闭连接（立即断开，非优雅关闭）
///
/// 不等待输出缓冲区数据发送，立即断开连接：
/// 1. 将状态设置为 kDisconnected
/// 2. 禁用所有事件监听
/// 3. 触发关闭回调
///
/// @note 与 shutdown() 不同，此函数会立即断开连接，可能导致数据丢失
void TcpConnection::forceClose()
{
    auto self = shared_from_this();
    loop_->runInLoop([self]()
                     {
                         if (self->state_ == kConnected || self->state_ == kDisconnecting)
                         {
                             self->setState(kDisconnected);
                             self->channel_->disableAll();
                             self->closeCallback_(self);
                         } });
}
/// 设置连接建立回调
/// @param cb 回调函数
void TcpConnection::setConnectionCallback(ConnectionCallback cb)
{
    connectionCallback_ = std::move(cb);
}

/// 设置消息到达回调
/// @param cb 回调函数
void TcpConnection::setMessageCallback(MessageCallback cb)
{
    messageCallback_ = std::move(cb);
}

/// 设置写完成回调
/// @param cb 回调函数
void TcpConnection::setWriteCompleteCallback(WriteCompleteCallback cb)
{
    writeCompleteCallback_ = std::move(cb);
}

/// 设置连接关闭回调
/// @param cb 回调函数
void TcpConnection::setCloseCallback(CloseCallback cb)
{
    closeCallback_ = std::move(cb);
}

/// 获取所属的 EventLoop
/// @return EventLoop 指针
EventLoop *TcpConnection::getLoop()
{
    return loop_;
}

/// 获取连接名称
/// @return 连接名称的引用
const std::string &TcpConnection::name()
{
    return name_;
}

const InetAddress &TcpConnection::localAddress() const
{
    return localAddr_;
}
const InetAddress &TcpConnection::peerAddress() const
{
    return peerAddr_;
}
/// 检查连接是否已建立
/// @return 如果连接状态为 kConnected 返回 true，否则返回 false
bool TcpConnection::connected() const
{
    return state_ == kConnected;
}

/// 在 EventLoop 线程中发送数据（string 版本）
///
/// 将 string 转换为 char* 后调用 sendInLoop(const char*, size_t)。
///
/// @param message 要发送的字符串
void TcpConnection::sendInLoop(const std::string &message)
{
    sendInLoop(message.data(), message.size());
}

/// 线程安全的发送函数（非阻塞写核心实现）
///
/// 在 EventLoop 线程中将数据发送到 socket。采用"直接写入 + 缓冲区缓冲"的策略：
/// 1. 如果当前没有正在写且输出缓冲区为空，尝试直接写入 socket（快速路径）
/// 2. 如果一次性写完所有数据，触发 writeCompleteCallback_
/// 3. 如果 socket 不可写（EAGAIN/EWOULDBLOCK）或数据未写完，将剩余数据放入缓冲区
/// 4. 启用写事件监听，等待下次 socket 可写时继续发送（由 handleWrite 处理）
///
/// @param data 要发送的数据指针
/// @param len 数据长度
void TcpConnection::sendInLoop(const char *data, size_t len)
{
    loop_->assertInLoopThread(); // 确保在所属 EventLoop 线程执行
    if (state_ == kDisconnected) // 连接已断开，直接返回
        return;

    ssize_t nwrote = 0;      // 已写入字节数
    size_t remaining = len;  // 剩余未写入字节数
    bool faultError = false; // 是否发生严重错误（非 EAGAIN/EWOULDBLOCK）

    // 快速路径：当前没有正在写且输出缓冲区为空，尝试直接写入
    if (!channel_->isWriting() && outputBuffer_.readableBytes() == 0)
    {
        nwrote = write(fd_, data, len);
        if (nwrote >= 0)
        {
            remaining = len - nwrote;
            // 数据全部发送完毕且注册了写完成回调
            if (remaining == 0 && writeCompleteCallback_)
            {
                writeCompleteCallback_(shared_from_this());
            }
        }
        else
        {
            nwrote = 0;
            // EAGAIN/EWOULDBLOCK 是正常的非阻塞状态，不算错误
            if (errno != EAGAIN && errno != EWOULDBLOCK)
            {
                LOG_ERROR("write 失败：{}", std::strerror(errno));
                faultError = true; // 标记发生严重错误
            }
        }
    }

    // 如果没有严重错误且还有剩余数据未发送
    if (!faultError && remaining > 0)
    {
        // 将剩余数据追加到输出缓冲区
        outputBuffer_.append(data + nwrote, remaining);
        // 如果尚未监听写事件，启用写事件监听
        if (!channel_->isWriting())
        {
            channel_->enableWriteing();
        }
    }
}

/// 在 EventLoop 线程中执行实际的关闭操作
///
/// 执行 TCP 半关闭（SHUT_WR），向对端发送 FIN 包：
/// 1. 确保在 EventLoop 线程中执行
/// 2. 检查是否还有数据正在发送（channel_->isWriting()）
/// 3. 如果没有正在发送的数据，关闭写端（SHUT_WR）
///
/// 注意：如果输出缓冲区还有数据未发送完，不会立即关闭写端，
/// 而是等待 handleWrite 完成数据发送后再执行关闭。
void TcpConnection::shutdownInLoop()
{
    loop_->assertInLoopThread();
    if (!channel_->isWriting())
    {
        ::shutdown(fd_, SHUT_WR);
    }
}

/// 处理读事件回调（非阻塞读核心实现）
///
/// 当 socket 变为可读时被 Channel 调用，负责从 socket 读取数据到输入缓冲区。
/// 这是非阻塞 IO 的关键部分，采用循环读策略（在 Buffer::readFd 内部实现），
/// 直到遇到 EAGAIN/EWOULDBLOCK 才停止读取。
///
/// 根据读取结果触发不同的回调：
/// - n > 0: 成功读取数据，触发 messageCallback_ 通知业务层
/// - n == 0: 对端关闭连接（FIN），触发 handleClose()
/// - n < 0: 读取失败，触发 handleError()
void TcpConnection::handleRead()
{
    loop_->assertInLoopThread(); // 确保在所属 EventLoop 线程执行

    if (state_ == kDisconnected)
        return;

    // 从 socket 读取数据到输入缓冲区
    ssize_t n = inputBuffer_.readFd(fd_);

    // kDisconnecting 状态：已发送 FIN 关闭写端，读端仍打开
    // 此时若对端发送 FIN（n == 0），需要正常关闭连接
    if (state_ == kDisconnecting)
    {
        if (n == 0)
            handleClose();
        return;
    }

    if (inputBuffer_.readableBytes() > 0)
    {
        if (enableHeartbeat_)
        {
            lastMessageTime_ = TimeUtils::now();

            // 检查是否是心跳包 PING
            if (inputBuffer_.readableBytes() >= kPingPacket.size() &&
                std::string(inputBuffer_.peek(), kPingPacket.size()) == kPingPacket)
            {
                inputBuffer_.retrieve(kPingPacket.size());
                LOG_INFO("[收到心跳] 连接 {} 收到PING,回复PONG", name_.c_str());
                send(kPongPacket);
            }
            // 检查是否是心跳响应 PONG
            else if (inputBuffer_.readableBytes() >= kPongPacket.size() &&
                     std::string(inputBuffer_.peek(), kPongPacket.size()) == kPongPacket)
            {
                inputBuffer_.retrieve(kPongPacket.size());
                handleHeartbeatResponse();
            }
        }
        // 普通业务数据，触发消息回调
        else
        {
            messageCallback_(shared_from_this(), &inputBuffer_);
        }
    }

    if (n == 0)
    {
        // 对端发送 FIN，连接正常关闭
        handleClose();
    }
    else if (n < 0)
    {
        // EAGAIN/EWOULDBLOCK 是非阻塞 IO 的正常情况（暂时无数据）
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return;

        LOG_ERROR("read 失败: {}", std::strerror(errno));
        handleError();
    }
}

/// 处理写事件回调（非阻塞写核心实现）
///
/// 当 socket 变为可写时被 Channel 调用，负责将输出缓冲区中的数据发送出去。
/// 这是非阻塞 IO 的关键部分：
/// 1. 尝试将 outputBuffer_ 中的数据写入 socket（ET模式下循环写）
/// 2. 如果全部写完，关闭写事件监听并触发 writeCompleteCallback_
/// 3. 如果连接正在断开中且数据已写完，执行半关闭
///
/// 注意：由于是非阻塞 socket，write() 可能只写入部分数据，剩余数据仍在缓冲区中，
/// 等待下次写事件触发时继续发送。
void TcpConnection::handleWrite()
{
    loop_->assertInLoopThread(); // 确保在所属 EventLoop 线程执行

    // 状态检查：如果连接已断开或正在断开中，不处理写事件
    if (state_ == kDisconnected || state_ == kDisconnecting)
        return;

    // 检查是否注册了写事件（防止重复处理）
    if (channel_->isWriting())
    {
        // ET模式下必须循环写，直到缓冲区为空或遇到EAGAIN
        while (outputBuffer_.readableBytes() > 0)
        {
            // 从输出缓冲区读取数据并写入 socket
            ssize_t n = write(fd_, outputBuffer_.peek(), outputBuffer_.readableBytes());

            if (n > 0)
            {
                // 成功写入 n 字节，从缓冲区中移除已发送的数据
                outputBuffer_.retrieve(n);
            }
            else
            {
                // EAGAIN/EWOULDBLOCK表示发送缓冲区已满，退出循环等待下次触发
                if (errno != EAGAIN && errno != EWOULDBLOCK)
                {
                    // write 失败，记录错误日志
                    LOG_ERROR("write 失败: {}", std::strerror(errno));
                }
                break;
            }
        }

        // 检查输出缓冲区是否已清空
        if (outputBuffer_.readableBytes() == 0)
        {
            // 缓冲区为空，关闭写事件监听（避免不必要的事件触发）
            channel_->disableWriting();

            // 触发写完成回调（通知上层数据已全部发送）
            if (writeCompleteCallback_)
            {
                writeCompleteCallback_(shared_from_this());
            }

            // 如果连接正在断开中（shutdown() 已调用），此时可以真正关闭写端
            if (state_ == kDisconnecting)
            {
                shutdownInLoop();
            }
        }
        // 如果缓冲区还有数据（遇到EAGAIN），保持写事件监听，等待下次可写时继续发送
    }
}

/// 处理连接关闭事件（TCP连接生命周期的最后阶段）
///
/// 当检测到对端关闭连接（FIN）或本地主动关闭时被调用。
/// 负责执行连接的最终清理工作：
/// 1. 确保在 EventLoop 线程中执行
/// 2. 验证当前连接状态（必须是 kConnected 或 kDisconnecting）
/// 3. 将状态设置为 kDisconnected，表示连接已完全关闭
/// 4. 禁用 Channel 的所有事件监听（防止后续事件触发）
/// 5. 触发 closeCallback_ 回调，通知上层（如 EchoServer）移除该连接
///
/// @note 此函数是 TCP 连接关闭的统一入口，无论是对端关闭还是主动关闭都会调用此函数
void TcpConnection::handleClose()
{
    loop_->assertInLoopThread();                              // 确保在所属 EventLoop 线程执行

    // 幂等性检查：同一 epoll 事件可能同时触发 EPOLLHUP/EPOLLERR/EPOLLIN，
    // 导致 handleClose 被多次调用。若连接已关闭，直接返回避免重复处理。
    if (state_ == kDisconnected)
        return;

    assert(state_ == kConnected || state_ == kDisconnecting); // 验证连接状态

    setState(kDisconnected); // 标记连接已断开
    channel_->disableAll();  // 禁用所有事件监听

    cancelHeartbeat(); // 取消心跳定时器

    // 触发关闭回调，通知上层（如 EchoServer）移除连接
    closeCallback_(shared_from_this());
}

/// 处理错误事件
///
/// 当 socket 发生错误时被 Channel 调用，记录错误日志并关闭连接。
void TcpConnection::handleError()
{
    loop_->assertInLoopThread();

    // 状态检查：如果连接已断开，不重复处理错误
    if (state_ == kDisconnected)
        return;

    LOG_ERROR("TcpConnection 报错: {}", std::strerror(errno));
    handleClose();
}

/// 设置连接状态
/// @param s 新的连接状态
void TcpConnection::setState(ConnectionState s)
{
    state_ = s;
}

/// 启动心跳机制
///
/// 在随机延迟后开始第一次心跳检查，避免多个连接同时发送心跳。
void TcpConnection::startHeartbeat()
{
    loop_->assertInLoopThread();

    std::uniform_int_distribution<int> dist(0, kRandomOffsetMs);
    int randomOffset = dist(getRandomGenerator());

    LOG_DEBUG("[第一次心跳设置]，心跳间隔时间为：{}", randomOffset);

    scheduleHeartbeatCheck(randomOffset);
}

void TcpConnection::cancelHeartbeat()
{
    loop_->assertInLoopThread();

    loop_->cancelTimerById(heartbeatTimerId);
}

/// 调度心跳检查定时器
///
/// 该函数负责在指定延迟后执行心跳检查逻辑，实现TCP连接的健康检测。
/// 心跳检查逻辑分为三种情况：
/// 1. 已发送心跳但未收到响应：累计失败次数，达到3次则强制关闭连接
/// 2. 最近有数据传输：跳过本次心跳，重置失败计数
/// 3. 需要发送心跳：发送PING包，设置更长的超时等待时间(1.5倍间隔)
///
/// @param delayMs 延迟毫秒数，之后执行心跳检查
void TcpConnection::scheduleHeartbeatCheck(int delayMs)
{
    auto self = shared_from_this();
    heartbeatTimerId = loop_->runAfter(delayMs, [self]()
                                       {
                        if (self->state_ == kConnected)
                        {
                            // 计算距离上次数据接收的时间间隔
                            int64_t timeSinceLastData = TimeUtils::TimeDiffMs(TimeUtils::now(), self->lastMessageTime_);

                            // 情况1：已发送心跳包但未收到响应（超时）
                            if (self->heartbeatSent_)
                            {
                                self->consecutiveFailures_++;
                                LOG_DEBUG("[心跳超时] 连接 {} 未收到心跳响应(连续失败：{})", self->name_.c_str(), self->consecutiveFailures_);

                                if (self->consecutiveFailures_ >= 3)
                                {
                                    LOG_DEBUG("[心跳失败] 连接 {} 连续失败3次，强制关闭", self->name_.c_str());
                                    self->forceClose();
                                }
                                else
                                {
                                    self->adjustHeartbeatInterval(true);
                                    self->scheduleHeartbeatCheck(self->currentHeartbeatIntervalMs_);
                                }
                            }
                            // 情况2：最近有数据传输，无需发送心跳
                            else if (timeSinceLastData < self->currentHeartbeatIntervalMs_)
                            {
                                LOG_DEBUG("[心跳跳过] 连接 {} 最近{}ms有数据，跳过心跳", self->name_.c_str(), timeSinceLastData);
                                self->consecutiveFailures_ = 0;
                                self->scheduleHeartbeatCheck(self->currentHeartbeatIntervalMs_);
                            }
                            // 情况3：需要发送心跳包
                            else
                            {
                                self->sendPing();
                                self->consecutiveFailures_ = 0;
                                // 等待响应的时间设为心跳间隔的1.5倍
                                self->scheduleHeartbeatCheck(self->currentHeartbeatIntervalMs_ * 1.5);
                            }
                        } });
}

/// 根据网络状况动态调整心跳间隔
///
/// 心跳失败时增大间隔，成功时根据RTT自适应调整：
/// - 失败时：间隔翻倍（不超过最大值）
/// - 成功时：如果RTT>1000ms，增大间隔；如果RTT<200ms，减小间隔
///
/// @param isFailure 上次心跳是否失败
void TcpConnection::adjustHeartbeatInterval(bool isFailure)
{
    if (isFailure)
    {
        // 失败时间隔翻倍，不超过最大值
        currentHeartbeatIntervalMs_ = std::min(currentHeartbeatIntervalMs_ * 2, kMaxHeartbeatIntervalMs);
        LOG_DEBUG("[心跳调整] 连接 {} 心跳间隔调整为 {}ms (失败)", name_.c_str(), currentHeartbeatIntervalMs_);
    }
    else
    {
        // 根据RTT动态调整
        if (rttMs_ > 1000)
        {
            // RTT较大，增大心跳间隔
            currentHeartbeatIntervalMs_ = std::min(currentHeartbeatIntervalMs_ + 2000, kMaxHeartbeatIntervalMs);
        }
        else if (rttMs_ < 200 && currentHeartbeatIntervalMs_ > kMinHeartbeatIntervalMs)
        {
            // RTT较小且当前间隔大于最小值，减小间隔
            currentHeartbeatIntervalMs_ = std::max(currentHeartbeatIntervalMs_ - 1000, kMinHeartbeatIntervalMs);
        }
        LOG_DEBUG("[心跳调整] 连接 {} 心跳间隔调整为 {}ms (RTT: {:.1f}ms)", name_.c_str(), currentHeartbeatIntervalMs_, rttMs_);
    }
}

/// 发送Ping心跳包
///
/// 设置心跳发送标志，记录发送时间，然后发送PING包。
void TcpConnection::sendPing()
{
    heartbeatSent_ = true;
    lastHeartbeatSendTime_ = TimeUtils::now();
    LOG_DEBUG("[发送心跳] 连接 {} 发送PING (间隔: {}ms)", name_.c_str(), currentHeartbeatIntervalMs_);
    send(kPingPacket);
}

/// 处理心跳响应（Pong）
///
/// 收到PONG响应时更新状态，计算RTT并进行指数移动平均滤波，
/// 然后根据RTT调整心跳间隔。
void TcpConnection::handleHeartbeatResponse()
{
    heartbeatSent_ = false;
    lastMessageTime_ = TimeUtils::now();

    // 计算当前RTT
    int64_t currentRtt = TimeUtils::TimeDiffMs(TimeUtils::now(), lastHeartbeatSendTime_);

    // 指数移动平均滤波：rtt = 0.7 * 旧rtt + 0.3 * 当前rtt
    rttMs_ = (rttMs_ * 0.7) + (currentRtt * 0.3);

    LOG_DEBUG("[收到心跳响应] 连接 {} 收到PONG (RTT: {}ms, 平滑RTT: {}ms)", name_.c_str(), currentRtt, static_cast<int>(rttMs_));

    // 根据RTT调整心跳间隔
    adjustHeartbeatInterval(false);
}