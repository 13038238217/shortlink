#include "http/HttpRequest.h"

/// @brief 默认构造函数
///
/// 初始化HTTP请求对象，将方法设置为kInvalid，版本设置为kUnknown，
/// 路径和请求体初始化为空字符串，请求头集合为空。
HttpRequest::HttpRequest() : method_(kInvalid), version_(kUnknown)
{
}

/// @brief 设置HTTP请求方法
///
/// 将请求行中的方法字符串解析为对应的枚举值
/// @param start 方法字符串起始指针
/// @param end 方法字符串结束指针
/// @return 如果成功解析并设置方法返回true，否则返回false
bool HttpRequest::setMethod(const char *start, const char *end)
{
    std::string m(start, end);
    if (m == "GET")
        method_ = kGet;
    else if (m == "POST")
        method_ = kPost;
    else if (m == "HEAD")
        method_ = kHead;
    else if (m == "PUT")
        method_ = kPut;
    else if (m == "DELETE")
        method_ = kDelete;
    else
        method_ = kInvalid;
    return method_ != kInvalid;
}

/// @brief 获取HTTP请求方法（枚举值）
/// @return 当前请求方法的枚举值
HttpRequest::Method HttpRequest::method() const
{
    return method_;
}

/// @brief 获取HTTP请求方法（字符串形式）
///
/// 将内部枚举值转换为对应的字符串表示
/// @return 当前请求方法的字符串表示（如"GET"、"POST"等）
std::string HttpRequest::methodString() const
{
    switch (method_)
    {
    case kGet:
        return "GET";
    case kPost:
        return "POST";
    case kHead:
        return "HEAD";
    case kPut:
        return "PUT";
    case kDelete:
        return "DELETE";
    default:
        return "INVALID";
    }
}

/// @brief 设置请求路径
///
/// 从请求行中提取URL路径部分并保存
/// @param start 路径字符串起始指针
/// @param end 路径字符串结束指针
void HttpRequest::setPath(const char *start, const char *end)
{
    path_.assign(start, end);
}

/// @brief 获取请求路径
/// @return 当前请求路径的常量引用
const std::string &HttpRequest::path() const
{
    return path_;
}

/// @brief 设置HTTP版本
/// @param v HTTP版本枚举值
void HttpRequest::setVersion(Version v)
{
    version_ = v;
}

/// @brief 获取HTTP版本（枚举值）
/// @return 当前HTTP版本的枚举值
HttpRequest::Version HttpRequest::version() const
{
    return version_;
}

/// @brief 获取HTTP版本（字符串形式）
///
/// 将内部版本枚举值转换为对应的字符串表示
/// @return 当前HTTP版本的字符串表示（如"HTTP/1.1"）
std::string HttpRequest::versionString() const
{
    switch (version_)
    {
    case kHttp10:
        return "HTTP/1.0";
    case kHttp11:
        return "HTTP/1.1";
    default:
        return "HTTP/1.0";
    }
}

/// @brief 添加请求头
///
/// 解析HTTP请求头的一行，提取键值对并添加到headers_映射中
/// @param start 头名称起始指针
/// @param colon 冒号位置指针（分隔键和值）
/// @param end 行结束指针
void HttpRequest::addHeader(const char *start, const char *colon, const char *end)
{
    std::string key(start, colon);

    // 跳过冒号及其后的空白字符
    colon++;
    while (colon < end && isspace(*colon))
        colon++;
    std::string value(colon, end);
    headers_[key] = value;
}

/// @brief 获取指定请求头的值
///
/// 根据头名称查找对应的头值，如果不存在返回空字符串
/// @param key 头名称
/// @return 头值字符串，如果不存在返回空字符串
std::string HttpRequest::getHeader(const std::string &key) const
{
    auto it = headers_.find(key);
    return it != headers_.end() ? it->second : "";
}

/// @brief 获取 Content-Length 请求头的值
///
/// 解析 Content-Length 头，返回请求体的长度。如果没有设置或解析失败，返回 -1。
/// @return 请求体长度，如果不存在或无效返回 -1
int HttpRequest::getContentLength() const
{
    std::string lenStr = getHeader("Content-Length");
    if (lenStr.empty())
    {
        return -1;
    }
    try
    {
        return std::stoi(lenStr);
    }
    catch (...)
    {
        return -1;
    }
}

/// @brief 设置请求体
/// @param body 请求体内容
void HttpRequest::setBody(const std::string &body)
{
    body_ = std::move(body);
}

/// @brief 获取请求体
/// @return 请求体内容的常量引用
const std::string &HttpRequest::body() const
{
    return body_;
}

/// @brief 重置请求对象
///
/// 将所有成员变量恢复到默认状态，准备解析新的请求
void HttpRequest::reset()
{
    method_ = kInvalid;
    version_ = kUnknown;
    path_.clear();
    headers_.clear();
    body_.clear();
}