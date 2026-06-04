#include <arpa/inet.h>
#include <iostream>
#include <cstring>
#include "InetAddress.h"

///
/// 构造函数：通过端口号创建监听地址
/// 将 sin_addr 设置为 INADDR_ANY，表示监听所有可用网络接口
/// @param port 端口号（主机字节序），会转换为网络字节序
///
InetAddress::InetAddress(uint16_t port)
{
    addr_.sin_family = AF_INET;                    // 设置地址族为 IPv4
    addr_.sin_addr.s_addr = htonl(INADDR_ANY);     // 监听所有接口
    addr_.sin_port = htons(port);                  // 端口号转换为网络字节序
}

///
/// 构造函数：通过IP地址和端口号创建地址
/// @param ip IP地址字符串（点分十进制格式，如 "192.168.1.1"）
/// @param port 端口号（主机字节序）
///
InetAddress::InetAddress(const std::string &ip, uint16_t port)
{
    addr_.sin_family = AF_INET;                    // 设置地址族为 IPv4
    addr_.sin_port = htons(port);                  // 端口号转换为网络字节序
    // 将点分十进制IP字符串转换为网络字节序的二进制形式
    if (inet_pton(AF_INET, ip.data(), &addr_.sin_addr) <= 0)
    {
        std::cerr << "inet_pton失败：" << std::strerror(errno) << std::endl;
        exit(EXIT_FAILURE);
    }
}

///
/// 构造函数：通过 sockaddr_in 结构体直接初始化
/// @param addr 已初始化的 sockaddr_in 结构体
///
InetAddress::InetAddress(const sockaddr_in &addr) : addr_(addr) {}

///
/// 获取IP地址字符串
/// 使用 inet_ntop 将网络字节序的二进制IP转换为点分十进制字符串
/// @return IP地址字符串
///
std::string InetAddress::Ip() const
{
    std::string buf(INET_ADDRSTRLEN, '\0');        // 预分配足够空间
    inet_ntop(AF_INET, &addr_.sin_addr, buf.data(), sizeof(buf));
    return buf;
}

///
/// 获取端口号
/// 使用 ntohs 将网络字节序转换为主机字节序
/// @return 端口号（主机字节序）
///
uint16_t InetAddress::Port() const
{
    return ntohs(addr_.sin_port);
}

///
/// 获取地址族
/// @return 地址族（AF_INET 表示 IPv4）
///
sa_family_t InetAddress::family() const
{
    return addr_.sin_family;
}

///
/// 获取格式化的 IP:端口字符串
/// @return 如 "192.168.1.1:8080" 格式的字符串
///
std::string InetAddress::IpPort() const
{
    return Ip() + ":" + std::to_string(Port());
}

///
/// 获取底层 sockaddr_in 结构体指针
/// @return const 指针，用于传递给系统调用
///
const sockaddr_in *InetAddress::getSockAddr() const
{
    return &addr_;
}