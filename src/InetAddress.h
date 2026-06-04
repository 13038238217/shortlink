#pragma once
#include <netinet/in.h>
#include <string>

///
/// 网络地址封装类
/// 封装 sockaddr_in 结构体，提供方便的地址操作接口
///
class InetAddress
{
public:
    /// 默认构造函数，创建空地址（addr_ 成员默认初始化为全0）
    InetAddress() = default;

    /// 构造函数：通过端口号创建地址（用于监听）
    /// @param port 端口号（主机字节序）
    explicit InetAddress(uint16_t);

    /// 构造函数：通过IP地址和端口号创建地址
    /// @param ip IP地址字符串（如 "127.0.0.1"）
    /// @param port 端口号（主机字节序）
    InetAddress(const std::string &, uint16_t);

    /// 构造函数：通过 sockaddr_in 结构体创建地址
    /// @param addr sockaddr_in 结构体引用
    explicit InetAddress(const sockaddr_in &);

    /// 获取IP地址字符串
    /// @return IP地址字符串（如 "192.168.1.1"）
    std::string Ip() const;

    /// 获取端口号
    /// @return 端口号（主机字节序）
    uint16_t Port() const;

    /// 获取地址族
    /// @return 地址族（如 AF_INET）
    sa_family_t family() const;

    /// 获取IP:端口字符串
    /// @return 格式化的地址字符串（如 "192.168.1.1:8080"）
    std::string IpPort() const;

    /// 获取底层 sockaddr_in 结构体指针（const版本）
    /// @return sockaddr_in 常量指针
    const sockaddr_in *getSockAddr() const;

private:
    /// 底层网络地址结构体
    sockaddr_in addr_{};
};