#pragma once
#include <memory>
#include <map>

class TcpConnection;
class Buffer;
class EventLoop;
class EventLoopThreadPool;
class Channel;

/**
 * @brief Echo服务器类，实现TCP回显服务
 * 
 * EchoServer是一个基于Reactor模式的TCP服务器实现，
 * 负责监听端口、接收客户端连接，并将收到的数据原样回显给客户端。
 */
class EchoServer
{
public:
    /**
     * @brief 构造函数
     * @param loop 主事件循环（用于监听socket）
     * @param port 监听端口号
     * @param threadNum 工作线程池大小
     */
    EchoServer(EventLoop *, int, int);
    
    /**
     * @brief 析构函数
     */
    ~EchoServer();
    
    /**
     * @brief 启动服务器
     * 
     * 初始化线程池并开始监听客户端连接
     */
    void start();

private:
    /**
     * @brief 处理新的客户端连接
     * 
     * 当有新的客户端连接到来时被调用，接受连接并创建TcpConnection
     */
    void handleAccept();
    
    /**
     * @brief 连接建立回调
     * @param conn 新建立的TCP连接
     * 
     * 在TCP连接建立成功后被调用
     */
    void onConnection(const std::shared_ptr<TcpConnection> &);
    
    /**
     * @brief 消息到达回调
     * @param conn 收到消息的TCP连接
     * @param buf 包含消息数据的缓冲区
     * 
     * 当从客户端收到数据时被调用，实现echo逻辑
     */
    void onMessage(const std::shared_ptr<TcpConnection> &, Buffer*);
    
    /**
     * @brief 连接关闭回调
     * @param conn 即将关闭的TCP连接
     * 
     * 在TCP连接关闭时被调用
     */
    void onClose(const std::shared_ptr<TcpConnection> &);
    
    /**
     * @brief 移除连接
     * @param conn 要移除的TCP连接
     * 
     * 从连接映射表中移除指定连接
     */
    void removeConnection(const std::shared_ptr<TcpConnection> &);

    EventLoop *mainLoop_;                    ///< 主事件循环，用于监听listen socket
    std::unique_ptr<EventLoopThreadPool> threadPool_; ///< 工作线程池，处理客户端连接
    int port_;                               ///< 监听端口号
    int listenFd_;                           ///< 监听socket文件描述符
    std::unique_ptr<Channel> acceptChannel_; ///< 用于处理accept事件的Channel
    std::map<std::string, std::shared_ptr<TcpConnection>> connections_; ///< 存储所有活跃连接
    int nextConnId_;                         ///< 下一个连接ID，用于生成唯一连接标识
};