#pragma once
#include "mahjong.hpp"
#include "util.hpp"
#include <array>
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
    struct Layout
    {
        int headerRow{2};
        int messageRow{3};
        int topPlayerRow{5};
        int centerAreaStartRow{8}; // 中心区域起始行（弃牌区标签）
        int centerAreaGridRow{9};  // 中心区域内容起始行（弃牌区/记分板内容）
        int centerAreaRows{14};    // 中心区域可用行数
        int bottomPlayerRow{24};
        int selectionRow{26};
        int actionRow{0};
    };

    const int min_rows{30}, min_cols{120},
        left_player_cols{22},
        right_player_cols{22},
        top_player_rows{4},
        bottom_player_rows{6},
        header_rows{4};
    int rows{35}, cols{120};
    int center_cols{80};
    Layout layout;
    bool summaryVisible{false};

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
    void update_layout();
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
        if (cols > 2 && static_cast<int>(msg.size()) >= cols)
            msg = msg.substr(0, cols - 2);
        int startCol = (cols > static_cast<int>(msg.size())) ? (cols - static_cast<int>(msg.size())) / 2 : 1;
        if (startCol < 1)
            startCol = 1;
        int startRow = rows / 2;
        if (startRow < 1)
            startRow = 1;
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
#endif
        center_cols = cols - right_player_cols - left_player_cols;
        if (center_cols < 1)
            center_cols = 1;
        update_layout();
        can_draw = (rows >= min_rows && cols >= min_cols);
        if (!can_draw)
        {
            draw_screen_too_small_message();
        }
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
