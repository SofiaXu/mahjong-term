#pragma once
#include "mahjong.hpp"

struct ScoreBreakdown
{
    int base{8};
    int flowers{0};
    bool selfDraw{false};
    bool dealerWin{false};
    int exposedPongs{0};
    int kongs{0};
    bool ready{false};
    bool fromDiscard{false};
    int total() const;
};

ScoreBreakdown score_hand(const Player &p, bool selfDraw);
