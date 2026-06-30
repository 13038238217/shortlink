#pragma once

#include "HttpRequest.h"

class Buffer;

/**
 * @brief HTTP 请求解析上下文类
 * 
 * 负责管理 HTTP 请求的解析状态和已解析的请求数据。
 * 使用状态机模式逐步解析 HTTP 请求的各个部分：
 * 请求行 -> 请求头 -> 请求体。
 */
class HttpContext
{
public:
    /**
     * @brief 解析状态枚举
     * 
     * 定义 HTTP 请求解析过程中的各个阶段
     */
    enum ParseStata
    {
        kExpectRequestLine,  ///< 等待解析请求行（如 "GET /path HTTP/1.1"）
        kExpectHeaders,      ///< 等待解析请求头
        kExpectBody,         ///< 等待解析请求体（仅针对 POST 等有请求体的方法）
        kGotAll              ///< 请求已完整解析
    };

    /**
     * @brief 默认构造函数
     * 
     * 初始化解析状态为 kExpectRequestLine，准备开始解析新请求
     */
    HttpContext();

    /**
     * @brief 解析 HTTP 请求
     * 
     * 从输入缓冲区中解析 HTTP 请求数据，根据当前状态逐步解析请求行、
     * 请求头和请求体。支持分多次调用逐步解析完整请求。
     * 
     * @param buf 输入缓冲区，包含待解析的 HTTP 数据
     * @return true 表示解析成功（可能尚未完成全部解析），false 表示解析失败
     */
    bool parseRequest(Buffer *buf);

    /**
     * @brief 检查请求是否已完整解析
     * 
     * @return true 表示请求已完整解析（状态为 kGotAll），false 表示还在解析中
     */
    bool gotAll() const;

    /**
     * @brief 获取已解析的 HTTP 请求对象
     * 
     * @return 指向 HttpRequest 对象的常量引用
     */
    const HttpRequest &request() const;

    /**
     * @brief 重置解析上下文
     * 
     * 将解析状态恢复为初始状态，清空已解析的请求数据，
     * 准备解析下一个新请求（用于长连接场景）
     */
    void reset();

private:
    /**
     * @brief 解析 HTTP 请求行
     * 
     * 解析请求行中的方法、路径和 HTTP 版本信息。
     * 请求行格式：METHOD PATH HTTP/VERSION\r\n
     * 
     * @param start 请求行起始指针
     * @param end 请求行结束指针（不包含 \r\n）
     * @return true 表示解析成功，false 表示解析失败
     */
    bool parseRequestLine(const char *start, const char *end);

    ParseStata state_;     ///< 当前解析状态
    HttpRequest request_;  ///< 已解析的 HTTP 请求对象
};