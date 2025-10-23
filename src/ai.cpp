#include "ai.hpp"
#include "rules.hpp"
#include "util.hpp"
#include <map>
#include <set>
#include <limits>
#include <algorithm>

static bool is_numbered(const Tile &t)
{
    return t.suit == Suit::Man || t.suit == Suit::Pin || t.suit == Suit::Sou;
}

// 计算手牌中某张牌的价值搭子（连续牌组）
static int count_taatsu(const Hand &hand, const Tile &t)
{
    if (!is_numbered(t))
        return 0;

    int count = 0;
    // 检查顺子搭子（两面、两张连续）
    for (const auto &other : hand)
    {
        if (other.id == t.id || other.suit != t.suit)
            continue;
        int diff = std::abs(other.rank - t.rank);
        if (diff == 1)
            count += 2; // 两面搭子价值高
        else if (diff == 2)
            count += 1; // 嵌张搭子
    }
    return count;
}

// 粗略计算向听数（简化版本）
// 返回值越小越接近听牌
static int estimate_shanten(const Hand &hand)
{
    if (hand.size() % 3 != 1 && hand.size() % 3 != 2)
        return 99;

    // 统计刻子、对子、搭子数量
    std::map<std::pair<Suit, int>, int> tile_count;
    for (const auto &t : hand)
    {
        if (t.suit != Suit::Flower)
            tile_count[{t.suit, t.rank}]++;
    }

    int pairs = 0, triplets = 0, taatsu = 0;
    std::set<std::pair<Suit, int>> counted;

    for (const auto &[key, cnt] : tile_count)
    {
        if (cnt >= 3)
            triplets++;
        else if (cnt == 2)
            pairs++;

        // 检查顺子搭子
        if (is_numbered(Tile{key.first, key.second, 0, ""}) && counted.find(key) == counted.end())
        {
            auto next1 = std::make_pair(key.first, key.second + 1);
            auto next2 = std::make_pair(key.first, key.second + 2);

            if (tile_count.count(next1) && key.second <= 8)
            {
                taatsu++;
                counted.insert(key);
                counted.insert(next1);
            }
            else if (tile_count.count(next2) && key.second <= 7)
            {
                taatsu++;
                counted.insert(key);
                counted.insert(next2);
            }
        }
    }

    // 粗略向听数 = 8 - 2*(刻子数) - (对子数) - (搭子数)
    int shanten = 8 - 2 * triplets - std::min(pairs, 1) - taatsu;
    return std::max(0, shanten);
}

// 判断移除某张牌后是否改善向听数
static int shanten_after_discard(const Hand &hand, int tile_id)
{
    Hand test_hand = hand;
    remove_tile_by_id(test_hand, tile_id);
    return estimate_shanten(test_hand);
}

AIDecision ai_choose_discard(const Player &me, const GameState &st, const std::array<Player, 4> &players)
{
    // 如果已是 14 张（我方摸到后），先检查自摸
    if (me.concealed.size() % 3 == 2)
    {
        auto r = check_win_258(me.concealed);
        if (r.win)
            return {-1}; // -1 => 自摸
    }

    // 计算当前向听数
    int current_shanten = estimate_shanten(me.concealed);

    // 给每张牌评分（分数越低越适合打出）
    std::map<int, int> score; // id -> score

    for (auto &t : me.concealed)
    {
        int s = 0;

        // === 1. 向听数分析 ===
        int shanten_after = shanten_after_discard(me.concealed, t.id);
        if (shanten_after < current_shanten)
        {
            // 打出此牌会增加向听数，保留它
            s += 10;
        }
        else if (shanten_after > current_shanten)
        {
            // 打出此牌会减少向听数，优先打出
            s -= 5;
        }

        // === 2. 牌型价值评估 ===
        // 统计相同牌数量
        int same = 0;
        for (auto &x : me.concealed)
            if (x.suit == t.suit && x.rank == t.rank && x.id != t.id)
                same++;

        if (same >= 3)
            s += 5; // 刻子（4张可暗杠）
        else if (same == 2)
            s += 5; // 刻子成型
        else if (same == 1)
            s += 3; // 对子

        // 258将潜力（特殊规则）
        if (is_numbered(t) && (t.rank == 2 || t.rank == 5 || t.rank == 8))
        {
            if (same >= 1)
                s += 3; // 有对子的258更有价值
            else
                s += 1; // 单张258有潜力
        }

        // === 3. 搭子和连牌 ===
        int taatsu_value = count_taatsu(me.concealed, t);
        s += taatsu_value;

        // 近邻牌加分
        if (is_numbered(t))
        {
            for (int dr = -2; dr <= 2; ++dr)
            {
                if (dr == 0)
                    continue;
                int rr = t.rank + dr;
                if (rr >= 1 && rr <= 9)
                {
                    for (auto &x : me.concealed)
                    {
                        if (x.suit == t.suit && x.rank == rr && x.id != t.id)
                        {
                            if (std::abs(dr) == 1)
                                s += 2; // 紧邻（搭子潜力）
                            else
                                s += 1; // 隔一张（嵌张潜力）
                        }
                    }
                }
            }

            // 幺九惩罚（难以成顺）
            if (t.rank == 1 || t.rank == 9)
            {
                if (same == 0 && taatsu_value == 0)
                    s -= 4; // 孤立幺九
                else
                    s -= 1; // 有配合的幺九
            }
        }
        else
        {
            // 字牌处理
            if (same == 0)
                s -= 5; // 孤立字牌最差
            else if (same == 1)
                s += 1; // 字牌对子有价值（可碰）
        }

        // === 4. 孤张检测 ===
        if (same == 0 && taatsu_value == 0)
        {
            s -= 3; // 完全孤立的牌
        }

        // === 5. 防守系统 ===
        bool high_danger = false;
        bool medium_danger = false;

        // 检查是否会直接点炮
        for (int i = 0; i < 4; ++i)
        {
            if (i == st.curPlayer)
                continue;

            const auto &opponent = players[i];

            // 直接检测：加上此牌是否能胡
            if (would_win_with_tile(opponent.concealed, t))
            {
                high_danger = true;
                break;
            }

            // 分析弃牌模式推断危险牌
            if (opponent.ready)
            {
                // 对手已听牌，更谨慎
                medium_danger = true;
            }

            // 检查此牌是否为生张（没人打过）
            bool is_raw = true;
            for (int j = 0; j < 4; ++j)
            {
                for (const auto &disc : players[j].discards)
                {
                    if (disc.suit == t.suit && disc.rank == t.rank)
                    {
                        is_raw = false;
                        break;
                    }
                }
                if (!is_raw)
                    break;
            }

            // 生张在有人听牌时很危险
            if (is_raw && opponent.ready)
            {
                medium_danger = true;
            }
        }

        if (high_danger)
            s -= 8; // 严重危险（会点炮）
        else if (medium_danger)
            s -= 4; // 中等危险（可能点炮）

        // 安全牌加分：已经有人打过的牌相对安全
        bool someone_discarded = false;
        for (int j = 0; j < 4; ++j)
        {
            if (j == st.curPlayer)
                continue;
            for (const auto &disc : players[j].discards)
            {
                if (disc.suit == t.suit && disc.rank == t.rank)
                {
                    someone_discarded = true;
                    s += 1; // 安全牌
                    break;
                }
            }
            if (someone_discarded)
                break;
        }

        score[t.id] = s;
    }

    // 选择最低分（允许小范围随机避免过于机械）
    int bestId = -1;
    int bestScore = std::numeric_limits<int>::max();
    std::vector<int> candidates; // 分数接近的候选

    for (auto &kv : score)
    {
        if (kv.second < bestScore)
        {
            bestScore = kv.second;
            bestId = kv.first;
            candidates.clear();
            candidates.push_back(kv.first);
        }
        else if (kv.second == bestScore)
        {
            candidates.push_back(kv.first);
        }
    }

    // 如果有多个同分牌，随机选择一个（增加不可预测性）
    if (candidates.size() > 1)
    {
        std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
        bestId = candidates[dist(rng())];
    }

    return {bestId};
}
