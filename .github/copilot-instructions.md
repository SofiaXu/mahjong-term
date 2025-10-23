# Copilot Instructions for mahjong-term

## 项目概述
C++20 终端四人麻将游戏，单可执行程序，特色规则：带花牌、258将（将牌必须2/5/8点）。核心架构：状态机驱动 + ANSI终端渲染 + 非阻塞输入。

## 架构与核心模块

### 模块协作关系
```
main.cpp (信号+输入循环) 
  ↓
Game (状态机核心)
  ↓ ↓ ↓
Renderer  Mahjong规则  AI决策  Rules计分
```

### 关键文件职责

**`src/main.cpp`** - 入口与系统交互
- 信号处理：SIGINT退出、SIGWINCH窗口大小变化
- 非阻塞按键读取（`read(STDIN_FILENO, &c, 1)`）
- 主循环驱动Game

**`src/game.hpp`** - **核心状态机（完整类定义在头文件）**
- 状态枚举：`HumanPhase` (Idle/Selecting/Reaction/RoundOver)
- 回合推进：`next_step()` / `ai_turn()` / `begin_human_turn()`
- 响应处理：`handle_post_discard()` → 荣和检查 → 吃/碰/杠队列
- 人类交互：`ActionButton` 热键映射 → `resolve_human_action()`
- 关键成员变量：
  - `pending*` 系列：`pendingClaimTile/From/NextPlayer/ClaimQueue` 协调多人响应
  - `humanChiOptions`：吃牌选项（[1-9]键绑定）
  - `actionButtons` + `keyToAction`：动态热键映射

**`src/mahjong.hpp|cpp`** - 牌数据与规则原语
- `Tile{ suit, rank, id, emoji }`：**id是唯一标识**（必须用 `*_by_id` 函数操作）
- `check_win_258()`：4面子+258将判胡（字牌只能作刻）
- `draw_with_flower()`：自动补花（循环抓直到非花牌）
- `would_win_with_tile()` / `is_ready_hand()`：听牌检测（遍历 `tile_catalog()` 原型）

**`src/rules.hpp|cpp`** - 计分系统
- `ScoreBreakdown`：番种分解（花+2、自摸+2、庄家+2、碰+1、杠+2等）
- `score_hand()`：总分计算

**`src/ai.hpp|cpp`** - 简单启发式AI
- `ai_choose_discard()`：返回tile id；**返回-1表示自摸**
- 评分逻辑：258将潜力+2、近邻牌+1、对子/刻子+2/+3、字牌-1、孤张-2

**`src/renderer.hpp|cpp`** - ANSI终端渲染
- RAII管理：`start()` 进入alt screen+raw mode，`~Renderer()/stop()` 恢复
- 最小尺寸要求：120×40（否则 `can_draw=false`）

**`src/util.hpp`** - 工具函数（随机数、洗牌、ANSI转义序列）

## 构建与调试

### 构建命令
```bash
cmake -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=1
cmake --build build
./build/mahjong-term
```
- 产物：`build/mahjong-term` + `build/compile_commands.json`
- 编译选项：`-Wall -Wextra -Wpedantic`（Linux/macOS）或 `/W4 /utf-8`（MSVC）

### 运行环境要求
- UTF-8终端，窗口≥120×40（否则仅显示提示）
- 字体需支持麻将emoji（花牌U+1F022-29可能缺字形但不影响功能）

### 调试热键
- `R`：强制重绘（触发 `resize()` + 全屏刷新）
- `q`：退出游戏
- 窗口大小变化：SIGWINCH自动触发 `resize()`

## 核心规则与数据约定

### 玩家布局（固定索引）
- `ps[0]`：人类玩家（底部）
- `ps[1/2/3]`：AI玩家（左/上/右）
- **渲染顺序与此严格绑定**

### 牌操作关键规则
1. **牌的唯一标识是id**（同花色点数可能有4张），必须使用：
   - `remove_tile_by_id(hand, id)` 或 `take_tile_by_id(hand, id)`
2. **抓牌统一接口**：`draw_with_flower(player, st)` 自动跳过花牌
3. **操作后排序**：调用 `sort_hand(hand)` 保持展示有序
4. **弃牌后触发**：`handle_post_discard()` → 荣和检查（优先）→ 吃/碰/杠队列

### 状态机关键流程

**人类回合** (`HumanPhase::Selecting`)：
- `A/D`：移动光标（更新 `selected_tile_idx`）
- `Space`：出牌 → `discard_selected_tile()`
- `H`：自摸和（需 `check_win_258` 成功）
- `G`：暗杠（需当前选中牌有4张）
- `T`：听牌（需 `can_declare_ting_with_selected()` 成功）

**响应阶段** (`HumanPhase::Reaction`)：
- `H`：荣和
- `P`：碰（需 `human_can_peng(tile)`）
- `G`：杠（需 `human_can_kong_from_discard(tile)`）
- `[1-9]`：吃（按 `humanChiOptions` 索引，仅下家可吃）
- `S`：过（放弃响应）

**结算后** (`HumanPhase::RoundOver`)：
- `R`：重新开始 → `restart_round()`

### 判胡与听牌逻辑
- **自摸**：摸牌后立即 `check_win_258(hand)`，人类按H确认，AI返回-1
- **荣和**：`handle_post_discard` 先检查所有他家 `would_win_with_tile()`（优先于碰杠）
- **听牌**：`is_ready_hand()` 遍历原型牌目录测试 +1牌能否胡

### 吃牌特殊处理
- **仅下家能吃**：检查 `pendingNextPlayer == pid`
- `compute_chi_options()`：返回所有合法组合（去重、排序）
- `consumeIds`：记录手牌中消耗的牌id（避免混淆相同牌）

## 扩展与定制

### 新增计分项
1. 扩展 `ScoreBreakdown` 字段（`rules.hpp`）
2. 修改 `score_hand()` 计算逻辑（`rules.cpp`）
3. 在 `Game::compose_summary_lines()` 添加中文展示

### 调整AI策略
修改 `ai.cpp::ai_choose_discard()`：
- 保持**返回-1表示自摸**的语义
- 调整评分权重（将潜力、近邻、对子等）

### 添加新热键
1. 在 `update_human_turn_buttons()` 或 `prepare_human_reaction()` 添加 `ActionButton`
2. 在 `resolve_human_action()` 处理新动作
3. 自动支持大小写（`keyToAction` 双绑定逻辑）

### 新规则集
1. 实现新的 `check_win_*()` 函数（参考 `check_win_258()`）
2. 替换调用点：
   - 自摸判定：`begin_human_turn()` / `ai_turn()`
   - 荣和判定：`handle_post_discard()` 循环
   - 听牌判定：`is_ready_hand()`

## 常见陷阱与最佳实践

### 终端渲染注意事项
- **严格RAII**：不要在 `Renderer` 外部管理终端状态
- 渲染顺序：先绘制各区块（`draw_player` / `draw_discardArea`）→ 最后 `end_draw()` 统一刷新
- 终端尺寸不足时 `can_draw=false`，SIGWINCH会自动重试

### 数据操作陷阱
- **牌id是唯一标识**，花色点数可能重复（4副牌），移除时必须用id
- 弃牌后**必须调用** `handle_post_discard()`（处理响应队列）
- `clear_reaction_state()` 清空响应字段，避免状态污染

### 状态机协调
- `pendingNextPlayer`：记录顺序出牌的下家（区别于吃碰杠打断）
- `pendingClaimQueue`：存储多人响应顺序（按逆时针 `(fromPlayer+1..+3)%4`）
- 人类响应时 `humanPhase=Reaction`，必须等动作或Pass后才恢复 `next_step()`

### 调试入口（非传统结构）
- **主要逻辑在 `game.hpp` 头文件中**（完整类定义，非分离）
- 查找行为变更优先搜索：
  - 回合推进：`next_step` / `ai_turn` / `begin_human_turn`
  - 响应处理：`handle_post_discard` / `process_claim_queue` / `prepare_human_reaction`
  - 动作执行：`perform_*` / `ai_attempt_*` / `discard_selected_tile`

### 代码风格约定
- C++20特性：`std::optional` / `std::array` / 结构化绑定
- 避免裸指针：`std::unique_ptr<Renderer>` 管理资源
- 消息显示：`push_message()` → `flush_pending_message()`
- 错误处理：消息反馈 + `settle_wall_exhaustion()`（流局）或 `finalize_round()`（结算）
