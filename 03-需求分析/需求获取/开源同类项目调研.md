# 开源同类项目调研

> 用途：《需求规格说明书》需求获取（文档分析法）材料 + 后续概要设计阶段的技术选型依据。
> 方法：GitHub Search API 量化检索（按 star 排序）14 组关键词 + 对 6 个最相关项目做源码结构级分析。
> 调研日期：2026-10-08。

---

## 一、检索方法说明

不使用"随手搜两个项目"的方式，而是按 **14 组关键词**在 GitHub 上做量化普查，每组取 star 数前 6~8 名，再对命中的项目按"形态接近度"分层：

关键词组：`hex wargame`、`topic:hex-grid`、`topic:wargame`、`topic:turn-based-strategy`、`hexagonal grid`、`wargame simulation`、`hex strategy language:C++`、`civilization clone`、`topic:hexmap`、`military simulation strategy game`、`兵棋`、`hex board game engine`、`topic:hexagonal-grid`、`wargame AI hex`

---

## 二、项目清单（按形态接近度分层）

### 第 1 层：形态几乎相同（C++ / 六边形 / 回合制 / 战棋）

| 项目 | 星 | 语言 | 许可 | 说明 |
|---|---|---|---|---|
| [wesnoth/wesnoth](https://github.com/wesnoth/wesnoth) | 6917 | **C++** | GPL-2.0 | 开源回合制战棋，六边形地图、地形防御、回合结算——**本项目最主要参照** |
| [ihhub/fheroes2](https://github.com/ihhub/fheroes2) | 3495 | **C++** | GPL-2.0 | 英雄无敌 II 引擎重制：地图探索 + 回合制战斗 + 存档回放 |
| [afwbkbc/glsmac](https://github.com/afwbkbc/glsmac) | 636 | **C++** | AGPL-3.0 | 《半人马座阿尔法星》开源重制（文明血统的 4X） |
| [Robosturm/Commander_Wars](https://github.com/Robosturm/Commander_Wars) | 301 | **C++** | LGPL-3.0 | 高级战争类回合制战术游戏 |
| [shreyasnisal/Vaporum](https://github.com/shreyasnisal/Vaporum) | 1 | **C++** | 无 | **WinSock2 联网 + 六边形 + 回合制坦克对战**——虽小但三要素齐全，联网部分值得看 |
| [ejrh/hex](https://github.com/ejrh/hex) | 10 | **C++** | MIT | 轻量"回合制策略游戏引擎" |

### 第 2 层：兵棋 / 推演引擎（规则与数据分离）

| 项目 | 星 | 语言 | 许可 | 说明 |
|---|---|---|---|---|
| [triplea-game/triplea](https://github.com/triplea-game/triplea) | 1581 | Java | GPL-3.0 | **回合制兵棋 + 棋盘游戏引擎**（类 Axis & Allies），含大厅服务器与 HTTP 客户端 |
| [Panopticon-AI-team/panopticon](https://github.com/Panopticon-AI-team/panopticon) | 125 | TS | Apache-2.0 | **兵棋推演平台，兼容强化学习智能体** |
| [sudasana/armcom2](https://github.com/sudasana/armcom2) | 114 | Python | 无 | Armoured Commander II：二战坦克车组 Roguelike，六边形地图 |
| [remance/Masendor](https://github.com/remance/Masendor) | 148 | Python | MIT | 历史战役模拟推演 |
| [yiyuezhuo/Late-Qing-Naval-Combat-Demo](https://github.com/yiyuezhuo/Late-Qing-Naval-Combat-Demo) | 15 | C# | MIT | **甲午海战历史推演**，含数据/本地化工具链 |
| [yiyuezhuo/Hex-Wargame-JavaScript](https://github.com/yiyuezhuo/Hex-Wargame-JavaScript) | 38 | JS | MIT | **经典六角格兵棋**（含想定编辑器），规则体系完整 |
| [captainfzw/WarGamePlatform](https://github.com/captainfzw/WarGamePlatform) | 5 | Python | 无 | 一个兵棋平台 |
| [shouyuantianxia/…Combat-and-Verification-Platform-Design](https://github.com/shouyuantianxia/Algorithmic-Game-Theory-Application-on-Multi-agent-Combat-and-Verification-Platform-Design) | 65 | Python | 无 | 本科毕设《多智能体博弈兵棋推演理论与验证平台设计》（强化学习） |

### 第 3 层：文明类复刻（同时列出，用于说明"为什么我们不选它当主参照"）

| 项目 | 星 | 语言 | 许可 | 说明 |
|---|---|---|---|---|
| [Freeciv](https://freeciv.fandom.com/wiki/Map_format) | — | C | GPL-2.0 | 文明 2 复刻，支持六边形 tileset |
| [yairm210/Unciv](https://github.com/yairm210/unciv) | — | Kotlin | GPL-3.0 | 文明 5 复刻，规则 JSON 数据驱动 |
| [axx0/Civ2-clone](https://github.com/axx0/Civ2-clone) | 108 | C# | GPL-3.0 | 文明 2 重制 |
| [C-evo](https://blakessanctum.wordpress.com/2023/11/12/c-evo-distant-horizon-civilization-2-freeciv-like-opensource-fan-game/) | — | Delphi | 源码开放 | 文明 2 风格 |

### 第 4 层：六边形网格库（只取数学与数据结构，不取玩法）

| 项目 | 星 | 语言 | 许可 | 可借鉴 |
|---|---|---|---|---|
| [vonWolfehaus/von-grid](https://github.com/vonWolfehaus/von-grid) | 391 | JS | MIT | 六边形/方形网格系统 |
| [Hexworks/mixite](https://github.com/Hexworks/mixite) | 193 | Kotlin | Apache-2.0 | **GUI 无关的六边形网格库**，多种网格布局 |
| [jeremyz/godot-hexgrid](https://github.com/jeremyz/godot-hexgrid) | 156 | GDScript | MIT | 专为"六角格棋盘游戏"设计的框架，主题含 `astar`/`lineofsight`/`wargame` ——**功能清单可直接对照** |
| [pgeerkens/HexGridUtilitiesForGames](https://github.com/pgeerkens/HexGridUtilitiesForGames) | 147 | C# | MIT | 寻路 + 视野（FOV） |
| [romlok/godot-gdhexgrid](https://github.com/romlok/godot-gdhexgrid) | 216 | GDScript | MIT | 六边形网格实现 |

---

## 三、深度架构分析：wesnoth/src 目录（最重要的一节）

Wesnoth 与我们的**语言相同（C++）、形态相同（六边形回合制）**，其 `src/` 目录本身就是一份"这类系统该有哪些模块"的权威答案。逐目录对应到本项目：

| Wesnoth 目录/文件 | 职责 | 本项目对应模块 |
|---|---|---|
| `map/` | 地图与六边形坐标 | 地图模块（六边形网格、坐标换算） |
| `terrain/` | 地形定义与地形规则 | 地形模块 |
| `units/` + `movetype.cpp` | 单位定义、移动类型（按地形+兵种决定消耗） | 作战单元 + **兵种通行矩阵** |
| `pathfind/` | 寻路（A\*、可达域） | 机动模块 |
| `actions/` | 行动执行（移动、攻击等） | 行动/命令模块 |
| `attack_prediction.cpp` | **战斗结果预测** | 交战裁决 + 战斗预测（原创功能） |
| `formula/` | **公式引擎**（规则以公式描述，而非硬编码） | 战斗力计算（数据驱动） |
| `ai/` | AI 决策 | 敌方指挥 AI |
| `whiteboard/` | **白板推演**（正式下令前的沙盘） | 计划推演（原创功能） |
| `replay/` | 回放 | 复盘回放 |
| `savegame/` + `serialization/` | 存档与序列化 | 推演记录存取（SQLite） |
| `synced_context` / `synced_commands` / `random_synced` / `synced_checkup` | **确定性同步**：只同步命令、同步随机数、哈希校验 | **联机对战架构（关键借鉴）** |
| `play_controller` / `playsingle_controller` / `playmp_controller` | 单机/联机/回放共用同一回合控制器 | 推演引擎的统一抽象 |
| `team.cpp` / `side_controller.hpp` | 阵营与各方控制权 | 红蓝阵营、控制权交接 |
| `game_state` / `game_board` | 全局状态与棋盘 | 战场态势 |
| `server/` + `network_asio.cpp` + `wesnothd_connection.cpp` | 联机服务器与网络层 | 联机模块 |
| `gui/` + `widgets/` + `display.cpp` + `draw_manager.cpp` | 界面与绘制 | GUI 模块 |
| `statistics.cpp` | 战果统计 | 推演统计与评分 |
| `mt_rng.cpp` / `random_deterministic.cpp` | 随机数（含确定性随机） | 裁决随机数（必须可复现） |

**结论**：我们的模块划分将参照这套结构，但按项目规模裁剪。其中 **`synced_*`（确定性同步）** 与 **`formula/`（公式引擎）** 是两项最能体现设计深度的借鉴，且**极少有课程作业会做到这一层**。

### 其他项目的可借鉴点

- **TripleA**：`game-app` / `http-clients` / `lobby_server.yaml` / `triplea_maps.yaml` 的结构说明——**规则与地图数据外置**，引擎与内容分离；这是我们"想定文件（scenario）可编辑"需求的依据。
- **Panopticon**：兵棋平台 + RL 智能体接口——提示我们把 **AI 决策接口与推演引擎解耦**（便于后续接更强 AI，呼应课件"避免控制耦合"）。
- **godot-hexgrid**：其主题标签 `astar`、`lineofsight`、`wargame` 正好是一份**功能自查清单**（寻路、视线、战斗），可用于核对我们的需求是否遗漏。
- **Vaporum**：`Code/` + `Run/` 的极简结构 + WinSock2 联网，说明**小规模项目也能实现联网回合制**，做法上不必上重型框架。

---

## 四、雷同规避策略

**判断**：其它小组若做同类选题，最可能的检索路径是"开源 文明 → FreeCiv / Unciv / C-evo"。这三个项目**知名度最高、最容易被同时找到**。

**我们的差异化路径**：

1. **主参照选 Wesnoth（C++、六边形、回合制、同语言）**，而不是 FreeCiv/Unciv（C / Kotlin，且是"文明发展"型，与我们形态不符）。
2. **补参照选 TripleA（兵棋引擎）与 Vaporum（联网六边形回合制）**，覆盖"兵棋规则"与"联网"两个维度。
3. **战斗模型以文明六的指数伤害公式为基准**（这是一个有量化数据支撑的选择，而不是"抄个开源项目"）。
4. **架构上做两项超出课程作业常规深度的事**：确定性同步的联机、公式引擎驱动的战斗力计算（见《原创设计要点》）。
5. 引用文献中**明确列出检索方法与筛选理由**（本文第一节），即使与他人引用同名项目，也能体现独立调研过程。

## 五、许可证提醒（写进约束条件）

- Wesnoth（GPL-2.0）、fheroes2（GPL-2.0）、glsmac（AGPL-3.0）、TripleA（GPL-3.0）均为**传染性许可证**：直接复制其代码会使本项目被迫同样开源。
- **本项目的处置**：**只借鉴架构思想与算法思路，不复制任何代码**；六边形网格数学按公开教材（Red Blob Games）自实现；美术素材不使用商业游戏资源。
- 这一条同时呼应课件第 2 章 2.6 节"软件工程伦理"，可写入 SRS 的约束条件。

---

## 参考链接

1. [wesnoth/wesnoth](https://github.com/wesnoth/wesnoth) ｜ [源码 src/ 目录](https://github.com/wesnoth/wesnoth/tree/master/src)
2. [triplea-game/triplea](https://github.com/triplea-game/triplea)
3. [ihhub/fheroes2](https://github.com/ihhub/fheroes2)
4. [afwbkbc/glsmac](https://github.com/afwbkbc/glsmac)
5. [shreyasnisal/Vaporum](https://github.com/shreyasnisal/Vaporum)
6. [ejrh/hex](https://github.com/ejrh/hex)
7. [Panopticon-AI-team/panopticon](https://github.com/Panopticon-AI-team/panopticon)
8. [sudasana/armcom2](https://github.com/sudasana/armcom2)
9. [yiyuezhuo/Hex-Wargame-JavaScript](https://github.com/yiyuezhuo/Hex-Wargame-JavaScript)
10. [yiyuezhuo/Late-Qing-Naval-Combat-Demo](https://github.com/yiyuezhuo/Late-Qing-Naval-Combat-Demo)
11. [jeremyz/godot-hexgrid](https://github.com/jeremyz/godot-hexgrid)
12. [Hexworks/mixite](https://github.com/Hexworks/mixite)
13. [pgeerkens/HexGridUtilitiesForGames](https://github.com/pgeerkens/HexGridUtilitiesForGames)
14. [yairm210/unciv](https://github.com/yairm210/unciv)
15. [Freeciv 地图格式（六边形说明）](https://freeciv.fandom.com/wiki/Map_format)
