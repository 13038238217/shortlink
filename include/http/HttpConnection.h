#pragma once

#include <memory>
#include <functional>
#include "TcpConnection.h"
#include "http/HttpContext.h"
#include "http/HttpResponse.h"

/**
 * @brief HTTP 连接类
 * 
 * 封装 HTTP 协议处理逻辑，负责：
 * - 解析 HTTP 请求（基于状态机）
 * - 调用用户业务回调处理请求
 * - 构造并发送 HTTP 响应
 * 
 * 采用工厂模式创建对象，继承 std::enable_shared_from_this 用于回调中的安全引用。
 * 使用 weak_ptr 持有 TcpConnection，避免循环引用。
 */
class HttpConnection : public std::enable_shared_from_this<HttpConnection>
{
public:
    /**
     * @brief HTTP 请求回调函数类型
     * 
     * 当 HTTP 请求解析完成后调用此回调，用户在此处理业务逻辑并构建响应。
     * 
     * @param req 解析完成的 HTTP 请求对象（只读）
     * @param resp HTTP 响应对象（可写）
     */
    using HttpCallback = std::function<void(const HttpRequest &, HttpResponse &)>;

    /**
     * @brief 工厂方法创建 HttpConnection 对象
     * 
     * 由于构造函数是 private 的，必须通过此方法创建对象。
     * 创建流程：
     * 1. 使用 new 创建对象
     * 2. 用 shared_ptr 管理对象
     * 3. 调用 init() 设置回调（此时 shared_from_this() 可用）
     * 
     * @param tcpConn 底层 TCP 连接对象
     * @return 返回 HttpConnection 的 shared_ptr
     */
    static std::shared_ptr<HttpConnection> create(const std::shared_ptr<TcpConnection> &tcpConn)
    {
        auto conn = std::shared_ptr<HttpConnection>(new HttpConnection(tcpConn));
        conn->init(); // 在对象被 shared_ptr 管理后再设置回调
        return conn;
    }

    /**
     * @brief 析构函数
     * 
     * 清理资源，由于使用 weak_ptr 持有 TcpConnection，无需手动释放。
     */
    ~HttpConnection();

    /**
     * @brief 设置 HTTP 请求处理回调
     * 
     * 注册用户业务处理函数，当 HTTP 请求解析完成后调用。
     * 
     * @param cb HTTP 请求回调函数
     */
    void setHttpCallback(HttpCallback cb);

private:
    /**
     * @brief 私有构造函数
     * 
     * 禁止直接使用 new 创建对象，必须通过 create() 工厂方法。
     * 
     * @param tcpConn 底层 TCP 连接对象，使用 weak_ptr 持有以避免循环引用
     */
    explicit HttpConnection(const std::shared_ptr<TcpConnection> &tcpConn);

    /**
     * @brief 初始化方法
     * 
     * 在对象被 shared_ptr 管理后调用，设置 TcpConnection 的消息回调。
     * 此时可以安全地使用 shared_from_this()。
     */
    void init();

    /**
     * @brief 处理接收到的数据
     * 
     * 将数据传递给 HttpContext 进行解析，当一个完整的 HTTP 请求解析完成后，
     * 调用 onRequest() 处理请求。
     * 
     * @param buf 包含待解析数据的缓冲区
     */
    void handleMessage(Buffer *buf);

    /**
     * @brief 请求处理完成回调
     * 
     * 当 HTTP 请求解析完成后调用，负责：
     * 1. 创建 HttpResponse 对象
     * 2. 调用用户注册的 httpCallback_ 处理业务逻辑
     * 3. 发送 HTTP 响应
     * 4. 根据响应决定是否保持连接
     * 
     * @param req 解析完成的 HTTP 请求对象
     */
    void onRequest(const HttpRequest &req);

    /**
     * @brief 底层 TCP 连接的弱引用
     * 
     * 使用 weak_ptr 避免与 TcpConnection 形成循环引用，
     * 在需要时通过 lock() 获取 shared_ptr。
     */
    std::weak_ptr<TcpConnection> tcpConn_;

    /**
     * @brief HTTP 请求解析上下文
     * 
     * 维护 HTTP 请求解析的状态机，支持分块解析。
     */
    HttpContext context_;

    /**
     * @brief HTTP 请求处理回调函数
     * 
     * 用户注册的业务处理函数，用于处理解析完成的 HTTP 请求。
     */
    HttpCallback httpCallback_;
};