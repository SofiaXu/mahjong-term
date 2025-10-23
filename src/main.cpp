#include <algorithm>
#include <atomic>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <errno.h>
#include <iostream>
#include <string>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include <vector>
#include "game.hpp"
static std::atomic<bool> g_running{true};
static std::atomic<bool> g_needs_redraw{false};

void sigintHandler(int)
{
    g_running = false;
}

void sigwinchHandler(int)
{
    g_needs_redraw = true;
}

int main()
{
    signal(SIGINT, sigintHandler);
    signal(SIGWINCH, sigwinchHandler);

    auto game = std::make_unique<Game>();

    g_needs_redraw = true;
    game->start();

    // 将 STDIN 设置为非阻塞，记录原始标志以便退出时恢复
    int orig_flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    if (orig_flags != -1)
    {
        (void)fcntl(STDIN_FILENO, F_SETFL, orig_flags | O_NONBLOCK);
    }

    while (g_running)
    {
        if (g_needs_redraw)
        {
            game->resize();
            g_needs_redraw = false;
            continue;
        }

        char c;
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n > 0)
        {
            if (c == 'q')
                break;
            if (c == 'R')
            {
                g_needs_redraw = true;
                continue;
            }
            game->input(c);
        }
        else
        {
            if (n == -1)
            {
                if (errno == EINTR)
                {
                    // 被信号中断，重试循环
                    continue;
                }
                if (errno != EAGAIN && errno != EWOULDBLOCK)
                {
                    // 其他错误：避免紧密自旋，稍作休眠
                }
            }
            // 无输入时短暂休眠，避免占用 100% CPU
            usleep(1000); // ~1ms
        }
    }

    // 恢复 STDIN 原阻塞标志
    if (orig_flags != -1)
    {
        (void)fcntl(STDIN_FILENO, F_SETFL, orig_flags);
    }
    return 0;
}
