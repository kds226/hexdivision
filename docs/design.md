# 概要设计说明书

| 项 | 内容 |
|---|---|
| 文档编号 | HD-HLD-001 |
| 版本 | v0.1 |
| 状态 | 草稿 |
| 依据 | 《软件需求规格说明书》HD-SRS-001 v0.2 |
| 编写日期 | 2026-11-28 |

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
| 对象组织 | 基类 → 武器类型 → 型号 三层继承 | CON-TECH-04 |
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

| # | 模块 | 层 | 职责一句话 | 对应需求域 |
|---|---|---|---|---|
| 1 | `domain/weapon` | 领域 | 武器类型与型号的定义、30 个型号的注册与查表 | UNIT |
| 2 | `domain/unit` | 领域 | 单个作战单元的状态与行为 | UNIT、MOVE、COMBAT |
| 3 | `domain/battlefield` | 领域 | 矩形战场、坐标换算、障碍物、半场判定 | MAP |
| 4 | `domain/targeting` | 领域 | 为单元选择射程内最近的可见敌方目标 | COMBAT |
| 5 | `domain/combat` | 领域 | 伤害裁决与修正项链 | COMBAT |
| 6 | `sim/steprunner` | 推演 | 按固定步长推进、暂停/单步/重置、产出行状态报告 | STEP、CONC |
| 7 | `sim/scriptloader` | 推演 | 解析脚本、校验半场与造价 | SCRIPT |
| 8 | `core/log` | 基础 | 分级日志输出，供裁决与推进留可追溯记录 | MAINT |
| 9 | `infra/recordstore` | 基础 | 推演记录写入 SQLite 与按局查询 | DATA |
| 10 | `net/protocol` | 基础 | 消息类型定义与快照/指令的序列化 | NET |
| 11 | `net/server` | 基础 | 主机侧：监听、客户端管理、快照广播 | NET |
| 12 | `net/client` | 基础 | 客户端：连接、指令上传、快照接收 | NET |
| 13 | `ui/mainwindow` | 表现 | 四块布局的装配与菜单 | UI |
| 14 | `ui/battleview` | 表现 | 战场渲染、缩放平移与点选 | UI、MAP |
| 15 | `ui/panels` | 表现 | 单元信息、推演控制、状态报告三块面板 | UI |

### 3.3 模块依赖

| 模块 | 依赖 | 依赖方式 |
|---|---|---|
| `ui/mainwindow` | `ui/battleview`、`ui/panels`、`sim/steprunner`、`net/server`、`net/client` | 组装与信号槽 |
| `ui/battleview` | `domain/battlefield`、`domain/unit` | 只读 |
| `ui/panels` | `sim/steprunner`、`domain/unit` | 只读快照 |
| `sim/steprunner` | `domain/*`、`domain/combat`、`domain/targeting`、`net/protocol` | 调用；快照交协议层序列化 |
| `sim/scriptloader` | `domain/weapon`、`domain/battlefield` | 构造对象 |
| `domain/combat` | `domain/unit`、`domain/weapon` | 只读 |
| `domain/unit` | `domain/weapon` | 只读型号数据 |
| `domain/targeting` | `domain/unit`、`domain/battlefield` | 只读 |
| 各层 | `core/log` | 单向调用 |
| `domain/weapon`、`domain/battlefield` | 无（仅 Qt Core） | — |

无循环依赖。领域层四模块之间只有单向只读依赖。

### 3.4 测试组织

单元测试与被测代码分目录存放，与源码同仓库：

| 目录 | 内容 |
|---|---|
| `tests/` | 单元测试工程，用 Qt Test（`QT += testlib`），按被测模块命名 `test_<模块>.cpp` |
| `tests/main.cpp` | 测试入口，聚合各测试类 |

可测性由分层保证：领域层不依赖 Qt Widgets，五个领域模块都能脱离界面直接构造与断言。
基础层中 `core/log` 与 `infra/*` 允许在测试中被替换或跳过（数据库用临时文件、网络用回环）。

## 4 模块设计

每个模块给出职责、输入、输出、对外接口与耦合内聚等级。

### 4.1 `domain/weapon`

- **职责**：定义武器类型与型号的静态属性；提供 30 个型号的注册表与按标识查表。
- **输入**：内置型号表（代码内常量）+ 可选想定覆盖值。
- **输出**：按 `type + model` 返回型号参数；按类型列出型号清单。
- **对外接口**：`const ModelSpec* findModel(type, model)`、`QList<QString> types()`、`QList<QString> modelsOf(type)`。
- **内聚**：功能内聚（只做型号查表一件事）。
- **耦合**：数据耦合；对上层只传 `ModelSpec` 值，不暴露内部容器。

### 4.2 `domain/unit`

- **职责**：一个作战单元的运行状态——位置、速度、方向、生命值、弹药、索敌目标、状态机。
- **输入**：型号参数（构造时）+ 每步的推进量与伤害。
- **输出**：当前状态；`isAlive()`、`currentSpeed()`（随生命值变化）。
- **对外接口**：`update(dt)`、`applyDamage(int)`、`setHeading(double)`、`snapshot()`。
- **内聚**：功能内聚；状态机迁移集中在一处（顺序内聚）。
- **耦合**：数据耦合；只依赖 `WeaponType/Model` 的只读数据。

### 4.3 `domain/battlefield`

- **职责**：矩形战场尺寸与半场判定、坐标与像素换算、障碍物阻挡判定。
- **输入**：战场尺寸、障碍物列表、查询点或线段。
- **输出**：是否在本方半场、是否被阻挡、像素坐标。
- **对外接口**：`isInOwnHalf(side, x, y)`、`blocked(x, y)`、`blockedSegment(a, b)`、`toPixel(pos)`、`fromPixel(px)`。
- **内聚**：功能内聚。
- **耦合**：数据耦合；不持有单元，只做几何判定。

### 4.4 `domain/targeting`

- **职责**：为给定单元选出射程内、距离最近的敌方有效单元。
- **输入**：己方单元、全体单元列表、视野判定回调。
- **输出**：目标指针或空。
- **对外接口**：`Unit* nearest(Unit* self, const QList<Unit*>& all, const Visibility& vis)`。
- **内聚**：功能内聚。
- **耦合**：数据耦合；用**平方距离**比较，避免开方。
- **说明**：视野约束通过回调解耦，二期接入真视野时只替换回调，不改本模块。

### 4.5 `domain/combat`

- **职责**：按修正项链计算强度并结算伤害；产出可解释的修正项明细。
- **输入**：攻方与守方的单元、修正项链、上下文（是否工事内等）。
- **输出**：伤害值 + 修正项清单。
- **对外接口**：`Damage resolve(attacker, defender, context)`；`ModifierChain::add(DamageModifier*)`。
- **内聚**：功能内聚。
- **耦合**：数据耦合；修正项通过**接口注入**，新增修正项不改本模块（NFR-MAINT-01）。

### 4.6 `sim/steprunner`

- **职责**：按固定步长推进推演；管理运行状态；每步产出一份不可变状态快照。
- **输入**：初始单元集合、战场、想定参数、控制命令。
- **输出**：状态快照（供界面与记录使用）、胜负判定结果。
- **对外接口**：`start()`、`pause()`、`resume()`、`step()`、`reset()`、信号 `snapshotReady(Snapshot)`。
- **内聚**：过程内聚（每步按固定顺序：推进 → 索敌 → 裁决 → 清理 → 报告）。
- **耦合**：数据耦合；向下调用领域层，向上只发信号，不直接操作控件。

### 4.7 `sim/scriptloader`

- **职责**：解析脚本 JSON，构造单元，校验半场与造价，返回可读错误。
- **输入**：脚本文件路径。
- **输出**：单元集合 + 想定参数；或错误列表（含行号与原因）。
- **对外接口**：`LoadResult load(const QString& path)`。
- **内聚**：功能内聚。
- **耦合**：外部耦合（依赖脚本格式），按工程规范 §4.3 已抽成独立的 IO 模块。

### 4.8 `core/log`

- **职责**：提供分级日志（ERROR / WARN / INFO / DEBUG），供各层输出可追溯的运行记录。
- **输入**：级别、模块名、消息。
- **输出**：格式化后的日志行，默认写标准错误，可配置写文件。
- **对外接口**：`Log::error(module, msg)`、`warn`、`info`、`debug`；`Log::setLevel(level)`。
- **内聚**：功能内聚。
- **耦合**：无外部耦合；各层通过它输出日志，形成单向依赖（各层 → core/log）。
- **约定**：默认级别 INFO；交战裁决、机动消耗、视野判定必须输出可追溯日志（工程规范 §4.7）。

### 4.9 `infra/recordstore`

- **职责**：把每步快照写入 SQLite；按局查询历史；读出某局全部快照用于回放。
- **输入**：局标识、快照。
- **输出**：历史列表、快照序列。
- **对外接口**：`beginRun()`、`appendSnapshot(step, snapshot)`、`listRuns()`、`loadRun(id)`。
- **内聚**：功能内聚。
- **耦合**：外部耦合（依赖 SQLite 表结构）；表结构变更只影响本模块。

### 4.10 `net/protocol`

- **职责**：定义联机消息类型与序列化格式，服务端与客户端共用。
- **输入**：快照、指令、脚本等业务对象。
- **输出**：可传输的字节流；或反向解析出的业务对象。
- **对外接口**：`encodeSnapshot(Snapshot)`、`decodeSnapshot(bytes)`、`encodeCommand(Command)`、
  `decodeCommand(bytes)`、`MessageType`。
- **内聚**：功能内聚。
- **耦合**：数据耦合；服务端与客户端都只依赖本模块的类型，彼此不直接依赖。
- **说明**：协议的版本字段随消息发送，服务端与客户端版本不一致时拒绝连接，避免静默错配。

### 4.11 `net/server`

- **职责**：主机侧联机——监听端口、管理客户端、每步广播快照、接收并校验客户端指令。
- **输入**：本步快照、客户端连接与上传的指令。
- **输出**：广播字节流；交给 `StepRunner` 的指令队列。
- **对外接口**：`listen(port)`、`broadcastSnapshot(snapshot)`、信号 `commandReceived(Command)`、
  `clientJoined/Left(side)`。
- **内聚**：功能内聚。
- **耦合**：数据耦合；只经 `net/protocol` 与外界交换数据，不感知领域模型细节。
- **约定**：客户端只能指挥本方；越权指令丢弃并记 WARN 日志。断线不影响主机继续推演。

### 4.12 `net/client`

- **职责**：客户端联机——连接主机、上传本方指令、接收并渲染快照。
- **输入**：主机地址与端口、本地操作。
- **输出**：上传的指令；交给界面的快照。
- **对外接口**：`connectTo(host, port)`、`sendCommand(Command)`、信号 `snapshotReceived(Snapshot)`、
  `disconnected()`。
- **内聚**：功能内聚。
- **耦合**：数据耦合；只依赖 `net/protocol`。
- **约定**：客户端**不本地计算推演**，只渲染主机下发的快照；步号跳号时提示并中止同步（FR-NET-06）。

### 4.13 `ui/mainwindow`

- **职责**：装配四块布局、菜单与状态栏；连接推演层信号。
- **输入**：用户操作、推演快照。
- **输出**：界面变化。
- **对外接口**：Qt 主窗口，无对外 API。
- **内聚**：功能内聚。
- **耦合**：数据耦合；只通过信号槽与推演层交互，不直接调用其内部方法。

### 4.14 `ui/battleview`

- **职责**：绘制战场、障碍物、单元与射程圈；处理点选与视图缩放平移。
- **输入**：快照、选中状态、视图参数。
- **输出**：绘制结果；选中单元信号。
- **内聚**：功能内聚。
- **耦合**：数据耦合；只读 `battlefield` 与快照。

### 4.15 `ui/panels`

- **职责**：单元信息面板、推演控制区、状态报告区三块。
- **输入**：快照、选中单元、控制命令。
- **输出**：界面更新；控制信号。
- **内聚**：功能内聚（三块各自单一职责，合为一个目录便于复用快照）。
- **耦合**：数据耦合。

### 4.16 耦合与内聚汇总

| 模块 | 内聚等级 | 耦合等级 | 说明 |
|---|---|---|---|
| `domain/weapon` | 功能 | 数据 | 只做查表，值传递 |
| `domain/unit` | 功能 | 数据 | 状态自洽，不反向依赖上层 |
| `domain/battlefield` | 功能 | 数据 | 纯几何判定 |
| `domain/targeting` | 功能 | 数据 | 视野用回调解耦 |
| `domain/combat` | 功能 | 数据 | 修正项接口注入 |
| `sim/steprunner` | 过程 | 数据 | 每步固定顺序 |
| `sim/scriptloader` | 功能 | 外部 | 依赖脚本格式，已隔离 |
| `core/log` | 功能 | 无 | 只被调用，不反向依赖业务模块 |
| `infra/recordstore` | 功能 | 外部 | 依赖表结构，已隔离 |
| `net/protocol` | 功能 | 数据 | 只定义消息格式 |
| `net/server` | 功能 | 外部 | 依赖传输，已隔离 |
| `net/client` | 功能 | 外部 | 依赖传输，已隔离 |
| `ui/mainwindow` | 功能 | 数据 | 信号槽交互 |
| `ui/battleview` | 功能 | 数据 | 只读快照 |
| `ui/panels` | 功能 | 数据 | 只读快照 |

**无内容耦合、无公共耦合、无控制耦合**：不使用全局可变变量；不通过参数开关控制他模块执行路径；
三个外部耦合都已抽成独立模块，符合工程规范 §4.3 的允许条件。

## 5 面向对象设计

### 5.1 类结构

类图见《软件需求规格说明书》§7.3（图 7-4），本文不重复绘制。设计阶段相对需求模型的变化：

| 变化 | 说明 |
|---|---|
| 新增 `StepRunner` | 承载步进循环与状态机，需求模型中的「推演步进」落为具体类 |
| 新增 `ScriptLoader`、`RecordStore`、`NetTransfer` | 三个外部耦合模块的封装类 |
| `Model` 增加工厂方法 | `Model::newUnit()` 负责实例化，避免上层 `switch` 型号 |
| `DamageModifier` 改为纯接口 | 修正项通过 `ModifierChain::add()` 注入 |

### 5.2 关键设计决策

| 决策 | 理由 | 对应要求 |
|---|---|---|
| **三层继承**：`WeaponType`（抽象）→ `Model`（抽象）→ 具体型号 | 满足「类型 × 型号」两层分类；新增型号只加类，不改既有代码 | CON-TECH-04、FR-UNIT-03 |
| **析构函数为虚** | 单元通过基类指针统一管理，非虚析构会导致派生类资源泄漏 | 面向对象评分项 |
| **型号表集中为常量表** | 型号参数是数据不是逻辑，集中一处便于对账与调参 | FR-UNIT-02 |
| **修正项做成接口 + 链** | 新增修正项不改既有代码，是「可扩展」的落点 | NFR-MAINT-01、FR-COMBAT-05 |
| **快照不可变** | 跨线程传递无需加锁，界面与推演解耦 | FR-CONC-01 ~ 02 |
| **索敌用平方距离** | 避免每步对每个候选目标开方 | NFR-PERF-01 |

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
| weapon | `domain/weapon.h` | `ModelSpec`、`WeaponRegistry` |
| unit | `domain/unit.h` | `Unit`、`UnitState` |
| battlefield | `domain/battlefield.h` | `Battlefield`、`Vec2`、`Obstacle` |
| targeting | `domain/targeting.h` | `TargetSelector` |
| combat | `domain/combat.h` | `Damage`、`DamageModifier`、`ModifierChain`、`CombatResolver` |
| steprunner | `sim/steprunner.h` | `StepRunner`、`Snapshot` |
| scriptloader | `sim/scriptloader.h` | `ScriptLoader`、`LoadResult` |
| log | `core/log.h` | `Log`、`LogLevel` |
| recordstore | `infra/recordstore.h` | `RecordStore` |
| protocol | `net/protocol.h` | `MessageType`、`encodeSnapshot`、`encodeCommand` |
| server | `net/server.h` | `GameServer` |
| client | `net/client.h` | `GameClient` |
| battleview | `ui/battleview.h` | `BattleView` |
| panels | `ui/panels.h` | `InfoPanel`、`ControlPanel`、`ReportPanel` |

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

30 个型号的完整参数见需求文档附录 A，本文不重复。

### 7.2 脚本

脚本格式见需求文档附录 B。加载流程：读文件 → 解析 JSON → 逐条校验（字段完整、型号存在、
位置在本方半场）→ 汇总造价并与上限比较 → 全部通过才构造单元。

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
| 推演线程 | 跑 `StepRunner`，按步长推进 |

- 推演线程每完成一步，产出一份 `Snapshot`（值语义、不可变），通过信号槽投递给主线程。
- 主线程只读快照，**不持有任何推演对象的指针**。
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
| MAP 战场区域 | `domain/battlefield`、`ui/battleview` |
| SCRIPT 脚本与部署 | `sim/scriptloader` |
| UNIT 单元与武器 | `domain/weapon`、`domain/unit` |
| MOVE 推进 | `domain/unit`、`domain/battlefield` |
| COMBAT 交战 | `domain/targeting`、`domain/combat` |
| STEP 推演步进 | `sim/steprunner` |
| WIN 胜负 | `sim/steprunner` |
| UI 界面与人机交互 | `ui/mainwindow`、`ui/battleview`、`ui/panels` |
| CONC 并发 | `sim/steprunner` 与界面线程的分工 |
| NET 网络与联机 | `net/protocol`、`net/server`、`net/client` |
| DATA 推演记录与回放 | `infra/recordstore` |
| 日志与可追溯 | `core/log`（对应 NFR-MAINT-03） |
| VIS / EW / FAC / AIR | 二期，接口预留：视野以回调注入 `TargetSelector`，设施以 `Battlefield` 扩展 |
