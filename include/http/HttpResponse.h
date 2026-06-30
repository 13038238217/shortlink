#pragma once

#include <string>
#include <unordered_map>

/// HTTP 响应类，封装 HTTP 响应的状态行、头部和响应体
class HttpResponse
{
public:
    /// HTTP 状态码枚举
    enum HttpStatusCode
    {
        kUnknown = 0,               ///< 未知状态码
        k200Ok = 200,               ///< 请求成功
        k301MovedPermanently = 301, ///< 永久重定向
        k302Found = 302,
        k400BadRequest = 400,         ///< 请求参数错误
        k404NotFound = 404,           ///< 资源未找到
        k500InternalServerError = 500 ///< 服务器内部错误
    };

    /// 构造函数
    /// @param close 是否关闭连接（默认关闭）
    HttpResponse(bool close = true);

    /// 设置 HTTP 状态码
    /// @param code 状态码枚举值
    void setStatusCode(HttpStatusCode code);

    /// 设置状态消息
    /// @param message 状态消息字符串
    void setStatusMessage(const std::string &message);

    /// 添加 HTTP 响应头部
    /// @param key 头部名称
    /// @param value 头部值
    void addHeader(const std::string &key, const std::string &value);

    /// 设置响应体
    /// @param body 响应体内容
    void setBody(const std::string &body);

    /// 设置是否关闭连接
    /// @param on 关闭标志
    void setCloseConnection(bool on);

    /// 获取连接关闭状态
    /// @return 是否关闭连接
    bool closeConnection() const;

    /// 将 HTTP 响应转换为字符串格式
    /// @return 完整的 HTTP 响应字符串
    std::string toString() const;

    /// 设置 404 Not Found 响应
    void set404NotFound();

    /// 设置 200 OK 响应
    /// @param contentType 内容类型（默认为 text/html）
    void set200Ok(const std::string &contentType = "text/html");

    /// 设置 400 Bad Request 响应
    /// @param body 自定义响应体（为空则使用默认 HTML 页面）
    void set400BadRequest(const std::string &body = "");

    /// 设置 301 Moved Permanently 重定向响应
    /// @param location 重定向目标 URL
    void set301MovedPermanently(const std::string &location);

    /// 设置 500 Internal Server Error 响应
    /// @param body 自定义响应体（为空则使用默认 HTML 页面）
    void set500InternalServerError(const std::string &body = "");

    /// 设置 Content-Type 头部
    /// @param contentType 内容类型
    void setContentType(const std::string &contentType);

private:
    HttpStatusCode statusCode_;                            ///< HTTP 状态码
    std::string statusMessage_;                            ///< 状态消息
    std::unordered_map<std::string, std::string> headers_; ///< 响应头部集合
    std::string body_;                                     ///< 响应体内容
    bool closeConnection_;                                 ///< 是否关闭连接标志（长连接还是短连接的标志，默认短连接）
};