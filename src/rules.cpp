#include "rules.hpp"

int ScoreBreakdown::total() const
{
    int score = base;
    score += flowers;
    if (selfDraw)
        score += 2;
    if (dealerWin)
        score += 2;
    score += exposedPongs;
    score += kongs * 2;
    if (ready)
        score += 1;
    if (!selfDraw && fromDiscard)
        score += 1;
    return score;
}

ScoreBreakdown score_hand(const Player &p, bool selfDraw)
{
    ScoreBreakdown s;
    s.flowers = static_cast<int>(p.flowers.size());
    s.selfDraw = selfDraw;
    s.dealerWin = p.dealer;
    s.ready = p.ready;
    s.fromDiscard = !selfDraw;
    for (const auto &meld : p.melds)
    {
        if (meld.type == MeldType::Pong)
            s.exposedPongs += 1;
        else if (meld.type == MeldType::Kong)
            s.kongs += 1;
    }
    return s;
}
