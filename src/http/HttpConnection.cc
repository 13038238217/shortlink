#include "http/HttpConnection.h"
#include "Logger.h"

/**
 * @brief HttpConnection 构造函数
 *
 * 初始化 HTTP 连接对象，将传入的 TcpConnection 保存为 weak_ptr。
 * 注意：此构造函数是 private 的，必须通过 create() 工厂方法调用。
 *
 * @param tcpConn 底层 TCP 连接对象，使用 weak_ptr 持有以避免循环引用
 */
HttpConnection::HttpConnection(const std::shared_ptr<TcpConnection> &tcpConn)
    : tcpConn_(tcpConn)
{
}

/**
 * @brief 初始化方法
 *
 * 在对象被 shared_ptr 管理后调用，设置 TcpConnection 的消息回调函数。
 * 使用 shared_from_this() 获取自身的 shared_ptr，确保在回调期间对象不会被销毁。
 *
 * 回调逻辑：当 TcpConnection 接收到数据时，会调用 handleMessage() 方法处理。
 */
void HttpConnection::init()
{
    // 获取自身的 shared_ptr，确保回调期间对象存活
    auto self = shared_from_this();

    // 设置 TcpConnection 的消息回调，将数据转发给 handleMessage 处理
    tcpConn_.lock()->setMessageCallback([self](const auto &, Buffer *buf)
                                        { self->handleMessage(buf); });
}

/**
 * @brief HttpConnection 析构函数
 *
 * 清理资源，记录析构日志。由于使用 weak_ptr 持有 TcpConnection，
 * 无需手动释放连接，由智能指针自动管理。
 */
HttpConnection::~HttpConnection()
{
    // 尝试获取底层 TCP 连接，记录客户端地址
    auto conn = tcpConn_.lock();
    LOG_DEBUG("[HttpConnection] 析构: {}", conn ? conn->peerAddress().IpPort() : "null");
}

/**
 * @brief 设置 HTTP 请求处理回调
 *
 * 将用户提供的业务处理函数保存到成员变量中，当 HTTP 请求解析完成后调用此回调。
 *
 * @param cb HTTP 请求回调函数，参数为 HttpRequest（只读）和 HttpResponse（可写）
 */
void HttpConnection::setHttpCallback(HttpCallback cb)
{
    httpCallback_ = std::move(cb);
}

/**
 * @brief 处理接收到的数据
 *
 * 将数据传递给 HttpContext 进行 HTTP 请求解析。采用增量解析方式，
 * 如果数据不完整则等待下次数据到达后继续解析。
 *
 * 实际场景分析：
 * - 对于大请求（如上传100MB文件），会被分成多个 TCP 段传输
 * - 每次收到数据后，状态机继续解析，不会从头开始
 * - 直到收到完整的请求头和请求体后才开始处理
 * - 期间客户端不会发送其他请求，缓冲区中只有一个请求（可能不完整）
 *
 * 解析流程：
 * 1. 调用 context_.parseRequest(buf) 继续解析请求
 * 2. 如果解析完成一个完整请求，调用 onRequest() 处理
 * 3. 重置 context_ 状态，准备处理下一个请求
 *
 * @param buf 包含待解析数据的缓冲区
 */
void HttpConnection::handleMessage(Buffer *buf)
{
    // 解析请求（parseRequest 每次只解析一个请求）
    bool ok = context_.parseRequest(buf);

    // 如果请求解析完成
    if (context_.gotAll())
    {
        // 调用业务回调处理请求
        onRequest(context_.request());

        // 重置解析上下文，准备处理下一个请求
        context_.reset();
    }
    else if (!ok)
    {
        // 尚未解析完成
    }
    else
    {
        // 如果解析失败，可以在这里添加错误处理逻辑
    }
    (void)ok; // 静默未使用警告
}

/**
 * @brief 请求处理完成回调
 *
 * 当 HTTP 请求解析完成后调用，负责：
 * 1. 创建 HttpResponse 对象
 * 2. 调用用户注册的 httpCallback_ 处理业务逻辑
 * 3. 如果没有注册回调，返回 404 响应
 * 4. 通过 TcpConnection 发送 HTTP 响应
 * 5. 根据响应头决定是否关闭连接（支持 Connection: close/keep-alive）
 *
 * @param req 解析完成的 HTTP 请求对象
 */
void HttpConnection::onRequest(const HttpRequest &req)
{
    // 创建 HTTP 响应对象，默认启用 keep-alive
    HttpResponse response(true);

    // 如果注册了业务回调，调用用户业务逻辑处理请求
    if (httpCallback_)
    {
        httpCallback_(req, response);
    }
    else
    {
        // 未注册回调，返回 404 Not Found
        response.set404NotFound();
    }

    // 通过 weak_ptr 获取底层 TCP 连接
    auto conn = tcpConn_.lock();
    if (conn)
    {
        // 发送 HTTP 响应
        conn->send(response.toString());

        // 根据响应决定是否关闭连接
        if (response.closeConnection())
        {
            conn->shutdown();
        }
    }
}