#pragma once
#include "mahjong.hpp"
#include <optional>

struct AIDecision
{
    int discardTileId{-1};
};

// 增强AI决策系统：
// 1) 自摸检测：如果当前手牌能胡 -> 返回-1（自摸）
// 2) 向听数分析：计算每张牌的向听数贡献，优先保留减少向听数的牌
// 3) 牌型价值评估：
//    - 258将潜力 +3（特殊规则）
//    - 刻子（3张）+5，对子（2张）+3
//    - 搭子（连续2张）+2，两面搭子 +3
//    - 近邻牌（距离1）+2，（距离2）+1
//    - 孤张 -3，幺九孤张 -4
//    - 字牌孤张 -5（难以成顺）
// 4) 防守系统：
//    - 分析他家弃牌模式，推断危险牌
//    - 已打过的牌相对安全 +1
//    - 生张（他家可能在等）-4
//    - 检测他家可能胡此牌 -8（严重危险）
// 5) 综合评分最低者打出
AIDecision ai_choose_discard(const Player &me, const GameState &st, const std::array<Player, 4> &players);
