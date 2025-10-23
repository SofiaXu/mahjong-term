## Copilot Instructions for mahjong-term (Concise)

### What this project is
- C++20 终端四人麻将（带花、258将）。单可执行文件。核心：状态机驱动 + ANSI 渲染 + 非阻塞输入。

### Architecture quick map
- `src/main.cpp`: 信号(SIGINT/SIGWINCH) + 非阻塞按键读取，驱动 `Game`。
- `src/game.hpp`: 核心状态机(完整定义在头文件)。`HumanPhase`=Idle/Selecting/Reaction/RoundOver。
- `src/mahjong.hpp|cpp`: 牌/规则原语，`Tile{id,suit,rank,emoji}`；听牌/判胡/补花等。
- `src/ai.hpp|cpp`: 启发式AI，`ai_choose_discard()` 评分择牌（返回-1表示自摸）。
- `src/rules.hpp|cpp`: 计分，`ScoreBreakdown` + `score_hand()`。
- `src/renderer.hpp|cpp`: ANSI 渲染，RAII 管理终端、布局、最小尺寸校验。
- `src/util.hpp`: 随机、洗牌、ANSI转义。

### Non‑obvious rules and invariants
- 牌的唯一标识是 `id`；移除/取牌必须用 `remove/take_*_by_id()`。
- 抓牌必须经 `draw_with_flower()`（自动补花直到非花）。
- 任何出牌后：调用 `handle_post_discard()`，先荣和检查，再吃/碰/杠入队。
- 操作后应 `sort_hand()` 以维持展示与决策的有序性。
- AI 自摸：`ai_choose_discard()` 返回 -1；人类自摸按 `H` 确认。
- 听牌/胡牌判定基于 258 将：`check_win_258()`；字牌只能作刻。
- 仅下家可吃：由 `pendingNextPlayer` 控制；吃的候选见 `humanChiOptions`([1–9]键)。

### Human/AI turn and reactions
- 人类出牌阶段(Selecting)：`A/D`移选，`Space`出牌，`H`和，`G`暗杠，`T`宣听。
- 反应阶段(Reaction)：`H`荣和，`P`碰，`G`明杠，`[1–9]`吃，`S`过。
- 弃牌后的多人竞争由 `pendingClaimQueue`（逆时针优先级）协调。

### Build, run, debug
```bash
cmake -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=1
cmake --build build
./build/mahjong-term
```
- 终端需 UTF‑8 且 ≥120×40；不足仅提示不渲染。`R` 强制重绘，`q` 退出。

### Typical edits and where
- 改判胡规则：`mahjong.cpp::check_win_258()` 及其调用点（自摸/荣和/听牌）。
- 调AI策略：`ai.cpp::ai_choose_discard()` 权重；保留“返回 -1 表示自摸”。
- 新计分项：`rules.hpp::ScoreBreakdown` + `rules.cpp::score_hand()`，并在 `Game::compose_summary_lines()` 展示。
- 新热键：`game.hpp` 的 `update_human_turn_buttons()` 与 `resolve_human_action()`；大小写自动双绑定。
- 调整布局：`renderer.cpp` 的 `Layout` 与 `update_layout()`；遵循 RAII 渲染顺序，最后 `end_draw()` 刷新。

### Pitfalls to avoid
- 不要绕过 `Renderer` 的 RAII 进入/退出 raw 模式。
- 出牌流转必须经过 `handle_post_discard()`，否则荣和与吃碰杠会失联。
- 反应完记得 `clear_reaction_state()`；`pendingNextPlayer` 与顺序出牌不同于吃碰杠打断。
- 修改玩家数量需全局处理 `std::array<Player, 4>` 的固定索引与渲染顺序约束。

### Fast checklist for agents
- 使用 tile id API；操作后 `sort_hand()`；抓牌走 `draw_with_flower()`。
- 维护自摸返回 -1 语义；出牌后调用 `handle_post_discard()`。
- 尊重吃牌“仅下家”与反应优先级；不要破坏 `HumanPhase` 流程。
- 修改规则/计分/AI后，启局自检：自摸/荣和/听牌/吃碰杠/流局是否仍可达。
