#include "renderer.hpp"
#include "ai.hpp"
#include "rules.hpp"
#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <thread>
#include <unordered_map>
#include <cctype>
#include <sstream>
#include <deque>
#include <set>

class Game
{
private:
    enum class HumanPhase
    {
        Idle,
        Selecting,
        Reaction,
        RoundOver
    };

    enum class HumanAction
    {
        Discard,
        Hu,
        Chi,
        Pong,
        Kong,
        Ting,
        Pass,
        Restart,
        ToggleSummary
    };

    struct ActionButton
    {
        HumanAction action;
        char key;
        std::string label;
        int param{-1};
    };

    struct ChiOption
    {
        std::array<Tile, 3> tiles;
        std::array<int, 2> consumeIds;
    };

    std::unique_ptr<Renderer> renderer;
    bool is_start{false};
    bool has_message{false};
    int selected_tile_idx{0};
    std::string message;
    std::array<Player, 4> ps;
    GameState st;
    HumanPhase humanPhase{HumanPhase::Idle};
    std::vector<ActionButton> actionButtons;
    std::unordered_map<char, std::pair<HumanAction, int>> keyToAction;
    std::optional<Tile> pendingClaimTile;
    int pendingClaimFrom{-1};
    int pendingNextPlayer{-1};
    bool humanTurnPrepared{false};
    std::optional<ScoreBreakdown> lastBreakdown;
    std::vector<std::string> lastSummaryLines;
    bool roundSummaryVisible{false};
    std::deque<int> pendingClaimQueue;
    std::vector<ChiOption> humanChiOptions;

    void reset_players()
    {
        ps = {{
            Player{"Human", true, {}, {}, {}, {}, false, 0, false, 0, 0},
            Player{"AI1", false, {}, {}, {}, {}, false, 1, false, 0, 0},
            Player{"AI2", false, {}, {}, {}, {}, false, 2, false, 0, 0},
            Player{"AI3", false, {}, {}, {}, {}, false, 3, false, 0, 0},
        }};
    }
    void update_dealer(int dealerIdx)
    {
        if (dealerIdx < 0 || dealerIdx >= static_cast<int>(ps.size()))
            dealerIdx = 0;
        st.dealer = dealerIdx;
        st.curPlayer = dealerIdx;
        for (int i = 0; i < static_cast<int>(ps.size()); ++i)
            ps[i].dealer = (i == dealerIdx);
    }
    Player &current_player() { return ps[st.curPlayer]; }
    const Player &current_player() const { return ps[st.curPlayer]; }
    void advance_to_next_player() { st.curPlayer = (st.curPlayer + 1) % 4; }
    bool draw_tile_for(Player &player)
    {
        auto before = player.concealed.size();
        draw_with_flower(player, st);
        return player.concealed.size() > before;
    }
    void settle_wall_exhaustion()
    {
        st.ended = true;
        st.winner = -1;
        st.selfDraw = false;
        pendingClaimQueue.clear();
        pendingClaimTile.reset();
        pendingClaimFrom = -1;
        pendingNextPlayer = -1;
        win_message();
        finalize_round();
    }
    void flush_pending_message()
    {
        if (!has_message)
            return;
        renderer->draw_message_line(message);
        renderer->end_draw();
        has_message = false;
    }
    std::optional<Tile> take_tile_by_id(Hand &hand, int id)
    {
        for (auto it = hand.begin(); it != hand.end(); ++it)
        {
            if (it->id == id)
            {
                Tile out = *it;
                hand.erase(it);
                return out;
            }
        }
        return std::nullopt;
    }
    void update_after_discard(Player &player, const Tile &out)
    {
        player.discards.push_back(out);
        st.discards.push_back(out);
        renderer->draw_player(player, st.curPlayer);
        renderer->draw_discardArea(st);
        renderer->end_draw();
    }
    void set_action_buttons(const std::vector<ActionButton> &buttons)
    {
        actionButtons = buttons;
        keyToAction.clear();
        std::vector<std::string> labels;
        for (const auto &btn : actionButtons)
        {
            labels.push_back(btn.label);
            auto pair = std::make_pair(btn.action, btn.param);
            keyToAction[btn.key] = pair;
            if (std::isalpha(static_cast<unsigned char>(btn.key)))
            {
                char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(btn.key)));
                char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(btn.key)));
                keyToAction[lower] = pair;
                keyToAction[upper] = pair;
            }
        }
        renderer->draw_action_bar(labels);
        renderer->end_draw();
    }
    void clear_action_buttons()
    {
        actionButtons.clear();
        keyToAction.clear();
        renderer->draw_action_bar({});
        renderer->end_draw();
    }
    void update_human_selection()
    {
        auto &human = ps[0];
        if (human.concealed.empty())
        {
            selected_tile_idx = 0;
            renderer->draw_bottom_player_tile_selection(human, -1);
        }
        else
        {
            if (selected_tile_idx < 0)
                selected_tile_idx = static_cast<int>(human.concealed.size()) - 1;
            if (selected_tile_idx >= static_cast<int>(human.concealed.size()))
                selected_tile_idx = 0;
            renderer->draw_bottom_player_tile_selection(human, selected_tile_idx);
        }
        renderer->end_draw();
    }
    const std::vector<Tile> &tile_catalog() const
    {
        static std::vector<Tile> catalog;
        if (catalog.empty())
        {
            int id = -1000;
            for (int r = 1; r <= 9; ++r)
                catalog.push_back(Tile{Suit::Man, r, id--, ""});
            for (int r = 1; r <= 9; ++r)
                catalog.push_back(Tile{Suit::Pin, r, id--, ""});
            for (int r = 1; r <= 9; ++r)
                catalog.push_back(Tile{Suit::Sou, r, id--, ""});
            for (int r = 1; r <= 4; ++r)
                catalog.push_back(Tile{Suit::Wind, r, id--, ""});
            for (int r = 1; r <= 3; ++r)
                catalog.push_back(Tile{Suit::Dragon, r, id--, ""});
        }
        return catalog;
    }
    bool is_ready_hand(const Hand &hand) const
    {
        for (const auto &proto : tile_catalog())
        {
            if (would_win_with_tile(hand, proto))
                return true;
        }
        return false;
    }
    bool can_peng_player(const Player &p, const Tile &tile) const
    {
        if (p.ready)
            return false;
        int count = 0;
        for (const auto &t : p.concealed)
            if (t.suit == tile.suit && t.rank == tile.rank)
                ++count;
        return count >= 2;
    }
    bool can_kong_from_discard_player(const Player &p, const Tile &tile) const
    {
        if (p.ready)
            return false;
        int count = 0;
        for (const auto &t : p.concealed)
            if (t.suit == tile.suit && t.rank == tile.rank)
                ++count;
        return count >= 3;
    }
    bool human_can_peng(const Tile &tile) const { return can_peng_player(ps[0], tile); }
    bool human_can_kong_from_discard(const Tile &tile) const { return can_kong_from_discard_player(ps[0], tile); }
    bool human_can_concealed_kong() const
    {
        if (ps[0].ready)
            return false;
        if (ps[0].concealed.empty())
            return false;
        if (selected_tile_idx < 0 || selected_tile_idx >= static_cast<int>(ps[0].concealed.size()))
            return false;
        const auto &base = ps[0].concealed[selected_tile_idx];
        int count = 0;
        for (const auto &t : ps[0].concealed)
            if (t.suit == base.suit && t.rank == base.rank)
                ++count;
        return count == 4;
    }
    std::vector<ChiOption> compute_chi_options(const Player &p, const Tile &tile) const
    {
        std::vector<ChiOption> out;
        if (p.ready)
            return out;
        if (!(tile.suit == Suit::Man || tile.suit == Suit::Pin || tile.suit == Suit::Sou))
            return out;
        std::set<std::array<int, 3>> seen;
        for (size_t i = 0; i < p.concealed.size(); ++i)
        {
            const auto &a = p.concealed[i];
            if (a.suit != tile.suit)
                continue;
            for (size_t j = i + 1; j < p.concealed.size(); ++j)
            {
                const auto &b = p.concealed[j];
                if (b.suit != tile.suit)
                    continue;
                std::array<int, 3> ranks{a.rank, b.rank, tile.rank};
                std::sort(ranks.begin(), ranks.end());
                if (ranks[0] + 1 != ranks[1] || ranks[1] + 1 != ranks[2])
                    continue;
                if (!seen.insert(ranks).second)
                    continue;
                ChiOption opt;
                opt.consumeIds = {a.id, b.id};
                std::array<Tile, 3> meld{a, tile, b};
                std::sort(meld.begin(), meld.end(), [](const Tile &A, const Tile &B)
                          {
                              if (A.suit != B.suit)
                                  return static_cast<int>(A.suit) < static_cast<int>(B.suit);
                              if (A.rank != B.rank)
                                  return A.rank < B.rank;
                              return A.id < B.id; });
                opt.tiles = meld;
                out.push_back(opt);
            }
        }
        std::sort(out.begin(), out.end(), [](const ChiOption &lhs, const ChiOption &rhs)
                  {
                      if (lhs.tiles[0].suit != rhs.tiles[0].suit)
                          return static_cast<int>(lhs.tiles[0].suit) < static_cast<int>(rhs.tiles[0].suit);
                      if (lhs.tiles[0].rank != rhs.tiles[0].rank)
                          return lhs.tiles[0].rank < rhs.tiles[0].rank;
                      return lhs.tiles[1].rank < rhs.tiles[1].rank; });
        return out;
    }
    std::string format_chi_option(const ChiOption &opt) const
    {
        std::string text;
        for (size_t i = 0; i < opt.tiles.size(); ++i)
        {
            if (i)
                text += '-';
            text += tile_compact(opt.tiles[i]);
        }
        return text;
    }
    bool can_declare_ting_with_selected() const
    {
        if (ps[0].ready)
            return false;
        if (ps[0].concealed.size() % 3 != 2)
            return false;
        if (ps[0].concealed.empty())
            return false;
        if (selected_tile_idx < 0 || selected_tile_idx >= static_cast<int>(ps[0].concealed.size()))
            return false;
        Hand tmp = ps[0].concealed;
        tmp.erase(tmp.begin() + selected_tile_idx);
        return is_ready_hand(tmp);
    }
    void update_human_turn_buttons()
    {
        if (humanPhase != HumanPhase::Selecting)
            return;
        std::vector<ActionButton> buttons;
        buttons.push_back(ActionButton{HumanAction::Discard, ' ', "[Space] 出牌"});
        if (human_can_concealed_kong())
            buttons.push_back(ActionButton{HumanAction::Kong, 'g', "[G] 杠"});
        else
            buttons.push_back(ActionButton{HumanAction::Kong, 'g', "[G] 杠"});
        buttons.push_back(ActionButton{HumanAction::Ting, 't', ps[0].ready ? "[T] 听中" : "[T] 听牌"});
        auto selfWin = check_win_258(ps[0].concealed);
        if (selfWin.win)
            buttons.push_back(ActionButton{HumanAction::Hu, 'h', "[H] 和牌"});
        set_action_buttons(buttons);
        if (selfWin.win)
        {
            renderer->draw_message_line("可以自摸，按 H 和牌。");
            renderer->end_draw();
        }
    }
    void clear_reaction_state()
    {
        pendingClaimTile.reset();
        pendingClaimFrom = -1;
        pendingNextPlayer = -1;
        pendingClaimQueue.clear();
        humanChiOptions.clear();
        st.lastDiscard.reset();
        st.lastDiscardPlayer = -1;
        humanPhase = HumanPhase::Idle;
        clear_action_buttons();
    }
    void begin_human_turn(bool skipDraw)
    {
        if (st.ended)
            return;
        auto &human = ps[0];
        if (!skipDraw)
        {
            if (!draw_tile_for(human))
            {
                settle_wall_exhaustion();
                flush_pending_message();
                return;
            }
        }
        sort_hand(human.concealed);
        renderer->draw_player(human, 0);
        humanTurnPrepared = true;
        humanPhase = HumanPhase::Selecting;
        if (selected_tile_idx >= static_cast<int>(human.concealed.size()))
            selected_tile_idx = static_cast<int>(human.concealed.size()) - 1;
        if (selected_tile_idx < 0)
            selected_tile_idx = 0;
        update_human_selection();
        update_human_turn_buttons();
        renderer->draw_header(st);
        renderer->draw_message_line("你的回合");
        renderer->end_draw();
    }
    void finish_reaction_pass()
    {
        clear_action_buttons();
        humanChiOptions.clear();
        humanPhase = HumanPhase::Idle;
        if (st.ended)
            return;
        if (process_claim_queue())
            return;
        if (pendingNextPlayer != -1)
        {
            st.curPlayer = pendingNextPlayer;
            pendingNextPlayer = -1;
        }
        renderer->draw_header(st);
        flush_pending_message();
        next_step();
    }
    void perform_peng()
    {
        if (!pendingClaimTile)
            return;
        auto tile = *pendingClaimTile;
        std::vector<Tile> meldTiles;
        meldTiles.push_back(tile);
        int removed = 0;
        auto &human = ps[0];
        for (auto it = human.concealed.begin(); it != human.concealed.end() && removed < 2;)
        {
            if (it->suit == tile.suit && it->rank == tile.rank)
            {
                meldTiles.push_back(*it);
                it = human.concealed.erase(it);
                ++removed;
            }
            else
            {
                ++it;
            }
        }
        if (removed < 2)
        {
            push_message("无法碰牌。");
            finish_reaction_pass();
            return;
        }
        if (!st.discards.empty())
            st.discards.pop_back();
        human.melds.push_back(Meld{MeldType::Pong, meldTiles, false});
        sort_hand(human.concealed);
        renderer->draw_player(human, 0);
        clear_reaction_state();
        st.curPlayer = 0;
        humanTurnPrepared = false;
        begin_human_turn(true);
    }
    void perform_human_chi(int optionIndex)
    {
        if (!pendingClaimTile || optionIndex < 0 || optionIndex >= static_cast<int>(humanChiOptions.size()))
        {
            push_message("无法吃牌。");
            flush_pending_message();
            return;
        }
        auto opt = humanChiOptions[optionIndex];
        auto &human = ps[0];
        bool removedFirst = remove_tile_by_id(human.concealed, opt.consumeIds[0]);
        bool removedSecond = remove_tile_by_id(human.concealed, opt.consumeIds[1]);
        if (!removedFirst || !removedSecond)
        {
            push_message("吃牌失败：手牌中缺少所需组合。");
            flush_pending_message();
            humanChiOptions.clear();
            finish_reaction_pass();
            return;
        }
        std::array<Tile, 3> meldTiles = opt.tiles;
        for (auto &t : meldTiles)
            if (pendingClaimTile && t.id == pendingClaimTile->id)
                t = *pendingClaimTile;
        std::sort(meldTiles.begin(), meldTiles.end(), [](const Tile &A, const Tile &B)
                  {
                      if (A.suit != B.suit)
                          return static_cast<int>(A.suit) < static_cast<int>(B.suit);
                      if (A.rank != B.rank)
                          return A.rank < B.rank;
                      return A.id < B.id; });
        Meld meld;
        meld.type = MeldType::Chow;
        meld.tiles.assign(meldTiles.begin(), meldTiles.end());
        meld.concealed = false;
        human.melds.push_back(meld);
        if (!st.discards.empty())
            st.discards.pop_back();
        humanChiOptions.clear();
        renderer->draw_player(human, 0);
        renderer->draw_discardArea(st);
        renderer->end_draw();
        clear_reaction_state();
        st.curPlayer = 0;
        humanTurnPrepared = false;
        begin_human_turn(true);
    }
    void perform_kong_from_discard()
    {
        if (!pendingClaimTile)
            return;
        auto tile = *pendingClaimTile;
        std::vector<Tile> meldTiles;
        meldTiles.push_back(tile);
        int removed = 0;
        auto &human = ps[0];
        for (auto it = human.concealed.begin(); it != human.concealed.end() && removed < 3;)
        {
            if (it->suit == tile.suit && it->rank == tile.rank)
            {
                meldTiles.push_back(*it);
                it = human.concealed.erase(it);
                ++removed;
            }
            else
            {
                ++it;
            }
        }
        if (removed < 3)
        {
            push_message("无法杠牌。");
            finish_reaction_pass();
            return;
        }
        if (!st.discards.empty())
            st.discards.pop_back();
        human.melds.push_back(Meld{MeldType::Kong, meldTiles, false});
        sort_hand(human.concealed);
        renderer->draw_player(human, 0);
        clear_reaction_state();
        st.curPlayer = 0;
        humanTurnPrepared = false;
        if (!draw_tile_for(human))
        {
            settle_wall_exhaustion();
            flush_pending_message();
            return;
        }
        sort_hand(human.concealed);
        renderer->draw_player(human, 0);
        begin_human_turn(true);
    }
    void perform_concealed_kong()
    {
        if (!human_can_concealed_kong())
        {
            push_message("当前选择的牌无法杠。");
            flush_pending_message();
            return;
        }
        auto &human = ps[0];
        const auto base = human.concealed[selected_tile_idx];
        std::vector<Tile> meldTiles;
        for (auto it = human.concealed.begin(); it != human.concealed.end();)
        {
            if (it->suit == base.suit && it->rank == base.rank)
            {
                meldTiles.push_back(*it);
                it = human.concealed.erase(it);
            }
            else
            {
                ++it;
            }
        }
        human.melds.push_back(Meld{MeldType::Kong, meldTiles, true});
        if (!draw_tile_for(human))
        {
            settle_wall_exhaustion();
            flush_pending_message();
            return;
        }
        sort_hand(human.concealed);
        renderer->draw_player(human, 0);
        selected_tile_idx = std::min(selected_tile_idx, static_cast<int>(human.concealed.size()) - 1);
        update_human_selection();
        update_human_turn_buttons();
    }
    bool human_can_hu_with_tile(const Tile &tile) const
    {
        return would_win_with_tile(ps[0].concealed, tile);
    }
    bool prepare_human_reaction(const Tile &tile, int fromPlayer)
    {
        bool canHu = human_can_hu_with_tile(tile);
        bool canPeng = human_can_peng(tile);
        bool canKong = human_can_kong_from_discard(tile);
        humanChiOptions.clear();
        bool canChi = false;
        if (pendingNextPlayer == 0)
        {
            humanChiOptions = compute_chi_options(ps[0], tile);
            canChi = !humanChiOptions.empty();
        }
        if (!canHu && !canPeng && !canKong && !canChi)
            return false;
        std::vector<ActionButton> buttons;
        if (canHu)
            buttons.push_back(ActionButton{HumanAction::Hu, 'h', "[H] 和牌"});
        if (canPeng)
            buttons.push_back(ActionButton{HumanAction::Pong, 'p', "[P] 碰"});
        if (canKong)
            buttons.push_back(ActionButton{HumanAction::Kong, 'g', "[G] 杠"});
        if (canChi)
        {
            for (size_t idx = 0; idx < humanChiOptions.size() && idx < 9; ++idx)
            {
                char key = static_cast<char>('1' + idx);
                std::string label = "[" + std::string(1, key) + "] 吃 " + format_chi_option(humanChiOptions[idx]);
                buttons.push_back(ActionButton{HumanAction::Chi, key, label, static_cast<int>(idx)});
            }
        }
        buttons.push_back(ActionButton{HumanAction::Pass, 's', "[S] 过"});
        set_action_buttons(buttons);
        pendingClaimTile = tile;
        pendingClaimFrom = fromPlayer;
        humanPhase = HumanPhase::Reaction;
        std::string msg = "玩家 P" + std::to_string(fromPlayer + 1) + " 打出 " + tile_compact(tile) + "，选择操作";
        renderer->draw_message_line(msg);
        renderer->end_draw();
        return true;
    }
    void ai_discard_after_claim(int pid)
    {
        auto &ai = ps[pid];
        sort_hand(ai.concealed);
        auto dec = ai_choose_discard(ai, st, ps);
        int id = dec.discardTileId;
        if (id == -1 && !ai.concealed.empty())
            id = ai.concealed.back().id;
        auto tile = take_tile_by_id(ai.concealed, id);
        if (!tile && !ai.concealed.empty())
        {
            tile = ai.concealed.back();
            ai.concealed.pop_back();
        }
        if (!tile)
        {
            settle_wall_exhaustion();
            return;
        }
        update_after_discard(ai, *tile);
        renderer->draw_header(st);
        handle_post_discard(*tile, pid);
    }
    bool ai_attempt_kong_from_discard(int pid, const Tile &tile)
    {
        auto &ai = ps[pid];
        if (!can_kong_from_discard_player(ai, tile))
            return false;
        std::vector<Tile> meldTiles;
        meldTiles.push_back(tile);
        int removed = 0;
        for (auto it = ai.concealed.begin(); it != ai.concealed.end() && removed < 3;)
        {
            if (it->suit == tile.suit && it->rank == tile.rank)
            {
                meldTiles.push_back(*it);
                it = ai.concealed.erase(it);
                ++removed;
            }
            else
            {
                ++it;
            }
        }
        if (removed < 3)
            return false;
        push_message("玩家 P" + std::to_string(pid + 1) + " 杠了 " + tile_compact(tile));
        if (!st.discards.empty())
            st.discards.pop_back();
        ai.melds.push_back(Meld{MeldType::Kong, meldTiles, false});
        pendingClaimQueue.clear();
        pendingClaimTile.reset();
        pendingClaimFrom = -1;
        st.lastDiscard.reset();
        st.lastDiscardPlayer = -1;
        pendingNextPlayer = -1;
        st.curPlayer = pid;
        renderer->draw_player(ai, pid);
        if (!draw_tile_for(ai))
        {
            settle_wall_exhaustion();
            return true;
        }
        sort_hand(ai.concealed);
        renderer->draw_player(ai, pid);
        auto win = check_win_258(ai.concealed);
        if (win.win)
        {
            st.ended = true;
            st.winner = pid;
            st.selfDraw = true;
            win_message();
            finalize_round();
            return true;
        }
        ai_discard_after_claim(pid);
        return true;
    }
    bool ai_attempt_chow(int pid, const Tile &tile)
    {
        if (pendingNextPlayer != pid)
            return false;
        auto options = compute_chi_options(ps[pid], tile);
        if (options.empty())
            return false;
        auto opt = options.front();
        auto &ai = ps[pid];
        if (!remove_tile_by_id(ai.concealed, opt.consumeIds[0]) ||
            !remove_tile_by_id(ai.concealed, opt.consumeIds[1]))
            return false;
        std::array<Tile, 3> meldTiles = opt.tiles;
        for (auto &t : meldTiles)
            if (t.id == tile.id)
                t = tile;
        std::sort(meldTiles.begin(), meldTiles.end(), [](const Tile &A, const Tile &B)
                  {
                      if (A.suit != B.suit)
                          return static_cast<int>(A.suit) < static_cast<int>(B.suit);
                      if (A.rank != B.rank)
                          return A.rank < B.rank;
                      return A.id < B.id; });
        Meld meld;
        meld.type = MeldType::Chow;
        meld.tiles.assign(meldTiles.begin(), meldTiles.end());
        meld.concealed = false;
        ai.melds.push_back(meld);
        push_message("玩家 P" + std::to_string(pid + 1) + " 吃了 " + tile_compact(tile));
        if (!st.discards.empty())
            st.discards.pop_back();
        pendingClaimQueue.clear();
        pendingClaimTile.reset();
        pendingClaimFrom = -1;
        st.lastDiscard.reset();
        st.lastDiscardPlayer = -1;
        pendingNextPlayer = -1;
        st.curPlayer = pid;
        renderer->draw_player(ai, pid);
        renderer->draw_discardArea(st);
        renderer->end_draw();
        ai_discard_after_claim(pid);
        return true;
    }
    bool ai_attempt_peng(int pid, const Tile &tile)
    {
        auto &ai = ps[pid];
        if (!can_peng_player(ai, tile))
            return false;
        std::vector<Tile> meldTiles;
        meldTiles.push_back(tile);
        int removed = 0;
        for (auto it = ai.concealed.begin(); it != ai.concealed.end() && removed < 2;)
        {
            if (it->suit == tile.suit && it->rank == tile.rank)
            {
                meldTiles.push_back(*it);
                it = ai.concealed.erase(it);
                ++removed;
            }
            else
            {
                ++it;
            }
        }
        if (removed < 2)
            return false;
        push_message("玩家 P" + std::to_string(pid + 1) + " 碰了 " + tile_compact(tile));
        if (!st.discards.empty())
            st.discards.pop_back();
        ai.melds.push_back(Meld{MeldType::Pong, meldTiles, false});
        pendingClaimQueue.clear();
        pendingClaimTile.reset();
        pendingClaimFrom = -1;
        st.lastDiscard.reset();
        st.lastDiscardPlayer = -1;
        pendingNextPlayer = -1;
        st.curPlayer = pid;
        renderer->draw_player(ai, pid);
        ai_discard_after_claim(pid);
        return true;
    }
    bool ai_attempt_claim(int pid, const Tile &tile)
    {
        if (ai_attempt_kong_from_discard(pid, tile))
            return true;
        if (ai_attempt_peng(pid, tile))
            return true;
        if (ai_attempt_chow(pid, tile))
            return true;
        return false;
    }
    bool process_claim_queue()
    {
        while (!pendingClaimQueue.empty() && pendingClaimTile)
        {
            int pid = pendingClaimQueue.front();
            pendingClaimQueue.pop_front();
            if (pid == pendingClaimFrom)
                continue;
            if (pid == 0)
            {
                if (prepare_human_reaction(*pendingClaimTile, pendingClaimFrom))
                    return true;
                continue;
            }
            if (ai_attempt_claim(pid, *pendingClaimTile))
                return true;
        }
        pendingClaimQueue.clear();
        pendingClaimTile.reset();
        pendingClaimFrom = -1;
        st.lastDiscard.reset();
        st.lastDiscardPlayer = -1;
        humanChiOptions.clear();
        return false;
    }
    void handle_post_discard(const Tile &out, int fromPlayer)
    {
        st.lastDiscard = out;
        st.lastDiscardPlayer = fromPlayer;
        pendingNextPlayer = (fromPlayer + 1) % 4;
        pendingClaimTile = out;
        pendingClaimFrom = fromPlayer;
        pendingClaimQueue.clear();
        for (int k = 1; k <= 3; ++k)
        {
            int pid = (fromPlayer + k) % 4;
            if (pid == 0)
                continue;
            if (would_win_with_tile(ps[pid].concealed, out))
            {
                st.ended = true;
                st.winner = pid;
                st.selfDraw = false;
                win_message();
                pendingClaimQueue.clear();
                pendingClaimTile.reset();
                pendingClaimFrom = -1;
                pendingNextPlayer = -1;
                finalize_round();
                return;
            }
        }
        for (int k = 1; k <= 3; ++k)
        {
            int pid = (fromPlayer + k) % 4;
            if (pid == fromPlayer)
                continue;
            pendingClaimQueue.push_back(pid);
        }
        if (process_claim_queue())
            return;
        if (pendingNextPlayer != -1)
        {
            st.curPlayer = pendingNextPlayer;
            pendingNextPlayer = -1;
        }
    }
    void discard_selected_tile(bool markTing)
    {
        auto &human = ps[0];
        if (human.concealed.empty())
            return;
        if (selected_tile_idx >= static_cast<int>(human.concealed.size()))
            selected_tile_idx = static_cast<int>(human.concealed.size()) - 1;
        if (selected_tile_idx < 0)
            selected_tile_idx = 0;
        auto out = human.concealed[selected_tile_idx];
        human.concealed.erase(human.concealed.begin() + selected_tile_idx);
        if (markTing)
            ps[0].ready = true;
        update_after_discard(human, out);
        clear_action_buttons();
        humanPhase = HumanPhase::Idle;
        humanTurnPrepared = false;
        handle_post_discard(out, 0);
        flush_pending_message();
        if (!st.ended && humanPhase != HumanPhase::Reaction)
        {
            if (pendingNextPlayer != -1)
            {
                st.curPlayer = pendingNextPlayer;
                pendingNextPlayer = -1;
                st.lastDiscard.reset();
                st.lastDiscardPlayer = -1;
            }
            next_step();
        }
    }
    void attempt_declare_ting()
    {
        if (ps[0].ready)
        {
            push_message("已经处于听牌状态。");
            flush_pending_message();
            return;
        }
        if (!can_declare_ting_with_selected())
        {
            push_message("当前选择的出牌无法听。");
            flush_pending_message();
            return;
        }
        push_message("宣告听牌。");
        flush_pending_message();
        discard_selected_tile(true);
    }
    void resolve_human_action(HumanAction action, int param = -1)
    {
        if (humanPhase == HumanPhase::Reaction)
        {
            switch (action)
            {
            case HumanAction::Hu:
                st.ended = true;
                st.winner = 0;
                st.selfDraw = false;
                win_message();
                finalize_round();
                return;
            case HumanAction::Chi:
                if (param >= 0)
                    perform_human_chi(param);
                break;
            case HumanAction::Pong:
                perform_peng();
                break;
            case HumanAction::Kong:
                perform_kong_from_discard();
                break;
            case HumanAction::Pass:
                finish_reaction_pass();
                break;
            case HumanAction::ToggleSummary:
            case HumanAction::Restart:
                break;
            default:
                break;
            }
            return;
        }
        if (humanPhase != HumanPhase::Selecting)
            return;
        switch (action)
        {
        case HumanAction::Discard:
            discard_selected_tile(false);
            break;
        case HumanAction::Hu:
        {
            auto r = check_win_258(ps[0].concealed);
            if (!r.win)
            {
                push_message("当前不能和牌。");
                flush_pending_message();
                return;
            }
            st.ended = true;
            st.winner = 0;
            st.selfDraw = true;
            win_message();
            finalize_round();
            return;
        }
        case HumanAction::Kong:
            perform_concealed_kong();
            break;
        case HumanAction::Ting:
            attempt_declare_ting();
            break;
        case HumanAction::ToggleSummary:
        case HumanAction::Restart:
            break;
        default:
            break;
        }
    }
    void apply_round_scores(const ScoreBreakdown &bd)
    {
        for (auto &p : ps)
            p.roundScore = 0;
        if (st.winner < 0)
        {
            for (auto &p : ps)
                p.totalScore += p.roundScore;
            return;
        }
        int fan = std::max(1, bd.total());
        if (st.selfDraw)
        {
            for (int i = 0; i < 4; ++i)
            {
                if (i == st.winner)
                    ps[i].roundScore = fan * 3;
                else
                    ps[i].roundScore = -fan;
            }
        }
        else
        {
            int discarder = st.lastDiscardPlayer;
            int gain = 0;
            for (int i = 0; i < 4; ++i)
            {
                if (i == st.winner)
                    continue;
                int loss = fan;
                if (discarder >= 0 && i == discarder)
                    loss = fan * 2;
                ps[i].roundScore = -loss;
                gain -= ps[i].roundScore;
            }
            ps[st.winner].roundScore = gain;
        }
        for (auto &p : ps)
            p.totalScore += p.roundScore;
    }
    std::vector<std::string> compose_summary_lines(const std::optional<ScoreBreakdown> &bd) const
    {
        std::vector<std::string> lines;
        lines.push_back("=== 本局结算 ===");
        if (st.winner >= 0 && bd)
        {
            const auto &winP = ps[st.winner];
            std::ostringstream oss;
            oss << "胡牌: P" << (st.winner + 1) << ' ' << winP.name << ' '
                << (st.selfDraw ? "(自摸)" : "(荣和)") << "  总番: " << bd->total();
            lines.push_back(oss.str());
            std::vector<std::string> factors;
            factors.push_back("基础8");
            if (bd->flowers > 0)
                factors.push_back("花+" + std::to_string(bd->flowers));
            if (bd->selfDraw)
                factors.push_back("自摸+2");
            if (bd->dealerWin)
                factors.push_back("庄家+2");
            if (bd->exposedPongs > 0)
                factors.push_back("碰+" + std::to_string(bd->exposedPongs));
            if (bd->kongs > 0)
                factors.push_back("杠+" + std::to_string(bd->kongs * 2));
            if (bd->ready)
                factors.push_back("听牌+1");
            if (!bd->selfDraw && bd->fromDiscard)
                factors.push_back("荣和+1");
            std::ostringstream detail;
            detail << "番项: ";
            for (size_t i = 0; i < factors.size(); ++i)
            {
                detail << factors[i];
                if (i + 1 < factors.size())
                    detail << " | ";
            }
            lines.push_back(detail.str());
            if (!st.selfDraw && st.lastDiscardPlayer >= 0)
            {
                std::ostringstream ron;
                ron << "放铳: P" << (st.lastDiscardPlayer + 1) << ' ' << ps[st.lastDiscardPlayer].name;
                lines.push_back(ron.str());
            }
        }
        else
        {
            lines.push_back("流局：无人得分。");
        }
        lines.push_back("—— 玩家得分 ——");
        for (size_t i = 0; i < ps.size(); ++i)
        {
            const auto &p = ps[i];
            std::ostringstream row;
            row << "P" << (i + 1) << ' ' << p.name << "  本局: "
                << (p.roundScore >= 0 ? "+" : "") << p.roundScore
                << "  总分: " << p.totalScore;
            lines.push_back(row.str());
        }
        return lines;
    }
    std::string round_over_message() const
    {
        return std::string("本局结束，按 R 重开；按 N ") +
               (roundSummaryVisible ? "隐藏" : "显示") + "积分板。";
    }
    void update_round_over_actions()
    {
        std::string toggleLabel = roundSummaryVisible ? "[N] 隐藏积分板" : "[N] 显示积分板";
        set_action_buttons({ActionButton{HumanAction::Restart, 'r', "[R] 重新开始"},
                            ActionButton{HumanAction::ToggleSummary, 'n', toggleLabel}});
    }
    void refresh_round_over_view()
    {
        if (roundSummaryVisible)
            renderer->draw_summary_block(lastSummaryLines);
        else
        {
            renderer->draw_summary_block({});
            renderer->draw_discardArea(st);
        }
        message = round_over_message();
        renderer->draw_message_line(message);
        update_round_over_actions();
    }
    void toggle_round_summary()
    {
        if (humanPhase != HumanPhase::RoundOver)
            return;
        roundSummaryVisible = !roundSummaryVisible;
        refresh_round_over_view();
    }
    void finalize_round()
    {
        if (!st.ended || humanPhase == HumanPhase::RoundOver)
            return;
        clear_action_buttons();
        has_message = false;
        message.clear();
        pendingClaimQueue.clear();
        humanChiOptions.clear();
        if (st.winner >= 0)
        {
            lastBreakdown = score_hand(ps[st.winner], st.selfDraw);
            apply_round_scores(*lastBreakdown);
        }
        else
        {
            for (auto &p : ps)
                p.roundScore = 0;
            lastBreakdown.reset();
        }
        renderer->draw_header(st);
        renderer->draw_player(ps[0], 0);
        renderer->draw_left_player(ps[1]);
        renderer->draw_top_player(ps[2]);
        renderer->draw_right_player(ps[3]);
        lastSummaryLines = compose_summary_lines(lastBreakdown);
        roundSummaryVisible = true;
        refresh_round_over_view();
        humanPhase = HumanPhase::RoundOver;
        humanTurnPrepared = false;
        pendingClaimTile.reset();
        pendingClaimFrom = -1;
        pendingNextPlayer = -1;
    }
    void restart_round()
    {
        int nextDealer = st.dealer;
        if (st.winner >= 0)
            nextDealer = st.winner;
        pendingClaimTile.reset();
        pendingClaimFrom = -1;
        pendingNextPlayer = -1;
        pendingClaimQueue.clear();
        humanChiOptions.clear();
        humanPhase = HumanPhase::Idle;
        humanTurnPrepared = false;
        selected_tile_idx = 0;
        has_message = false;
        message.clear();
        lastBreakdown.reset();
        lastSummaryLines.clear();
        roundSummaryVisible = false;
        clear_action_buttons();
        deal(ps, st);
        update_dealer(nextDealer);
        st.round = std::max(1, st.round + 1);
        st.lastDiscard.reset();
        st.lastDiscardPlayer = -1;
        st.ended = false;
        st.winner = -1;
        st.selfDraw = false;
        renderer->clear();
        renderer->draw_all(ps, st);
        next_step();
    }

public:
    Game()
    {
        renderer = std::make_unique<Renderer>();
        reset_players();
        st.dealer = 0;
        st.curPlayer = 0;
        st.round = 0;
    }
    ~Game()
    {
        if (renderer && renderer->is_start)
        {
            renderer->stop();
        }
    }

    void start()
    {
        renderer->start();
        assign_winds(ps, st);
        int dealerIdx = 0;
        for (int i = 0; i < static_cast<int>(ps.size()); ++i)
        {
            if (ps[i].dealer)
            {
                dealerIdx = i;
                break;
            }
        }
        deal(ps, st);
        update_dealer(dealerIdx);
        st.round = 1;
        renderer->clear();
        renderer->draw_all(ps, st);
        is_start = true;
        humanPhase = HumanPhase::Idle;
        next_step();
    }

    void next_step()
    {
        if (humanPhase == HumanPhase::RoundOver)
            return;
        renderer->draw_header(st);
        flush_pending_message();
        while (!st.ended && st.curPlayer != 0)
        {
            renderer->draw_message_line("AI思考中……");
            renderer->end_draw();
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            auto currentId = st.curPlayer;
            ai_turn();
            flush_pending_message();
            if (st.ended || humanPhase == HumanPhase::Reaction || humanPhase == HumanPhase::RoundOver)
                return;
            if (pendingNextPlayer != -1)
            {
                st.curPlayer = pendingNextPlayer;
                pendingNextPlayer = -1;
            }
            else if (st.curPlayer == currentId)
            {
                advance_to_next_player();
            }
            renderer->draw_header(st);
        }
        if (st.ended)
            return;
        if (!humanTurnPrepared || humanPhase != HumanPhase::Selecting)
        {
            begin_human_turn(false);
        }
    }

    void input(const char c)
    {
        if (renderer->can_draw == false)
            return;
        if (humanPhase == HumanPhase::RoundOver)
        {
            auto it = keyToAction.find(c);
            if (it != keyToAction.end())
            {
                auto [action, param] = it->second;
                if (action == HumanAction::Restart)
                    restart_round();
                else if (action == HumanAction::ToggleSummary)
                    toggle_round_summary();
            }
            return;
        }
        if (humanPhase == HumanPhase::Reaction)
        {
            auto it = keyToAction.find(c);
            if (it != keyToAction.end())
            {
                auto [action, param] = it->second;
                resolve_human_action(action, param);
            }
            return;
        }
        if (humanPhase != HumanPhase::Selecting)
            return;
        switch (c)
        {
        case 'a':
        case 'A':
            selected_tile_idx--;
            update_human_selection();
            update_human_turn_buttons();
            break;
        case 'd':
        case 'D':
            selected_tile_idx++;
            update_human_selection();
            update_human_turn_buttons();
            break;
        default:
        {
            auto it = keyToAction.find(c);
            if (it != keyToAction.end())
            {
                auto [action, param] = it->second;
                resolve_human_action(action, param);
            }
            break;
        }
        }
    }

    void push_message(const std::string &msg)
    {
        message = msg;
        has_message = true;
    }

    void resize()
    {
        renderer->resize();
        // 如果终端太小，提前返回，不执行后续绘制
        if (!renderer->can_draw)
        {
            return;
        }
        renderer->clear();
        renderer->draw_all(ps, st);
        renderer->draw_bottom_player_tile_selection(ps[0], selected_tile_idx);
        if (humanPhase == HumanPhase::RoundOver)
        {
            refresh_round_over_view();
            return;
        }
        if (!actionButtons.empty())
        {
            std::vector<std::string> labels;
            labels.reserve(actionButtons.size());
            for (const auto &btn : actionButtons)
                labels.push_back(btn.label);
            renderer->draw_action_bar(labels);
        }
        renderer->draw_message_line(message);
        renderer->end_draw();
    }

    void ai_turn()
    {
        auto &me = ps[st.curPlayer];
        if (!draw_tile_for(me))
        {
            settle_wall_exhaustion();
            return;
        }
        sort_hand(me.concealed);
        auto dec = ai_choose_discard(me, st, ps);
        if (dec.discardTileId == -1)
        {
            st.ended = true;
            st.winner = st.curPlayer;
            st.selfDraw = true;
            win_message();
            finalize_round();
            return;
        }
        int id = dec.discardTileId;
        auto tile = take_tile_by_id(me.concealed, id);
        if (!tile && !me.concealed.empty())
        {
            tile = me.concealed.back();
            me.concealed.pop_back();
            push_message("AI未找到计划打出的牌，改为打出最后一张。");
        }
        if (!tile)
        {
            settle_wall_exhaustion();
            return;
        }
        update_after_discard(me, *tile);
        renderer->draw_header(st);
        handle_post_discard(*tile, st.curPlayer);
    }

    void win_message()
    {
        std::string endMsg;
        if (st.winner >= 0)
        {
            auto &winP = ps[st.winner];
            endMsg = "玩家 P" + std::to_string(st.winner + 1) + "（" + winP.name + "）和牌！ " + (st.selfDraw ? "[自摸] " : "[荣和] ");
        }
        else
        {
            endMsg = "流局（墙牌用尽）。";
        }
        push_message(endMsg);
    }
};
