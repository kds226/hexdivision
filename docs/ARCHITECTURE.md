# 设计文档

| 项目 | 内容 |
|---|---|
| 版本 | v1.0 |
| 状态 | 基线（2026-12-15） |
| 关联文档 | [需求规格说明](REQUIREMENTS.md)、[测试报告](TESTING.md)、[用户手册](MANUAL.md) |

## 1 设计目标

- **内核与表现分离**：推演、规则、AI、寻路、记录、协议全部位于无界面静态库 `hdlib`，可脱离窗口独立测试与复用；`hdapp3d` 只做渲染与交互。
- **共享契约**：`Snapshot`、`Command`、`ScriptUnit`/`LoadResult` 是推演、界面、记录、联机的唯一数据边界；表现层不直接修改战场。
- **确定性**：固定步长与有序遍历；随机因子由步号/种子驱动；AI 只读取当前被己方目视/探测到的敌方信息。
- **可扩展**：新增型号只填参数表，不改推演流程；新增弹种/协议字段/特效有明确扩展点。
- **单机、联机、调试同源**：三种模式共用同一 `StepRunner` 与同一套规则、快照和记录，差异只在输入来源与 AI 开关。

## 2 系统结构

![分层结构](../assets/images/fig-architecture.png)

图 2-1 分层结构

| 层 | 模块（`hdlib`，17 个） | 职责 |
|---|---|---|
| 领域层 | `domain/weapon`、`unit`、`battlefield`、`targeting`、`combat`、`geometry` | 型号参数与工厂、单位状态、战场/矿场/密林/基地查询、候选过滤与选敌、伤害裁决、几何/视线 |
| 推演层 | `sim/steprunner`、`scriptloader`、`crowdprobe`、`stepworker`；`nav/navgrid` | 固定步推演、AI、经济、补给、延迟命中、胜负、快照、想定校验、占位避让、A* 寻路、线程门面 |
| 基础层 | `infra/recordstore`、`net/protocol`、`server`、`client`、`discovery`、`core/log` | SQLite 记录/回放、协议 v2、主机权威、客户端、局域网发现、分级日志 |

| 模块（`hdapp3d`，9 个 + 入口） | 职责 |
|---|---|
| `app/main` | 入口、命令行参数、启动流程 |
| `view/scene`、`view/terrain` | OpenGL 场景与后期、地形/水体/植被/阴影、单位/弹道/粒子、迷雾、相机 |
| `ui/mainwindow`、`widgets`、`cover`、`sideselect`、`netlobby`、`resultpanel` | 主窗口与 HUD、自绘控件、封面、选方页、联机大厅、结算面板 |
| `core/assets` | 资源路径解析（exe 同级 → 源码目录回退） |

依赖规则：`hdlib` 只允许 Qt Core/Network/Sql 与标准库；出现任何 Widgets/OpenGL 头文件即编译失败。`hdapp3d` 通过 `BattleScene` 接口调用渲染层，通过 `StepRunner`/快照与内核交互。测试（`tests/`，18 套件）只链接 `hdlib`。

## 3 面向对象设计

### 3.1 单位与武器

```text
Troops（抽象基类）
├── Army      （陆军：直射需视线；坦克/装甲/火炮/导弹/步兵/反坦克/雷达/防空/工兵/支援）
└── Airforce  （空军：无人机；攻击机/轰炸机数据保留但不部署）
ModelSpec / WeaponRegistry：型号参数表 + 工厂创建
```

- `Troops` 定义纯虚 `fight(const AttackRequest&) const` 与 `canEngage(domain)`；陆军、空军及具体类型重写；析构函数为虚。
- `WeaponRegistry` 持有不可变 `ModelSpec` 表（12 类 33 型号）；`Unit` 持 `const Troops*`，不拥有型号对象；对象由注册表与 `std::unique_ptr` 管理（RAII）。
- 新增型号：在 `weapon.cpp` 表内加一行；造价/属性/分档自动进入部署菜单、脚本校验与测试；推演与渲染流程不变。
- 多态替代分支：`fight()` 统一直射/曲射/延迟命中/对空等差异；目标过滤与领域限制由 `canEngage` 与 `TargetSelector` 协作。

### 3.2 单位状态与所有权

- `Unit`：位置、朝向、当前生命/最大生命、弹药、状态（Waiting/Moving/Engaging/Stopped/Dead）、目标、路径、开火计时、滞空步数、占位半径 18。
- `StepRunner` 以 `std::vector<std::unique_ptr<Unit>>` 持有战场单位；单位失效后保留记录用于战报/结算，但退出占位与索敌；新单位（增援/矿队补员）追加到表尾。
- 查找按编号线性扫描（`findUnit`，O(n)）；AI 路线/矿路映射使用 `QHash<QString,int>`；快照按阵营、编号 `std::sort` 排序保证输出稳定。

![单位与武器类图](../assets/images/fig-class.png)

图 3-1 单位与武器类图

## 4 核心数据契约

| 结构 | 关键字段 | 说明 |
|---|---|---|
| `ModelSpec` | type/model/name/cost/maxHp/maxSpeed/attack/defense/range/maxAmmo/sight/kind/domain/manualTarget | 不可变值对象；速度/射程/视野为领域单位；固定火箭炮 `manualTarget=true` |
| `Battlefield` | 宽高、障碍矩形、矿场（圆心/半径）、基地（圆心/半径）、密林 | 提供 `blocked`、`blockedSegment`、`inOwnBase`、`withinRange`、`inDenseForest` 查询；不依赖渲染 |
| `Command` | id、unitId、type、heading、pointX/pointY、targetId | `submit` 校验并返回 `CommandReceipt`；非法指令拒绝且不改变状态 |
| `Snapshot` | stepNo、units、现金/收入/矿场、积分、结束原因 | 不可变副本；界面/记录/联机/回放共用 |
| `ScriptUnit`/`LoadResult` | side/type/model/x/y/speed/heading/spawnStep/ammo/endurance；budget/economy/redCost/blueCost | 脚本校验结果；错误带条目索引与原因 |
| `PendingStrike` | attackerId/targetId/side/spec/pos/impactStep/randomFactor | 延迟命中：开火步入队，落地步结算 |
| `AiOrder` | role、routeMine、scout、fx/fy、laneMid、pushStarted、retreating、nextDecision | 仅 AI 使用；单人扇位与调试三路共用结构，由模式开关选择 |

## 5 推演内核

### 5.1 步序

`StepRunner::step()` 固定顺序：`++m_stepNo → applyCommands → phaseSpawn → runAi → phaseMove → applyPendingStrikes → resupplyPass → accrueIncome → phaseTarget → phaseResolve → phaseCleanup → phaseMinerWaves`。

- `applyCommands`：遍历 `m_pending`，按类型调用单位朝向/待命/指定目标/清覆盖/MoveTo（A* 寻路），清空队列。
- `phaseSpawn`：按 `spawnStep` 激活单位；`phaseMove`：占位避让与路径跟随；`phaseCleanup`：清理失效单位、统计胜负、生成快照。
- 4 步/秒；步数上限可调；随机因子由 `m_rng` 与步号驱动，同种子可复现。

### 5.2 目标与裁决

- `phaseTarget` 每步重建 `spotted[2]`（友军目视/探测）与 `forestDetected[2]`（密林内雷达/无人机探测）；只允许锁定当前集合内目标。
- `TargetSelector`：过滤存活、敌方、已上场、弹药、领域、射程、直射视线、密林、可见；`nearest` 严格最近保留；`smart` 按距离、克制、价值、残血加权。
- `phaseResolve`：`fight()` 计算是否命中与伤害；直射即时扣血；延迟弹在 `applyPendingStrikes` 落地结算；伤害扣减、扣弹药、致死、战报与表现事件计数（`shotsFired`）。
- 伤害：攻击、防御、克制系数、随机因子、钳制；生命值 ≤0 自动失效；速度按生命比例折减到 50%。

### 5.3 视野与密林

- `Visibility` 接口（`canSee`）由 `OccludedVisibility` 实现：障碍线段求交判断遮挡；视野与射程独立。
- 密林：林内目标对普通目视不可见，仅雷达/无人机按各自 sight 探测；树冠透明度、标签、小地图使用同一可见集合。
- 迷雾：按阵营视角与已探索记忆渲染；表现层不参与规则判定。

![一步推演时序图](../assets/images/fig-sequence.png)

图 5-1 一步推演时序图

### 5.4 寻路与移动

- `NavGrid::findPath`：50×50 网格、40 单位格；障碍膨胀；8 邻接，斜向禁止穿墙角；开放表 `std::priority_queue<Node, …, std::greater<Node>>`；`gScore`/`parent`/`closed` 数组；八向启发式；返回路径后做视线平滑与贴地 Chaikin 曲线。
- 移动由 `Unit::update(1.0, CrowdProbe)` 推进：按当前速度沿路径/朝向；转向角速度 18°/步；地面圆形占位避让；无人机直线；固定火箭炮 0 速。
- 速度：`初始速度 = 型号/脚本速度 × 模式系数`；单人 1.25，调试/联机/默认 1.0；当前速度再乘生命折减。

### 5.5 经济、补给与采矿

- `incomePerSecond`：遍历矿场；只统计在矿场半径内的 `miner`；双方都有矿工时该矿停产；否则每车 ×8 金/秒；`accrueIncome` 按 1/4 秒累计到现金。
- `resupplyPass`：基地圈优先补弹（固定火箭炮除外）；再处理补给车：目标有效、需弹、在绿圈 120 内、冷却已过、库存 >0 时补满目标并扣库存、置冷却 10 秒。
- `phaseMinerWaves`：每方三路，阵亡后该路 10 秒后在基地生成补员；矿工自动选安全矿场、换场/等待。
- 增援：`requestReinforcement` 校验半场/障碍/现金/是否结束/固定火箭炮基地圈；AI 采买在 `aiSpendCash`。

### 5.6 战术 AI

- **单人对手**（`m_aiRush`）：固定 9 单位；`setupAi` 分配中部矿场外围 18 个交错扇位（红偶/蓝奇，每 20°；半径 190–370，雷达/无人机 290–370）；开局从矿区前方散开出发，到位后待机；目标在 420 内且可见则接近开火；目标消失或偏离超过 220 时回扇位；不向玩家基地推进。
- **调试模式**（原行为）：8 单位按 `routeMine` 三路分兵，守矿/抢矿；雷达/无人机前出中线观测；保持原速、原补兵参数。
- 通用：残血（≤30%）回基地；射程 ≥280 的单位被近身到 0.55 射程内后撤；目标打分；AI 补兵按现金/上限/冷却与敌我构成轮换。
- 单人/调试差异只由 `m_aiRush` 与 `m_speedScale` 控制；联机关闭 AI。

### 5.7 胜负与快照

- 全灭判负；到达上限按“剩余造价 + 矿场×300 + 现金×0.2”积分；平局仅在完全相等时。
- `snapshot()` 生成单位、经济、矿场、积分、结束原因；单位按阵营/编号排序；供界面、记录、联机、回放共用。

## 6 网络设计

- 传输：TCP 长连接；`GameServer` 监听，`newConnection` → 接入；`GameClient` 连接、接收、断线重连提示；`Discovery` 局域网发现。
- 帧格式（协议 v2）：长度 + CRC32 + JSON；校验版本、字段类型、长度上限、消息序号；校验失败关闭/拒绝并记录日志。
- 流程：大厅/房间 → 主机创建/加入 → 双方各自手动部署（`Deploy` 上传）→ 主机合并校验（预算/半场/障碍）→ 开战 → 主机逐步推演并广播 `State` 快照 → 客户端上传 `Command`/`Deploy` → 主机校验执行；越权/非法指令拒绝并回执。
- 主机权威：客户端不本地推演；快照为唯一状态来源；主机与客户端共用同一套规则代码。
- Script 同步：协议层握手、校验、同步有测试；主窗口当前以 Deploy 同步手动部署，自动想定同步 UI 未接入。

## 7 持久化与回放

- `RecordStore`：SQLite 数据库位于 exe 同级 `hddivision.db`；三表：
  - `run(id, started_at, result, steps, red_units, blue_units)`
  - `snapshot(run_id, step_no, payload, PRIMARY KEY(run_id, step_no))`
  - `unit_state(run_id, step_no, unit_id, x, y, hp, ammo, PRIMARY KEY(run_id, step_no, unit_id))`；索引 `idx_unit_state_unit`。
- 写入：开局写 run，每步写 snapshot 与单位状态；使用预编译 `INSERT` 与 `bindValue`；写失败只提示、不中断推演。
- 回放：按 run_id 读取快照序列，从第 0 步逐步还原；回放与实时共用快照/渲染；退出关闭数据库连接。

![数据模型](../assets/images/fig-er.png)

图 7-1 数据模型（ER）

## 8 渲染与交互设计

- **管线**：`QOpenGLWidget` 渲染；离屏 HDR（RGBA16F）→ 亮部提取/模糊 → ACES 色调映射合成；bloom、FXAA-lite、暗角与颗粒；2048² 方向光阴影 + 3×3 PCF。
- **场景**：程序化地形/水面/植被/道路/障碍与基地/矿场；地面载具与步兵由代码生成模型与顶点动画；飞机/无人机使用 OBJ；单位选中环、射程/视野/补给圈、路径光带、弹道与爆炸粒子。
- **弹道与特效**：每型号定义点射节奏、弹速、弧线、曳光宽度/弹头、命中威力与震动；导弹类使用尾迹粒子；固定火箭炮为“重弹”档：弹体宽 14.5、弹头 29、爆炸规模 3.8、炮口焰 3.0；尾迹采样 22 ms、烟团更大并带橙色亮芯；绘制叠加外层暖光、白热芯、更大尾焰与弹头光晕；落地爆炸追加火球/烟柱/火花/冲击环/碎块/焦痕；其他型号不受影响。
- **迷雾与视角**：按阵营可见集合生成可见性纹理；树冠/标签/小地图同步；支持己方/对方/上帝视角切换与相机平移/缩放/旋转；固定 2.5D 等距视角。
- **界面**：封面三入口；选方页；主窗口顶栏（部署/暂停/单步/重置/上限/经济/视角/联机/回放）、单位面板、战报、小地图、部署菜单与预算/余款/增援置灰、结算面板；自绘控件统一风格。
- **输入**：左键点选/框选；右键 MoveTo；拖拽平移；滚轮缩放；Q/E 旋转；空格暂停；小地图跳转；顶栏按钮下发 Hold/转向/指定目标/清覆盖。

## 9 并发、资源与错误处理

- **线程**：`StepWorker` 提供启动/暂停/单步/快照/回执门面，3 项测试；主窗口当前用主线程 `QTimer` 驱动；联机 socket 在主线程事件循环异步执行；记录写库在主线程。
- **资源**：`Battlefield`、型号对象与 `Unit` 由 `std::unique_ptr`/Qt 对象树管理；模型/贴图/字体在场景初始化时加载并复用；`RecordStore` 退出关闭连接；测试/命令行的临时数据库按需清理。
- **错误处理**：
  - 脚本/部署：越界、未知型号、超预算、非法 JSON → 错误列表/红字提示，拒绝开始；
  - 指令：非法单位/目标/越权/越界 → `CommandReceipt` 拒绝，不改变状态；
  - 联机：CRC/字段/序号/越权 → 拒绝并记录；断线 → 提示，可按流程退出/重开；
  - 渲染/资源：缺失资源回退路径；未知型号回退默认模型；
  - 记录：写失败只提示，不中断推演；回放缺失记录给出提示。
- **日志**：`core/log` 分级（debug/info/warn/error），带类别与步号；命令行 `--report` 与 `--seq` 用于自动化核对。

## 10 扩展点与已知限制

**扩展点**：型号表（新增型号/分档）；`Troops` 子类与 `fight()`（新增弹种/攻击方式）；`Visibility` 实现（新视野规则）；协议帧类型与字段（追加式）；`RecordStore` 表结构（迁移）；`WeaponFx` 表与 `spawnImpact/spawnExplosion`（新特效）；`AiOrder`/`runAi`（新战术）；命令行与 `Battlefield` 注入（新地图）。

**已知限制**：见 [README](../README.md) “已知限制”与 [测试报告](TESTING.md) “遗留”；主要包括主线程推演、标准容器/无手写数据结构、联机 Script UI 未接入、无 UI 自动化、无音效、仅 Windows/单地图、干扰/工事仅预留、攻击机/轰炸机不部署。
