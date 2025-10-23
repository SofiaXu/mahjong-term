#include "mahjong.hpp"
#include "util.hpp"
#include <unordered_map>
#include <cassert>
#include <algorithm>

static std::string emoji_of(Suit s, int r)
{
    // 参考 Unicode Mahjong Tiles：
    // Winds:   U+1F000..U+1F003
    // Dragons: U+1F004..U+1F006
    // Man:     U+1F007..U+1F00F (1..9)
    // Sou:     U+1F010..U+1F018 (1..9)
    // Pin:     U+1F019..U+1F021 (1..9)
    // Flowers: U+1F022..U+1F029 (1..8)（部分终端可能字体缺失）
    char32_t cp = 0;
    switch (s)
    {
    case Suit::Wind:
        cp = 0x1F000 + (r - 1);
        break; // E,S,W,N
    case Suit::Dragon:
        cp = 0x1F004 + (r - 1);
        break; // Red,Green,White
    case Suit::Man:
        cp = 0x1F006 + r;
        break; // 1->🀇
    case Suit::Sou:
        cp = 0x1F00F + r;
        break; // 1->🀐
    case Suit::Pin:
        cp = 0x1F018 + r;
        break; // 1->🀙
    case Suit::Flower:
        cp = 0x1F021 + r;
        break; // 1->🀢(可能不全)
    }
    // 将 U+XXXXXX 转成 UTF-8
    std::string out;
    auto encode = [&](char32_t c)
    {
        if (c <= 0x7F)
            out.push_back(static_cast<char>(c));
        else if (c <= 0x7FF)
        {
            out.push_back(0xC0 | ((c >> 6) & 0x1F));
            out.push_back(0x80 | (c & 0x3F));
        }
        else if (c <= 0xFFFF)
        {
            out.push_back(0xE0 | ((c >> 12) & 0x0F));
            out.push_back(0x80 | ((c >> 6) & 0x3F));
            out.push_back(0x80 | (c & 0x3F));
        }
        else
        {
            out.push_back(0xF0 | ((c >> 18) & 0x07));
            out.push_back(0x80 | ((c >> 12) & 0x3F));
            out.push_back(0x80 | ((c >> 6) & 0x3F));
            out.push_back(0x80 | (c & 0x3F));
        }
    };
    encode(cp);
    return out;
}

std::vector<Tile> make_standard_wall()
{
    std::vector<Tile> wall;
    int id = 0;

    auto add_quad = [&](Suit s, int r)
    {
        for (int k = 0; k < 4; ++k)
            wall.push_back(Tile{s, r, id++, emoji_of(s, r)});
    };

    // Man/Pin/Sou 1-9 ×4
    for (int r = 1; r <= 9; ++r)
        add_quad(Suit::Man, r);
    for (int r = 1; r <= 9; ++r)
        add_quad(Suit::Pin, r);
    for (int r = 1; r <= 9; ++r)
        add_quad(Suit::Sou, r);

    // Winds: 1:E 2:S 3:W 4:N
    for (int r = 1; r <= 4; ++r)
        add_quad(Suit::Wind, r);

    // Dragons: 1:Red 2:Green 3:White
    for (int r = 1; r <= 3; ++r)
        add_quad(Suit::Dragon, r);

    // Flowers: 1..8 ×1
    for (int r = 1; r <= 8; ++r)
        wall.push_back(Tile{Suit::Flower, r, id++, emoji_of(Suit::Flower, r)});

    shuffle_vec(wall);
    return wall;
}

std::string tile_compact(const Tile &t)
{
    switch (t.suit)
    {
    case Suit::Man:
        return "M" + std::to_string(t.rank);
    case Suit::Pin:
        return "P" + std::to_string(t.rank);
    case Suit::Sou:
        return "S" + std::to_string(t.rank);
    case Suit::Wind:
        return std::string("W") + "ESWN"[t.rank - 1];
    case Suit::Dragon:
        return std::string("D") + "RGW"[t.rank - 1];
    case Suit::Flower:
        return "F" + std::to_string(t.rank);
    }
    return "?";
}

bool is_terminal_honor(const Tile &t)
{
    if (t.suit == Suit::Wind || t.suit == Suit::Dragon)
        return true;
    if (t.suit == Suit::Man || t.suit == Suit::Pin || t.suit == Suit::Sou)
        return (t.rank == 1 || t.rank == 9);
    return false;
}

bool is_valid_258_pair(const Tile &a, const Tile &b)
{
    if (a.id == b.id)
        return false;
    if (a.suit != b.suit || a.rank != b.rank)
        return false;
    if (a.suit == Suit::Man || a.suit == Suit::Pin || a.suit == Suit::Sou)
        return (a.rank == 2 || a.rank == 5 || a.rank == 8);
    return false; // 字牌或花不允许做将
}

static bool can_form_sets(std::multiset<std::pair<int, int>> s, std::multiset<std::pair<int, int>> z)
{
    // s: (suitIndex 0..2, rank 1..9) for Man/Pin/Sou
    // z: honors (category,rank) where category 3=Wind 4=Dragon
    // 递归消去顺/刻
    // 先处理字牌的刻子
    while (!z.empty())
    {
        auto x = *z.begin();
        auto c = z.count(x);
        if (c < 3)
            return false;
        for (int i = 0; i < 3; ++i)
            z.erase(z.find(x));
    }
    // 处理序数牌
    while (!s.empty())
    {
        auto x = *s.begin();
        s.erase(s.begin());
        // 试刻
        auto c2 = s.count(x);
        if (c2 >= 2)
        {
            s.erase(s.find(x));
            s.erase(s.find(x));
            if (can_form_sets(s, z))
                return true;
            // 回溯：把两张放回（此分支失败）
            s.insert(x);
            s.insert(x);
        }
        // 试顺（x, x+1, x+2 同花色且 rank<=7）
        int suit = x.first, r = x.second;
        if (r <= 7)
        {
            auto x1 = std::make_pair(suit, r + 1);
            auto x2 = std::make_pair(suit, r + 2);
            if (s.count(x1) && s.count(x2))
            {
                auto s2 = s;
                s2.erase(s2.find(x1));
                s2.erase(s2.find(x2));
                if (can_form_sets(s2, z))
                    return true;
            }
        }
        // 都不行 -> 失败
        return false;
    }
    return true;
}

MeldCheckResult check_win_258(const Hand &hand)
{
    MeldCheckResult res;
    if ((hand.size() % 3) != 2)
        return res;

    // 枚举所有可能的 258 将
    for (size_t i = 0; i < hand.size(); ++i)
    {
        for (size_t j = i + 1; j < hand.size(); ++j)
        {
            const auto &a = hand[i];
            const auto &b = hand[j];
            if (!is_valid_258_pair(a, b))
                continue;

            // 构造剩余牌 multiset
            std::multiset<std::pair<int, int>> s; // (suitIndex, rank) for M/P/S
            std::multiset<std::pair<int, int>> z; // honors
            for (size_t k = 0; k < hand.size(); ++k)
                if (k != i && k != j)
                {
                    const auto &t = hand[k];
                    if (t.suit == Suit::Man)
                        s.insert({0, t.rank});
                    else if (t.suit == Suit::Pin)
                        s.insert({1, t.rank});
                    else if (t.suit == Suit::Sou)
                        s.insert({2, t.rank});
                    else if (t.suit == Suit::Wind)
                        z.insert({3, t.rank});
                    else if (t.suit == Suit::Dragon)
                        z.insert({4, t.rank});
                    else
                        return res; // 花在手里不计入面子（原则上应提前补花）
                }
            if (can_form_sets(s, z))
            {
                res.win = true;
                res.pair = {a, b};
                return res;
            }
        }
    }
    return res;
}

void sort_hand(Hand &h)
{
    auto key = [](const Tile &t)
    {
        int suitOrder = (t.suit == Suit::Man ? 0 : (t.suit == Suit::Pin ? 1 : (t.suit == Suit::Sou ? 2 : (t.suit == Suit::Wind ? 3 : (t.suit == Suit::Dragon ? 4 : 5)))));
        return std::tuple{suitOrder, t.rank, t.id};
    };
    std::sort(h.begin(), h.end(), [&](auto &A, auto &B)
              { return key(A) < key(B); });
}

void draw_with_flower(Player &p, GameState &st)
{
    while (true)
    {
        if (st.wall.empty())
            return;
        auto t = st.wall.back();
        st.wall.pop_back();
        if (t.suit == Suit::Flower)
        {
            p.flowers.push_back(t);
            continue; // 继续补
        }
        else
        {
            p.concealed.push_back(t);
            break;
        }
    }
}

void deal(std::array<Player, 4> &ps, GameState &st)
{
    st.wall = make_standard_wall();
    st.discards.clear();
    st.ended = false;
    st.winner = -1;
    st.selfDraw = false;
    st.lastDiscard.reset();
    st.lastDiscardPlayer = -1;
    for (auto &pl : ps)
    {
        pl.concealed.clear();
        pl.flowers.clear();
        pl.discards.clear();
        pl.melds.clear();
        pl.ready = false;
        pl.roundScore = 0;
    }
    for (int r = 0; r < 3; ++r)
    {
        for (int p = 0; p < 4; ++p)
        {
            for (int k = 0; k < 4; ++k)
                draw_with_flower(ps[p], st);
        }
    }
    for (int p = 0; p < 4; ++p)
        draw_with_flower(ps[p], st); // 第 13 张
    for (auto &pl : ps)
        sort_hand(pl.concealed);
}

std::optional<Tile> draw_tile(GameState &st)
{
    if (st.wall.empty())
        return std::nullopt;
    auto t = st.wall.back();
    st.wall.pop_back();
    return t;
}

bool would_win_with_tile(const Hand &ori, const Tile &t)
{
    Hand h = ori;
    h.push_back(t);
    auto r = check_win_258(h);
    return r.win;
}

bool remove_tile_by_id(Hand &h, int id)
{
    for (auto it = h.begin(); it != h.end(); ++it)
    {
        if (it->id == id)
        {
            h.erase(it);
            return true;
        }
    }
    return false;
}

void assign_winds(std::array<Player, 4> &players, GameState &st)
{
    // 给第一个玩家分配随机风位
    static std::mt19937_64 &g = rng();
    std::uniform_int_distribution<int> dist(0, 3);
    players[0].wind = dist(g);
    players[0].dealer = (players[0].wind == 0);
    // 其余玩家按顺时针分配风位
    for (int i = 1; i < 4; ++i)
    {
        players[i].wind = (players[0].wind + i) % 4;
        players[i].dealer = (players[i].wind == 0);
        if (players[i].dealer)
        {
            st.dealer = i;
            st.curPlayer = i;
        }
    }
}
