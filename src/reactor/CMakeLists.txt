add_library(reactor STATIC
    Acceptor.cc
    Buffer.cc
    Channel.cc
    EchoServer.cc
    EPollPoller.cc
    EventLoop.cc
    EventLoopThread.cc
    EventLoopThreadPool.cc
    InetAddress.cc
    Logger.cc
    Poller.cc
    Socket.cc
    SocketUtils.cc
    TcpConnection.cc
    TcpServer.cc
    Timer.cc
    TimerQueue.cc
)

target_include_directories(reactor PUBLIC ${PROJECT_SOURCE_DIR}/include/reactor ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(reactor PUBLIC spdlog::spdlog pthread)