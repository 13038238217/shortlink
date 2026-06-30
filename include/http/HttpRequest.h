#pragma once

#include <string>
#include <unordered_map>

/// @brief HTTP请求解析类
/// 
/// 用于解析和存储HTTP请求的各个组成部分，包括请求方法、URL路径、
/// HTTP版本、请求头和请求体。提供了设置和获取这些信息的接口。
class HttpRequest
{
public:
    /// @brief HTTP请求方法枚举
    /// 
    /// 支持常见的HTTP方法，kInvalid表示无效或未解析的方法
    enum Method
    {
        kInvalid,  ///< 无效方法
        kGet,      ///< GET方法：请求获取指定资源
        kPost,     ///< POST方法：向服务器提交数据
        kHead,     ///< HEAD方法：仅获取响应头，不获取响应体
        kPut,      ///< PUT方法：上传或更新资源
        kDelete    ///< DELETE方法：删除指定资源
    };

    /// @brief HTTP版本枚举
    /// 
    /// 支持HTTP/1.0和HTTP/1.1版本
    enum Version
    {
        kUnknown,  ///< 未知版本
        kHttp10,   ///< HTTP/1.0
        kHttp11    ///< HTTP/1.1
    };

    /// @brief 默认构造函数
    /// 
    /// 初始化HTTP请求对象，设置默认值（kInvalid方法、kUnknown版本、空路径等）
    HttpRequest();

    /// @brief 设置HTTP请求方法
    /// 
    /// 从请求行中解析并设置HTTP方法
    /// @param start 方法字符串起始指针
    /// @param end 方法字符串结束指针
    /// @return 如果成功解析并设置方法返回true，否则返回false
    bool setMethod(const char *, const char *);

    /// @brief 获取HTTP请求方法（枚举值）
    /// @return 当前请求方法的枚举值
    Method method() const;

    /// @brief 获取HTTP请求方法（字符串形式）
    /// @return 当前请求方法的字符串表示（如"GET"、"POST"等）
    std::string methodString() const;

    /// @brief 设置请求路径
    /// 
    /// 从请求行中解析并设置URL路径部分
    /// @param start 路径字符串起始指针
    /// @param end 路径字符串结束指针
    void setPath(const char *, const char *);

    /// @brief 获取请求路径
    /// @return 当前请求路径的常量引用
    const std::string &path() const;

    /// @brief 设置HTTP版本
    /// @param v HTTP版本枚举值
    void setVersion(Version v);

    /// @brief 获取HTTP版本（枚举值）
    /// @return 当前HTTP版本的枚举值
    Version version() const;

    /// @brief 获取HTTP版本（字符串形式）
    /// @return 当前HTTP版本的字符串表示（如"HTTP/1.1"）
    std::string versionString() const;

    /// @brief 添加请求头
    /// 
    /// 向请求头集合中添加一个键值对
    /// @param keyStart 头名称起始指针
    /// @param keyEnd 头名称结束指针
    /// @param valueStart 头值起始指针
    /// @param valueEnd 头值结束指针（注：当前函数签名可能需要调整）
    void addHeader(const char *, const char *, const char *);

    /// @brief 获取指定请求头的值
    /// 
    /// 根据头名称查找对应的头值
    /// @param key 头名称
    /// @return 头值字符串，如果不存在返回空字符串
    std::string getHeader(const std::string &) const;

    /// @brief 获取 Content-Length 请求头的值
    /// 
    /// 解析 Content-Length 头，返回请求体的长度。如果没有设置或解析失败，返回 -1。
    /// @return 请求体长度，如果不存在或无效返回 -1
    int getContentLength() const;

    /// @brief 设置请求体
    /// @param body 请求体内容
    void setBody(const std::string &);

    /// @brief 获取请求体
    /// @return 请求体内容的常量引用
    const std::string &body() const;

    /// @brief 重置请求对象
    /// 
    /// 将所有成员变量恢复到默认状态，准备解析新的请求
    void reset();

private:
    Method method_;                            ///< HTTP请求方法
    Version version_;                          ///< HTTP版本
    std::string path_;                         ///< 请求路径（URL）
    std::unordered_map<std::string, std::string> headers_; ///< 请求头集合
    std::string body_;                         ///< 请求体内容
};