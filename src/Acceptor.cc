#include <cassert>
#include <unistd.h>
#include "Acceptor.h"
#include "Channel.h"
#include "EventLoop.h"
#include "InetAddress.h"

/// 构造函数
///
/// 创建 Acceptor 对象，完成监听 socket 的初始化：
/// 1. 创建非阻塞监听 socket
/// 2. 设置 SO_REUSEADDR 选项（允许快速重用端口）
/// 3. 设置 SO_REUSEPORT 选项（允许多进程/线程绑定同一端口）
/// 4. 绑定到指定监听地址
/// 5. 设置读事件回调（新连接到达时触发 handleRead）
///
/// @param loop 所属的 EventLoop
/// @param listenAddr 监听地址
/// @param reusePort 是否启用 SO_REUSEPORT 选项
Acceptor::Acceptor(EventLoop *loop, const InetAddress &listenAddr, bool reusePort)
    : loop_(loop), listenSocket_(Socket::createNonBlocking()),
      listenChannel_(std::make_unique<Channel>(loop, listenSocket_.fd())),
      listening_(false)
{
    // 启用 SO_REUSEADDR，允许快速重用
    listenSocket_.setReuseAddr(true);
    // 根据参数决定是否启用 SO_REUSEPORT
    listenSocket_.setReusePort(reusePort);
    // 绑定到监听地址
    listenSocket_.bindAddress(listenAddr);
    // 设置读事件回调，当有新连接到达时调用 handleRead
    listenChannel_->setReadCallback([this]()
                                    { handleRead(); });
}

/// 析构函数
///
/// 清理资源，禁用 listenChannel_ 的所有事件监听。
Acceptor::~Acceptor()
{
    listenChannel_->disableAll();
}

/// 开始监听端口
///
/// 将监听 socket 置于 LISTEN 状态，并注册读事件到 EventLoop：
/// 1. 确保在 EventLoop 线程中执行
/// 2. 调用 listen() 系统调用
/// 3. 启用 Channel 的读事件监听
/// 4. 设置 listening_ 标志为 true
void Acceptor::listen()
{
    loop_->assertInLoopThread();      // 确保在所属 EventLoop 线程执行
    assert(!listening_);              // 确保未重复调用
    listenSocket_.listen();           // 调用系统 listen()
    listenChannel_->enableReading();  // 注册读事件
    listening_ = true;                // 更新监听状态
}

/// 设置新连接回调函数
///
/// @param cb 回调函数，当有新连接到达时会被调用
void Acceptor::setNewConnectionCallback(NewConnectionCallback cb)
{
    newConnectionCallback_ = std::move(cb);
}

/// 获取监听状态
///
/// @return 如果正在监听返回 true，否则返回 false
bool Acceptor::listening() const
{
    return listening_;
}

/// 处理读事件（新连接到达）
///
/// 当监听 socket 变为可读时被 Channel 调用，负责接受所有待处理的新连接：
/// 1. 确保在 EventLoop 线程中执行
/// 2. 循环调用 accept() 接受新连接（ET 模式下必须循环处理）
/// 3. 如果注册了 newConnectionCallback_，将新连接传递给上层处理
/// 4. 如果没有注册回调，直接关闭新连接的 socket
///
/// @note 采用循环 accept 是为了处理 ET（边缘触发）模式下的批量连接到达场景
void Acceptor::handleRead()
{
    loop_->assertInLoopThread();

    InetAddress peerAddr;  // 用于存储客户端地址

    // 循环 accept，处理所有待处理的新连接（ET 模式必须循环）
    while (true)
    {
        // 接受新连接，peerAddr 会被填入客户端地址
        int connFd = listenSocket_.accept(peerAddr);

        if (connFd >= 0)
        {
            // 成功接受连接
            if (newConnectionCallback_)
            {
                // 调用回调函数，将新连接传递给上层（如 TcpServer）
                newConnectionCallback_(connFd, peerAddr);
            }
            else
            {
                // 没有注册回调，直接关闭连接
                close(connFd);
            }
        }
        else
        {
            // accept 返回负数，表示没有更多待处理连接或出错
            break;
        }
    }
}