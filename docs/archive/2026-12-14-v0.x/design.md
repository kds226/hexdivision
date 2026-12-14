# 概要设计说明书

| 项 | 内容 |
|---|---|
| 文档编号 | HD-HLD-001 |
| 版本 | v0.2 |
| 状态 | 草稿 |
| 依据 | 《软件需求规格说明书》HD-SRS-001 v0.3（2026-12-14 同步） |
| 编写日期 | 2026-12-14 |

## 1 引言

### 1.1 编写目的

本文把需求转化为可编码的模块结构：划分模块、明确每个模块的职责与接口、给出类结构与关键算法，
作为详细设计与编码的依据。

### 1.2 范围

覆盖《软件需求规格说明书》v0.2 中优先级为 M 的全部功能需求，以及 S 级中视野、记录、网络三项的接口预留。
不含具体算法的逐行实现（见详细设计）。

### 1.3 引用

- 《软件需求规格说明书》HD-SRS-001 v0.2 —— 需求编号在本文中直接引用，不再复述内容。
- 《工程规范》CONTRIBUTING.md —— 模块划分、命名、耦合内聚的判定标准。

## 2 设计目标与约束

| 项 | 要求 | 来源 |
|---|---|---|
| 语言标准 | C++17 | CON-TECH-03 |
| 界面框架 | Qt 5.14 Widgets | CON-TECH-02 |
| 对象组织 | `Troops` → `Army`/`Airforce` → 武器类型 → 型号 四层继承，`fight()` 为虚函数 | CON-TECH-04 |
| 模块形态 | 一个模块 = 一个 `.h` + 一个同名 `.cpp` | 工程规范 §4.2 |
| 耦合与内聚 | 数据耦合为主，功能内聚或顺序内聚 | 工程规范 §4.3 |
| 编译告警 | 零新增告警 | NFR-MAINT-04 |
| 并发 | 推演与界面分线程，以不可变快照通信 | FR-CONC-01 ~ 04 |

## 3 系统结构

### 3.1 分层结构

![图 3-1　系统分层结构](../assets/images/fig-architecture.png)

图 3-1　系统分层结构

四层单向依赖：表现层只依赖推演层，推演层依赖领域层与基础层，领域层不反向依赖任何上层。
**领域层不包含任何 Qt Widgets 代码**，可脱离界面单独测试。

基础层内部再分三组：`core/` 放不依赖外部系统的横切能力（日志等），
`infra/` 放对外部系统（数据库）的隔离，`net/` 放联机通信。
`net/` 拆成协议、服务端、客户端三个模块，因为联机是必须实现项：
主机托管推演并广播快照，客户端只渲染与上传指令（FR-NET-01 ~ 05）。

### 3.2 模块清单

| # | 模块 | 层 | 职责 | 对应需求域 |
|---|---|---|---|---|
| 1 | `domain/weapon` | 领域 | 武器类型与型号的定义、33 个型号（10 类作战装备 × 3 + 采矿车 1 个）的注册与查表 | UNIT |
| 2 | `domain/unit` | 领域 | 单个作战单元的状态与行为 | UNIT、MOVE、COMBAT |
| 3 | `domain/geometry` | 领域 | 纯几何运算：距离、射程判定、线段与矩形求交 | MAP、COMBAT |
| 4 | `domain/battlefield` | 领域 | 矩形战场、坐标换算、障碍物、半场判定、矿场范围判定 | MAP、ECON |
| 5 | `domain/targeting` | 领域 | 为单元选择射程内最近的可见敌方目标 | COMBAT |
| 6 | `domain/combat` | 领域 | 伤害裁决与修正项链 | COMBAT |
| 7 | `sim/steprunner` | 推演 | 按固定步长推进、暂停/单步/重置、产出行状态报告、矿场结算与增援投送、AI 矿场争夺与采买 | STEP、CONC、ECON |
| 8 | `sim/scriptloader` | 推演 | 解析脚本、校验半场与造价 | SCRIPT |
| 9 | `core/log` | 基础 | 分级日志输出，供裁决与推进留可追溯记录 | MAINT |
| 10 | `infra/recordstore` | 基础 | 推演记录写入 SQLite 与按局查询 | DATA |
| 11 | `net/protocol` | 基础 | 消息类型定义与快照/指令的序列化 | NET |
| 12 | `net/server` | 基础 | 主机侧：监听、客户端管理、快照广播 | NET |
| 13 | `net/client` | 基础 | 客户端：连接、指令上传、快照接收 | NET |
| 14 | `ui/mainwindow` | 表现 | 主窗口：推演控制、部署、指令与日志 | UI |
| 15 | `view/scene` | 表现 | 2.5D 等距场景：地形、植被、单位渲染与相机 | UI、MAP |
| 16 | `ui/widgets` | 表现 | 自绘控件：图标按钮、状态块、单位卡、小地图 | UI |
| 17 | `nav/navgrid` | 推演 | 全局寻路：障碍膨胀、A* 搜索、视线平滑 | MOVE |
| 18 | `sim/stepworker` | 推演 | 推演线程门面：后台推进与快照投递 | CONC |
| 19 | `view/terrain` | 表现 | 地形高度场、地表颜色、植被/建筑/山体布景、障碍矩形 | MAP、UI |

表现层工程为 `src/hdapp3d`，另有 `app/main.cpp`（入口）与 `core/assets`（资源路径解析）两个辅助文件，不单列为模块。视图为等距正交 2.5D，默认方位 90°、俯角 38°（地图东向右、南向下，Q/E 可旋转），支持平移与缩放；单位与地形同为低多边形模型。地形数据在 `view/terrain`，渲染、相机、迷雾与特效在 `view/scene`。

**与课程第 2 章第 13 页的五模块划分对应**：课件把作战推演系统分为战场环境、兵力管理、作战决策、
武器系统、战场记录五块。本项目的 20 个模块是这五块在实现层的细分，对应关系如下，便于评审时对账。

| 课程的五大模块 | 本项目对应的模块 |
|---|---|
| 战场环境模块 | `domain/geometry`、`domain/battlefield`、`view/terrain`、`view/scene` |
| 兵力管理模块 | `domain/weapon`、`domain/unit`、`sim/scriptloader` |
| 作战决策模块 | `domain/targeting`、`domain/combat`、`sim/steprunner`、`sim/crowdprobe`、`nav/navgrid`（经济结算与增援投送也落在 `sim/steprunner`，见需求 ECON） |
| 武器系统模块 | `domain/weapon` 的型号层、`domain/combat` 的修正项链 |
| 战场记录模块 | `infra/recordstore`、`core/log`、`ui/widgets` 的报告区 |

### 3.3 模块依赖

| 模块 | 依赖 | 依赖方式 |
|---|---|---|
| `ui/mainwindow` | `view/scene`、`ui/widgets`、`sim/steprunner`、`net/server`、`net/client` | 组装与信号槽 |
| `view/scene` | `domain/battlefield`、`domain/unit` | 只读 |
| `ui/widgets` | `sim/steprunner`、`domain/unit` | 只读快照 |
| `sim/steprunner` | `domain/*`、`domain/combat`、`domain/targeting`、`nav/navgrid`、`net/protocol` | 调用；快照交协议层序列化 |
| `sim/scriptloader` | `domain/weapon`、`domain/battlefield` | 构造对象 |
| `sim/crowdprobe` | `domain/battlefield`、`domain/unit` | 只读；实现 `TerrainProbe` |
| `domain/combat` | `domain/unit`、`domain/weapon` | 只读 |
| `domain/unit` | `domain/weapon` | 只读型号数据 |
| `domain/targeting` | `domain/unit`、`domain/battlefield` | 只读 |
| `nav/navgrid` | `domain/battlefield` | 只读 |
| 各层 | `core/log` | 单向调用 |
| `domain/geometry` | **无**（仅标准库数学） | — |
| `domain/battlefield`、`domain/targeting` | `domain/geometry` | 只读调用 |
| `domain/weapon` | 无（仅 Qt Core） | — |

无循环依赖。领域层四模块之间只有单向只读依赖。

### 3.4 测试组织

单元测试与被测代码分目录存放，与源码同仓库：

| 目录 | 内容 |
|---|---|
| `tests/` | 单元测试工程，用 Qt Test（`QT += testlib`），按被测模块命名 `tst_<模块>.cpp` |
| `tests/main.cpp` | 测试入口，聚合各测试类 |

可测性由分层保证：领域层不依赖 Qt Widgets，六个领域模块都能脱离界面直接构造与断言。
基础层中 `core/log` 与 `infra/*` 允许在测试中被替换或跳过（数据库用临时文件、网络用回环）。

## 4 模块设计

模块职责见 §3.2，对外接口见 §6.1，内聚与耦合等级见 §4.1；下表补输入、输出与实现约定。

| 模块 | 输入 | 输出 | 实现约定 |
|---|---|---|---|
| `domain/weapon` | 无（编译期常量） | 按类型与型号返回 `ModelSpec` | 型号表只存一份，单元持指针，不复制不修改 |
| `domain/unit` | 型号参数、每步位移量、伤害值 | 当前状态、当前速度 | 模板方法定推进骨架；`Unit` 持有 `const Troops*`，攻击经 `Troops::fight()` 动态派发 |
| `domain/geometry` | 坐标、尺寸 | 距离平方、布尔判定 | 无状态纯函数，不引用任何业务头文件，全程不开方 |
| `domain/battlefield` | 战场尺寸、障碍物、查询点或线段 | 半场判定、阻挡判定、像素换算 | 只做战场语义，几何计算委托 `geometry` |
| `domain/targeting` | 己方单元、全体单元、视野回调 | 目标指针或空 | 平方距离比较；距离相等取 ID 字典序小者 |
| `domain/combat` | 攻守双方、修正项链、交战上下文 | 伤害值、修正明细 | 修正项经接口注入；累加顺序固定 |
| `sim/steprunner` | 初始单元、战场、想定参数、控制命令 | 状态快照、胜负结果 | 五段固定序列；全局单一节拍 |
| `sim/scriptloader` | 脚本文件路径 | 单元集合，或错误列表 | 先逐条校验单元，再汇总校验造价 |
| `sim/crowdprobe` | 战场、本步在场单元、当前单元 | 该点的阻挡判定 | 叠加地形与圆形占位，作为 `TerrainProbe` 注入 `Unit::update()`；不持状态，不写单元 |
| `core/log` | 级别、模块名、消息 | 格式化的日志行 | 只被调用，不反向依赖业务模块 |
| `infra/recordstore` | 局标识、每步快照 | 历史列表、快照序列 | 表结构变更只影响本模块 |
| `net/protocol` | 快照、指令等业务对象 | 可传输字节流，或反解析出的对象 | 报文带协议版本 |
| `net/server` | 本步快照、客户端连接与指令 | 广播字节流、交 `StepRunner` 的指令队列 | 只经协议层交换数据；越权指令丢弃并记 `WARN` |
| `net/client` | 主机地址、本地操作 | 上传的指令、交界面的快照 | 不本地计算推演 |
| `ui/mainwindow` | 用户操作、推演快照 | 界面变化 | 只经信号槽与推演层交互 |
| `view/scene` | 快照、选中状态、视图参数 | 绘制结果、选中单元信号 | 只读快照，不改推演状态 |
| `ui/widgets` | 快照、选中单元、控制命令 | 界面更新、控制信号 | 三块面板共用同一份快照引用 |

### 4.1 耦合与内聚汇总

按课程第 2 章第 14–30 页的七级耦合与七级内聚判定，等级名称沿用课件用语。

#### 4.1.1 逐模块定级

| 模块 | 内聚等级 | 耦合等级 |
|---|---|---|
| `domain/geometry` | 功能 | **无耦合** |
| `domain/weapon` | 功能 | 数据 |
| `domain/unit` | 功能 | 数据 |
| `domain/battlefield` | 功能 | 数据 |
| `domain/targeting` | 功能 | 数据 |
| `domain/combat` | 功能 | 数据 |
| `sim/steprunner` | 过程 | 数据 |
| `sim/scriptloader` | 功能 | 外部 |
| `core/log` | 功能 | 无耦合 |
| `infra/recordstore` | 功能 | 外部 |
| `net/protocol` | 功能 | 数据 |
| `net/server` | 功能 | 外部 |
| `net/client` | 功能 | 外部 |
| `ui/mainwindow` | 功能 | 数据 |
| `view/scene` | 功能 | 数据 |
| `ui/widgets` | 功能 | 数据 |

#### 4.1.2 被排除的四种耦合

| 耦合 | 课件的判定 | 本项目的做法 |
|---|---|---|
| 标记耦合 | 传整个结构体而只用其中几个字段，改进办法是只传必要参数 | 跨模块只传所需字段。`Snapshot` 是刻意为跨层传输设计的数据传输对象，整体传递属其设计用途，不算标记耦合 |
| 控制耦合 | 传入标志位让被调模块走不同分支 | 不用标志位控制分支。索敌的视野判定改为传入回调，而非传 `bool useVision` |
| 公共耦合 | 多个模块共享全局变量 | **无全局可变变量**。随机数发生器由 `StepRunner` 持有并逐局播种，不使用全局实例 |
| 内容耦合 | 直接访问或修改他模块内部变量 | 所有数据成员私有，跨模块只经接口；无 `extern` 变量、无友元跨模块授权 |

#### 4.1.3 三处外部耦合的处理

课件指出外部耦合「不能完全避免」，因为多模块会依赖相同的文件格式、通信协议或数据库结构。
本项目的三处外部依赖都集中在基础层，且各自封装在单一模块内：

| 外部依赖 | 封装模块 | 更换时代价 |
|---|---|---|
| 脚本 JSON 格式 | `sim/scriptloader` | 只改本模块的解析与校验 |
| SQLite 表结构 | `infra/recordstore` | 只改本模块的 DDL 与映射 |
| 联机报文格式 | `net/protocol` | 只改本模块的编解码 |

#### 4.1.4 被排除的两种弱内聚

课程第 2 章用本项目的代码举了两处反面例子，本项目针对性规避：

| 弱内聚 | 课件的例子 | 本项目的规避做法 |
|---|---|---|
| 时间内聚 | 把初始化作战地图、加载部队数据库、初始化通信模块放进同一模块，只因为它们都在启动时执行 | **不设「系统初始化模块」**。各模块自管初始化：战场尺寸由 `Battlefield` 构造时给定，型号表是编译期常量，联机端口由 `net/server` 在启动时打开。没有一个模块是因为"同时执行"而聚合的 |
| 偶然内聚 | 把打印系统时间、初始化地图、统计作战单元数量塞进同一个模块 | **不设 `utils` / `common` / `misc` 这类大杂烩模块**。当前 20 个模块之外没有工具模块；将来若出现确实被多处复用的纯函数，放入 `domain/geometry` 或 `core/log`，两者都有明确的功能边界 |

这两条是本项目在模块划分上刻意保持克制的证据：宁可不建模块，也不建一个说不清职责的模块。

#### 4.1.5 关于两处非功能内聚

- `sim/steprunner` 为**过程内聚**：每步必须按「投放 → 推进 → 索敌 → 裁决 → 清理」的顺序执行，
  顺序改变会改变结果，这正是过程内聚的定义。不硬标为功能内聚。
- `ui/widgets` 三块面板合并为一个模块，属**功能内聚**的边界情况：三者都只是快照的只读投影，
  合并可共用同一份快照引用。若任一块增长到需要独立状态，应拆为三个模块。

## 5 面向对象设计

### 5.1 类结构

类图见《软件需求规格说明书》§7.3（图 7-4），本文不重复绘制。设计阶段相对需求模型的变化：

| 变化 | 说明 |
|---|---|
| 新增 `StepRunner` | 承载步进循环与状态机，需求模型中的「推演步进」落为具体类 |
| 明确 `fight()` 为虚函数 | 按课程第 3 章 p26 的示例，作战单元以 `fight()` 统一对外：`Army` 直射判视线、曲射不判，`Airforce` 越障不判视线，差异由派生类覆盖。`StepRunner` 只调用 `weapon()->fight(req)`，不出现型号分支 |
| 新增 `ScriptLoader`、`RecordStore`、`NetTransfer` | 三个外部耦合模块的封装类 |
| `WeaponRegistry` 提供工厂方法 | `WeaponRegistry::create()` 负责实例化，避免上层 `switch` 型号 |
| `DamageModifier` 改为纯接口 | 修正项通过 `ModifierChain::add()` 注入 |

### 5.2 关键设计决策

| 决策 | 理由 | 对应要求 |
|---|---|---|
| **四层继承**：`Troops`（抽象）→ `Army`/`Airforce`（军种）→ 10 个武器类型 → 具体型号 | 顶层统一 `fight()` 入口，军种层承担攻击规则差异，类型层承担攻击方式差异，型号层只给参数；满足「类型 × 型号」两级分类，新增型号只加类，不改既有代码 | CON-TECH-04、FR-UNIT-03 |
| **`fight()` 为纯虚函数** | 按课程第 3 章 p26 的示例，作战单元以 `fight()` 统一对外：`Army` 覆盖为直射判视线、曲射不判；`Airforce` 覆盖为越障不判视线。调用点只有 `weapon()->fight(req)` 一处，无型号分支 | 面向对象评分项 |
| **析构函数为虚** | 单元通过基类指针统一管理，非虚析构会导致派生类资源泄漏 | 面向对象评分项 |
| **型号表集中为常量表** | 型号参数是数据不是逻辑，集中一处便于对账与调参 | FR-UNIT-02 |
| **修正项做成接口 + 链** | 新增修正项不改既有代码 | NFR-MAINT-01、FR-COMBAT-05 |
| **快照不可变** | 跨线程传递无需加锁，界面与推演解耦 | FR-CONC-01 ~ 02 |
| **索敌用平方距离** | 避免每步对每个候选目标开方 | NFR-PERF-01 |
| **武器参数展平进型号表** | 每个型号只配一种武器，且武器无独立生命周期；单设武器类会多一层解引用而无收益 | FR-UNIT-02 |
| **型号差异用虚函数而非标志位** | 33 个型号写成 `switch` 需要 33 个分支，用虚函数则新增型号不改裁决逻辑 | 面向对象评分项 |

### 5.3 设计模式使用

| 模式 | 用在 | 作用 |
|---|---|---|
| 模板方法 | `Unit::update()` 固定「算速度 → 移位 → 判定阻挡」骨架 | 各型号只覆盖差异部分 |
| 策略 | `DamageModifier` 接口 | 修正项可插拔 |
| 工厂方法 | `Model::newUnit()` | 上层不感知具体型号类 |
| 观察者 | Qt 信号槽：`StepRunner` → 界面 | 推演与界面解耦 |

## 6 接口设计

### 6.1 接口清单

| 模块 | 头文件 | 对外符号 |
|---|---|---|
| weapon | `domain/weapon.h` | `ModelSpec`、`AttackRequest`、`AttackOutcome`、`Troops`、`Army`、`Airforce`、`WeaponRegistry` |
| unit | `domain/unit.h` | `Unit`、`UnitState` |
| geometry | `domain/geometry.h` | `Vec2`、`Rect`、纯几何函数 |
| battlefield | `domain/battlefield.h` | `Battlefield`、`Obstacle` |
| targeting | `domain/targeting.h` | `TargetSelector` |
| combat | `domain/combat.h` | `Damage`、`DamageModifier`、`ModifierChain`、`CombatResolver` |
| steprunner | `sim/steprunner.h` | `StepRunner`、`Snapshot` |
| scriptloader | `sim/scriptloader.h` | `ScriptLoader`、`LoadResult` |
| log | `core/log.h` | `Log`、`LogLevel` |
| recordstore | `infra/recordstore.h` | `RecordStore` |
| protocol | `net/protocol.h` | `MessageType`、`encodeSnapshot`、`encodeCommand` |
| server | `net/server.h` | `GameServer` |
| client | `net/client.h` | `GameClient` |
| scene | `view/scene.h` | `GLW`、`BattleScene` |
| panels | `ui/widgets.h` | `IconButton`、`StatChip`、`UnitCard`、`MiniMap` |

### 6.2 关键接口

```cpp
// domain/unit.h：单元对外接口。update 只做推进，攻击由 StepRunner 驱动。
class Unit {
public:
    virtual ~Unit() = default;
    virtual void        update(double dt) = 0;   // 按当前速度与方向前进一步
    virtual int         maxHp() const = 0;
    virtual int         currentHp() const = 0;
    virtual double      currentSpeed() const = 0; // 随生命值下降
};
```

```cpp
// domain/combat.h：修正项链。新增修正项只需实现接口，不改裁决器。
class DamageModifier {
public:
    virtual ~DamageModifier() = default;
    virtual QString name() const = 0;
    virtual int     apply(int base, const CombatContext& ctx) const = 0;
};
```

## 7 数据设计

### 7.1 型号参数

33 个型号的完整参数见需求文档附录 A，本文不重复。

### 7.2 脚本

脚本格式见需求文档附录 B。加载流程：读文件 → 解析 JSON → 逐条校验（字段完整、型号存在、
位置在本方半场）→ 汇总造价并与上限比较 → 全部通过才构造单元；构造后由 `StepRunner` 初始化战术 AI（兵种分工、散开位置、视野搜索）。

### 7.3 数据库表

| 表 | 字段 | 说明 |
|---|---|---|
| `run` | `id`、`started_at`、`result`、`steps` | 一局一条 |
| `snapshot` | `run_id`、`step_no`、`payload` | 每步快照，`payload` 存 JSON 文本 |
| `unit_state` | `run_id`、`step_no`、`unit_id`、`x`、`y`、`hp`、`ammo` | 便于按单元查询轨迹 |

`snapshot.payload` 与 `unit_state` 冗余存一份：前者用于整体回放，后者用于按单元查询轨迹。

## 8 并发设计

| 线程 | 职责 |
|---|---|
| 主线程（Qt 事件循环） | 界面渲染、用户输入、接收快照 |
| 推演线程（`StepWorker`，已实现、待接入主窗口） | 在独立线程内定时推进 `StepRunner`，快照与回执经信号槽投递 |

- 当前实现：`hdlib/sim/stepworker` 已提供独立线程门面并由 `tst_stepworker` 覆盖；主窗口仍用主线程 `QTimer` 驱动 `StepRunner`，迁移到独立线程列在 `docs/knowledge-map.md` 的差距表中。
- 接入后主线程只读快照，**不持有任何推演对象的指针**；快照为值语义。
- 停止推演：主线程置停止标志，推演线程在步边界检查后退出，保证不会停在半路。
- 步进严格串行：`StepRunner` 内部不并发，单步与连续推进走同一条代码路径（FR-CONC-03）。
- 联机不额外开线程：Qt 的 `QTcpServer` / `QTcpSocket` 是异步非阻塞的，跑在主线程事件循环里。
  主机侧每步的快照直接交给 `net/server` 编码广播，不跨线程。
- 客户端收到的快照与本地推演产出的快照是同一种类型，因此界面渲染代码只需一套。

## 9 出错处理

| 场景 | 处理 |
|---|---|
| 脚本格式错误、字段缺失 | 报出行号与字段名，拒绝加载，保持原战场不变 |
| 位置越出本方半场 | 报出单元标识与实际坐标，拒绝加载 |
| 总造价超上限 | 报出双方造价与上限，拒绝开局 |
| 型号标识不存在 | 报出未知型号名，列出可用型号 |
| 数据库不可写 | 推演照常进行，仅记录失败并提示，不中断 |
| 网络传输失败 | 提示具体原因（超时、拒绝、端口占用），不影响本地推演 |

## 10 与需求的对应

| 需求域 | 实现模块 |
|---|---|
| MAP 战场区域 | `domain/geometry`、`domain/battlefield`、`view/scene` |
| SCRIPT 脚本与部署 | `sim/scriptloader` |
| UNIT 单元与武器 | `domain/weapon`、`domain/unit` |
| MOVE 推进 | `domain/unit`、`domain/battlefield` |
| COMBAT 交战 | `domain/targeting`、`domain/combat` |
| STEP 推演步进 | `sim/steprunner` |
| WIN 胜负 | `sim/steprunner` |
| UI 界面与人机交互 | `ui/mainwindow`、`view/scene`、`ui/widgets` |
| CONC 并发 | `sim/steprunner` 与界面线程的分工 |
| NET 网络与联机 | `net/protocol`、`net/server`、`net/client` |
| DATA 推演记录与回放 | `infra/recordstore` |
| 九大知识点覆盖 | 逐项落点、证据与差距见 `docs/knowledge-map.md` |
| 日志与可追溯 | `core/log`（对应 NFR-MAINT-03） |
| VIS / EW / FAC / AIR | 二期，接口预留：视野以回调注入 `TargetSelector`，设施以 `Battlefield` 扩展 |

## 11 二期预留：干扰条件下的指令压缩

课程第 4 章第 117 页以战术场景讲最优二叉树（哈夫曼树）：敌后渗透、敌方强电子干扰、无线电只能发
二进制脉冲、单次传输超过 300 毫秒即被三角定位，因此要对八种战术指令按使用频度做极致压缩。
这一场景与本项目的电子对抗域直接对应。

**接入方式**：二期实现电子对抗时，在干扰区内把联机报文中的指令段由定长编码改为哈夫曼编码。

| 项 | 设计 |
|---|---|
| 权值来源 | 一局中各类指令的实际使用频度，或想定给定 |
| 建树时机 | 开局时按频度表建一次，双方共用；频度表随想定下发 |
| 生效条件 | 单元位于敌方干扰区内时启用压缩编码，区外仍用常规报文 |
| 预期效果 | 高频指令（进攻、掩护）编码短，单次报文可容纳的指令数增加 |

**为何列为二期**：编码与干扰区都依赖尚未实现的电子对抗域；一期先保证联机通路可用，
二期再在通路上叠加压缩。接口上只需替换 `net/protocol` 的指令编解码，不影响其他模块。

## 12 视觉与渲染实现

### 12.1 渲染管线

战场视图是 QOpenGLWidget，OpenGL 3.3 core，正交等距相机；地形与单位共用一套着色器。
模型数据封装为 MeshData（VAO/VBO/IBO），每个实例 8 个 float：位置 xyz、偏航角、缩放、阵营染色 rgb。
drawMesh() 只负责上传实例并绘制，不绑定着色器，因此同一批 VAO 可分别用于阴影、主场景与后处理前的通道。

渲染顺序：

1. 阴影贴图：2048² 深度纹理，只画地形、植被、建筑、单位与残骸；
2. 场景 FBO：RGBA16F 颜色 + 深度，画天空、地形、水面、道具、单位、残骸、粒子和 3D 弹道；
3. 后期：亮部提取 → 两次高斯模糊 → ACES 色调映射、bloom 合成、FXAA-lite、暗角、颗粒；
4. 2D 叠层：小地图圈、部署网格、选择框、交战连线、血条等画在最终帧上。

### 12.2 程序化载具

地面载具不再使用外部 OBJ，改为代码内建模，原因是旧模型的碎面片互不相连、炮塔与车体焊死，
无法做独立转向。建模基元：

- 六面体、倒角装甲体、任意轴向圆柱；
- 车体、炮塔各自一个 VBuild 顶点/索引缓冲；
- Rig 记录炮塔转轴与炮口位置，归一化后仍以模型空间表示；
- 统一建模空间：车头 +X、Y 向上、按米建模，最长边归一化为 1，XZ 居中，底面贴 y=0；
- 车体和炮塔共享同一归一化参数，炮塔网格绕自身转轴建模，实例位置再补转轴偏移。

已实现的程序化型号：主战坦克、装甲输送车、自行火炮、火箭炮、防空车、雷达车、步兵、工兵。
飞机与无人机保持 OBJ，因为其旧模型带机翼/旋翼结构，暂不需要炮塔分件。

### 12.3 光照与阴影

- 方向光 + 天空/地面环境光；载具额外补一盏弱补光，避免背光面黑成一块；
- 阴影：2048² DEPTH_COMPONENT24，比较模式 COMPARE_REF_TO_TEXTURE，CLAMP_TO_BORDER 白边界；
- 光源相机放在太阳一侧俯视战场，正交投影按相机地面覆盖范围拟合；
- 采样使用 3×3 PCF、法线偏移 0.85、深度偏移 0.0009；
- 地图外地面裙边按地形最低点下压生成，避免镜头到边缘时露出天空或切平河谷。

### 12.4 HDR 与后期

- 场景渲染到 RGBA16F FBO，避免高光被 8 位量化截断；
- 亮部阈值约 0.95，四分之一分辨率提取后做两次 5 抽头可分离高斯模糊；
- 合成阶段：曝光 1.12、ACES 近似曲线、饱和度 0.94、对比度 1.05、轻微冷暗部与暖高光；
- FXAA-lite 按亮度梯度做方向混合；暗角按到画面中心距离衰减；颗粒按屏幕坐标哈希；
- 结果写回 QOpenGLWidget 默认 FBO（不是 0），再画 2D 叠层。

### 12.5 单位动画

炮塔：按目标方向独立计算偏航，转速上限 150°/s；开火后坐沿炮管向后回弹。
步兵：单块程序化网格，顶点着色器按单位状态做形变：

- 行走：按左右腿/手臂反相正弦摆动，幅度随速度变化；
- 瞄准：上身轻微前倾；
- 开火后坐：上身向后顿一下；
- 阵亡：绕脚底前倾倒地，2.2 秒后移除，残骸继续冒烟；
- 步兵每个单位单独一个实例绘制，以便传入各自的行走相位、瞄准、后坐与倒地进度。

### 12.6 界面

启动封面提供单人模拟入口；主窗口为深色指挥所风格：顶栏推演控制与经济开关，
左列部署/单位类型，中部战场，右侧单位卡、小地图、任务卡，底部战报。
UI 图标与面板来自 Kenney CC0 素材，统一暗绿/琥珀强调色；部署与增援使用两级菜单。

### 12.7 相机与交互

- 正交相机，目标点 + 方位角/俯角 + 缩放；默认方位 90°、俯角 38°；
- 缩放范围 10–170，滚轮连续缩放；Q/E 旋转 15°，方向键/拖拽平移；
- 命令行 --camera x,y,zoom 可固定机位，便于截图对比与复现问题。

### 12.8 战场环境

- 树木：程序化生成阔叶树两种姿态、针叶树、枯树；树干分叉、树冠由多个低面球组成，不再使用整团低模 OBJ；
- 分布：按高度与低频噪声选树种，保留原有森林区域，另在开阔地生成成簇小树林，中央交战区留空；
- 地面：程序生成的 256² 可平铺细节纹理，R 通道大块明暗、G 通道草纹、B 通道土粒；世界着色器按三平面采样，坡面不拉伸；
- 远山：边界两圈，近坡矮而密、远峰高而疏，中间留荒地，形成纵深；
- 地图外：崖壁斜坡接外围荒地，崖顶贴合地形边缘高度，颜色越远越暗，避免镜头到边缘露出平板或天空。

### 12.9 战斗表现

射击事件由推演层驱动，不靠渲染层轮询：

- Unit 累计 shotsFired，写入 UnitSnapshot，经协议进 SimUnit；
- 渲染层比较上一帧累计值，增量就是这一步真正打出的发数；
- 每个射手按弹种参数排点射/齐射：步兵连发、坦克单发、导弹齐射，弹丸按延迟依次出膛；
- 炮口焰：核心闪光 + 沿枪管拉长的一层 + 前喷烟 + 火花 + 瞬时点光；
- 弹道：曳光、炮弹弧线、导弹尾迹（成团排开的灰烟）；
- 命中/爆炸：火花、烟尘、碎块、地面焦痕，十几秒内淡出；
- 屏幕震动：按离镜头中心距离衰减，多条正弦叠加后指数收敛；
- 射速与补给：ModelSpec 给每个型号射击间隔与补给周期，弹药打空后按周期补满，避免开局几秒打空后整场哑火。
- 密林隐蔽：地形森林圆心同时注册到 Battlefield；林内单位默认不可锁定，雷达/无人机或近距离单位发现后才进入索敌候选。
- 雷达/无人机：雷达无武装、探测距离远；无人机无武装、探测距离小且不受地形阻挡；非步兵地面单位不把无人机作为目标。
- 发光光带：射程圈、视野圈、弹道和移动路径用屏幕空间三角带绘制，外层辉光 + 内层亮芯，沿路径渐变并有流动亮头；移动路径从车辆当前位置起步，Chaikin 切角成曲线并带方向箭头。

### 12.10 素材与许可

| 内容 | 来源 | 许可 |
|---|---|---|
| 地面载具、步兵几何 | 本项目代码生成 | 本项目所有 |
| 飞机、无人机、部分场景道具 | Quaternius | CC0 |
| UI 图标/面板 | Kenney | CC0 |
| 字体 | Rajdhani、ZCOOL QingKe HuangYou | OFL |
| 地形与天空 | 本项目程序化生成 | 本项目所有 |

### 12.11 已知限制

- 步兵没有骨骼动画，只有程序化顶点形变；GLB 的 Walk/Run/Shoot/Death 片段尚未接入；
- 飞机/无人机仍用 OBJ，不参与程序化分件；
- 无音效与 BGM；
- 远山、雾霾和部分单位材质仍需继续调参；
- 后期与阴影增加 GPU 开销，低端集显上的帧率尚未单独量化。

## 13 修订记录

| 版本 | 日期 | 修改人 | 说明 |
|---|---|---|---|
| v0.2 | 2026-12-14 | 胡日升 | 胜负改成「全灭 + 超时积分」，步数上限可调（默认 1200），新增结算面板 |
| v0.2 | 2026-12-14 | 胡日升 | 新增战术 AI：目标打分（克制/残血/造价）、残血脱战回基地、远程被贴脸拉距离、雷达与无人机前出到中线、克制买兵 |
| v0.2 | 2026-12-14 | 邝代盛 | 补密林隐蔽、雷达/无人机侦察与反制、发光光带、曲线路径与空中单位选中；型号数同步为 32 |
| v0.2 | 2026-12-10 | 邝代盛 | 重写视觉与渲染设计：程序化载具、阴影、HDR 后期、步兵动画与当前界面；补程序化植被、地面细节、远山、战斗特效与射速补给 |
| v0.2 | 2026-11-28 | 邝代盛 | 初稿：分层结构、模块清单、接口与数据设计 |

## 弹药补给与补给车

- 每个单位持 `ammo`，`ModelSpec::maxAmmo` 是上限；`Unit::refillAmmo()` 一次性补满并清掉旧的装填计时。
- `Battlefield` 保存 `QVector<BaseArea> m_bases`（`center` + `radius` + `owner`），`inOwnBase(side, pos)` 判定是否在自家基地圈内。
- `StepRunner::step()` 顺序：`applyCommands → phaseSpawn → runAi → phaseMove → resupplyPass → accrueIncome → phaseTarget → phaseResolve → phaseCleanup`。
  `resupplyPass()` 在开火前结算补给：基地圈内或距友方补给车 `m_supplyRadius`（默认 90）以内的战斗单位直接补满。
- AI 分工：`runAi()` 先跑采矿车、再跑补给车（找弹药比例最低的友军靠近，全员满弹则回基地圈），
  然后才是「打空了回基地」和治疗/索敌/推进。这样补给车不会跟着大部队冲到火线上。
- 表现层：`BattleScene::setBaseAreas()` 画两块贴地圆盘 + 描边，和矿场（黄色圆盘）区分开。

## 战术 AI（目标打分与行为规则）

AI 每 12 步重新评估一次（`AiOrder::nextDecision`），决策顺序固定，便于逐条解释：

| 顺序 | 判断 | 行为 |
| --- | --- | --- |
| 1 | 采矿车 | 就近选矿场；有敌方战斗单位靠近 140 以内则绕开，进矿场即停车 |
| 2 | 补给车 | 找弹药余量比例最低的友军靠过去；全员满弹就回本方基地圈待命 |
| 3 | 弹药耗尽 | 撤回本方基地圈，进圈后由 `resupplyPass()` 补满再出战 |
| 4 | 血量 ≤30% | 不在火线上硬顶：丢掉目标、行军点指向基地圈，进圈后待机 |
| 5 | 有目标 | 射程 ≥280 且被贴到 0.55 倍射程内 → 反向拉开半个射程；否则按 0.85 倍射程压进 |
| 6 | 无目标 | 按角色前压 / 去矿场 / 侦察；雷达与无人机推进到中线观测位后停住 |

目标选择由 `TargetSelector::smart()` 负责，与 `nearest()` 共用同一套过滤（同营、已亡、
待机、`canEngage(domain)`、射程、视线、密林隐蔽、视野），只把「谁更值得打」换成打分：

| 攻击方 | 目标加成（分数越小越优先） |
| --- | --- |
| 反坦克 `atgm` | 坦克/装甲/防空 −240，软目标 +120 |
| 坦克 `tank` | 装甲 −110，步兵/反坦克 −70，坦克 −40 |
| 火炮/火箭炮 | 软目标、后勤 −110 |
| 步兵 | 飞机 −300（仅能打空的型号才有意义），后勤 −150 |
| 防空 `antiair` | 飞机 −320 |
| 通用 | 非战斗单位 −120，残血（≤30%）−130，造价 ×0.12 |

退出规则：`phaseTarget()` 会跳过 `AiOrder::retreating` 为真的单位，否则脱战单位在下一步
就被重新锁敌钉回原地，永远撤不出去——这是本轮调试踩到的主要坑。

补兵（`aiSpendCash()`）按敌我构成选型号，优先级：采矿车（0 辆时）→ 补给车（≥5 个单位时）
→ 防空（对面有飞机且本方无防空）→ 防空补量 → 反坦克（对面装甲多）→ 炮兵（对面步兵多）
→ 轮转坦克/反坦克/重坦/步兵。

## 胜负判定与结算面板

`StepRunner::phaseCleanup()` 每步末尾判定：

1. 统计双方存活单位；任一方为 0 即结束（双双为 0 判平）。
2. 否则若 `m_stepNo >= m_maxSteps`，按 `scoreOf(side)` 比积分：
   `存活单位造价之和 + 300×占住矿场数 + cash×0.2`，只在一模一样时判平。
   占矿判定与收入同一条规则（场内有本方采矿车且无对方采矿车），经济关闭时不参与计分。
3. 结果写入 `Snapshot::result`，同时把 `redScore/blueScore` 一起放进快照，界面与日志用同一份数字。

界面侧：`MainWindow::refresh()` 发现 `snapshot.finished` 且尚未展示过，就 `showResultPanel()`
把一块 `QFrame` 盖到战场中央（挂在窗口上而不是 GL 控件上，避免被悬停卡盖住）；
`startDeployRun()` / 重新载入脚本时 `hideResultPanel()`。
步数上限由顶栏 `QSpinBox`（`m_spinMaxSteps`，200–20000，默认 1200）控制，
改动时直接写进正在跑的 Runner。

## 联机协议加固（FR-NET-06 ~ 08）

- **帧格式**：`4 字节长度 + 4 字节 CRC32 + JSON 正文`。CRC32 覆盖整个 JSON，任何字节改动都会在
  `protocol::takeFrame` 里被识别并丢弃该帧，不会把半截数据当成合法消息。
- **长度保护**：长度字段为 0 或超过 8 MB 直接判定损坏并清空缓冲，避免伪造长度造成内存暴涨。
- **版本校验**：`kVersion = 2`，`takeFrame` 先查版本再解析消息；握手层另有 hello 里的版本比对，
  不一致时 Welcome 返回拒绝原因（「协议版本不一致」）。
- **字段完整性**：`jsonToSnapshot` / `jsonToCommand` / `jsonToReceipt` 对必填字段（单位坐标、血量、
  阵营、指令类型等）逐一校验，缺字段或取值非法整帧拒绝，由 `Client/Server` 发出 `protocolError`，
  界面在战报里提示「数据被篡改或损坏 / 协议校验失败」，不会静默采用坏数据。
- **想定同步**：新增 `Script` 消息，正文 `{script, checksum}`，`checksum` 是对脚本字节的 CRC32。
  客户端连接成功时主机补发当前想定；主机改变想定/部署时广播；客户端在未开战时改部署会回传主机，
  由主机校验后转发给其余客户端（主机为主）。开战瞬间主机会把最终部署打包成同一格式的想定广播，
  所以加入的客户端看到的是本局真实的兵种和站位，而不是默认想定。
- **异常上报**：`GameClient::protocolError`、`GameServer::protocolError` 分别连到界面战报。

