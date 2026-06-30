#include <cassert>
#include <sys/uio.h>
#include <algorithm>
#include "Buffer.h"

/// 构造函数：初始化缓冲区大小和读写指针位置
/// 缓冲区总大小 = kCheapPrepend(前置预留空间) + kInitialSize(初始数据空间)
/// 读写指针都初始化为 kCheapPrepend，此时缓冲区为空
Buffer::Buffer() : buffer_(kCheapPrepend + kInitialSize),
                   readerIndex_(kCheapPrepend), writerIndex_(kCheapPrepend)
{
}

/// 析构函数：默认实现，vector 会自动释放内存
Buffer::~Buffer() = default;

/// 获取可读字节数
/// @return 写指针位置 - 读指针位置
size_t Buffer::readableBytes() const
{
    return writerIndex_ - readerIndex_;
}

/// 获取可写字节数
/// @return 缓冲区总大小 - 写指针位置
size_t Buffer::writableBytes() const
{
    return buffer_.size() - writerIndex_;
}

/// 获取可预留字节数（读指针之前的空间）
/// @return 读指针位置
size_t Buffer::prependableBytes() const
{
    return readerIndex_;
}

/// 获取可读数据的起始地址
/// @return 缓冲区起始地址 + 读指针偏移
const char *Buffer::peek() const
{
    return begin() + readerIndex_;
}

/// 从文件描述符读取数据到缓冲区（使用 readv 实现分散读）
/// 设计思路：使用 readv 一次性读取数据到两个缓冲区（内部缓冲区 + 临时栈缓冲区）
/// 避免单次读取数据量过大时需要多次 read 调用或预分配大量内存
/// @param fd 文件描述符（通常是 socket）
/// @return 读取的字节数；-1 表示发生错误；0 表示对端关闭；>0 表示成功读取的字节数
ssize_t Buffer::readFd(int fd)
{
    char extrabuf[65536];       // 64KB 栈上临时缓冲区，用于存储溢出数据
    struct iovec vec[2];        // 分散读向量，支持一次读取到多个缓冲区
    vec[1].iov_base = extrabuf; // 第二个缓冲区固定为临时栈缓冲区
    vec[1].iov_len = sizeof(extrabuf);

    ssize_t cnt = 0; // 累计读取的总字节数
    ssize_t n{};     // 单次 readv 返回的字节数
    while (true)
    {
        // 每次循环重新计算可写空间，因为 writerIndex_ 可能在上次迭代中已更新
        const size_t writable = writableBytes();
        vec[0].iov_base = begin() + writerIndex_; // 第一个缓冲区为内部缓冲区的可写部分
        vec[0].iov_len = writable;
        // 如果内部缓冲区空间小于临时缓冲区，则使用双缓冲区；否则只用内部缓冲区
        const int iovcnt = (writable < sizeof(extrabuf)) ? 2 : 1;

        // 使用 readv 系统调用一次性读取数据到多个缓冲区
        n = readv(fd, vec, iovcnt);
        if (n < 0)
        {
            // EAGAIN/EWOULDBLOCK 表示非阻塞 IO 暂时无数据可读
            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                // 如果已经读取到数据则返回已读取量，否则返回 -1 表示无数据
                return cnt > 0 ? cnt : n;
            }
            else if (errno == EINTR)
            {
                // 被信号中断，不视为错误，继续循环重试
                continue;
            }
            // 其他错误，返回 -1
            return n;
        }
        else if (n == 0)
        {
            // 对端关闭连接：如果之前已经读到数据，返回已读字节数
            // （ET 模式下一次事件可能同时包含数据和 FIN）
            return cnt > 0 ? cnt : 0;
        }
        else if (static_cast<size_t>(n) <= writable)
        {
            // 数据全部写入内部缓冲区，只需移动写指针即可
            writerIndex_ += n;
            cnt += n;
        }
        else
        {
            cnt += n;
            // 数据超出内部缓冲区容量，先将内部缓冲区填满
            writerIndex_ = buffer_.size();
            // 剩余数据从临时缓冲区追加到内部缓冲区（会触发缓冲区扩容）
            append(extrabuf, n - writable);
        }
    }
}

/// 在缓冲区末尾追加数据
/// @param data 数据指针
/// @param len 数据长度
void Buffer::append(const char *data, size_t len)
{
    ensureWriteableBytes(len);                           // 确保有足够空间
    std::copy(data, data + len, begin() + writerIndex_); // 拷贝数据
    writerIndex_ += len;                                 // 移动写指针
}

/// 在缓冲区末尾追加字符串
/// @param str 要追加的字符串
void Buffer::append(const std::string &str)
{
    append(str.data(), str.size());
}

/// 确保缓冲区有足够的可写空间
/// @param len 需要的可写空间大小
void Buffer::ensureWriteableBytes(size_t len)
{
    if (writableBytes() < len)
    {
        makeSpace(len); // 空间不足时扩容或移动数据
    }
    assert(writableBytes() >= len); // 确保空间足够
}

/// 从缓冲区读取指定长度的数据（移动读指针）
/// @param len 要读取的字节数
void Buffer::retrieve(size_t len)
{
    assert(len <= readableBytes()); // 确保有足够数据可读
    if (len < readableBytes())
    {
        readerIndex_ += len; // 部分读取，移动读指针
    }
    else
    {
        retrieveAll(); // 全部读取，重置指针
    }
}

/// 读取缓冲区中所有数据（重置读写指针到初始位置）
void Buffer::retrieveAll()
{
    readerIndex_ = kCheapPrepend;
    writerIndex_ = kCheapPrepend;
}

/// 读取指定长度的数据并转换为字符串，同时移动读指针
/// @param len 要读取的字节数
/// @return 包含读取数据的字符串
std::string Buffer::retrieveAsString(size_t len)
{
    assert(len <= readableBytes());
    std::string result(peek(), len); // 从可读位置构造字符串
    retrieve(len);                   // 移动读指针
    return result;
}

/// 读取缓冲区中所有数据并转换为字符串，同时重置读写指针
/// @return 包含所有可读数据的字符串
std::string Buffer::retrieveAllAsString()
{
    return retrieveAsString(readableBytes());
}

/// 在缓冲区中查找指定的字节序列
/// 
/// @param needle 要查找的字节序列
/// @param len 序列长度
/// @return 指向找到的序列起始位置的指针，如果未找到返回 nullptr
const char *Buffer::find(const char *needle, size_t len) const
{
    if (len == 0 || readableBytes() < len)
    {
        return nullptr;
    }
    
    const char *crlf = std::search(peek(), begin() + writerIndex_, needle, needle + len);
    return crlf == begin() + writerIndex_ ? nullptr : crlf;
}

/// 获取缓冲区起始地址（非 const 版本）
/// @return 缓冲区起始指针
char *Buffer::begin()
{
    return &*buffer_.begin();
}

/// 获取缓冲区起始地址（const 版本）
/// @return 缓冲区起始指针
const char *Buffer::begin() const
{
    return &*buffer_.begin();
}

/// 确保缓冲区有足够空间，必要时扩容或移动数据
/// 策略：优先尝试移动数据（将可读数据移到缓冲区开头），空间不足时再扩容
/// @param len 需要的空间大小
void Buffer::makeSpace(size_t len)
{
    // 可写空间 + 前置预留空间 < 需要的空间 + kCheapPrepend
    if (writableBytes() + prependableBytes() < len + kCheapPrepend)
    {
        // 扩容：直接调整缓冲区大小
        buffer_.resize(writerIndex_ + len);
    }
    else
    {
        // 移动数据：将可读数据复制到缓冲区开头，释放前置空间
        assert(kCheapPrepend < readerIndex_);
        size_t readable = readableBytes();
        std::copy(begin() + readerIndex_, begin() + writerIndex_, begin() + kCheapPrepend);
        readerIndex_ = kCheapPrepend;
        writerIndex_ = readerIndex_ + readable;
        assert(readable == readableBytes()); // 确保数据完整性
    }
}