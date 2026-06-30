#pragma once

#include <functional>
#include <memory>
#include "TcpServer.h"

class InetAddress;
class EventLoop;
class TcpConnection;
class HttpRequest;
class HttpResponse;
class Buffer;

/**
 * @brief HTTP 服务器类
 *
 * 基于 TcpServer 封装的 HTTP 服务器实现，负责：
 * - 监听指定端口接收客户端连接
 * - 解析 HTTP 请求
 * - 调用用户提供的业务回调处理请求
 * - 发送 HTTP 响应
 *
 * 支持多线程模式，通过 setThreadNum() 设置工作线程数。
 */
class HttpConnection;

/**
 * @brief HTTP 服务器类
 * 
 * 封装了基于 Reactor 模式的 HTTP 服务器实现，继承自 TcpServer，
 * 自动处理 HTTP 协议的解析和响应流程。
 */
class HttpServer
{
public:
    /**
     * @brief HTTP 请求回调函数类型
     * 
     * 当 HTTP 请求解析完成后，会调用此回调函数处理业务逻辑。
     * 
     * @param req 解析完成的 HTTP 请求对象（只读）
     * @param resp HTTP 响应对象（可写，用于设置响应内容）
     */
    using HttpCallback = std::function<void(const HttpRequest &, HttpResponse &)>;

    /**
     * @brief 构造函数
     * 
     * 创建 HTTP 服务器实例，初始化底层 TcpServer 并设置新连接回调。
     * 
     * @param loop 主 EventLoop，用于处理监听事件
     * @param listenAddr 监听地址（包含 IP 和端口）
     * @param name 服务器名称，用于日志标识（可选，默认为 "HttpServer"）
     */
    HttpServer(EventLoop *loop, const InetAddress &listenAddr, const std::string &name = "HttpServer");

    /**
     * @brief 设置工作线程数
     * 
     * 设置处理客户端连接的工作线程数量，必须在 start() 之前调用。
     * 
     * @param numThreads 工作线程数，0 表示所有 I/O 在主线程处理
     */
    void setThreadNum(int numThreads);

    /**
     * @brief 启动服务器
     * 
     * 启动底层 TcpServer，开始监听端口并接受客户端连接。
     */
    void start();

    /**
     * @brief 设置 HTTP 请求处理回调
     * 
     * 注册业务处理函数，当 HTTP 请求解析完成后调用此回调。
     * 
     * @param cb HTTP 请求回调函数
     */
    void setHttpCallback(HttpCallback cb);

private:
    /**
     * @brief 处理新连接回调
     * 
     * 当 TcpServer 接受新连接时调用此函数，创建对应的 HttpConnection 对象
     * 并设置 HTTP 请求处理回调。
     * 
     * @param conn 新建立的 TCP 连接对象
     */
    void onNewConnection(const std::shared_ptr<TcpConnection> &);

    /**
     * @brief 底层 TCP 服务器实例
     * 
     * 负责监听端口、管理连接生命周期。
     */
    TcpServer tcpServer_;

    /**
     * @brief HTTP 请求处理回调函数
     * 
     * 用户注册的业务逻辑处理函数，用于处理解析完成的 HTTP 请求。
     */
    HttpCallback HttpCallback_;
};