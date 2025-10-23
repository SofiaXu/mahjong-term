#include "renderer.hpp"
#include <algorithm>
#include <sstream>
// platform headers for raw mode
#ifndef _WIN32
#include <termios.h>
#include <fcntl.h>
#endif

static std::string fmt_score(int value)
{
    return std::string(value >= 0 ? "+" : "") + std::to_string(value);
}

void Renderer::enable_raw_mode()
{
#ifdef _WIN32
    // Enable ENABLE_VIRTUAL_TERMINAL_INPUT so we can read raw input if needed
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn == INVALID_HANDLE_VALUE)
        return;
    DWORD mode = 0;
    if (!GetConsoleMode(hIn, &mode))
        return;
    // Save mode in static for disable
    static DWORD oldMode = mode;
    oldMode = mode;
    // disable line input, echo input
    DWORD newMode = mode & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT);
    newMode |= ENABLE_WINDOW_INPUT; // keep window input so resize events may work
    SetConsoleMode(hIn, newMode);
#else
    static struct termios orig_term;
    struct termios raw;
    if (tcgetattr(STDIN_FILENO, &orig_term) == -1)
        return;
    raw = orig_term;
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_iflag &= ~(IXON | ICRNL | BRKINT | INPCK | ISTRIP);
    raw.c_oflag &= ~(OPOST);
    raw.c_cflag |= (CS8);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
#endif
}

void Renderer::disable_raw_mode()
{
#ifdef _WIN32
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn == INVALID_HANDLE_VALUE)
        return;
    // restore by enabling line input and echo
    DWORD mode = 0;
    if (!GetConsoleMode(hIn, &mode))
        return;
    mode |= (ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT);
    SetConsoleMode(hIn, mode);
#else
    static struct termios orig_term;
    // Attempt to restore saved settings - best-effort
    if (tcgetattr(STDIN_FILENO, &orig_term) == -1)
        return;
    orig_term.c_lflag |= (ECHO | ICANON | IEXTEN | ISIG);
    orig_term.c_iflag |= (IXON | ICRNL);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_term);
#endif
}

void Renderer::update_layout()
{
    layout.headerRow = 2;
    layout.messageRow = std::max(layout.headerRow + 1, 3);
    layout.topPlayerRow = std::max(header_rows + 1, layout.messageRow + 1);

    // 统一计算中心区域（弃牌区和记分板共享）
    layout.centerAreaStartRow = layout.topPlayerRow + top_player_rows; // 标签行
    layout.centerAreaGridRow = layout.centerAreaStartRow + 1;          // 内容起始行
    layout.bottomPlayerRow = rows - bottom_player_rows;

    // 中心区域可用行数：从内容起始行到底部玩家区域之前
    layout.centerAreaRows = std::max(0, layout.bottomPlayerRow - layout.centerAreaGridRow - 1);

    layout.selectionRow = std::min(layout.bottomPlayerRow + 2, rows - 3);
    if (layout.selectionRow < layout.bottomPlayerRow)
        layout.selectionRow = layout.bottomPlayerRow;
    layout.actionRow = std::max(layout.selectionRow + 2, rows - 2);
    if (layout.actionRow >= rows)
        layout.actionRow = rows - 1;
}
void Renderer::draw_header(const GameState &st)
{
    const int startRow = layout.headerRow;
    const int startCol = left_player_cols;
    const int width = center_cols;
    std::ostringstream oss;
    int displayRound = st.round > 0 ? st.round : 1;
    oss << "四人麻将 (带花 / 258 将)  |  余牌: " << st.wall.size()
        << "  |  局数: " << displayRound
        << "  |  当前: P" << (st.curPlayer + 1);
    // draw header line centered
    int headerStartCol = startCol + (width - static_cast<int>(oss.str().size())) / 2;
    std::cout << ansi::move(startRow, headerStartCol) << ansi::bold() << oss.str() << ansi::reset();
}

void Renderer::draw_left_player(const Player &p)
{
    const int startCol = 2;
    const int startRow = 2;
    std::cout << ansi::move(startRow, startCol) << ansi::bold() << wind_string(p.wind, p.dealer) << ' ' << p.name << ansi::reset();
    std::cout << ansi::move(startRow + 1, startCol) << "手牌数: " << p.concealed.size();
    std::cout << ansi::move(startRow + 2, startCol) << "花(" << p.flowers.size() << "): ";
    for (auto &f : p.flowers)
        std::cout << f.emoji << ' ';
    std::cout << ansi::move(startRow + 3, startCol) << "得分: " << fmt_score(p.roundScore);
    std::cout << ansi::move(startRow + 4, startCol) << "总分: " << p.totalScore;
    std::cout << ansi::move(startRow + 5, startCol) << "副露: " << p.melds.size();
    for (size_t i = 0; i < p.melds.size(); ++i)
    {
        const auto &m = p.melds[i];
        std::string tag = "[副露]";
        if (m.type == MeldType::Chow)
            tag = "[吃]";
        else if (m.type == MeldType::Pong)
            tag = "[碰]";
        else if (m.type == MeldType::Kong)
            tag = "[杠]";
        std::cout << ansi::move(startRow + 6 + static_cast<int>(i), startCol) << tag << ' ';
        for (auto &t : m.tiles)
            std::cout << t.emoji << ' ';
    }
}

void Renderer::draw_right_player(const Player &p)
{
    const int startCol = cols - right_player_cols + 2;
    const int startRow = 2;
    std::cout << ansi::move(startRow, startCol) << ansi::bold() << wind_string(p.wind, p.dealer) << ' ' << p.name << ansi::reset();
    std::cout << ansi::move(startRow + 1, startCol) << "手牌数: " << p.concealed.size();
    std::cout << ansi::move(startRow + 2, startCol) << "花(" << p.flowers.size() << "): ";
    for (auto &f : p.flowers)
        std::cout << f.emoji << ' ';
    std::cout << ansi::move(startRow + 3, startCol) << "得分: " << fmt_score(p.roundScore);
    std::cout << ansi::move(startRow + 4, startCol) << "总分: " << p.totalScore;
    std::cout << ansi::move(startRow + 5, startCol) << "副露: " << p.melds.size();
    for (size_t i = 0; i < p.melds.size(); ++i)
    {
        const auto &m = p.melds[i];
        std::string tag = "[副露]";
        if (m.type == MeldType::Chow)
            tag = "[吃]";
        else if (m.type == MeldType::Pong)
            tag = "[碰]";
        else if (m.type == MeldType::Kong)
            tag = "[杠]";
        std::cout << ansi::move(startRow + 6 + static_cast<int>(i), startCol) << tag << ' ';
        for (auto &t : m.tiles)
            std::cout << t.emoji << ' ';
    }
}

void Renderer::draw_top_player(const Player &p)
{
    const int startCol = left_player_cols;
    const int startRow = layout.topPlayerRow;
    std::cout << ansi::move(startRow, startCol)
              << ansi::bold() << wind_string(p.wind, p.dealer) << ' ' << p.name << ansi::reset() << "  手牌数: " << p.concealed.size()
              << "  花(" << p.flowers.size() << "): ";
    for (auto &f : p.flowers)
        std::cout << f.emoji << ' ';
    std::cout << "  得分: " << fmt_score(p.roundScore) << "  总分: " << p.totalScore;
    if (!p.melds.empty())
    {
        std::cout << ansi::move(startRow + 1, startCol) << "副露: ";
        for (size_t i = 0; i < p.melds.size(); ++i)
        {
            const auto &m = p.melds[i];
            std::string tag = "[副露]";
            if (m.type == MeldType::Chow)
                tag = "[吃]";
            else if (m.type == MeldType::Pong)
                tag = "[碰]";
            else if (m.type == MeldType::Kong)
                tag = "[杠]";
            std::cout << tag << ' ';
            for (auto &t : m.tiles)
                std::cout << t.emoji << ' ';
            if (i + 1 != p.melds.size())
                std::cout << "  ";
        }
    }
}

void Renderer::draw_bottom_player(const Player &p)
{
    const int startCol = left_player_cols;
    const int startRow = layout.bottomPlayerRow;
    std::cout << ansi::move(startRow, startCol)
              << ansi::bold() << wind_string(p.wind, p.dealer) << ' ' << p.name << ansi::reset()
              << "  得分: " << fmt_score(p.roundScore) << "  总分: " << p.totalScore
              << "  花(" << p.flowers.size() << "): ";
    for (auto &f : p.flowers)
        std::cout << f.emoji << ' ';
    if (!p.melds.empty())
    {
        std::cout << ansi::move(startRow + 1, startCol) << "副露: ";
        for (size_t i = 0; i < p.melds.size(); ++i)
        {
            const auto &m = p.melds[i];
            std::string tag = "[副露]";
            if (m.type == MeldType::Chow)
                tag = "[吃]";
            else if (m.type == MeldType::Pong)
                tag = "[碰]";
            else if (m.type == MeldType::Kong)
                tag = "[杠]";
            std::cout << tag << ' ';
            for (auto &t : m.tiles)
                std::cout << t.emoji << ' ';
            if (i + 1 != p.melds.size())
                std::cout << "  ";
        }
    }
}

void Renderer::draw_player(const Player &p, int playerIdx)
{
    switch (playerIdx)
    {
    case 1:
        draw_left_player(p);
        break;
    case 2:
        draw_top_player(p);
        break;
    case 3:
        draw_right_player(p);
        break;
    case 0:
        draw_bottom_player(p);
    default:
        break;
    }
}

void Renderer::draw_discardArea(const GameState &st)
{
    const int startCol = left_player_cols;
    const int labelRow = layout.centerAreaStartRow;
    const int gridStartRow = layout.centerAreaGridRow;

    // 清空整个中心区域
    int clearEndRow = layout.bottomPlayerRow - 1;
    if (clearEndRow >= rows)
        clearEndRow = rows - 1;

    for (int r = labelRow; r <= clearEndRow; ++r)
    {
        if (r < 1)
            continue;
        std::cout << ansi::move(r, startCol) << std::string(center_cols, ' ');
    }

    std::cout << ansi::move(labelRow, startCol) << "弃牌区: ";

    // 使用统一的中心区域行数
    int gridRows = layout.centerAreaRows;
    if (gridRows <= 0)
        return;

    const int tileStride = 3;
    int perRow = std::max(1, center_cols / tileStride);
    int maxTiles = perRow * gridRows;
    size_t total = st.discards.size();
    size_t startIdx = (maxTiles > 0 && total > static_cast<size_t>(maxTiles)) ? total - maxTiles : 0;
    int row = 0;
    int col = 0;
    for (size_t i = startIdx; i < total; ++i)
    {
        int drawRow = gridStartRow + row;
        int drawCol = startCol + col * tileStride;
        if (drawRow >= rows)
            break;
        if (drawCol >= cols)
            drawCol = cols - 1;
        std::cout << ansi::move(drawRow, drawCol) << st.discards[i].emoji << ' ';
        ++col;
        if (col >= perRow)
        {
            col = 0;
            ++row;
            if (row >= gridRows)
                break;
        }
    }

    if (startIdx > 0)
    {
        std::string info = "(仅显示最近 " + std::to_string(total - startIdx) + "/" + std::to_string(total) + ")";
        int infoCol = startCol + 6;
        if (infoCol < cols)
        {
            if (static_cast<int>(info.size()) > center_cols - 6)
                info = "(仅显示最近 " + std::to_string(total - startIdx) + ")";
            std::cout << ansi::move(labelRow, infoCol) << ansi::dim() << info << ansi::reset();
        }
    }
}

void Renderer::draw_bottom_player_tile_selection(const Player &p, int selectedIdx)
{
    const int startCol = left_player_cols;
    const int startRow = layout.selectionRow;
    int idx = 0;
    // 清空行
    std::cout << ansi::move(startRow, startCol) << std::string(center_cols, ' ');
    std::cout << ansi::move(startRow, startCol);
    for (auto &t : p.concealed)
    {
        std::cout << ansi::move(startRow, startCol + idx * 3)
                  << (idx == selectedIdx ? ansi::invert() : "") << t.emoji << ansi::reset();
        idx++;
    }
}

void Renderer::draw_message_line(const std::string &msg)
{
    const int startRow = layout.messageRow;
    const int startCol = left_player_cols;
    const int width = center_cols;
    std::cout << ansi::move(startRow, startCol);
    // Clear the line first
    std::cout << std::string(width, ' ');
    std::cout << ansi::move(startRow, startCol);
    std::cout << ansi::bold() << msg << ansi::reset();
}

void Renderer::draw_action_bar(const std::vector<std::string> &labels)
{
    const int startRow = layout.actionRow;
    const int startCol = left_player_cols;
    const int width = center_cols;
    std::cout << ansi::move(startRow, startCol) << std::string(width, ' ');
    std::cout << ansi::move(startRow, startCol);
    for (size_t i = 0; i < labels.size(); ++i)
    {
        std::cout << labels[i];
        if (i + 1 < labels.size())
            std::cout << "   ";
    }
}

void Renderer::draw_summary_block(const std::vector<std::string> &lines)
{
    summaryVisible = !lines.empty();
    const int startCol = left_player_cols;
    const int width = center_cols;

    if (!summaryVisible)
    {
        // 不显示记分板时，清空区域已由 draw_discardArea 处理
        std::cout.flush();
        return;
    }

    // 记分板覆盖在中心区域之上，从中心区域起始行开始显示
    const int startRow = layout.centerAreaStartRow;

    // 清空整个中心区域（覆盖弃牌区）
    int clearEndRow = layout.bottomPlayerRow - 1;
    if (clearEndRow >= rows)
        clearEndRow = rows - 1;

    for (int r = startRow; r <= clearEndRow; ++r)
    {
        if (r < 1)
            continue;
        std::cout << ansi::move(r, startCol) << std::string(width, ' ');
    }

    // 使用统一的中心区域行数显示记分板
    int availableRows = layout.centerAreaRows + 1; // +1 包含标签行
    int blockRows = std::min(availableRows, static_cast<int>(lines.size()));

    for (int i = 0; i < blockRows; ++i)
    {
        int row = startRow + i;
        if (row >= rows)
            break;
        std::string text = lines[static_cast<size_t>(i)];
        if (static_cast<int>(text.size()) > width)
            text = text.substr(0, width);
        std::cout << ansi::move(row, startCol);
        if (i == 0)
        {
            std::cout << ansi::bold() << text << ansi::reset();
        }
        else
        {
            std::cout << text;
        }
    }
    std::cout.flush();
}

void Renderer::draw_all(const std::array<Player, 4> &ps, const GameState &st)
{
    draw_header(st);
    draw_bottom_player(ps[0]);
    draw_top_player(ps[2]);
    draw_right_player(ps[3]);
    draw_left_player(ps[1]);
    draw_discardArea(st);
    draw_action_bar({});
    if (!summaryVisible)
        draw_summary_block({});
    draw_bottom_player_tile_selection(ps[0], 0);
    end_draw();
}

void Renderer::clear()
{
    summaryVisible = false;
    std::cout << ansi::clear();
}

void Renderer::end_draw()
{
    std::cout.flush();
}
