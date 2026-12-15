# 详细设计说明书

| 项 | 内容 |
|---|---|
| 文档编号 | HD-DLD-001 |
| 版本 | v1.0 |
| 状态 | 定稿（设计基线；组内评审通过，课程验收待定） |
| 依据 | HD-SRS-001 v1.0、HD-HLD-001 v1.0、源码 v1.0 |
| 编写 | 第 1 组（邝代盛执笔，2026-12-14 收尾重写） |
| 关联 | HD-STR-001、CONTRIBUTING.md、appendix/knowledge-map.md |

## 1 引言

### 1.1 编写目的

把概要设计的模块细化到可编码/可核对程度：公共数据结构、关键算法、接口签名、协议与数据库；重点定死被界面、记录、联机共用的 Snapshot、Command、ScriptUnit 契约。本文数值与源码一致；型号参数全表见 HD-SRS-001 附录 A。

### 1.2 范围

hdlib 17 模块、hdapp3d 9 模块与入口；三种模式；协议 v2；记录回放；视觉/UI 关键实现。EW/FAC 仅列预留接口；空袭/飞机轰炸已删除，不在本文。

### 1.3 依据与约定

- 课程第 2 章：数据结构选型、复杂度、模块化；第 3 章：继承与多态；第 4 章：线性表/栈队列/堆/哈希/图；第 5 章：搜索与排序；第 6 章：Qt 控件/事件/信号槽/图形；附章：线程/互斥/进程通信/资源。
- 源码为最终事实源；旧版 v0.2 原文见 archive/2026-12-14-v0.x/detailed-design.md（其中 50 ms/步、32 型号、50×30 网格等为旧值，已作废）。

## 2 数据结构设计

### 2.1 选型原则

按课程第 4 章判据：变动频率、访问模式、规模。当前规模：默认 22 单位（双方各 11）、33 型号、3 矿场、2 基地、少量密林/障碍、50×50 寻路网格。

| 用途 | 结构 | 查找 | 插入/删除 | 选型理由 |
|---|---|---|---|---|
| 单元集合 | std::vector<unique_ptr<Unit>> | O(n) 遍历 | 尾部/整体增删；阵亡延后清理 | 每步全量遍历；所有权清晰；数量小 |
| 型号表 | static std::array<ModelSpec,33> + QHash 名索引 | O(1)/平均 O(1) | 不可变 | 编译期常量，脚本/部署/界面共用 |
| 待执行指令 | QVector<Command> m_pending | O(n) 小 | 尾部 | 每步开头批量应用；非跨步队列 |
| 延迟命中 | QVector<PendingStrike> | O(n) 小 | 尾部/清理 | 飞行中弹药少；按 impactStep 扫描 |
| 障碍/矿场/基地/密林 | QVector | O(n) 小 | 不可变 | 数量少，线性扫描 |
| 寻路网格 | 50×50 位图 + 开放表 priority_queue | O(1) 格 | 构建时写入 | 堆取最小 f；A* 图搜索 |
| 路径点 | std::vector<Vec2> | 顺序 | 尾部 | 按序消费，索引推进 |
| AI 订单 | QHash<QString,AiOrder> | 平均 O(1) | 平均 O(1) | 按 unit id 查角色/节拍/撤退/补给目标 |
| 补给冷却 | QHash<QString,int> m_supplyCooldownUntil | 平均 O(1) | 平均 O(1) | 按补给车 id 查可补给步号 |
| 快照序列 | QVector<Snapshot>（记录时逐条落库） | O(1) 下标/按步 | 尾部 | 回放按步；联机逐帧 |
| 修正项链 | QVector<DamageModifier*> | O(n) 固定 | 启动时装配 | 顺序固定，全量累加 |
| 采矿路绑定 | QHash<int, QString> + QHash<QString,int> | 平均 O(1) | 平均 O(1) | 阵营→路→车、车→路；补员去重 |
| 计时 | int 步号（nextDecision/cooldown/impactStep） | O(1) | — | 固定步长下用步号比较，无真实时钟依赖 |
| 日志 | QVector + QMutex | 追加 | 尾部 | 分级/可追溯 |

### 2.2 为什么不用链表/树/手写排序

- 单元集合以全量遍历为主、增删集中在开局与阵亡（阵亡由 phaseCleanup 一趟压缩），std::vector 连续内存与缓存友好优于链表；若规模升至数百且频繁中间插入，再换链表（值改为链表迭代器，ID 索引保持哈希）。
- 本项目的图搜索用 50×50 网格 + A*（优先队列/堆）；树结构未直接使用（课程“树与二叉树”知识点不以手写树为硬性要求，属于知识覆盖缺口，见 HD-COMP-001）。
- 搜索与排序：最近目标为线性扫描 + 平方距离；A* 开放表用 std::priority_queue；快照按 id 排序用 std::sort；没有手写冒泡/快排/归并。课程第 5 章知识以“应用 + 复杂度分析”覆盖，未手写全部排序，自评如实说明。
- 哈希：QHash 用于型号名、AI 订单、矿路绑定、冷却；平均 O(1)。

### 2.3 复杂度要点

- 步进：O(N) 移动 + O(N²) 索敌（N≤22）+ O(N²) 侧翼统计；可接受。
- 索敌：对每个候选先做 O(1) 排除，再距离平方；森林探测 O(N²)；smart 打分 O(N)。
- A*：网格 2500 格，最坏 O(V log V)；每次 MoveTo/重算在实际场景毫秒级；每 20–40 步重算，非每步。
- 渲染：实例化批量；2048² 阴影 + HDR 为主要 GPU 开销；未量化低端机。

## 3 公共数据定义

### 3.1 单位与坐标

| 概念 | 类型 | 单位/约定 |
|---|---|---|
| 领域坐标 | Vec2 {double x,y} | 0–2000；原点左上，x 右、y 下 |
| 世界坐标 | QVector3D | 600×600；world = domain×0.3 − 300；地图中心为原点 |
| 方向 | double heading | 度；0 为 +x；顺时针；红方初始 45、蓝方 225 |
| 速度 | double | 领域单位/步；单人模式初始 = maxSpeed×1.25（setAiRush 时 m_speedScale=1.25，既有单位同步缩放）；调试/联机/默认 ×1.0；当前 = 初始×(0.5+0.5×hp/maxHp) |
| 时间 | 步 int stepNo | 固定 4 步/秒（250 ms/步）；界面上限默认 1680 步（7 分钟） |
| 射程/视野/半径 | double | 领域单位；世界显示 ×0.3 |
| HP/弹药/造价/攻击/防御 | int | — |

### 3.2 ModelSpec（33 项常量表）

字段：type、model、name、cost、maxHp、maxSpeed、attack、defense、range、maxAmmo、sight、kind（Direct/Indirect/None）、domain（Ground/Air）、manualTarget（固定火箭炮 true）。

派生函数：fireInterval()：infantry 2、armor 3、aircraft 6、tank 8、atgm 8、artillery 12（rocket 24）、missile 16、其他 4；resupplySteps()：infantry 40、armor 32、atgm 36、artillery 36（rocket 60）、tank 45、missile 56、其他 0（固定火箭炮不吃补给；飞机不补给）。

### 3.3 UnitSnapshot / Snapshot

UnitSnapshot：id、type、model、side、pos、speed、heading、hp、maxHp、ammo、maxAmmo、targetId、targetX/Y、hasTargetPos、moveToX/Y、hasMoveTo、state、deathCause、spawnStep、shotsFired。

Snapshot：stepNo、elapsedMs、units[]（按 id 升序）、redAlive/blueAlive、redCost/blueCost、redCash/blueCash、redIncome/blueIncome、redMines/blueMines、finished、result、redScore/blueScore。

约束：单位按 id 排序保证确定性与回放；失效单位不入快照；v1.0 无空袭字段；经济/矿场/积分来自 StepRunner 唯一口径（scoreOf/incomePerSecond/snapshot 同一实现）。

### 3.4 Command / CommandReceipt / 脚本

CmdType：SetHeading、SetTarget、Hold、ClearOverride、MoveTo。Command：id、side、unitId、type、heading、targetId、pointX、pointY。CommandReceipt：id、accepted、appliedStep、reason。

ScriptUnit：side、type、model、x、y、speed、heading、spawnStep、ammo、endurance。LoadResult：ok、budget、units、redCost、blueCost、economy、errors[]。

### 3.5 枚举与几何

Side（Red/Blue）、Result（None/RedWin/BlueWin/Draw）、UnitState（Waiting/Moving/Engaging/Stopped/Dead）、DeathCause（None/Destroyed/Retired）、AttackKind、UnitDomain、RunState（Idle/Running/Paused/Finished）、UiMode（Single/Net/Debug）。geometry：Vec2、Rect、distance/withinRange（等于算在范围内）、线段与矩形求交等纯函数，无状态。

## 4 领域层详细设计

### 4.1 domain/weapon

- 类层次：Troops（纯虚 spec()/fight()；虚析构；默认 canEngage=Ground、requiresLineOfSight=true、ignoresObstacles=false、isCombatant=kind!=None）→ Army / Airforce → 12 类型 → 33 型号类（final）。
- 行为差异：Army::fight：直射需视线、曲射不判；Infantry::canEngage 地面+空中；AntiAir::canEngage 仅空中；Airforce（Aircraft）越障、不判视线；固定火箭炮 manualTarget=true。
- WeaponRegistry：单例；静态 kSpecs 33 行；create(type,model) 按类构造；find/modelsOf/types/modelCount；不参与运行时修改。
- 克制表（counterBonusBetween）：atgm→tank/armor +15；tank→armor/infantry +10；artillery/missile→radar/engineer +10；antiair→aircraft +20；aircraft→tank/artillery +10；其余 0。
- 造价/预算/积分均取 ModelSpec::cost；部署菜单与脚本校验共用同一表。

### 4.2 domain/unit

- 状态：Waiting（未上场，不计入快照/目标/占位）→ Moving/Engaging/Stopped → Dead；失效由 applyDamage/retire 设置并清目标/覆盖。
- 推进 Unit::update(1.0, probe)：按当前速度沿移动方向/路径行进；转向速率 18°/步；路径点到达切换；障碍/占位由 TerrainProbe/CrowdProbe 判定；到达终点清 moveTo；边界钳制；速度随 HP 折减。
- 占位：圆形半径 18；CrowdProbe 叠加地形与占据单元；失效单位立即让位；空中单元不与地面占位。
- 弹药：consumeAmmo() 扣 1 并 shotsFired++；canFire() 检查弹药/开火间隔；noteFired(step, interval) 记录下一次可开火步；refillAmmo() 补满并清计时；固定火箭炮不吃补给。
- 目标/覆盖：targetId（当前锁定）与 overrideTarget（玩家指定，独立字段）；Hold/SetTarget 等由 StepRunner 应用。
- 移动：A* 只提供 waypoints；地面路径贴地/平滑在界面 onGroundOrder 与表现层完成，推演层只走 waypoints（避免领域层依赖 Qt 图形）。

### 4.3 domain/battlefield

- 2000×2000；障碍矩形/水域；矿场 MineField（center,radius）；基地 BaseArea（center,radius,owner）；密林 ForestZone（center,radius）；半场 isInOwnHalf（x<1000 / x>=1000）；基地 inOwnBase；矿场 inMineField；密林 inDenseForest；jammedAt/fortificationBonus 预留接口。
- 地图内容由表现层注册（registerMapMines/Bases/Forests）——领域层不知道地图长什么样；脚本/测试可自建小战场。
- 判断函数以几何为基础；无状态修改（除注册）。

### 4.4 domain/targeting

- 过滤顺序（TargetSelector）：存活、非本方、已上场、弹药>0、领域 canEngage、射程、直射视线（blockedSegment）、可见（由调用方传入 candidates/spotted）；固定火箭炮 manualTarget 不自动。
- nearest：平方距离最小；距离相同按 id 字典序；用于单测/回退。
- smart：与 nearest 同过滤；得分 = 距离 + 类型价值修正 + 残血/后勤/高造价修正（负值优先）：atgm→装甲/防空 −240、软/后勤 +120；tank→armor −110、infantry/atgm −70、tank −40；artillery/missile→软/后勤 −110；infantry→aircraft −300、后勤 −150；antiair→aircraft −320；非战斗 −120；HP≤30% −130；造价×0.12；取最小分。
- 调用方（phaseTarget）：先算 forestDetected（仅雷达/无人机 sight）、spotted（当前视野；密林须已探测）、手动覆盖校验；再对候选做 aircraft 过滤（仅 infantry/antiair 可打空）；最后 smart。

### 4.5 domain/combat

- 公式：base=attack；strength=attack+Σ攻方修正/defense+Σ守方修正；raw=base×exp((攻−守)/25)×randomFactor；随机因子 [0.75,1.25]；round/clamp [0,守方当前HP]。
- 修正链：TypeCounter（克制）、Fortification（+5 防御，预留）、Flank（目标周围 100 内友军≥2 时 (n−1)×2）、Attrition（按攻方失血百分比扣减）、Jam（干扰，预留）；compute 输出明细（base/攻守强度/随机因子/各修正项）；resolve 扣血/返 Damage。
- 延迟命中：StepRunner phaseResolve 对 delayedImpact 的型号（Indirect、atgm、antiair）不立即扣血：consumeAmmo、noteFired、记 PendingStrike{attackerId,attackerSpec,targetId,targetPos,impactStep,randomFactor}；applyPendingStrikes 于落地步重算（目标仍存活且在范围内；以 attackerSpec 与 ctx 计算），伤害扣减、日志、事件；目标已失效则空爆。
- 固定火箭炮：manualTarget=true，仅玩家 SetTarget 指定；4 发；无补给；延迟命中；范围 1000；速度 0；基地圈部署。
- 攻击机/战斗轰炸机：数据保留，不部署；相关对空规则仍服务 UAV/防空。

## 5 推演层详细设计

### 5.1 sim/steprunner

- 构造：Battlefield + LoadResult + Log；失败/空脚本直接 finished；buildUnits 创建 Unit 并写入 AI 订单；m_rng 种子默认随机，可 setSeed。
- 步序（step）：applyCommands → phaseSpawn → runAi → phaseMove → applyPendingStrikes → resupplyPass → accrueIncome → phaseTarget → phaseResolve → phaseCleanup → phaseMinerWaves（详见 HD-SRS-001 §2.5）。
- 模式：m_aiEnabled/m_aiSide[2]；setManualSide 令该方 AI 关闭、holdManualUnits 驻停（采矿/补给仍由 runAi 分支处理）；setAiEnabled(false) 双方手操；调试默认双方 AI；玩家手操单位仍自动开火，固定火箭炮仅手动。
- 指令：submit 校验并 pending；applyCommands 应用（SetHeading/Hold/SetTarget/ClearOverride/MoveTo）；MoveTo 经 NavGrid 寻路（空中直接 setMoveTo）；SetTarget 对补给车允许我方目标，对战斗单位仅敌方；无效回执原因。
- 目标/开火：phaseTarget（覆盖/手动/自动）；phaseResolve：按射速与弹药、fight()、修正、延迟或即时；shotsFired 驱动表现。
- 补给（resupplyPass）：先基地补弹（固定火箭炮除外；补给车在基地补满库存）；再逐补给车：仅当其 overrideTarget 为有效我方战斗单位、目标需弹、目标在绿圈 120 内、冷却已过、库存>0：补满目标、库存−1、清目标、冷却=step+40；日志。手操补给车由 runAi 手动分支靠近目标；AI 补给车由 runAi 设 overrideTarget 为最缺弹友军。
- 经济（accrueIncome/incomePerSecond/requestReinforcement）：每矿场独占车数×8/秒；争占 0；每步按 1/4 秒累计；现金 double、快照取整；开战现金=剩余预算；增援按半场/障碍/现金/结束/固定火箭炮基地圈校验；AI 采买在 aiSpendCash；经济开关统一入口。
- 采矿队（phaseMinerWaves/registerMinerSlots/assignMinerLane）：开局/开战追加 3 支/方，路 NE/SW/中心；死亡登记 lane→respawnAt=step+40；到期在基地生成并绑定同一路；每路最多 1；不耗经济；状态重置。runAi 采矿分支：选安全矿场、威胁规避、换场/等待。
- 人机（runAi/aiSpendCash）：仅单人对手（setAiRush）；固定 9 战斗单位（2 坦克+2 装甲+2 步兵+1 雷达+1 无人机+1 火箭炮车）；setupAi 给红偶/蓝奇 18 个交错扇位（半径 190~370，雷达/无人机 290~370）；无目标先到扇位，超过 220 回扇位，不推基地；雷达/无人机到扇位停住观测。调试模式不走 setAiRush，仍为原 8 单位 autoDeploy（1520）、原三路分兵/守矿分支、原速；aiSpendCash 单人 18/60 步、调试 11/120 步。
- 延迟命中：impactDelaySteps（世界距=domain×0.3；弹种速度/最小最大飞行时间；ceil(flight×4) 步，≥1；火炮 260/1.1–2.1，火箭 150/2.6–5.0，导弹 300/1.3–2.4，反坦克/防空 300/0.55–1.2）；PendingStrike 于落地步用当时目标与记录的攻击者型号结算；攻击者已亡仍结算（弹药已发射）。
- 胜负（phaseCleanup/scoreOf）：全灭；超时积分 = 存活造价 + 300×占矿 + 0.2×现金；同时归零/相等判平；结果写入快照；日志。
- 快照：snapshot() 组装 UnitSnapshot（按 id 排序）、双方计数/造价/现金/收入/矿场/积分/结果；不含失效单位；无空袭字段。
- 测试辅助：damageUnit、setStartingCash、setSupplyRadius、setMaxSteps、setMinerWavesEnabled、setEconomyEnabled、setSeed。

### 5.2 sim/scriptloader

解析 JSON 根 budget/economy/units；逐条校验 side/type/model/x/y（半场）/speed（>0）/heading/spawnStep（≥0）/ammo/endurance；型号存在；汇总造价 ≤ budget；错误带 unitIndex/message；空 units/预算非法/超限拒绝；全部通过才 ok；失败保持调用方原状态。

### 5.3 sim/crowdprobe 与 nav/navgrid

- CrowdProbe：TerrainProbe 实现；地形阻挡 + 圆形占位（半径 18）；同一单元自身跳过；失效单元不阻挡；只读。
- NavGrid：50×50 格、40 单位/格；可通行位由 Battlefield 障碍/水域构建；障碍膨胀（安全边距 10）；8 邻域但禁止斜穿墙角；A*（f=g+h，priority_queue，欧氏/曼哈顿启发）；路径回溯、视线平滑（blockedSegment）；不可达返回 false；MoveTo 回退局部避让；空中跳过 A*。

### 5.4 战术 AI

见 HD-SRS-001 §2.5.9；实现要点：AiOrder{role,routeMine,scout,scoutDone,nextDecision,retreating,playerControlled,hasLaneMid,laneMid}；runAi 每步遍历；决策间隔约 12–40 步；补给/矿工特判；撤退触发 HP≤30%；远程拉开阈值 0.55×range，反向 0.5×range；雷达/UAV 中线观测位；aiSpendCash 阈值 200、上限 11、按敌我构成（kBuyThreshold/kMaxUnitsPerSide）；买兵在基地附近 spawn；不超现金。
- 玩家单位（playerControlled/manual side）不被 AI 移动；开火仍自动。

### 5.5 sim/stepworker 与线程

StepWorker 持 unique_ptr<StepRunner>；start(intervalMs) 在工作线程建 QTimer；onTick 推进并 publish 快照/回执；pause/stepOnce/reset/submitCommand；跨线程信号（snapshotReady/receiptsReady/finished）；3 项测试。主窗口当前直接用 QTimer 驱动 StepRunner，不经过 StepWorker（已知缺口）。

## 6 基础层详细设计

### 6.1 core/log

LogLevel（Debug/Info/Warn/Error）；Log::debug/info/warn/error(module,msg)；QMutex 保护；可挂输出/文件；UI 战报另用 m_eventLog（不依赖内核日志）；日志用于排查与裁决记录。

### 6.2 infra/recordstore

- 打开/关闭 SQLite（QSqlDatabase 连接名）；createTables：run(id INTEGER PK AUTOINCREMENT, started_at TEXT, result TEXT, steps INT, red_units INT, blue_units INT)、snapshot(run_id, step_no, payload TEXT, PK(run_id,step_no))、unit_state(run_id, step_no, unit_id TEXT, x REAL, y REAL, hp INT, ammo INT, PK(...))、索引 idx_unit_state_unit。
- beginRun/appendSnapshot/finishRun/listRuns/loadSnapshots；snapshot.payload 存 Snapshot JSON（protocol::snapshotToJson），unit_state 同步写；失败置 error 并提示，不阻断推演；测试用临时/内存库 7 项。

### 6.3 net/protocol（v2）

- 帧：4B 大端长度（0 或 >8 MB 判损坏）+ 4B CRC32（覆盖 JSON 正文）+ JSON；正文含 version/type/payload；kVersion=2。
- 消息：Hello（side/version）、Welcome（accepted/reason）、Snapshot、Command、Ack、Script（script/checksum）、Deploy（units[]）、Bye。
- 校验：takeFrame 长度/CRC/JSON/版本/类型；jsonToSnapshot 必填字段/枚举/数值；jsonToCommand 类型/字段/坐标；jsonToReceipt；坏帧丢弃并输出 error；checksumOf=CRC32。
- 编码：snapshotToJson（含经济/积分字段，v1.0 无空袭）、commandToJson（pointX/Y）、receiptToJson、Deploy 复用 QJsonArray。

### 6.4 net/server 与 net/client

- server：listen(port)/close/clientCount/serverPort；onNewConnection 维护 socket→buffer；Hello 校验版本→记录阵营→Welcome→补发 Script；Command 校验阵营（越权回 Ack 拒绝）→commandReceived；Script 校验 checksum→广播并 scriptReceived；Deploy→deployReceived；Snapshot/Ack 广播；断线清理；protocolError。
- client：connectTo(host,port,side)/disconnectFromHost；Hello；接收 Welcome→accepted/rejected；snapshot→snapshotReceived；Ack→receiptReceived；Script→scriptReceived；坏帧→protocolError；sendCommand/sendDeploy/sendScript 需握手；错误→errorOccurred。
- 测试：TestProtocol 11 项（握手、快照、指令、越权、CRC 篡改、缺字段、Script 两客户端同步等）；e2e 双实例。

### 6.5 net/discovery 与大厅

局域网房间发现（UDP 探测/广播）；NetLobby 展示房间、开房/加入/等待/退出；与 host/join 流程衔接；Esc/返回封面/退出联机路径。

## 7 表现层详细设计

### 7.1 窗口与模式

- Cover（三入口）→ 单人：SideSelect（红/蓝）→ MainWindow 部署；联机：NetLobby/自动主机/加入 → 各自部署 → 开战；调试：直接 MainWindow 自动对局。UiMode（Single/Net/Debug）由 applyUiMode 统一切换按钮可见性/文案/提示。
- MainWindow 负责：部署（m_deps、预算、菜单、网格、预部署幽灵、清空/导出/校验）、选择/框选、指令（右键地面/待命/改向/指定目标/取消覆盖/补给指定）、联机（server/client 信号、Deploy、断开、回退封面）、记录/回放、结算面板、HUD/按钮状态、提示条、战报、上限/经济开关。
- 单人：chooseSingleSide → predeployOpponent（bigmap 非己方 9 单元，只读）→ 手动部署己方（≥1）→ startDeployRun：手动或回退脚本 + 3 采矿队；玩家方 setManualSide；AI 对手自动。联机：双方手动；Deploy 合并；setAiEnabled(false)；调试：双方 autoDeploy（8+3=11）；双方 AI。
- 结算：refresh 发现 finished 后 showResultPanel；停标签层；重开隐藏；步数/上限可调。

### 7.2 渲染管线与场景

- BattleScene（QOpenGLWidget）：地形网格/植被/建筑/水面/远山/崖壁；程序化载具（车体+炮塔）；步兵/工兵/采矿（顶点动画/小组）；飞机/无人机 OBJ；阴影 2048²；HDR RGBA16F；ACES/bloom/FXAA/暗角/颗粒；2D 叠加层（光带、选中、弹道、路径、血条、小地图圈、部署网格、基地/矿场/密林）。
- 迷雾：m_vis/m_seen 两层，按己方视野生成可见性纹理；关闭迷雾不写记忆；clearFogMemory 切方/开战；unitVisible 规则：!fog 或己方可见；敌方在密林仅 forestDetected 显示；否则任一己方当前视野；标签/小地图/渲染一致。
- 密林：树冠半透明/模型显隐由 forestReveal（敌方林中单位被雷达/UAV 发现且可见时）触发；敌方林中未探测单位不渲染。
- 选中/光带：射程黄圈（固定火箭炮不画）、视野蓝圈、补给绿圈（仅补给车；不画蓝/黄）；选中环（飞行高度）；路径金色贴地（起点跟随/Chaikin/无箭头）；无人机直线；无空袭红线。
- 场景输入：鼠标左键选中/框选、右键移动（onGroundOrder）、右键部署删除、拖拽平移、滚轮/方向键/QE；部署左键放置；目标模式点选；补给指定同目标模式（点我方）。无选点模式（空袭已删）。

### 7.3 UI 控件与布局

- 自绘 IconButton/StatChip/UnitCard/MiniMap；顶栏 + 第二行 QHBoxLayout；右列 QVBoxLayout；底部 QTextEdit 战报；战场 QOpenGLWidget。
- 部署菜单 QMenu（11 大类）；悬停状态/提示条；部署幽灵（UnitCard/场景预览）；预算/余款；增援按现金置灰。
- 小地图：地形沙盘、基地、矿场、单位、迷雾、镜头框、选中圈（黄/蓝/绿）；点击跳转；图例；经济/积分。
- 结算面板 QFrame 挂 MainWindow；日志/伤害数字/事件；按钮状态 refreshDeployButtons/refresh。
- 颜色/字体：指挥所深色；Rajdhani/ZCOOL；素材许可见设计 §12.3。

### 7.4 命令行与测试钩子

入口 main.cpp 支持：--shot/--hud/--menushot/--covershot/--camera/--seq、--deploydemo/--deployauto/--deploystart/--selectfirst/--movetest/--steps/--god/--report/--noeconomy/--replay、--host/--join/--netlobby/--nethost/--netjoin/--netautotest、--debug/--sideselect/--chooseside、--deployfogtest、--flowtest/--clicktest/--pausetest/--reinforcedebug、--play/--combatdemo、--skipcover；用于截图、回归、联机 e2e 与演示。参数细节见 HD-UM-001。

## 8 出错处理

- 脚本/部署/指令/补给/联机/记录/渲染错误分级处理：拒绝并提示或降级继续；不崩溃、不静默吞错。
- 回执 rejected 原因可读；战报红字；日志记录 module/step。
- 联机坏帧/缺字段/CRC 不符/版本不符：丢弃并 protocolError；越权：Ack 拒绝。
- 记录失败：提示，不中断；DB 连接失败错误字符串。
- 防御：空脚本/空想定/未知型号/非法坐标/负数/边界钳制；除零/空指针在关键路径检查。
- 已知边界：极窄拥堵/路径不可达回退局部避让；资源缺失回退路径；未测极端输入 fuzz。

## 9 测试用例设计（摘要）

- 单元：每个套件按等价类/边界值/分支覆盖设计；坐标/射程等于边界、弹药 0、HP≤0、半场边界、造价刚好等于预算、A* 直线/绕墙/封死、协议 CRC 篡改/缺字段、记录回放、补给冷却/库存、经济争占/关闭/增援、防空锁定、延迟命中（命中前不掉血）。
- 集成/系统/验收见 HD-STR-001；测试总数 18 套件 183 项。

## 10 已知限制与修订记录

- 已知限制：主窗口主线程 QTimer（StepWorker 未接入）；无手写链表/树/排序；Script UI 自动同步未接入；无 UI 自动化/低端性能基准/音效/骨骼动画；EW/FAC 预留；攻击机/轰炸机仅数据；空袭删除。
- 后续只做 bug 修复；接口变更须同步 Snapshot/Command/协议/记录/文档。

| 版本 | 日期 | 修改人 | 说明 |
|---|---|---|---|
| v1.0 | 2026-12-14 | 邝代盛 | 收尾重写：按源码更新数据结构（50×50、33 型号、步频 4/秒）、公共结构、领域/推演/基础/表现层细节、补给/经济/密林/AI/延迟命中/协议 v2；删除空袭；旧版归档 |
| v0.2 | 2026-12-14 | 邝代盛 | 追加经济、AI、协议 v2 等章节（部分旧常量，已归档） |
| v0.2 | 2026-12-10 | 邝代盛 | 视觉/表现层补充 |
| v0.1 | 2026-11-28 | 邝代盛 | 初稿 |
