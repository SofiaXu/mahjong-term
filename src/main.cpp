#include <algorithm>
#include <atomic>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <string>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include <vector>
#include "game.hpp"
static std::atomic<bool> g_running{true};
static std::atomic<bool> g_needs_redraw{false};

// void disableRawMode()
// {
//     tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
//     // leave alternate screen
//     std::cout << "\x1b[?1049l" << std::flush;
// }

// void enableRawMode()
// {
//     tcgetattr(STDIN_FILENO, &orig_termios);
//     atexit(disableRawMode);
//     struct termios raw = orig_termios;
//     raw.c_lflag &= ~(ECHO | ICANON | ISIG);
//     raw.c_cc[VMIN] = 0;
//     raw.c_cc[VTIME] = 1; // 0.1s
//     tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
//     // use alternate screen
//     std::cout << "\x1b[?1049h" << std::flush;
// }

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
    while (g_running)
    {
        if (g_needs_redraw)
        {
            game->resize();
            g_needs_redraw = false;
        }

        // read keys non-blocking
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
    }
    return 0;
}
