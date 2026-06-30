#include <algorithm>
#include "http/HttpContext.h"
#include "Buffer.h"
#include "Logger.h"

/**
 * @brief 构造函数实现
 *
 * 初始化解析状态为 kExpectRequestLine，准备开始解析新的 HTTP 请求。
 */
HttpContext::HttpContext() : state_(kExpectRequestLine) {}

/**
 * @brief 解析 HTTP 请求主函数
 *
 * 使用状态机模式逐步解析 HTTP 请求的各个部分：
 * 1. 请求行（Method、Path、Version）
 * 2. 请求头（Key-Value 对）
 * 3. 请求体（可选）
 *
 * 支持分多次调用，每次调用处理缓冲区中的部分数据，直到请求完整或解析失败。
 *
 * @param buf 输入缓冲区，包含待解析的 HTTP 数据
 * @return true 表示当前解析阶段成功（可能尚未完成全部解析），false 表示解析失败
 */
bool HttpContext::parseRequest(Buffer *buf)
{
    bool ok = true;
    
    // 循环解析单个请求的各个部分（请求行 -> 请求头 -> 请求体）
    while (ok && state_ != kGotAll)
    {
        switch (state_)
        {
        case kExpectRequestLine: // 状态1：等待解析请求行
        {
            const char *crlf = buf->find("\r\n", 2);
            if (crlf)
            {
                ok = parseRequestLine(buf->peek(), crlf);
                if (ok)
                {
                    buf->retrieve(crlf - buf->peek() + 2);
                    state_ = kExpectHeaders;
                }
            }
            else
            {
                ok = false;  // 数据不足，等待更多数据
            }
            break;
        }
        case kExpectHeaders: // 状态2：等待解析请求头
        {
            const char *crlf = buf->find("\r\n", 2);
            if (crlf)
            {
                const char *colon = std::find(buf->peek(), crlf, ':');
                if (colon != crlf)
                {
                    request_.addHeader(buf->peek(), colon, crlf);
                }
                else
                {
                    // 空行表示请求头结束
                    if (request_.getContentLength() > 0)
                    {
                        state_ = kExpectBody;
                    }
                    else
                    {
                        state_ = kGotAll;
                    }
                }
                buf->retrieve(crlf - buf->peek() + 2);
            }
            else
            {
                ok = false;  // 数据不足，等待更多数据
            }
            break;
        }
        case kExpectBody: // 状态3：等待解析请求体
        {
            int contentLength = request_.getContentLength();
            if (contentLength >= 0 && buf->readableBytes() >= static_cast<size_t>(contentLength))
            {
                request_.setBody(std::string(buf->peek(), contentLength));
                buf->retrieve(contentLength);
                state_ = kGotAll;
            }
            else
            {
                ok = false;  // 数据不足，等待更多数据
            }
            break;
        }
        }
    }

    return ok;
}

/**
 * @brief 检查请求是否已完整解析
 *
 * @return true 表示请求已完整解析（状态为 kGotAll），false 表示还在解析中
 */
bool HttpContext::gotAll() const
{
    return state_ == kGotAll;
}

/**
 * @brief 获取已解析的 HTTP 请求对象
 *
 * @return 指向 HttpRequest 对象的常量引用
 */
const HttpRequest &HttpContext::request() const
{
    return request_;
}

/**
 * @brief 重置解析上下文
 *
 * 将解析状态恢复为初始状态（kExpectRequestLine），准备解析下一个新请求。
 */
void HttpContext::reset()
{
    state_ = kExpectRequestLine;
    request_.reset();
}

/**
 * @brief 解析 HTTP 请求行
 *
 * 请求行格式：METHOD PATH HTTP/VERSION\r\n
 * 示例：GET /api/users?id=1 HTTP/1.1\r\n
 *
 * @param start 请求行起始指针
 * @param end 请求行结束指针（不包含 \r\n）
 * @return true 表示解析成功，false 表示解析失败
 */
bool HttpContext::parseRequestLine(const char *start, const char *end)
{
    const char *begin = start;
    // 查找第一个空格（分隔方法和路径）
    const char *space = std::find(begin, end, ' ');

    // 解析 HTTP 方法
    if (space != end && request_.setMethod(begin, space))
    {
        begin = space + 1;
        // 查找第二个空格（分隔路径和版本）
        space = std::find(begin, end, ' ');
        if (space != end)
        {
            // 查找查询参数分隔符 ?
            const char *question = std::find(begin, space, '?');
            if (question != space)
            {
                // 只设置路径部分，忽略查询参数
                request_.setPath(begin, question);
            }
            else
            {
                // 没有查询参数，直接设置完整路径
                request_.setPath(begin, space);
            }

            // 解析 HTTP 版本
            begin = space + 1;
            // 检查版本字符串长度是否为 8（如 "HTTP/1.1"）
            if (end - begin == 8 && std::equal(begin, begin + 5, "HTTP/"))
            {
                if (std::equal(begin + 5, end, "1.0"))
                {
                    request_.setVersion(HttpRequest::kHttp10);
                }
                else if (std::equal(begin + 5, end, "1.1"))
                {
                    request_.setVersion(HttpRequest::kHttp11);
                }
                else
                {
                    // 不支持的 HTTP 版本
                    return false;
                }
                return true;
            }
        }
    }

    // 解析失败，记录警告日志
    LOG_WARN("[http]请求行解析失败");
    return false;
}