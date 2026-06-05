#pragma once

namespace SocketUtils
{
    int setNonBlockAndCloseOnExec(int);
    void setReuseAddr(int);
}