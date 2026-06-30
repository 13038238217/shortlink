#include "http/HttpServer.h"
#include "http/HttpConnection.h"
#include "Logger.h"

/**
 * @brief HttpServer 构造函数实现
 * 
 * 创建 HTTP 服务器实例，初始化底层 TcpServer，并注册新连接回调函数。
 * 当 TcpServer 接受新的 TCP 连接时，会调用 onNewConnection() 方法处理。
 * 
 * @param mainLoop 主 EventLoop，运行在主线程，负责处理监听事件
 * @param listenAddr 监听地址，包含 IP 地址和端口号
 * @param name 服务器名称，用于日志标识
 */
HttpServer::HttpServer(EventLoop *mainLoop, const InetAddress &listenAddr, const std::string &name)
    : tcpServer_(mainLoop, listenAddr, name)
{
    // 设置 TcpServer 的新连接回调，将新连接转发给 onNewConnection 处理
    tcpServer_.setNewConnection([this](const std::shared_ptr<TcpConnection> &conn)
                                { this->onNewConnection(conn); });
}

/**
 * @brief 设置工作线程数
 * 
 * 将工作线程数设置委托给底层的 TcpServer，由 TcpServer 管理线程池。
 * 必须在 start() 之前调用此方法。
 * 
 * @param numThreads 工作线程数量，0 表示所有 I/O 操作在主线程处理
 */
void HttpServer::setThreadNum(int numThreads)
{
    tcpServer_.setThreadNum(numThreads);
}

/**
 * @brief 启动 HTTP 服务器
 * 
 * 启动底层 TcpServer，使其开始监听指定端口并接受客户端连接。
 * 启动后，TcpServer 会创建线程池（如果配置了工作线程）并开始事件循环。
 */
void HttpServer::start()
{
    tcpServer_.start();
}

/**
 * @brief 设置 HTTP 请求处理回调
 * 
 * 将用户提供的业务处理函数保存到成员变量中，当 HTTP 请求解析完成后调用此回调。
 * 
 * @param cb HTTP 请求回调函数，参数为 HttpRequest（只读）和 HttpResponse（可写）
 */
void HttpServer::setHttpCallback(HttpCallback cb)
{
    HttpCallback_ = std::move(cb);
}

/**
 * @brief 处理新连接的回调函数
 * 
 * 当 TcpServer 成功接受一个新的 TCP 连接时被调用，负责：
 * 1. 创建对应的 HttpConnection 对象来处理 HTTP 协议
 * 2. 将用户注册的 HTTP 回调传递给 HttpConnection
 * 3. 记录连接日志
 * 
 * @param conn 新建立的 TCP 连接对象，由 TcpServer 创建并管理
 */
void HttpServer::onNewConnection(const std::shared_ptr<TcpConnection> &conn)
{
    // 使用工厂方法创建 HttpConnection 对象
    auto httpConn = HttpConnection::create(conn);
    
    // 将用户设置的 HTTP 回调传递给 HttpConnection
    httpConn->setHttpCallback(HttpCallback_);

    // 记录新连接日志，包含客户端地址信息
    LOG_INFO("[HttpServer] 新连接: {}", conn->peerAddress().IpPort());
}