#pragma once
#include <vector>
#include <string>
#include <array>
#include <optional>
#include <map>
#include <set>

enum class Suit
{
    Man,
    Pin,
    Sou,
    Wind,
    Dragon,
    Flower
};

struct Tile
{
    Suit suit{};
    int rank{};        // 1-9 for Man/Pin/Sou; 1-4 for Wind(E,S,W,N); 1-3 for Dragon(R,G,W); 1-8 for Flower
    int id{};          // unique index for stability
    std::string emoji; // UTF-8 emoji
    bool operator<(const Tile &other) const { return id < other.id; }
};

using Hand = std::vector<Tile>;

enum class MeldType
{
    Chow,
    Pong,
    Kong
};

struct Meld
{
    MeldType type{};
    std::vector<Tile> tiles;
    bool concealed{false};
};

struct Player
{
    std::string name;
    bool isHuman{false};
    Hand concealed;             // 手牌（暗）
    std::vector<Tile> flowers;  // 花
    std::vector<Tile> discards; // 舍牌
    std::vector<Meld> melds;    // 副露
    bool dealer{false};
    int wind{0};    // 0-3 东南西北
    bool ready{false};
    int roundScore{0};
    int totalScore{0};
};

struct GameState
{
    std::vector<Tile> wall;     // 牌墙（简单整墙）
    std::vector<Tile> discards; // 场上弃牌（河底）
    int curPlayer{0};           // 0..3，当前行动者
    int dealer{0};              // 庄家
    int round{0};
    bool ended{false};
    int winner{-1};       // -1 未决；0..3 胡家
    bool selfDraw{false}; // 是否自摸
    std::optional<Tile> lastDiscard;
    int lastDiscardPlayer{-1};
};

struct MeldCheckResult
{
    bool win{false};
    std::vector<std::array<Tile, 3>> sets; // 组成的面子
    std::pair<Tile, Tile> pair{};          // 组成的将
};

std::vector<Tile> make_standard_wall(); // 144 张（含 8 花）
std::string tile_compact(const Tile &t);
bool is_terminal_honor(const Tile &t);

// 将牌必须 2/5/8（序数牌）
bool is_valid_258_pair(const Tile &a, const Tile &b);

// 判和：4 面子 + 258 将（支持字牌刻、序数顺/刻）
MeldCheckResult check_win_258(const Hand &hand);

// 补花：从墙顶不断抓，直到不是花
void draw_with_flower(Player &p, GameState &st);

// 排序：按花色->点数->id
void sort_hand(Hand &h);

// 发牌：庄 14，其余 13
void deal(std::array<Player, 4> &players, GameState &st);

// 抓一张（不含补花逻辑）
std::optional<Tile> draw_tile(GameState &st);

// 测试：胡别人打出的这张？
bool would_win_with_tile(const Hand &ori, const Tile &t);

// 移除手牌中一张特定 id
bool remove_tile_by_id(Hand &h, int id);

// 生成风位和先手位
void assign_winds(std::array<Player, 4> &players, GameState &st);
