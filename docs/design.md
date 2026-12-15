# 概要设计说明书

| 项 | 内容 |
|---|---|
| 文档编号 | HD-HLD-001 |
| 版本 | v1.0 |
| 状态 | 定稿（设计基线；组内评审通过，课程验收待定） |
| 依据 | HD-SRS-001 v1.0、HD-PLAN-001 v1.0、课程第 2/3/6 章与附章知识点 |
| 编写 | 第 1 组（邝代盛执笔，2026-12-14 收尾重写） |
| 关联 | HD-DLD-001、HD-STR-001、appendix/knowledge-map.md |

## 1 引言

### 1.1 编写目的

把需求转化为可编码的模块结构：划分层次与模块、明确职责与接口、给出类结构、耦合内聚定级、数据与并发设计，作为详细设计与编码的依据。本文不重复需求条文与型号全表（引用 HD-SRS-001）；不展开算法逐行实现（见 HD-DLD-001）。

### 1.2 范围

覆盖 v1.0 交付的全部模块：hdlib 17 个模块、hdapp3d 9 个模块、app/main.cpp 入口；三种运行模式（单人/联机/调试）；联机协议 v2；经济/补给/密林/AI/视觉等增强。EW/FAC 仅保留接口，不在本期实现范围。

### 1.3 引用与依据

- HD-SRS-001 v1.0：需求编号在本文直接引用，不复述。
- CONTRIBUTING.md：模块划分、命名、耦合内聚判定标准。
- 课程第 2 章：软件生命周期、模块化、耦合七级/内聚七级、结构化设计、UML；第 3 章：抽象类、继承、多态、虚析构；第 6 章：Qt 控件/布局/信号槽/事件；附章：线程/互斥/进程通信/资源管理。
- 旧版 v0.2 原文见 archive/2026-12-14-v0.x/design.md。

## 2 设计目标与约束

| 目标/约束 | 要求 | 来源 |
|---|---|---|
| 分层解耦 | 表现层只依赖推演/视图接口；hdlib 不依赖 Qt Widgets/OpenGL；模型与界面分离 | 课程模块化；NFR-MAINT-02 |
| 对象组织 | Troops → Army/Airforce → 类型 → 型号 四层继承；fight() 纯虚；虚析构 | CON-TECH-04；课程第 3 章 p26 |
| 接口稳定 | 模块 = .h + .cpp；公共结构少而稳定；快照/指令/协议变更同步三处 | CONTRIBUTING.md |
| 耦合/内聚 | 数据耦合为主，功能内聚/顺序内聚为主；避免公共耦合/内容耦合/偶然内聚 | 课程第 2 章；NFR-MAINT |
| 确定性 | 固定步长、种子化 RNG、同输入同结果；快照值语义 | NFR-REL-01；FR-STEP |
| 性能 | 默认 22 单位、50×50 网格；寻路/索敌有界；渲染实例化 + HDR | NFR-PERF |
| 可测试 | 领域/推演/网络/记录可脱离界面测试；18 套件 183 项 | HD-STR-001 |
| 可维护 | 模块职责单一；新增修正/型号/协议字段有明确扩展点 | NFR-MAINT-01 |
| 平台 | C++17 / Qt 5.14.2 / OpenGL 3.3 / Windows x64 | CON-TECH、CON-ENV |
| 功能冻结 | v1.0 后仅缺陷修复；接口兼容优先 | HD-PLAN-001 |

## 3 系统结构

### 3.1 分层结构

![图 3-1　系统分层结构](../assets/images/fig-architecture.png)

图 3-1 系统分层结构

四层单向依赖：

- 表现层 hdapp3d（view、ui、core/assets、app）：只读快照、发指令、渲染与交互；
- 推演层 sim（steprunner、scriptloader、crowdprobe、stepworker）+ nav：步进、AI、经济、补给、寻路；
- 领域层 domain（weapon、unit、battlefield、targeting、combat、geometry）：规则与对象模型；
- 基础层 core/log、infra/recordstore、net（protocol/server/client/discovery）：日志、SQLite、TCP 协议与联机。

依赖规则：domain 不依赖 sim/表现层；hdlib 不包含任何 Widgets/OpenGL 头；net 只经 protocol 交换业务对象；记录、联机、界面共享同一份 Snapshot。按课程第 2 章“结构化设计”：自顶向下分解为“战场环境、兵力管理、作战决策、武器系统、战场记录”五块，再细分为模块。

| 课程五大模块 | 本项目对应模块 |
|---|---|
| 战场环境 | domain/geometry、domain/battlefield、view/terrain、view/scene |
| 兵力管理 | domain/weapon、domain/unit、sim/scriptloader、ui/mainwindow（部署） |
| 作战决策 | domain/targeting、domain/combat、sim/steprunner、sim/crowdprobe、nav/navgrid、sim/stepworker |
| 武器系统 | domain/weapon 型号层、domain/combat 修正项链 |
| 战场记录 | infra/recordstore、core/log、ui/widgets、ui/resultpanel |

### 3.2 模块清单（hdlib 17 模块 + hdapp3d 9 模块 + 入口）

**hdlib（17 模块 + 3 个公共头文件接口）**

| # | 模块 | 层 | 职责 | 需求域 |
|---|---|---|---|---|
| 1 | domain/geometry | 领域 | 距离、射程、线段与矩形求交、纯几何函数 | MAP/COMBAT |
| 2 | domain/types | 领域 | 公共枚举（Side、Result、UnitState、DeathCause 等）与轻量类型 | 全局 |
| 3 | domain/command | 领域 | Command、CmdType、CommandReceipt（指令与回执） | UI/MOVE/COMBAT/NET |
| 4 | domain/snapshot | 领域 | UnitSnapshot、Snapshot（不可变值对象；界面/记录/联机共享） | 全局 |
| 5 | domain/weapon | 领域 | 四层武器类、ModelSpec、33 型号注册表、fight()/canEngage/射速/补给周期 | UNIT/COMBAT |
| 6 | domain/unit | 领域 | 单元状态机、属性、位置/速度/方向、路径跟随、占位、开火/弹药/伤害接口 | UNIT/MOVE |
| 7 | domain/battlefield | 领域 | 矩形战场、障碍、半场、矿场、基地、密林、干扰/工事查询 | MAP/VIS/ECON |
| 8 | domain/targeting | 领域 | 候选过滤、nearest 与 smart 目标选择、领域/视线/视野约束 | COMBAT/AI |
| 9 | domain/combat | 领域 | 伤害公式、修正项链（类型克制/工事/侧翼/失血/干扰）、compute/resolve | COMBAT |
| 10 | sim/scriptloader | 推演 | JSON 脚本解析、字段/型号/半场/造价校验、LoadResult | SCRIPT |
| 11 | sim/steprunner | 推演 | 固定步推进 11 段、AI、经济、矿场、补给、延迟命中、胜负、快照 | STEP/AI/ECON/SUP/WIN |
| 12 | sim/crowdprobe | 推演 | 地形+圆形占位叠加，作为 TerrainProbe 注入 Unit::update | MOVE |
| 13 | sim/stepworker | 推演 | 推演线程门面：独立线程/QTimer、信号槽投递快照；已实现并测试，主窗口未接入 | CONC |
| 14 | nav/navgrid | 推演 | 50×50 网格 A*、障碍膨胀、禁止斜穿墙角、视线平滑 | MOVE |
| 15 | core/log | 基础 | 分级日志（QMutex 保护），裁决/推进/错误可追溯 | MAINT |
| 16 | infra/recordstore | 基础 | SQLite run/snapshot/unit_state 建表、写入、按局查询、回放读取 | DATA |
| 17 | net/protocol | 基础 | 消息类型、v2 帧（长度+CRC32+JSON）、严格序列化/反序列化、checksum | NET |
| 18 | net/server | 基础 | TCP 监听、Hello/Welcome、客户端索引、快照广播、Deploy/Script/Command 处理、越权拦截 | NET |
| 19 | net/client | 基础 | 连接、握手、上传指令/部署/脚本、接收快照/回执/脚本、错误上报 | NET |
| 20 | net/discovery | 基础 | 局域网大厅/房间发现（UDP 广播/扫描，供联机大厅） | NET |

> 注：上表 1–20 含 17 个 .h/.cpp 成对模块（domain 6 + sim 4 + nav 1 + core 1 + infra 1 + net 4）与 3 个公共头文件接口（types/command/snapshot）。

**hdapp3d（9 模块 + app/main 入口）**

| # | 模块 | 职责 |
|---|---|---|
| 1 | view/terrain | 地形高度场、地表颜色、植被/建筑/山体布景、障碍矩形、世界坐标换算 |
| 2 | view/scene | QOpenGLWidget 场景：程序化模型、植被/地面、阴影、HDR/后期、迷雾、光带/弹道/爆炸、相机与输入、选中/路径/补给绿圈、部署预览 |
| 3 | ui/mainwindow | 主窗口与三模式控制：封面/选方/大厅衔接、部署/增援、选方与手操指令、补给指定、联机入口与 Deploy、记录/回放、结算、HUD、提示/战报 |
| 4 | ui/widgets | 自绘控件：IconButton、StatChip、UnitCard、MiniMap、按钮/面板 |
| 5 | ui/cover | 启动封面：单人/联机/调试入口、退出 |
| 6 | ui/sideselect | 单人独立选方页（红/蓝、返回主界面/Esc） |
| 7 | ui/netlobby | 联机大厅：房间列表、开房/加入/等待/退出 |
| 8 | ui/resultpanel | 结算面板：双方兵力/造价/矿场/现金/积分/原因；收起 |
| 9 | core/assets | 资源路径解析（exe 同级 assets、源码回退） |
| — | app/main | 入口、命令行参数、截图/回归/联机测试钩子 |

### 3.3 模块依赖

| 模块 | 依赖 | 方式 |
|---|---|---|
| ui/mainwindow | view/scene、ui/widgets、ui/cover、ui/sideselect、ui/netlobby、ui/resultpanel、sim/steprunner、net/server、net/client、net/discovery、infra/recordstore | 组装、信号槽、值传递 |
| view/scene | view/terrain、domain/battlefield、domain/snapshot | 只读快照与场景数据 |
| ui/widgets | domain/snapshot | 只读快照 |
| sim/steprunner | domain/*、nav/navgrid、sim/crowdprobe、sim/scriptloader、core/log | 调用；快照交协议层 |
| sim/scriptloader | domain/weapon、domain/battlefield | 构造对象 |
| sim/crowdprobe | domain/battlefield、domain/unit | 只读参数 |
| domain/targeting | domain/unit、domain/battlefield、domain/weapon | 只读 |
| domain/combat | domain/unit、domain/weapon | 只读 |
| domain/unit | domain/weapon、domain/geometry | 只读 |
| domain/battlefield | domain/geometry | 只读调用 |
| net/server/client | net/protocol、domain/command、domain/snapshot | 序列化/反序列化 |
| net/discovery | Qt Network（UDP） | 独立 |
| infra/recordstore | Qt SQL；domain/snapshot（经 JSON 文本） | 隔离 |
| core/log | 无业务依赖 | 单向调用 |

无循环依赖；领域层只读依赖；表现层经快照与指令与推演交互。

### 3.4 测试组织

- 单元测试：src/tests/，Qt Test；18 套件；按模块命名 tst_模块；每套件 initTestCase/cleanupTestCase。
- 集成/系统/验收：命令行参数（--deployauto、--nethost/--netjoin、--deployfogtest、--hud、--seq、--report 等）；tools/check_deploy_fog.py 部署迷雾回归；双实例 e2e；截图专项。
- 可测性：领域/推演不依赖 Widgets/OpenGL；SQLite 用临时库；网络用回环；协议纯函数可单测。

## 4 模块设计

各模块输入/输出/约定见 HD-DLD-001；这里给出耦合内聚定级与关键设计。

### 4.1 耦合与内聚汇总

按课程第 2 章第 14–30 页的七级耦合/内聚判定。

| 模块 | 内聚等级 | 耦合等级 |
|---|---|---|
| domain/geometry | 功能 | 无耦合 |
| domain/weapon | 功能 | 数据 |
| domain/unit | 功能 | 数据 |
| domain/battlefield | 功能 | 数据 |
| domain/targeting | 功能 | 数据 |
| domain/combat | 功能 | 数据 |
| sim/steprunner | 过程 | 数据（外部：脚本/协议/记录隔离在基础层） |
| sim/scriptloader | 功能 | 外部（JSON） |
| sim/crowdprobe | 功能 | 数据 |
| sim/stepworker | 功能 | 数据（Qt 信号槽） |
| nav/navgrid | 功能 | 数据 |
| core/log | 功能 | 无耦合（被调用） |
| infra/recordstore | 功能 | 外部（SQLite） |
| net/protocol | 功能 | 数据（JSON/帧格式） |
| net/server | 功能 | 外部（TCP） |
| net/client | 功能 | 外部（TCP） |
| net/discovery | 功能 | 外部（UDP/局域网） |
| view/terrain | 功能 | 数据 |
| view/scene | 功能边界 | 数据（只读快照/场景数据） |
| ui/mainwindow | 过程/功能（组装层） | 数据 + 外部（Qt 网络/DB/资源） |
| ui/widgets、cover、sideselect、netlobby、resultpanel | 功能 | 数据 |
| core/assets | 功能 | 外部（文件系统） |

**被排除的耦合**

- 标记耦合：跨模块只传必要字段；Snapshot 是跨层 DTO，整体传递属设计用途。
- 控制耦合：不用布尔标志控制分支；目标选择用策略/接口（nearest/smart），视野用注入回调；模式差异由枚举/策略集中处理，不下沉到领域。
- 公共耦合：无全局可变变量；RNG 由 Runner 持有并播种；WeaponRegistry 为只读单例（不可变数据）。
- 内容耦合：成员私有，跨模块只经接口；无 extern、无跨模块友元。

**外部耦合集中**

| 外部依赖 | 封装模块 | 更换代价 |
|---|---|---|
| 脚本 JSON | sim/scriptloader | 只改解析/校验 |
| 联机帧与 JSON | net/protocol | 只改编解码 |
| SQLite 表 | infra/recordstore | 只改 DDL/映射 |
| 地形/资源文件 | view/terrain、core/assets | 只改资源加载 |

**弱内聚规避**

- 不设“系统初始化模块”：各模块自管初始化；
- 不设 utils/common/misc 大杂烩；纯几何进 geometry，日志进 core/log；
- StepRunner 为过程内聚（固定步序，顺序改变会改变结果）；ui/mainwindow 为组装层，承担模式与流程编排，已拆出 cover/sideselect/netlobby/resultpanel/widgets 降低体量。

**已知例外**：ui/mainwindow 同时协调部署、指令、联机、记录、结算，扇出较高；已拆出 5 个 UI 子模块并保持业务规则在 hdlib；后续若扩展需继续拆分为 controller。

### 4.2 关键模块设计决策

| 决策 | 理由 | 需求 |
|---|---|---|
| 领域层与 Qt Widgets 解耦 | 可脱离界面测试、便于回放/联机复用 | NFR-MAINT-02 |
| 快照值语义、只读传播 | 界面/记录/联机一套数据；减少共享状态 | FR-CONC-02 |
| 武器四层继承 + 纯虚 fight() + 虚析构 | 课件第 3 章示例；多态替代型号分支；满足面向对象评分 | CON-TECH-04 |
| 型号参数集中常量表 + Registry | 对账、调参、脚本校验共用一份；型号是数据不是逻辑 | FR-UNIT-02 |
| 修正项链接口 | 新增修正不改既有；工事/干扰预留 | NFR-MAINT-01 |
| 固定步长 + 种子 RNG | 确定性、可测试、可回放 | NFR-REL-01 |
| 延迟命中 PendingStrike | 视觉飞行时间与伤害结算一致，避免“一发射就暴毙” | FR-COMBAT-09/10 |
| 脚本与手动部署共用 LoadResult | 校验、造价、开战入口唯一；对手预部署只读 | FR-SCRIPT-08 |
| 联机主机权威 + 客户端只发指令/部署 | 避免双端状态漂移；越权拦截 | FR-NET-02/08 |
| 协议 v2 CRC32 + 严格反序列化 | 坏帧/篡改/缺字段可检测；避免静默错配 | FR-NET-06 |
| 基地/矿场/密林由表现层注册到 Battlefield | 领域层不知道地图长什么样；地图数据与规则分离 | MAP/ECON/VIS |
| 补给车“指定目标 + 绿圈 + 冷却 + 库存” | 用户要求；避免自动范围补弹过强 | FR-SUP |
| 密林仅雷达/无人机发现，渲染/标签/小地图同源 | 用户要求；避免“推演看不见、画面看得见”的不一致 | FR-VIS-05 |
| 玩家单位手操/开局静止，自动开火 | 用户要求；AI 方与调试方仍自动 | FR-UNIT-08、CON-RULE-03 |
| 飞机轰炸整体删除 | 用户收尾决定；降低维护面与演示风险 | FR-AIR-04 |
| 独立选方页 + 封面三入口 | 降低首次上手成本；避免“未选方不能部署”的困惑 | FR-UI-01、FR-SCRIPT-10 |
| 布局用 Qt 布局管理器，地图用 QOpenGLWidget 自绘 | 控件自适应；地图自研渲染管线 | FR-UI-02、FR-PRES |

### 4.3 设计模式

| 模式 | 位置 | 作用 |
|---|---|---|
| 模板方法 | Unit::update / 步进序列 | 固定骨架，型号/阶段只填差异 |
| 工厂 | WeaponRegistry::create / spawnUnit | 按 type/model 构造对象，上层无 switch |
| 策略 | TargetSelector（nearest/smart）；Visibility；DamageModifier | 算法/修正可替换 |
| 责任链 | ModifierChain | 多个修正依次作用于强度 |
| 观察者 | Qt 信号槽（StepWorker、GameServer/Client、按钮、计时器） | 推演/网络与界面解耦 |
| 门面 | StepWorker、RecordStore、GameServer/GameClient | 隐藏线程/DB/TCP 细节 |
| 数据传输对象 | Snapshot、Command、CommandReceipt、LoadResult | 跨层/跨进程/落库统一契约 |
| 状态机 | UnitState、RunState、UiMode | 单元/推演/界面模式切换 |

## 5 面向对象设计

### 5.1 类结构

类图见 HD-SRS-001 §7.3（图 7-4）；核心类：

- 武器层：Troops（抽象，fight()=0，虚析构）→ Army / Airforce → Tank/Armor/Artillery/MissileLauncher/Atgm/Infantry/Radar/Aircraft/AntiAir/Engineer/Miner/Supply → 33 个具体型号类（final）；WeaponRegistry 单例建表/查找/创建。
- 战场层：Unit（const Troops* + 位置/速度/方向/HP/弹药/状态/目标/路径/计时/占位）；Battlefield（障碍/矿场/基地/密林/干扰/工事）；TargetSelector（nearest/smart）；CombatResolver + ModifierChain + DamageModifier 子类（TypeCounter、Fortification、Flank、Attrition、Jam）。
- 推演层：StepRunner（聚合 Battlefield、vector<unique_ptr<Unit>>、Script、AI orders、现金/补给/矿场/延迟弹药/RNG）；ScriptLoader；CrowdProbe；StepWorker；NavGrid。
- 表现层：BattleScene（QOpenGLWidget）实现视图接口；MainWindow 组装；IconButton/UnitCard/MiniMap 等。
- 基础层：Log；RecordStore；protocol 自由函数；GameServer/GameClient；Discovery。

### 5.2 关键设计说明

- **多态替代分支**：StepRunner 不按型号写攻击 switch；u->weapon()->fight(req) 走虚函数；canEngage、requiresLineOfSight、ignoresObstacles、isCombatant 由类型覆盖（Army 直射判视线、曲射不判；Infantry 可对空；AntiAir 只对空；Airforce 越障不判视线）。
- **虚析构**：Troops 与 Unit 均虚析构；Unit 由 unique_ptr 管理；Troops 对象由 Registry 创建/持有，Unit 持 const 指针。
- **封装**：型号参数只读；Unit 状态经 getter/受控方法；Battlefield 查询接口；StepRunner 内部状态不暴露，仅快照。
- **继承与容器分工**：继承表达“是什么”（分类/行为），容器表达“有哪些”（聚合/检索）；不用继承做集合，不用容器+type switch 做分类。
- **构造/析构顺序**：成员按声明逆序析构；Run 结束/重开由 MainWindow 重建 Runner，避免残留；Unit 失效后由 phaseCleanup 移除；快照中不包含失效单位。
- **const 引用与值语义**：跨层参数用 const 引用；Snapshot/Command 按值传递；Unit 禁拷贝；接口 const 正确性。

## 6 接口设计

### 6.1 接口清单（摘要）

| 模块 | 主要对外符号 |
|---|---|
| domain/weapon | ModelSpec、AttackKind、UnitDomain、Troops、Army、Airforce、各类型/型号类、WeaponRegistry |
| domain/unit | Unit、UnitState、TerrainProbe、DeathCause |
| domain/battlefield | Battlefield、Obstacle、MineField、BaseArea、ForestZone |
| domain/targeting | TargetSelector::nearest/smart |
| domain/combat | Damage、CombatContext、DamageModifier、ModifierChain、CombatResolver |
| domain/command/snapshot/types | Command/CmdType/CommandReceipt；Snapshot/UnitSnapshot；Side/Result |
| sim/steprunner | StepRunner（step、submit、snapshot、reset、setManualSide、setAiEnabled、setMaxSteps、setEconomyEnabled、setMinerWavesEnabled、setStartingCash、requestReinforcement、damageUnit、cash、finished 等） |
| sim/scriptloader | ScriptLoader::load/parse、LoadResult、ScriptUnit、ScriptError |
| sim/stepworker | StepWorker（start/pause/stepOnce/reset/submitCommand；snapshotReady/receiptsReady/finished） |
| nav/navgrid | NavGrid::findPath、smooth |
| infra/recordstore | RecordStore（open/close/createTables/beginRun/appendSnapshot/finishRun/listRuns/loadSnapshots） |
| net/protocol | MessageType、encodeFrame/takeFrame、checksumOf、snapshotToJson/jsonToSnapshot、commandToJson/jsonToCommand、receiptToJson/jsonToReceipt |
| net/server | GameServer（listen/close/setScript/script/broadcastSnapshot/broadcastReceipt；commandReceived/scriptReceived/deployReceived/clientCountChanged/protocolError） |
| net/client | GameClient（connectTo/disconnectFromHost/sendCommand/sendDeploy/sendScript；accepted/rejected/snapshotReceived/receiptReceived/scriptReceived/protocolError/errorOccurred） |
| view/scene | View 接口（setUnits、setSelection、setOrderPath、setTargetingMode、setFogEnabled、clearFogMemory、setDeployMode、setViewSide 等）；BattleScene 实现 |
| ui/* | MainWindow、CoverWindow、SideSelect、NetLobby、ResultPanel、IconButton、UnitCard、MiniMap 等 |

### 6.2 关键接口约定

- **StepRunner::submit(Command)**：校验单元存在/阵营/存活/目标合法性（SetTarget：敌方；补给车：我方；固定火箭炮手动目标）；返回 Receipt；无效给出中文原因；指令进入 pending，下一步 applyCommands 生效。
- **StepRunner::snapshot()**：返回当前步不可变副本；单位按 id 排序；含经济/矿场/积分/结束原因；供界面/记录/联机共用。
- **StepRunner 模式**：setManualSide(side)（单人玩家方手操、AI 对侧）；setAiEnabled(false)（联机双方手操）；调试默认双方 AI。
- **WeaponRegistry**：find(type,model) 只读；modelsOf(type)；types()；create() 返回 Troops；modelCount()=33。
- **View 接口**：界面只通过接口设置快照/选中/路径/视角/迷雾/待部署；场景不反向改推演状态；交互经回调（onPick/onGroundClick/onGroundOrder/onBoxSelect 等）。
- **协议**：帧加密/解析见 HD-DLD-001 §6.3；客户端指令需握手后可发；主机校验阵营；Deploy 仅客户端上传蓝方部署；Script 协议层支持（主窗口当前用 Deploy 同步部署，见 §11.3）。

## 7 数据设计

### 7.1 型号参数

33 型号完整表见 HD-SRS-001 附录 A；源码真相 domain/weapon.cpp。设计要点：ModelSpec 不可变值对象；Unit 持 const Troops*；脚本与部署按 type+model 查表；造价同时用于预算、现金、积分。

### 7.2 脚本与想定

JSON，字段见 HD-SRS-001 附录 B；运行想定 assets/scripts/bigmap.json（budget 2000，红蓝各 9 单元：2 坦克+2 装甲+2 步兵+1 雷达+1 无人机+1 火箭炮车，造价 1880）。加载流程：读文件 → 解析 → 逐条校验 → 汇总造价 → 通过才构造；失败保持原战场；界面手动部署与 LoadResult 共用造价/校验。

### 7.3 数据库表

| 表 | 字段 | 说明 |
|---|---|---|
| run | id, started_at, result, steps, red_units, blue_units | 一局一条；自动递增 |
| snapshot | run_id, step_no, payload | 每步快照 JSON；主键 (run_id, step_no) |
| unit_state | run_id, step_no, unit_id, x, y, hp, ammo | 单元级查询；索引 (run_id, unit_id, step_no) |

snapshot.payload 与 unit_state 有冗余：前者整体回放，后者按单元轨迹查询；写入失败不阻断推演，界面提示。

### 7.4 共享结构

Snapshot/UnitSnapshot、Command/CommandReceipt、ScriptUnit/LoadResult 为跨层契约；字段清单与变更影响见 HD-DLD-001 §3。协议 v2 序列化与反序列化严格校验字段（缺字段/非法枚举/越界拒绝整帧）。

## 8 并发与线程设计

| 线程 | 职责 | 当前状态 |
|---|---|---|
| 主线程（Qt 事件循环） | 界面渲染、用户输入、QTimer 驱动 StepRunner::step、网络异步 socket、记录写入 | 当前实际运行方式 |
| 推演线程（StepWorker） | 独立线程内 QTimer 推演，快照/回执经信号槽跨线程投递 | 已实现并有 3 项测试；主窗口未接入 |

- 步进严格串行：StepRunner 内部不并发；单步与连续走同一路径；同种子确定性。
- 快照值语义：Snapshot 为值类型，UI 只持副本；StepWorker 以 queued signal 投递（Qt 元类型注册）。
- 共享状态：Log 用 QMutex；无跨线程共享可变推演对象；网络 socket 在主线程事件循环异步执行。
- 停止/重置：主线程停 QTimer 或 StepWorker::pause；重建 Runner 时清空旧快照/事件缓存（m_silentSwap/m_lastIds 等防误报）。
- 已知缺口：FR-CONC-01 将主窗口切到 StepWorker 未执行，列为课程知识点部分覆盖（HD-COMP-001）；修复时只需替换驱动与快照接收，不改变 StepRunner/UI 接口。

## 9 出错处理

| 场景 | 处理 |
|---|---|
| 脚本语法/字段/型号/半场/造价错误 | ScriptLoader 返回错误列表（单元序号+原因）；拒绝加载/开战；保持原战场；日志/提示 |
| 手动部署非法（越区/障碍/火箭炮出基地圈/预算不足/0 单位） | 红字提示/拒绝；不扣预算；不进入推演 |
| 指令非法（单元不存在/非本方/已失效/目标非法/超范围） | 回执 accepted=false + 原因；状态栏/战报提示；不改变状态 |
| 补给指定非法（敌方/固定火箭炮/无库存/未冷却） | 拒绝/等待；日志说明；不扣库存 |
| 联机握手版本不符/坏帧/缺字段/越权 | 拒绝连接/丢帧并 protocolError；提示；不断本地推演 |
| 断线/连接失败/端口占用 | 提示具体原因；回到可操作状态；不崩溃 |
| 记录失败 | 提示但不中断推演 |
| 推演结束/重开/退出 | 结算面板；停计时器；重建/返回；清缓存；Esc/返回主界面可用 |
| 极端/未知型号/空想定 | Runner 标记 finished/拒绝；界面提示原因 |

## 10 与需求的对应

| 需求域 | 实现模块 |
|---|---|
| MAP、VIS、ECON（地图/矿场/基地/密林） | domain/battlefield、view/terrain、view/scene、ui/mainwindow |
| SCRIPT | sim/scriptloader、ui/mainwindow、ui/sideselect |
| UNIT、COMBAT | domain/weapon、domain/unit、domain/targeting、domain/combat |
| MOVE | domain/unit、nav/navgrid、sim/crowdprobe、sim/steprunner |
| STEP、WIN、AI | sim/steprunner、ui/resultpanel、ui/mainwindow |
| UI、PRES | ui/*、view/scene、view/terrain |
| CONC | sim/stepworker、sim/steprunner（当前主线程驱动；见 §8） |
| NET | net/protocol、net/server、net/client、net/discovery、ui/netlobby |
| DATA | infra/recordstore、core/log |
| SUP | sim/steprunner、ui/mainwindow、ui/widgets |
| EW/FAC | domain/combat/battlefield 预留接口；无玩法入口（未纳入） |
| 九大知识点 | 见 appendix/knowledge-map.md 与 HD-COMP-001 |

## 11 联机设计

### 11.1 角色与权威

主机（红方）托管 StepRunner，广播快照与回执；客户端（蓝方）只上传指令/部署并渲染快照；主机对指令做阵营越权校验；结果与超时由主机判定。

### 11.2 协议 v2

帧格式：4 字节长度（上限 8 MB）+ 4 字节 CRC32 + JSON 正文（含版本/消息类型）。消息：Hello/Welcome/Snapshot/Command/Ack/Script/Deploy/Bye。校验：长度/CRC/版本/消息类型/必填字段/枚举值；坏帧丢弃并通过 protocolError 上报。详见 HD-DLD-001 §6.3。

### 11.3 手动部署（Deploy）与想定同步（Script）

- 联机部署：双方各自手动部署；客户端将蓝方部署数组用 Deploy 上传主机；主机收到 deployReceived 后合并蓝方部署、回合并发开战快照；主界面各自维护 m_netBlueDeps/m_netDeploySent。
- Script 消息与 checksum 已在协议/服务端/客户端实现，TestProtocol::scriptSyncsBetweenClients 覆盖；当前主窗口保留手动部署 Deploy 流程，未接入自动想定同步 UI 钩子（记录为部分实现，见 HD-SRS-001 FR-NET-07）。后续如接入，不改变协议格式。
- 想定/部署一致性：开战快照中单位 id/位置/类型与主机一致；客户端不本地求值。

### 11.4 断线/退出

大厅与等待页 Esc/「返回封面」/「退出联机」；开战后断开提示；主机继续本地推演；重开清空网络状态。联机 e2e 双实例（--nethost/--netjoin + --netautotest）已验证。

## 12 视觉与渲染设计

### 12.1 渲染管线

QOpenGLWidget（OpenGL 3.3 core）正交等距相机；实例化单位/植被/道具；2048² 方向光阴影（3×3 PCF）；RGBA16F HDR → ACES/bloom/FXAA-lite/暗角/颗粒；2D 叠层（光带、选中、路径、弹道、小地图、血条）画在最终帧。程序化载具（车体/炮塔分件、炮塔独立偏航/后坐）、步兵顶点动画（行走/瞄准/后坐/倒地）、程序化植被/地面/远山/崖壁、粒子/曳光/导弹尾迹/爆炸/焦痕/震动/动光（由快照 shotsFired 驱动）。详见 HD-DLD-001 §7 与旧版 §12（归档）。

### 12.2 视觉元素与规则对应

- 射程黄圈、视野蓝圈、补给绿圈（仅补给车，不画蓝圈）；选中环（空中随高度）；移动路径金色贴地曲线、起点跟随、无箭头；无人机直线；无红色轰炸航线（空袭已删）。
- 迷雾可见性纹理与模型/标签/小地图一致；密林树冠/模型显隐；敌方林中单位仅在雷达/无人机探测时显示。
- 命中反馈、伤害数字、战报；结算面板停标签层。

### 12.3 素材与许可

程序化载具/步兵/地形/天空由代码生成；飞机/无人机与部分道具 Quaternius（CC0）；UI 图标/面板 Kenney（CC0）；字体 Rajdhani、ZCOOL（OFL）；无商业素材；课程材料不入库。

## 13 已知限制与后续

- 主窗口未接入 StepWorker 线程；当前单线程事件循环（快照/记录/协议仍解耦）。
- 数据结构和搜索排序以标准容器与 A* 应用为主，无手写链表/树/排序；Qt 图形框架未使用（自绘 OpenGL）。
- 联机 Script 自动同步 UI 未接入；以 Deploy 同步手动部署。
- UI 自动化/1280×720 穷举/低端帧率/内存基准未做；无音效、无 GLB 骨骼动画。
- 攻击机/战斗轰炸机仅数据保留；空袭已移除；EW/FAC 仅预留。
- 后续只做 bug 修复与文档勘误；任何修复按 HD-PLAN-001 §3.2/§7 登记与回归。

## 14 修订记录

| 版本 | 日期 | 修改人 | 说明 |
|---|---|---|---|
| v1.0 | 2026-12-14 | 邝代盛 | 收尾重写：按最终实现更新分层/模块（hdlib 17、hdapp3d 9）、耦合内聚、OO、接口、数据、并发（主线程 QTimer 现状）、联机 v2+Deploy、视觉；删除空袭/飞机轰炸内容；新增已知限制；旧版归档 |
| v0.2 | 2026-12-14 | 胡日升/邝代盛 | 胜负积分、战术 AI、密林/雷达/无人机、光带、协议 v2（追加式章节，已归档） |
| v0.2 | 2026-12-10 | 邝代盛 | 视觉与渲染重写 |
| v0.2 | 2026-11-28 | 邝代盛 | 初稿：分层、模块、接口、数据设计 |
