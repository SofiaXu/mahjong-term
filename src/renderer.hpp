#pragma once
#include "mahjong.hpp"
#include "util.hpp"
#include <string>
#include <vector>
#include <iostream>
#ifdef WIN32
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

class Renderer
{
private:
    const int min_rows{40}, min_cols{120},
        left_player_cols{20}, left_player_rows{40},
        right_player_cols{20}, right_player_rows{40},
        top_player_rows{5}, bottom_player_rows{7}, header_rows{5};
    int rows{35}, cols{120};
    int center_cols{80};
    void enter_alt()
    {
        std::cout << ansi::alt_screen_on() << ansi::hide_cursor() << ansi::clear() << ansi::home();
        std::cout.flush();
    }
    void exit_alt()
    {
        std::cout << ansi::show_cursor() << ansi::alt_screen_off();
        std::cout.flush();
    }
    void enable_raw_mode();
    void disable_raw_mode();
    std::string wind_string(int wind, bool isDealer)
    {
        static const std::array<std::string, 4> windChars{"东", "南", "西", "北"};
        return (isDealer ? "[" : " ") + windChars[wind % 4] + (isDealer ? "]" : " ");
    }

public:
    bool can_draw{true};
    bool is_start{false};
    // RAII-style interface
    Renderer() = default;
    ~Renderer() { stop(); }
    void start()
    {
        resize();
        if (can_draw)
        {
            enter_alt();
            enable_raw_mode();
            // draw_board_background();
            is_start = true;
        }
    }
    void stop()
    {
        std::cout << ansi::clear();
        std::cout.flush();
        disable_raw_mode();
        exit_alt();
        is_start = false;
    }
    void draw_screen_too_small_message()
    {
        std::cout << ansi::clear() << ansi::home();
        std::string msg = "终端窗口太小（当前大小 " + std::to_string(cols) + "x" + std::to_string(rows) + "），请调整到至少 " + std::to_string(min_cols) + "x" + std::to_string(min_rows) + " 后重试。";
        int startCol = (cols - static_cast<int>(msg.size())) / 2;
        int startRow = rows / 2;
        std::cout << ansi::move(startRow, startCol) << ansi::bold() << msg << ansi::reset();
        std::cout.flush();
    }
    void resize()
    {
#ifdef WIN32
        // Windows-specific resizing code
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi);
        rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
        cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
#else
        struct winsize ws;
        ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws);
        rows = ws.ws_row;
        cols = ws.ws_col;
        center_cols = cols - right_player_cols - left_player_cols;
        can_draw = (rows > min_rows && cols > min_cols);
        if (!can_draw)
        {
            draw_screen_too_small_message();
        }
#endif
    }
    void draw_header(const GameState &st);
    void draw_left_player(const Player &p);
    void draw_right_player(const Player &p);
    void draw_top_player(const Player &p);
    void draw_bottom_player(const Player &p);
    void draw_player(const Player &p, int playerIdx);
    void draw_discardArea(const GameState &st);
    void draw_all(const std::array<Player, 4> &ps, const GameState &st);
    void clear();
    void end_draw();
    void draw_bottom_player_tile_selection(const Player &p, int selectedIdx);
    void draw_message_line(const std::string &msg);
    void draw_action_bar(const std::vector<std::string> &labels);
    void draw_summary_block(const std::vector<std::string> &lines);
};
