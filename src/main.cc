#include "EventLoop.h"
#include "EchoServer.h"
int main(int argc, char const *argv[])
{
    EventLoop loop;
    EchoServer server(&loop, 8888);
    server.start();
    loop.loop();

    return 0;
}
