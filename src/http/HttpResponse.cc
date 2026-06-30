#include "http/HttpResponse.h"

/// 构造函数
/// @param close 是否关闭连接（默认关闭：短连接模式）
HttpResponse::HttpResponse(bool close)
    : statusCode_(kUnknown), closeConnection_(close) {}

/// 设置 HTTP 状态码
/// @param code 状态码枚举值
void HttpResponse::setStatusCode(HttpStatusCode code)
{
    statusCode_ = code;
}

/// 设置状态消息
/// @param msg 状态消息字符串
void HttpResponse::setStatusMessage(const std::string &msg)
{
    statusMessage_ = msg;
}

/// 添加 HTTP 响应头部
/// @param key 头部名称
/// @param value 头部值
void HttpResponse::addHeader(const std::string &key, const std::string &value)
{
    headers_[key] = value;
}

/// 设置响应体
/// @param body 响应体内容
void HttpResponse::setBody(const std::string &body)
{
    body_ = body;
}

/// 设置是否关闭连接（true：短连接，false：长连接）
/// @param on 关闭标志
void HttpResponse::setCloseConnection(bool on)
{
    closeConnection_ = on;
}

/// 获取连接关闭状态
/// @return 是否关闭连接
bool HttpResponse::closeConnection() const
{
    return closeConnection_;
}

/// 将 HTTP 响应转换为字符串格式
/// 格式：HTTP/1.1 状态码 状态消息\r\n
///       Connection: close/keep-Alive\r\n
///       Content-Length: 长度\r\n
///       其他头部\r\n
///       \r\n
///       响应体
/// @return 完整的 HTTP 响应字符串
std::string HttpResponse::toString() const
{
    std::string result;
    result.reserve(256 + body_.size());

    result.append("HTTP/1.1 ");
    result.append(std::to_string(statusCode_));
    result.append(" ");
    result.append(statusMessage_);
    result.append("\r\n");

    if (closeConnection_)
    {
        result.append("Connection: close\r\n");
    }
    else
    {
        result.append("Connection: keep-Alive\r\n");
    }

    result.append("Content-Length: ");
    result.append(std::to_string(body_.size()));
    result.append("\r\n");

    for (const auto &header : headers_)
    {
        result.append(header.first);
        result.append(": ");
        result.append(header.second);
        result.append("\r\n");
    }

    result.append("\r\n");
    result.append(body_);

    return result;
}

/// 设置 404 Not Found 响应
/// 设置状态码为 404，Content-Type 为 text/html，响应体为简单的 HTML 页面
void HttpResponse::set404NotFound()
{
    setStatusCode(k404NotFound);
    setStatusMessage("Not Found");
    setContentType("text/html");
    setBody("<html><head><title>404 Not Found</title></head><body><h1>404 Not Found</h1></body></html>");
}

/// 设置 200 OK 响应
/// @param contentType 内容类型（默认为 text/html）
void HttpResponse::set200Ok(const std::string &contentType)
{
    setStatusCode(k200Ok);
    setStatusMessage("OK");
    setContentType(contentType);
}

/// 设置 400 Bad Request 响应
/// 设置状态码为 400，Content-Type 为 text/html，支持自定义响应体
/// @param body 自定义响应体（为空则使用默认 HTML 页面）
void HttpResponse::set400BadRequest(const std::string &body)
{
    setStatusCode(k400BadRequest);
    setStatusMessage("Bad Request");
    setContentType("text/html");
    if (body.empty())
    {
        setBody("<html><head><title>400 Bad Request</title></head>"
                "<body><h1>400 Bad Request</h1></body></html>");
    }
    else
    {
        setBody(body);
    }
}

/// 设置 301 Moved Permanently 重定向响应
/// 设置状态码为 301，并添加 Location 头部指向目标 URL
/// @param location 重定向目标 URL
void HttpResponse::set301MovedPermanently(const std::string &location)
{
    setStatusCode(k301MovedPermanently);
    setStatusMessage("Moved Permanently");
    addHeader("Location", location);
}

/// 设置 500 Internal Server Error 响应
/// 设置状态码为 500，Content-Type 为 text/html，支持自定义响应体
/// @param body 自定义响应体（为空则使用默认 HTML 页面）
void HttpResponse::set500InternalServerError(const std::string &body)
{
    setStatusCode(k500InternalServerError);
    setStatusMessage("Internal Server Error");
    setContentType("text/html");
    if (body.empty())
    {
        setBody("<html><head><title>500 Internal Server Error</title></head>"
                "<body><h1>500 Internal Server Error</h1></body></html>");
    }
    else
    {
        setBody(body);
    }
}

/// 设置 Content-Type 头部
/// @param contentType 内容类型
void HttpResponse::setContentType(const std::string &contentType)
{
    addHeader("Content-Type", contentType);
}