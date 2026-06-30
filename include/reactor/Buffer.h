#pragma once

#include <unistd.h>
#include <vector>
#include <string>

/// 基于 std::vector<char> 实现的缓冲区类，采用环形缓冲区设计
/// 用于网络数据的高效读写，支持从文件描述符读取数据
class Buffer
{
public:
    /// 预留的前置空间大小，用于在数据头部快速插入数据
    static const size_t kCheapPrepend = 8;
    /// 缓冲区初始大小
    static const size_t kInitialSize = 1024;

    /// 构造函数，初始化缓冲区
    Buffer();
    /// 析构函数
    ~Buffer();

    /// 获取可读字节数
    /// @return 可读数据的长度
    size_t readableBytes() const;

    /// 获取可写字节数
    /// @return 可写入数据的长度
    size_t writableBytes() const;

    /// 获取可预留字节数（readerIndex_ 之前的空间）
    /// @return 可预留空间的长度
    size_t prependableBytes() const;

    /// 获取可读数据的起始地址
    /// @return 指向可读数据开头的指针
    const char *peek() const;

    /// 从文件描述符读取数据到缓冲区
    /// @param fd 文件描述符
    /// @param saveErrno 用于保存错误码的指针
    /// @return 读取的字节数，失败返回 -1
    ssize_t readFd(int);

    /// 在缓冲区末尾追加数据
    /// @param data 数据指针
    /// @param len 数据长度
    void append(const char *data, size_t len);

    /// 在缓冲区末尾追加字符串
    /// @param str 要追加的字符串
    void append(const std::string &str);

    /// 确保缓冲区有足够的可写空间
    /// @param len 需要的可写空间大小
    void ensureWriteableBytes(size_t len);

    /// 从缓冲区读取指定长度的数据（移动读指针）
    /// @param len 要读取的字节数
    void retrieve(size_t len);

    /// 读取缓冲区中所有数据（重置读指针到写指针位置）
    void retrieveAll();

    /// 读取指定长度的数据并转换为字符串，同时移动读指针
    /// @param len 要读取的字节数
    /// @return 包含读取数据的字符串
    std::string retrieveAsString(size_t len);

    /// 读取缓冲区中所有数据并转换为字符串，同时重置读指针
    /// @return 包含所有可读数据的字符串
    std::string retrieveAllAsString();

    /// 在缓冲区中查找指定的字节序列
    /// 
    /// @param needle 要查找的字节序列
    /// @param len 序列长度
    /// @return 指向找到的序列起始位置的指针，如果未找到返回 nullptr
    const char *find(const char *needle, size_t len) const;

private:
    /// 获取缓冲区起始地址（非 const 版本）
    /// @return 缓冲区起始指针
    char *begin();

    /// 获取缓冲区起始地址（const 版本）
    /// @return 缓冲区起始指针
    const char *begin() const;

    /// 确保缓冲区有足够空间，必要时扩容或移动数据
    /// @param len 需要的空间大小
    void makeSpace(size_t len);

    /// 底层存储容器
    std::vector<char> buffer_;
    /// 读指针位置
    size_t readerIndex_;
    /// 写指针位置
    size_t writerIndex_;
};