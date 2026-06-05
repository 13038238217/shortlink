include_directories(${PROJECT_SOURCE_DIR}/src/include)

add_executable(
    main 
    main.cc 
    Channel.cc 
    EPollPoller.cc 
    EventLoop.cc 
    Poller.cc 
    EventLoopThread.cc 
    EventLoopThreadPool.cc
    EchoServer.cc
    Buffer.cc
    TcpConnection.cc
    SocketUtils.cc
    Timer.cc
    TimerQueue.cc
    socket.cc
    Acceptor.cc
    TcpServer.cc
    InetAddress.cc
    Logger.cc
)

add_executable(
    client
    Client.cc
)

target_link_libraries(main PRIVATE spdlog::spdlog)