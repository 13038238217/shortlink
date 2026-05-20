#include "SocketUtils.h"
#include <sys/fcntl.h>
#include <sys/socket.h>

namespace SocketUtils
{
    int setNonBlockAndCloseOnExec(int fd)
    {
        int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK | O_CLOEXEC);
        return fd;
    }
    void setReuseAddr(int fd)
    {
        int opt = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    }
}