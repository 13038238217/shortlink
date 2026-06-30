#pragma once

#include <string>
#include <unordered_map>

class HttpRequest;
class HttpResponse;

// 静态文件处理器，负责将本地文件系统中的静态资源（HTML、CSS、JS、图片等）返回给客户端
class StaticFileHandler
{
public:
    // 构造函数，指定静态文件根目录，默认为 ./static
    explicit StaticFileHandler(const std::string &rootDir = "./static");

    // 处理静态文件请求，根据请求路径查找本地文件并写入响应
    // 返回 true 表示成功处理，false 表示文件不存在或路径非法
    bool handle(const HttpRequest &, HttpResponse &);

private:
    // 根据请求路径构建安全的本地文件路径，防止目录穿越攻击（如 ../ 等）
    std::string buildSafePath(const std::string &);

    // 读取指定路径的文件内容，以字符串形式返回
    std::string readFile(const std::string &);

    // 根据文件扩展名获取对应的 MIME 类型，用于设置响应头 Content-Type
    std::string getMineType(const std::string &);

    // 静态文件根目录路径
    std::string rootDir_;

    // 文件扩展名到 MIME 类型的映射表
    static const std::unordered_map<std::string, std::string> mimeTypes_;
};