#include <sys/stat.h>
#include "http/StaticFileHandler.h"
#include "fstream"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include "http/HttpRouter.h"

// 构造函数：初始化静态文件根目录，确保路径以 '/' 结尾，便于后续拼接
StaticFileHandler::StaticFileHandler(const std::string &rootDir) : rootDir_(rootDir)
{
    if (!rootDir_.empty() && rootDir.back() != '/')
    {
        rootDir_ += '/';
    }
}

// 处理静态文件请求的主入口
// 流程：解析请求路径 → 构建安全本地路径 → 检查文件存在性 → 读取文件 → 设置响应
// 返回 true 表示成功返回 200 响应，false 表示 4xx/5xx 错误
bool StaticFileHandler::handle(const HttpRequest &req, HttpResponse &resp)
{
    std::string path = req.path();

    // 根路径默认返回 index.html
    if (path == "/")
    {
        path = "/index.html";
    }

    // 构建安全的本地文件路径，防止目录穿越
    std::string filePath = buildSafePath(path);
    if (filePath.empty())
    {
        resp.set400BadRequest();
        return false;
    }

    // 检查文件是否存在且为普通文件
    struct stat fileStat;
    if (stat(filePath.c_str(), &fileStat) != 0 || !S_ISREG(fileStat.st_mode))
    {
        resp.set404NotFound();
        return false;
    }

    // 读取文件内容，若文件非空但读取失败则返回 500
    std::string content = readFile(filePath);
    if (content.empty() && fileStat.st_size > 0)
    {
        resp.set500InternalServerError();
        return false;
    }

    // 根据扩展名获取 MIME 类型，设置 200 响应
    std::string mime = getMineType(filePath);
    resp.set200Ok(mime);
    resp.setBody(std::move(content));
    return true;
}

// 构建安全的本地文件路径
// 检测 URL 路径中是否包含 ".." 来防止目录穿越攻击
// 返回空字符串表示路径非法
std::string StaticFileHandler::buildSafePath(const std::string &urlPath)
{
    if (urlPath.find("..") != std::string::npos)
    {
        return "";
    }
    // 拼接根目录与请求路径，去掉路径开头的 '/' 避免产生双斜杠
    return rootDir_ + (urlPath.front() == '/' ? urlPath.substr(1) : urlPath);
}

// 以二进制方式读取整个文件内容
// 使用 ate 模式打开以快速获取文件大小，一次性分配足够内存后读取
// 读取失败返回空字符串
std::string StaticFileHandler::readFile(const std::string &filePath)
{
    // 以二进制模式打开，ate 将文件指针定位到末尾
    std::ifstream file(filePath, std::ios::binary | std::ios::ate);
    if (!file.is_open())
    {
        return "";
    }

    // tellg 获取文件大小（即末尾位置），然后回到开头
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    // 预分配字符串内存，一次性读取全部内容
    std::string content(size, '\0');
    if (!file.read(&content[0], size))
    {
        return "";
    }

    return content;
}

// 根据文件路径中的扩展名查找对应的 MIME 类型
// 未找到匹配时返回默认的二进制流类型
std::string StaticFileHandler::getMineType(const std::string &filePath)
{
    // 查找最后一个 '.' 的位置，提取扩展名
    size_t dotPos = filePath.rfind('.');
    if (dotPos == std::string::npos)
    {
        return "application/octet-stream";
    }

    std::string ext = filePath.substr(dotPos);
    auto it = mimeTypes_.find(ext);
    if (it != mimeTypes_.end())
    {
        return it->second;
    }
    return "application/octet-stream";
}

// 静态 MIME 类型映射表，扩展名 → Content-Type
const std::unordered_map<std::string, std::string> StaticFileHandler::mimeTypes_ = {
    // 文本类
    {".html", "text/html; charset=utf-8"},
    {".htm", "text/html; charset=utf-8"},
    {".css", "text/css; charset=utf-8"},
    {".js", "application/javascript; charset=utf-8"},
    {".json", "application/json; charset=utf-8"},
    {".xml", "application/xml; charset=utf-8"},
    {".txt", "text/plain; charset=utf-8"},
    {".csv", "text/csv; charset=utf-8"},

    // 图片类
    {".png", "image/png"},
    {".jpg", "image/jpeg"},
    {".jpeg", "image/jpeg"},
    {".gif", "image/gif"},
    {".svg", "image/svg+xml"},
    {".ico", "image/x-icon"},
    {".webp", "image/webp"},
    {".bmp", "image/bmp"},

    // 字体类
    {".woff", "font/woff"},
    {".woff2", "font/woff2"},
    {".ttf", "font/ttf"},
    {".eot", "application/vnd.ms-fontobject"},
    {".otf", "font/otf"},

    // 音视频类
    {".mp3", "audio/mpeg"},
    {".mp4", "video/mp4"},
    {".webm", "video/webm"},
    {".ogg", "audio/ogg"},
    {".wav", "audio/wav"},

    // 其他
    {".pdf", "application/pdf"},
    {".zip", "application/zip"},
    {".wasm", "application/wasm"},
};