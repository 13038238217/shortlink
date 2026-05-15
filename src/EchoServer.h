/**
 * @file EchoServer.h
 * @brief Echo服务器类头文件，基于主从Reactor多线程模型
 * 
 * 采用经典的主从Reactor模式实现高并发网络服务：
 * - 主Reactor（mainLoop）：负责监听新连接
 * - 从Reactor（subLoop）：负责处理已连接客户端的读写事件
 * - 线程池：管理多个subLoop，实现负载均衡
 */
#pragma once

#include <memory>
#include <map>

class Channel;
class EventLoop;
class EventLoopThreadPool;

/**
 * @class EchoServer
 * @brief Echo服务器类，实现简单的回显服务
 * 
 * 接收客户端数据并原样回显，采用主从Reactor模式实现多线程并发处理。
 */
class EchoServer
{
public:
    /**
     * @brief 构造函数
     * @param mainLoop 主事件循环，用于监听新连接
     * @param port 监听端口号
     * @param threadNum 从Reactor线程数量，默认为0（单线程模式）
     */
    EchoServer(EventLoop *mainLoop, int port, int threadNum = 0);

    /**
     * @brief 析构函数
     */
    ~EchoServer();

    /**
     * @brief 启动服务器
     * 
     * 启动线程池并开始监听客户端连接
     */
    void start();

private:
    /**
     * @brief 处理新连接（主Reactor回调）
     * 
     * 接受客户端连接并将其分配到subLoop处理
     */
    void handleAccept();

    /**
     * @brief 处理客户端数据读取（Sub Reactor回调）
     * @param channel 连接对应的Channel对象
     */
    void handleRead(std::shared_ptr<Channel> channel);

    /**
     * @brief 处理连接关闭（Sub Reactor回调）
     * @param channel 连接对应的Channel对象
     */
    void handleClose(std::shared_ptr<Channel> channel);

    /**
     * @brief 处理连接错误（Sub Reactor回调）
     * @param channel 连接对应的Channel对象
     */
    void handleError(std::shared_ptr<Channel> channel);

    EventLoop *mainLoop_{};                          ///< 主事件循环，用于监听新连接
    std::unique_ptr<EventLoopThreadPool> threadPool_; ///< 事件循环线程池，管理多个subLoop
    int port_;                                       ///< 监听端口号
    int listenFd_;                                   ///< 监听socket文件描述符
    std::unique_ptr<Channel> acceptChannel_;         ///< 用于accept的Channel
    std::map<int, std::shared_ptr<Channel>> connections_; ///< 活跃连接映射表（fd -> Channel）
};