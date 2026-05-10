/**
 * @file EchoServer.h
 * @brief EchoServer类的头文件
 *
 * EchoServer是基于Reactor模式的单线程回显服务器，负责管理监听socket和客户端连接。
 */

#include <memory>
#include <map>

// 前置声明，解决循环依赖
class EventLoop;
class Channel;

/**
 * @class EchoServer
 * @brief 基于Reactor模式的单线程回显服务器
 *
 * EchoServer负责：
 * 1. 创建并管理监听socket
 * 2. 接受新连接
 * 3. 处理客户端数据（回显）
 * 4. 管理所有连接的生命周期
 */
class EchoServer
{
public:
    /**
     * @brief 构造函数
     *
     * @param loop 所属的EventLoop指针
     * @param port 监听端口
     */
    EchoServer(EventLoop *loop, int port);

    /**
     * @brief 析构函数
     *
     * 关闭监听socket
     */
    ~EchoServer();

    /**
     * @brief 启动服务器
     *
     * 开始监听并启用读事件
     */
    void start();

    /**
     * @brief 设置socket为非阻塞模式并添加CLOEXEC标志
     *
     * @param fd 要设置的文件描述符
     * @return 返回设置后的fd
     */
    int setNonBlockAndCloseOnExec(int fd);

private:
    /**
     * @brief 处理新连接
     *
     * 使用accept4接受新连接，创建Channel并注册回调
     */
    void handleAccept();

    /**
     * @brief 处理客户端数据读取
     *
     * 读取数据并回显给客户端
     *
     * @param channel 连接对应的Channel
     */
    void handleRead(std::shared_ptr<Channel> channel);

    /**
     * @brief 处理连接关闭
     *
     * 完整关闭流程：禁用事件、移除Channel、关闭socket、清理map
     *
     * @param channel 要关闭的连接Channel
     */
    void handleClose(std::shared_ptr<Channel> channel);

    /**
     * @brief 处理连接错误
     *
     * 打印错误信息并关闭连接
     *
     * @param channel 发生错误的连接Channel
     */
    void handleError(std::shared_ptr<Channel> channel);

    EventLoop *loop_;                                     ///< 所属的EventLoop
    int port_;                                            ///< 监听端口
    int listenFd_;                                        ///< 监听socket的fd
    std::unique_ptr<Channel> acceptChannel_;              ///< 监听连接的Channel
    std::map<int, std::shared_ptr<Channel>> connections_; ///< 管理所有连接（fd -> Channel）
};