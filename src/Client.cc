/**
 * @file Client.cc
 * @brief 简单的TCP客户端实现
 * 
 * 功能：
 * 1. 连接到指定服务器
 * 2. 从标准输入读取数据并发送到服务器
 * 3. 接收服务器响应
 * 4. 自动响应PING心跳包
 */

#include <iostream>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <thread>
#include <atomic>
#include <csignal>

const std::string kPingPacket = "PING";
const std::string kPongPacket = "PONG";

std::atomic<bool> g_running(true);
int g_socketFd = -1;

void signalHandler(int signum) {
    g_running = false;
    if (g_socketFd >= 0) {
        shutdown(g_socketFd, SHUT_RDWR);
        close(g_socketFd);
    }
    std::cout << "\n客户端已退出" << std::endl;
    exit(0);
}

void receiveThread() {
    char buffer[1024];
    std::string pendingData;
    
    while (g_running) {
        ssize_t n = read(g_socketFd, buffer, sizeof(buffer) - 1);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // 非阻塞模式下没有数据可读，等待一下再重试
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            std::cerr << "读取失败: " << std::strerror(errno) << std::endl;
            break;
        }
        if (n == 0) {
            // 连接被关闭
            std::cout << "连接已关闭" << std::endl;
            break;
        }
        
        buffer[n] = '\0';
        pendingData += buffer;
        
        // 处理收到的数据
        while (!pendingData.empty()) {
            // 检查是否是PING包
            if (pendingData.size() >= kPingPacket.size() &&
                pendingData.substr(0, kPingPacket.size()) == kPingPacket) {
                std::cout << "[收到] PING -> 自动回复 PONG" << std::endl;
                send(g_socketFd, kPongPacket.data(), kPongPacket.size(), 0);
                pendingData = pendingData.substr(kPingPacket.size());
            }
            // 检查是否是PONG包
            else if (pendingData.size() >= kPongPacket.size() &&
                     pendingData.substr(0, kPongPacket.size()) == kPongPacket) {
                std::cout << "[收到] PONG (心跳响应)" << std::endl;
                pendingData = pendingData.substr(kPongPacket.size());
            }
            // 普通数据
            else {
                std::cout << "[收到] " << pendingData << std::endl;
                pendingData.clear();
            }
        }
    }
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "用法: " << argv[0] << " <服务器IP> <端口>" << std::endl;
        return 1;
    }
    
    const char* serverIp = argv[1];
    int port = std::stoi(argv[2]);
    
    // 注册信号处理
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    // 创建socket
    g_socketFd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_socketFd < 0) {
        std::cerr << "创建socket失败: " << std::strerror(errno) << std::endl;
        return 1;
    }
    
    // 设置非阻塞模式
    int flags = fcntl(g_socketFd, F_GETFL, 0);
    fcntl(g_socketFd, F_SETFL, flags | O_NONBLOCK);
    
    // 设置服务器地址
    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    if (inet_pton(AF_INET, serverIp, &serverAddr.sin_addr) <= 0) {
        std::cerr << "无效的IP地址: " << serverIp << std::endl;
        close(g_socketFd);
        return 1;
    }
    
    std::cout << "正在连接到 " << serverIp << ":" << port << "..." << std::endl;
    
    // 尝试连接
    int ret = connect(g_socketFd, (sockaddr*)&serverAddr, sizeof(serverAddr));
    if (ret < 0 && errno != EINPROGRESS) {
        std::cerr << "连接失败: " << std::strerror(errno) << std::endl;
        close(g_socketFd);
        return 1;
    }
    
    // 等待连接完成（非阻塞连接需要轮询）
    fd_set writeSet;
    FD_ZERO(&writeSet);
    FD_SET(g_socketFd, &writeSet);
    
    timeval timeout{};
    timeout.tv_sec = 5;
    timeout.tv_usec = 0;
    
    ret = select(g_socketFd + 1, nullptr, &writeSet, nullptr, &timeout);
    if (ret <= 0) {
        std::cerr << "连接超时" << std::endl;
        close(g_socketFd);
        return 1;
    }
    
    // 检查连接是否成功
    int error = 0;
    socklen_t len = sizeof(error);
    getsockopt(g_socketFd, SOL_SOCKET, SO_ERROR, &error, &len);
    if (error != 0) {
        std::cerr << "连接失败: " << std::strerror(error) << std::endl;
        close(g_socketFd);
        return 1;
    }
    
    std::cout << "连接成功！" << std::endl;
    std::cout << "输入消息发送到服务器（按Ctrl+C退出）:" << std::endl;
    
    // 创建接收线程
    std::thread recvThread(receiveThread);
    recvThread.detach();
    
    // 主线程处理用户输入
    std::string input;
    while (g_running) {
        std::getline(std::cin, input);
        if (!g_running) break;
        
        if (input.empty()) continue;
        
        ssize_t n = send(g_socketFd, input.data(), input.size(), 0);
        if (n < 0) {
            std::cerr << "发送失败: " << std::strerror(errno) << std::endl;
            break;
        }
        std::cout << "[发送] " << input << std::endl;
    }
    
    return 0;
}